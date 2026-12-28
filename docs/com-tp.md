# Com TP reception and transmission

English | [简体中文](com-tp.zh-CN.md) |
[Configuration](bsw-configuration.md#buffered-tp) |
[Coverage](bsw-requirements.md#com)

AUTOSAR CP R26-11. Com and CanTp exchange buffered SDUs
through PduR. [CanTp](cantp.md) handles frames. A TP I-PDU uses the
[TP callbacks][api] even for a single frame (SF). Both TP and NORMAL
use `PduR_ComTransmit`. Only NORMAL uses [pulls](com-trigger-transmit.md).

## Routing and ownership

For local 1:1 routes, PduR maps each ID into the callee's domain and
forwards buffers, lengths, results and retry information directly.
[Reception][rx] and [transmission][tx] use these callbacks.

| CanTp calls | PduR calls | Com service ID |
| --- | --- | --- |
| PduR_CanTpStartOfReception | Com_StartOfReception | 0x46 |
| PduR_CanTpCopyRxData | Com_CopyRxData | 0x44 |
| PduR_CanTpRxIndication | Com_TpRxIndication | 0x45 |
| PduR_CanTpCopyTxData | Com_CopyTxData | 0x43 |
| PduR_CanTpTxConfirmation | Com_TpTxConfirmation | 0x48 |

Com owns a session per active TP I-PDU. Borrow pointers only during a call.
Guard state with SchM, call external services and [hooks](com-callouts.md)
outside the area and recheck ownership on return. Reject invalid IDs,
directions, states and required pointers even with DET off.
Use [ComStack types][types] `BufReq_ReturnType`, `TpDataStateType` and
[`RetryInfoType`][retry]. Count SDU bytes in `PduLengthType`.

## Reception

1. [Start][start] reserves the buffer. Zero total length means unknown.
   Return full capacity on success. Oversize returns `BUFREQ_E_OVFL`,
   stopped or occupied returns `BUFREQ_E_NOT_OK`. Rejection leaves the
   output and any existing session intact. No final callback is due.
   Allow null `info` only without initial data or metadata.
2. Save addressing at start. Treat the [SF or first frame (FF)][first]
   as a preview. Commit its payload once via `Com_CopyRxData`. Check each
   chunk against both remaining capacity and any known total before copying.
   Return remaining capacity. A zero-byte copy queries it. A failed copy
   returns `BUFREQ_E_NOT_OK` without advancing or writing any bytes.
3. The host treats a mismatch with a known total as a reception failure.
   On success reset shared Rx monitoring at indication (00715) and run the
   Rx hook once, even for DEFERRED. For a [short but complete SDU][short],
   process complete signals, skip partial groups and treat a missing update
   bit on a complete field as set. Skip a dynamic tail starting beyond the
   received end. At the end its length is zero. Check before subtracting.
4. A failed indication skips the hook. Both failure and [hook veto][hook]
   invoke configured invalid actions for **all** signals and groups
   (00838, 00839). NOTIFY keeps the old value. REPLACE processes the initial
   value. Discard session metadata on failure or veto. Preserve old values
   on clear update bits and filter rejection (00882). Only received updates
   refresh bit-specific deadlines. No partial copy refreshes a timer or
   changes a published value or group shadow.
5. Publish immediately or follow [deferred reception](rx-contract.md).
   Keep the latest accepted value and length per signal or group separate
   from reassembly. Preserve each configured notification and publish the
   [latest accepted metadata](com-metadata.md) per I-PDU before callbacks.

## Transmission

- Follow [explicit send](com-explicit-send.md) and [timing](com-tx-timing.md).
  Before each submission sample current bytes, logical length and persistent
  or default metadata together. Apply any saved one-shot override. Freeze
  the result of the Tx hook before PduR calls `CanTp_Transmit`.
  Commit ownership on acceptance, accounting for inline completion.
  On immediate rejection release the provisional image. Only this rejection
  can cause Com Retry with fresh data at the next Tx tick.
- Keep accepted bytes, update bits and addressing immutable until the
  [terminal result][large] (00662). Writes affect future submissions.
  Skip overlapping scheduled sends and report
  `COM_E_SKIPPED_TRANSMISSION` (00863). A mode change leaves the transfer
  running. For either [explicit service][explicit] retain the accepted
  request across the lock and respect MDT after release (00867, 00868).
  Use the existing host merge rule. The last accepted explicit request
  selects the override, copied before return.
- [CopyTxData][copy] supplies exactly the requested bytes. Insufficient data
  returns `BUFREQ_E_BUSY` without partial output or cursor advance.
  Return remaining logical bytes. Both copy APIs allow null data for zero
  bytes. Tx also processes retry state on a zero-byte call.
  `TP_DATACONF` confirms earlier copies, `TP_CONFPENDING` retains them and
  `TP_DATARETRY` rewinds by `TxTpDataCnt` from the cursor. Reject a rewind
  past unconfirmed data before subtraction. [CanTp][segment] passes null
  retry and retries BUSY within N_Cs. No segment reruns a Com hook.
  Invalid sessions or rewinds return `BUFREQ_E_NOT_OK` without copying.
  An undefined `TpDataState` is a parameter error (`SWS_Com_00693`,
  `SWS_COMTYPE_00027`, `SWS_Com_91014`). With DET on, Com reports
  `COM_E_PARAM` before entering TxIPdu. With DET off, it returns
  `BUFREQ_E_NOT_OK` without touching the cursor or caller storage.
- TRANSMIT clears live bits on acceptance. CONFIRMATION clears them only
  on successful TP completion. Only an eligible whole-message success
  reloads unexpired MDT or counts toward N+1 confirmations of its own
  sequence. A failed completion never triggers Com Retry.

## Deadlines and shutdown

Keep the [Tx deadline rules](com-tx-timing.md), including immediate
rejection and N-Times. Copies and retries never extend the deadline.
On expiry notify once, expire pending requests with Retry enabled and
[request cancellation][dm] via `PduR_ComCancelTransmit` when configured.
[PduR][route] maps the destination ID to `CanTp_CancelTransmit` and
returns its result unchanged. A disabled route returns `E_NOT_OK` without
calling CanTp. Com ignores the return for timeout handling.
[Successful cancellation][cancel] can deliver a negative confirmation
inline. Timeout alone never releases an active image. With Retry off,
an inline release lets MDT-delayed work run that tick (00812). Select
its address before timeout callbacks can queue another request.

The [Mixed 29 loopback](../tests/integration/cantp/stack/test_stack.c)
binds event `0x31` to the Rx tail and `0x62` to the Tx flag. A three-tick
Rx deadline continues during assembly. A separate six-tick Tx deadline
requests cancellation while waiting for FC. Neither timeout publishes
partial data. CanTp reports N_Cr separately. A subsequent SF produces
one `PREPASSED` per direction. With reception monitoring disabled, a
segmented transfer on either bus still delivers data and reports Tx
success alone. Com does not request Rx cancellation.

The [route loopback](../tests/integration/routes/test_routes.c) advances
only Com while testing its Tx deadlines. The 10-byte Classical CAN
transfer uses three ticks for the first request and two thereafter.
The 69-byte FD transfer uses two and three. For each route, first
deliver CTS after expiry, then on a later transfer deliver CTS one
tick before expiry and confirm the CF after expiry. Each timeout
reports one `PREFAILED` to its own event, even without a user timeout
callback. With cancellation enabled, late CTS cannot start a CF and
confirmation of an already posted CF earns no ACK. With cancellation
disabled, the transfer completes and the ACK still arrives. Neither
late result reports `PREPASSED`. Reuse the route immediately and check
the new payload, ACK handle and `PREPASSED` on the next success.
The one-byte SF has a one-tick deadline and never requests cancellation.
It reports `PREFAILED` once for `0x604`. Its late confirmation still
delivers the ACK without a second Dem report.

TP-30/31 also overlap the two segmented sends on separate channels.
The [external ECU](../tests/integration/tp_routes.cmake) disables
cancellation on one sender at a time. First leave both CanTp `Tc` flags
on so an unwanted request would cancel the transfer. Repeat with only
the corresponding peer's `Tc` off.
Run both choices with two NORMAL routes per direction and DET off,
then with pure TP and DET on. Check the ACK and Dem results per route.
Submit FD one Com tick before Classical CAN. The subsequent deadlines
expire together. Require one `PREFAILED` each for `0x430` and `0x431`
in either order. Reverse the start order and let only Classical CAN
expire. Deliver its late CTS, then complete FD on its last valid tick.
Only FD reports `PREPASSED`. Reuse both channels and verify both payloads.

TP-21 and TP-26–29 check [success callbacks](com-tx-timing.md#tx-success-notifications)
after whole transfers. Skipped periods and segment copies earn no success.
TP-27 checks that rejection and acceptance alone leave the count at zero.
Only the two successful confirmations advance it to one and two. Both
ACK callbacks that resubmit verify that the old TP session has closed.
On STREAM, the inline ACK or a synchronous Dem monitor callback writes
a new flag after Transmit clearing. Check bit 56 with Retry on and off.
If Dem restarts the group first, the next tick sends the new image
without the old three-tick MDT. On MARKED, an asynchronous callback
writes after Confirmation clearing. Both next images retain the update
bit. A duplicate result for an idle session has no effect.

Stopping the last group stops both directions and monitoring immediately.
Discard partial reception, cancel pending work and issue configured Tx
error notifications. For N-Times, intermediate successes release the
image but leave the user trigger unconfirmed until N+1 (00479, 00305).
TP-32 checks both inline and asynchronous final success after two
asynchronous results. A failure releases the session while leaving the
user trigger unconfirmed. The last stop reports it unless a subsequent
successful submission has already confirmed the data.
[Stop notifications](com-groups.md#unconfirmed-tx-triggers) follow the
same trigger rules for NORMAL and TP.
Reject copies and ignore stopped indications.
The host must drain the old lower session before reusing the route after
restart. A callback carries only an ID.

## Acceptance contract

[Reception](../tests/unit/Com/test_com_tp.c) covers TP-05–16 and
[transmission](../tests/unit/Com/tptx/test_tp_tx.c) covers TP-17–32 and
DIAG-04/05 with DET on and off. Check error reports, return values,
untouched outputs and recovery after rejection.

DIAG-05 casts 3 to `TpDataStateType` only in the host test. This deliberate
exception to advisory MISRA C:2025 R10.5 supplies a value outside the three
defined states without changing the public enum or the production code.
Recheck the test if the set of legal states changes.

Use normal addressing and physical communication for frame lengths.
Place a fixed signal's update bit beyond the first chunk for TP-29.
On a shared 72-byte I-PDU, replay all 65 pending bytes, then rewind
9 bytes and copy the last 16. Check the signal, fill and final update
bit before and after a preserving restart.
For TP-30, confirm the first request after five of its six ticks.
On the next request, the pending dynamic tail sets a four-tick deadline.
The fixed signal triggers transmission and owns the callback but has a
nine-tick period. Check that neither notification nor cancellation occurs
early. After cancellation fails, read the submitted data and check that
neither action repeats over the next four ticks.
Without a positive regular period, reject timeout cancellation even if
the I-PDU has a positive first interval.

- TP-01 runs the two CAN profiles and the C99 consumer without TP.
  TP-04 permutes the peer, PduR and Com handles. Check all five callbacks,
  including zero-length queries, overflow and terminal failure.
- TP-02 checks [singlecast bindings](../config/tp_routes.h) and address
  widths in both directions. Reject missing or reversed FC, shared
  callbacks, nonempty spare bindings, three bytes,
  oversized tuples and binding mismatches. Preserve the fifth Mixed 29 byte
  across deferred publication, group reads, Tx hooks and retries.
- TP-03 checks [storage and bit layouts](../tests/unit/Com/test_com_layout.c)
  and accepts a fixed 12-byte UINT8_N on Classical CAN TP.
- TP-10/11 use a four-byte prefix and a 512-byte maximum tail. Declare and
  deliver two bytes. Process the signal at offset 0 as updated despite
  its absent update bit at offset 3. Skip the tail. Declaring four but
  copying two fails the session.
- TP-14 also completes A and B before one Rx tick. If both pass the hook,
  a clear bit, filter rejection or NOTIFY in B preserves A's pending field
  with B's metadata. An invalid LEFT (255) or RIGHT (254) produces one
  deferred group notification through LEFT's slot 1 with handle 65535.
  STATE uses slot 0. Two accepted updates yield two acknowledgements.
  Both read B's value and metadata. Run the Rx hook once per successful
  indication, never again at publication. A later invalidation must not
  replay either acknowledgement.
- TP-16 takes the shared first interval of three ticks from LEVEL and
  the period of four from STREAM. Exclude STATE's shorter intervals of
  two then three ticks from both minima. The group uses five then three.
  Check eight ticks, pause monitoring for four, then repeat the schedule.
  Repeated enable preserves the count. Re-enabling after the pause
  reloads the first intervals.
- TP-30/31 permute IDs. Check the cancellation target, both return values
  and the original Com ID on completion. Reject swapped return handles
  and missing required metadata. Test both Retry settings and a disabled
  route. STREAM must deliver handle 42 from timeout slot 0 with Retry
  enabled and slot 65535 with Retry disabled. All lower slots in the
  full table fail the test if called. With just the last function
  cleared in a test copy, the binding check must accept the first
  65535 entries and reject the full table. Combine TP-26 and TP-32
  by stopping after each success.

| ID | Expected result |
| --- | --- |
| TP-01 | Both ECUs without TP retain NORMAL, NM and C99 consumer behavior. |
| TP-02 | Reject missing FC, wrong direction and inconsistent metadata. |
| TP-03 | Reject overlapping storage, overflow and illegal update bits. |
| TP-04 | Permute IDs and check all five callbacks and result propagation. |
| TP-05 | Start with 0 or maximum returns full capacity. |
| TP-06 | Maximum + 1 leaves output intact. Next legal start succeeds. |
| TP-07 | Com rejects a second start and preserves the session and address. |
| TP-08 | SF and FF previews appear exactly once in the assembled SDU. |
| TP-09 | Zero-byte query preserves position. Excess data fails atomically. |
| TP-10 | Keep complete fields in short SDUs. Reject a total mismatch. |
| TP-11 | Empty and maximum dynamic tails round-trip at exact length. |
| TP-12 | Abort skips the hook. Abort and veto apply NOTIFY and REPLACE. |
| TP-13 | IMMEDIATE publishes once at completion with the saved address. |
| TP-14 | DEFERRED protects A during B and counts accepted updates. |
| TP-15 | Clear bit keeps its timer. Filter veto keeps values and shadow. |
| TP-16 | Shared and independent Rx deadlines. Success reloads the shared timer even if the hook vetoes delivery. |
| TP-17 | After FF, new writes leave later bytes and active address intact. |
| TP-18 | Exact copy succeeds. BUSY preserves destination and position. |
| TP-19 | Query and confirm prior bytes at zero length without advancing. |
| TP-20 | Replay pending bytes exactly. Reject rewind into confirmed data. |
| TP-21 | Periodic overlap reports one skip. No second session starts. |
| TP-22 | Locked explicit send waits for release and MDT even in NONE. |
| TP-23 | Reuse caller storage. Override B survives, then persistent A. |
| TP-24 | Entry and submission hooks run. Veto prevents lower submission. |
| TP-25 | Only eligible final success reloads a running MDT. |
| TP-26 | An initial or repeated equal write leaves the TP schedule intact. Only N+1 successes for the new event count after a mode switch. |
| TP-27 | Retry with fresh length and data. Keep the original deadline. |
| TP-28 | Inline completion counts once. Late failure starts no retry. |
| TP-29 | Check both live clear points and original bits in later chunks. |
| TP-30 | Expiry notifies once. Cancel refusal keeps the image locked. |
| TP-31 | Cancel succeeds. Inline failure releases once without retry. |
| TP-32 | Stop mid-copy, restart and drain without altering new state. With zero repetitions, acknowledge the sampled send once and report only the hook's later write at stop. |
| DIAG-04 | At T7 a periodic slot and a repetition overlap active transfers. Report two skips before a third I-PDU's timeout notification. Read both original snapshots, resume the cycle at T8, confirm the event at T9, check no repetition at T10 and finish at T11. |
| DIAG-05 | Reject retry state 3 via PduR with Retry on and off. Check the DET stop for a zero-byte query and preservation of the unconfirmed window with DET off. |

[CanTp acceptance](cantp.md#acceptance-contract) covers TP-33–36. Recheck
addressed cases with the [ECUC layouts](bsw-configuration.md#cantp).

[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=69
[short]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[route]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=55
[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=36
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=41
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=113
[first]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=27
[hook]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=130
[explicit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[large]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=59
[copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=115
[segment]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[cancel]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=54
[types]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=17
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=18

<!-- SPDX-License-Identifier: Apache-2.0 -->
