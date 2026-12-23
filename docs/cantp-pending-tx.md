# CanTp pending Tx N-SDUs

English | [简体中文](cantp-pending-tx.zh-CN.md) |
[CanTp](cantp.md) | [Configuration](bsw-configuration.md#cantp) |
[Coverage](bsw-requirements.md#cantp)

By default a busy Tx channel rejects new requests (00123, 00389).
With queueing enabled, each channel serves requests in FIFO order.
[AUTOSAR CP R26-11 §7.2.3][queue] leaves ordering to the implementation.

## Admission and ownership

- With support enabled, accept a valid request for a different N-SDU on
  the busy channel as pending (00384, 00387). Return `E_OK` immediately
  (00388). An idle channel with only its frame slot busy still rejects.
  A busy CanIf mailbox alone does not cause queueing.
- Reject an active ID ([00206][api]). AOSAR also rejects a duplicate
  pending ID, even with a new address. Preserve the original request.
  Check length, functional SF limit and required address before admission.
- Save the full length and the resolved CAN ID and address prefix for
  the selected [layout](bsw-configuration.md#cantp) (00385). Do not
  overwrite the active address, retain caller pointers or copy payload
  (00298, 00299). Pending entries neither reserve frames nor match FC.
- Acceptance freezes the [Com image](com-tp.md#transmission) and applies
  TRANSMIT clearing. Promotion never repeats the callout, starts Com Retry
  or restarts MDT. Only eligible final success clears CONFIRMATION bits,
  reloads MDT or credits N-Times.

## Dispatch and cancellation

On release, atomically remove the oldest request from pending and give
it the channel (00386). Reserve it before diagnostic and completion hooks.
After notifying the previous owner, start the surviving request at the
first safe point without recursive dispatch or a new upper request.
After inline confirmation, resume when the lower call returns. After
asynchronous confirmation, submit on the next main tick to avoid
reentering the same confirmation handle (00215). Data and FC confirmations
hold that handle through notifications, even across channels. Other handles
remain independent.
Reset SN, BS and STmin. Pull via `PduR_CanTpCopyTxData` with null retry.
A lower rejection now ends the SDU in failure (00343), without requeueing.

AOSAR starts N_Cs at promotion, before the first copy ([00167][copy]).
After the previous owner's callbacks and on each tick before the first
copy, give a final N_Br poll on the same handle priority. This also
applies when WAIT restarts N_Br for one tick. In either channel order,
the successor keeps its channel and can make its first copy on the last
N_Cs tick if the handle is available and no final poll needs it.
A cancelled poll, an earlier poll or a different handle adds no delay.
Waiting for the channel consumes no protocol timer. Waiting for a shared
frame and retrying BUSY share one N_Cs budget. Use the existing
[frame deadlines](cantp.md#timing-and-diagnostics) thereafter. A late
confirmation after N_As only frees the old slot (00075, 00248).

The [Com deadline](com-tp.md#deadlines-and-shutdown) includes queueing.
Repeated WAIT can keep the channel busy indefinitely. AOSAR treats a
pending request as outstanding for [cancellation][cancel] (00254–00256).
With CanTpTc enabled, unlink just that ID, notify
`PduR_CanTpTxConfirmation` once with its callback ID and `E_NOT_OK`,
and return `E_OK`. No lower frame needs cancellation. Timeout alone
cannot release Com's image. Drain before planned shutdown.

## Acceptance contract

Run with DET off and on. [Com loopback][loop] checks snapshots, retries
and deadlines. [Controlled peers](../tests/integration/cantp/test_pending.c)
check queue order, timing and reentry. For refused cancellation, pair
PTX-12 with [TP-30](../tests/unit/Com/tptx/test_tp_tx.c) on image retention.

- **PTX-01** Check default off, both switch values, invalid expressions,
  capacity rejection and no queue storage when off or Rx-only.
- **PTX-02** With support off, repeat [test_retry][loop]. Busy returns
  `E_NOT_OK`. Com retries with 88 bytes and the original deadline.
- **PTX-03** While A awaits FC, accept B with `E_OK`. No B copy, frame
  or confirmation before release. B starts without resubmission.
- **PTX-04** Fill one channel with distinct IDs in descending order.
  Observe FIFO through the last ID, then reuse all rows.
- **PTX-05** Stall one channel with WAIT. Another channel with its own
  frame completes. Rx on the first channel remains independent.
- **PTX-06** Resubmit active and pending IDs with changed addresses.
  Expect `E_NOT_OK`, unchanged order and one result per accepted ID.
- **PTX-07** On a busy channel, call `CanTp_Transmit` directly. Reject
  zero or excessive length and addresses above 255. For functional
  multi-frame requests, reject and report `CANTP_E_INVALID_TATYPE` (0x49/0x90)
  with DET off and on (00093). Missing required metadata with DET on
  must stop an isolated host process with `CANTP_E_PARAM_POINTER`
  (0x49/0x03). With DET off, reject it without a development error.
  Each returning rejection must yield `E_NOT_OK` and preserve the queue.
- **PTX-08** Explicitly trigger Mixed 29 behind FD. Rewrite the 64-byte
  tail to 80 before release. Send the original 8 + 64 bytes. Count two
  [Tx callouts](com-callouts.md#transmission), one at trigger entry and
  one before PduR submission. Promotion and segmentation add none.
  Check MDT and CONFIRMATION clearing. On channel 1, queue Normal Fixed
  to check TRANSMIT clearing. Reverse the order to queue the fixed
  12-byte SDU and count three successes for N-Times, none on promotion.
- **PTX-09** Reuse the caller's metadata buffer for each generic layout.
  Verify the saved ID, prefix and reverse FC address. Ignore unrelated FC.
- **PTX-10** Alternate Classical CAN and FD. Check SF/FF at 7/8 and
  62/63 bytes, one less with a prefix. Verify DLC, padding and, with
  sufficient capacity, the 4095/4096 FF boundary.
- **PTX-11** Configure four Tx IDs on one channel. Cancel head, middle,
  tail and sole pending ID separately. Keep the active transfer and FIFO
  order. Check one failure via a distinct callback handle.
- **PTX-12** Disabled cancellation returns `E_NOT_OK` without removing
  or confirming the request. In a separate run, repeat a
  successful cancel while idle. Expect `E_NOT_OK`,
  `CANTP_E_OPER_NOT_SUPPORTED` and no second confirmation.
- **PTX-13** Release A by success, failure or cancellation. Start B once.
  Reject B at LSduR and verify failure advances to C without Com Retry.
- **PTX-14** Keep FD waiting for FC through Mixed 29's sixth Com tick.
  Timeout cancellation removes only Mixed 29. Also release FD after
  four ticks, confirm the Mixed 29 FF and withhold FC. Com must still
  expire at six. Without cancellation retain the image until completion.
  Separately, stop and restart the Tx group with B queued behind A.
  Queue a fresh C before releasing A. B's first copy returns
  `BUFREQ_E_NOT_OK` while draining. Expect no B frame, exactly one
  `E_NOT_OK` confirmation for B (00087) and progress to C (00386).
  Reuse B's ID and verify the new payload on the bus.
- **PTX-15** Wait longer than N_Cs before promotion. Verify the full
  N_Cs budget starts at promotion. Check N_As and N_Bs boundaries
  separately. A same-tick cancel cannot mask a latched timeout.
- **PTX-16** Share a frame across channels and with Rx FC. A busy slot
  alone rejects an idle channel's request. Promote B with N_Cs set to
  three ticks. Keep the slot busy through tick one. At tick two acquire
  it and return `BUFREQ_E_BUSY` on the first copy. At tick three do not
  retry. Report `CANTP_E_CANTPNCS_TIMEOUT_OCCURRED` and `CANTP_E_TX_COM`
  once each, confirm B once with `E_NOT_OK` and advance to C.
  On both buses and in both channel orders, expire B's BUSY copy as Rx
  needs CTS or WAIT on the same handle. Confirm the FC and send C on its
  only N_Cs tick. Finish Rx, restoring capacity after WAIT.
  Restart N_Br for one tick after WAIT and restore capacity immediately.
  Send CTS first. With three N_Cs ticks, send C after CTS confirmation.
  With one tick, fail C once without copying and finish Rx.
  Withhold CTS confirmation and expect C to time out without copying.
  Check immediate dispatch with another handle or one more N_Br tick.
  In B's result callback, cancel C then Rx. D must submit on that
  tick after both callbacks return.
  Separately, a late confirmation after N_As must not complete a new owner.
- **PTX-17** Submit C from A's hooks while B waits. B keeps priority.
  Repeat with B cancelled in the hook. Only C may start. Check inline
  confirmation for recursion, duplicate results and premature timer ticks.
  Switch from asynchronous to inline confirmation on the same handle.
  From a data or failed FC notification, cancel the active Tx on another
  channel. Its successor must wait for the next tick on the same handle
  but may confirm inline on a different one. Check both handle choices
  inside each notification before it returns. A one-tick N_Cs permits
  one copy on the next tick, no retry on BUSY.
- **PTX-18** Seed pending requests. Shutdown and valid reinitialization
  clear them without notifying PduR. Check duplicate-init DET. With DET off,
  invalid reinitialization preserves order. No stale send after reset.
- **PTX-19** On both buses, disable CanTpTc for the active and queued
  IDs. Reject cancellation and duplicate requests through FF, FC wait,
  CF, STmin, promotion and SF confirmation. Keep the third ID queued
  until its predecessor sends, then cancel it with Tc enabled. Check
  copy counts, FIFO order and one result per request.
  Repeat the refusals one tick before N_Cs, N_As and N_Bs expire.
  CTS, WAIT and OVFLW before FF confirmation have no effect. Inject WAIT
  again on the last N_As tick and check that the FF still times out.
- **PTX-20** On both buses, submit B while copying A's SF (00212).
  Cancel A before its confirmation. In A's result callback, submit C
  and cancel the promoted B (00246). Neither cancellation may copy B.
  A's late confirmation frees the slot for C. Check one failure each
  for A and B, then one success for C. In PTX-17, check inside the
  callback that only a distinct frame handle can confirm inline (00215).

[queue]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=26
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=52
[copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[cancel]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=54
[loop]: ../tests/integration/cantp/stack/test_stack.c

<!-- SPDX-License-Identifier: Apache-2.0 -->
