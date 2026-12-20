# Com TP reception and transmission

English | [简体中文](com-tp.zh-CN.md) |
[Configuration](bsw-configuration.md#buffered-tp) |
[Coverage](bsw-requirements.md#com)

AUTOSAR CP R26-11. Com receives buffered SDUs from a test peer and sends
through PduR to a CanTp stub. PduR reception and CanTp frame processing
remain planned. A TP I-PDU uses the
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
`RetryInfoType`. Count SDU bytes in `PduLengthType`.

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

Stopping the last group stops both directions and monitoring immediately.
Discard partial reception, cancel pending work and issue configured Tx
error notifications. For N-Times, intermediate successes release the
image but leave the user trigger unconfirmed until N+1 (00479, 00305).
Reject copies and ignore stopped indications.
The host must drain the old lower session before reusing the route after
restart. A callback carries only an ID.

## Acceptance contract

[Reception](../tests/unit/Com/test_com_tp.c) covers TP-05–16 and
[transmission](../tests/unit/Com/tptx/test_tp_tx.c) covers TP-17–32
with DET on and off. Use CanTp and simulated CAN for TP-33–36. Check error reports,
return values, untouched outputs and recovery after rejection.
Use normal addressing and physical communication for frame lengths.
Place a fixed signal's update bit beyond the first chunk for TP-29.

- TP-03 also accepts a fixed 12-byte UINT8_N on Classical CAN TP.
- TP-10/11 use a four-byte prefix and a 512-byte maximum tail. Declare and
  deliver two bytes. Process the signal at offset 0 as updated despite
  its absent update bit at offset 3. Skip the tail. Declaring four but
  copying two fails the session.
- TP-14 also completes A and B before one Rx tick. If both pass the hook,
  a clear bit, filter rejection or NOTIFY in B preserves A's pending field
  with B's metadata. Two accepted updates yield two acknowledgements.
  Both read B's value and metadata. Run the Rx hook once per successful
  indication, never again at publication.
- TP-30/31 permute IDs. Check the cancellation target, both return values
  and the original Com ID on completion. Reject swapped return handles
  and missing required metadata. Test both Retry settings and a disabled
  route. Combine TP-26 and TP-32 by stopping after each success.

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
| TP-16 | Shared Rx DM resets on success even if the hook vetoes delivery. |
| TP-17 | After FF, new writes leave later bytes and active address intact. |
| TP-18 | Exact copy succeeds. BUSY preserves destination and position. |
| TP-19 | Query and confirm prior bytes at zero length without advancing. |
| TP-20 | Replay pending bytes exactly. Reject rewind into confirmed data. |
| TP-21 | Periodic overlap reports one skip. No second session starts. |
| TP-22 | Locked explicit send waits for release and MDT even in NONE. |
| TP-23 | Reuse caller storage. Override B survives, then persistent A. |
| TP-24 | Entry and submission hooks run. Veto prevents lower submission. |
| TP-25 | Only eligible final success reloads a running MDT. |
| TP-26 | Count N+1 whole successes. Old mode cannot credit a new event. |
| TP-27 | Retry with fresh length and data. Keep the original deadline. |
| TP-28 | Inline completion counts once. Late failure starts no retry. |
| TP-29 | Check both live clear points and original bits in later chunks. |
| TP-30 | Expiry notifies once. Cancel refusal keeps the image locked. |
| TP-31 | Cancel succeeds. Inline failure releases once without retry. |
| TP-32 | Stop mid-copy, restart and drain. Old results change no new state. |
| TP-33 | Classical CAN 7/8 bytes use SF / FF+CF. Reject functional FF. |
| TP-34 | FD TX_DL 64, lengths 62/63/64/125/126 need 1/2/2/2/3 data frames. |
| TP-35 | FD 72 bytes ends with 10 data bytes, PCI and one pad at DLC 9. |
| TP-36 | Check FC, BS and STmin. Wrong sequence aborts reception once. |

CanTp routes SF, FF, consecutive frames (CF) and reverse flow control (FC)
through LSduR. Frame confirmations go to CanTp. Check overflow FC only
for FF. Only CanTp adds [TP padding][pad] to a valid CAN FD data length.
Exclude PCI and padding from delivered bytes.

- TP-33 distinguishes TP-07 from a [new SF or FF][restart] on a busy Rx
  channel. Without frame metadata, the same N_AI ends the old reception
  with failure before restarting. Ignore a different N_AI or an incoming
  SF or FF with metadata. Neither case starts another Com session.
- TP-36 uses distinct [addresses][address] for Normal Fixed and Mixed 29.
  FF and CF go from A to B. FC goes from B to A. Check both
  directions and mismatches. Extended and Mixed 11 use no N-PDU metadata.
- TP-36 isolates N_As, N_Ar, N_Bs, N_Cs and N_Cr from Com deadlines.
  Expect one terminal failure callback per aborted session and check
  diagnostics separately. After N_As hold the N-PDU until frame confirmation.
  For [N_Cs][busy] stub CopyTxData to return BUSY, then supply data before
  expiry or stay BUSY until abort. For [N_Br][wait] provide enough space
  for FF but too little for the next block. Check zero-byte queries and
  FC(WAIT) up to WFTmax, then abort if still short.

[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=69
[short]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[route]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=55
[restart]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[busy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=33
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
[address]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=29
[pad]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42
[wait]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=30
[types]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=17

<!-- SPDX-License-Identifier: Apache-2.0 -->
