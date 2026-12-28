# Com transmit timing and acceptance contract

English | [简体中文](com-tx-timing.zh-CN.md) |
[Configuration](bsw-configuration.md#transmit-timing) |
[Host baseline](tx-contract.md)

AUTOSAR CP R26-11 · Normal I-PDUs on Classical CAN and CAN FD.
TX-01 through TX-10 retain zero minimum delay (MDT), zero repetitions
and Retry off. [MDT-01](../tests/acceptance/test_com_groups.c) checks this
baseline. [MDT-02 through MDT-08](../tests/acceptance/test_com_mdt.c)
exercise both cyclic settings. [NT-01–06 and NT-08–19][nt] cover repetitions
and deadlines, including MDT-06. [NT-07][exclude] checks update bits.
[RET-01](../tests/unit/Com/test_com.c) checks rejection with Retry off.
[RET-02 through RET-16 and INT-01 through INT-05][ret] enable Retry.

[ret]: ../tests/acceptance/test_com_retry.c
[nt]: ../tests/acceptance/test_com_n_times.c
[exclude]: ../tests/acceptance/test_com_tx_modes.c

## One schedule per I-PDU

Keep event, cyclic, repetition and retry requests distinct until dispatch.
Advance deadlines first, then merge eligible requests into at most one
`PduR_ComTransmit` per I-PDU per Tx tick. Freeze bytes and actual length
together under `TxIPdu`. Release the lock before callbacks and routing.
A timeout notification can stop an I-PDU and revoke its request.
Due retries include events raised by those notifications. After notifications
each first attempt or retry samples current data just before its own
[hook](com-callouts.md#transmission).
[SWS_Com_00478][once]

Establish any sequence and deadline before calling PduR.
[CanIf can confirm inline][inline] in `CANIF_TX_OFFLINE_ACTIVE`. Apply the
return value without undoing that confirmation. A later failure confirmation
after bus-off neither counts as success nor requests Retry.

### Minimum delay

One MDT spans both modes. Switching modes preserves it. The [first group
start][start] resets it, additional owners leave it running. While blocked,
retain pending work. [Com_TriggerTransmit][pull] bypasses MDT and leaves it
unchanged. [Explicit sends][explicit] observe MDT without starting
repetitions.

| Eligible attempt | Retry off | Retry on |
| --- | --- | --- |
| PduR accepts | Start MDT | Start MDT |
| PduR rejects | Start MDT | Leave MDT unchanged |

A successful confirmation reloads only a running MDT. With cyclic MDT off,
periodic sends, the cyclic part of `MIXED` and repetitions do not start
or reload it. The initial event still qualifies.
[MDT rules][mdt] · [Submission and confirmation][reload]

The serial host tracks MDT eligibility for the one outstanding hardware
frame per I-PDU. A rejected request or an inline confirmation leaves that
frame's eligibility unchanged.

The [first cyclic attempt][cycle] starts the period even on rejection.
A delayed later slot retains the original phase. With period 10, a slot
deferred from tick 10 to 12 still has its next due time at 20.
[Annex B.5][phase]

### Transfer properties

For a signal or group in DIRECT or MIXED, apply its
[configured property](bsw-configuration.md#tx-transfer-properties) at commit.
A change is a difference from the **last local value**, initially the
configured initial value. Compare scalar representations, including the
stored floating-point bits, or compare array length and bytes. Check the
dynamic length before CAN FD padding. A different CAN ID alone is not a
signal change. A rejected send does not roll the value back.
[SWS_Com_00734, SWS_Com_00768][changes]

For a shadow group, compare the values at group commit. Ignore intermediate
writes and apply any member selection. An array group copies the full span,
including padding, but only member bits contribute to change detection.
Invalidation follows the same rules. Equal writes still update filters and
update bits. A mode change can itself start a transmission.
[SWS_Com_00742, SWS_Com_00743, SWS_Com_00770][group-changes]

Both single-send properties end an unfinished repetition sequence, even
with N greater than zero. Their own success is sufficient. A dispatch hook
that queues another send preserves the sampled single, including its
notification and MDT. The new request waits for a later tick.
Single sends respect Retry. An unchanged write with a change-based property
leaves an existing sequence on its grid while the mode is stable.
[SWS_Com_00767][changes], [SWS_Com_00769][group-changes]

[changes]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=31
[group-changes]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=32

### Repetitions and Retry

- For an event with repetitions in `DIRECT` or `MIXED`, a positive count
  N requires N+1 successful confirmations. Allow for 256. Repeat at the
  configured interval from each event or repetition attempt. A new event
  replaces the sequence, including frozen repetitions. A late confirmation
  of a replaced event earns no credit. In a stable mode a `PENDING` write
  only updates data. [SWS_Com_00279][repeat], [SWS_Com_00305][repeat]
- A coincident cyclic send counts once toward the sequence on success.
  A pending pure `MIXED` cycle can count even after event replacement.
  A merged frame belongs to the event it served.
  The I-PDU handle cannot identify the payload version.
  [SWS_Com_00494][retry]
- With Retry enabled, each synchronous return other than `E_OK` schedules a
  retry for the next Tx tick with the latest committed bytes and length.
  Preserve the original MDT eligibility, repetition schedule and deadline.
  A replacement event cancels old repetitions but preserves a pending retry
  even if a mode switch then cancels the new event.
  With Retry off, the sequence continues at its normal interval.
  [SWS_Com_00773][retry], [SWS_Com_00774][retry]

## Tx success notifications

For each successful transmission, Com calls every configured
[`COM_TX_ACK` function](bsw-configuration.md#tx-success-callbacks) outside
TxIPdu. This includes unchanged signals and groups in the I-PDU
([SWS_Com_00883][ack], [SWS_Com_91016][ack-api]). The serial host uses
immediate Tx processing. It keeps no deferred Tx callback queue.

- Confirm each one-shot or periodic send once. A successful independent
  `Com_TriggerTransmit` supplies bytes. Only its later `E_OK` result notifies.
  Wait for all earlier results on that handle before an independent pull,
  including a hardware completion still due after a group restart.
  The [retained IF peer](bsw-configuration.md#retained-if-buffers)
  rejects a conflicting pull. A successful pull blocks a queued direct
  submission until the peer returns its result.
- A standalone explicit send succeeds independently of N-Times. When a
  pure MIXED cycle counts toward an active event, Com waits for N+1
  successes before notifying.
  If the event has already completed, timed out or ended on a mode switch,
  the cycle still earns its own notification. A frame merged with the
  retired event cannot earn another one.
- A retry alone keeps the original request's eligibility. Switching to
  `NONE` preserves the retry, but cannot turn an incomplete event or
  repetition into a successful one-shot.
- A synchronous result can arrive while an older hardware frame is still
  pending. Com processes the result under TxIPdu and calls the user as soon
  as PduR returns `E_OK`, after MDT and update-bit handling. This preserves a
  new write from the callback. An asynchronous result notifies directly in
  the confirmation call. Rejection, failure and last stop produce no success
  notification. Restart does not restore eligibility for the stopped frame.

[ack]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53
[ack-api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=120

## Deadlines and transitions

Ordinary [Tx monitoring][dm] starts on first submission, even on rejection.
This includes both single-send properties in modes with N greater than
zero. A veto before submission cannot start a window. A one-tick first
window allows the initial attempt and expires on the next tick.
Retries leave the running deadline intact. For a monitored
N-Times event, start at completion of the initiating send service, including
a group commit. Shadow staging alone has no effect. In `DIRECT`
with N greater than zero, any new event, including a single send, resets
an already running deadline, even one started by an explicit send. Only the final success ends sequence monitoring.
[Section 7.2.6.2.1][ntdm], [SWS_Com_00308][direct], [SWS_Com_00739][direct]

For a monitored N-Times transfer the user receives a single final ACK.
Dem receives a `PREPASSED` for each configured event on **every** successful
confirmation while the timer runs, including inline and intermediate
results (`SWS_Com_00909`). [Retry tests](../tests/acceptance/test_com_retry.c)
check a one-tick FD group deadline, callback order for Command and
recovery. [TP tests](../tests/unit/Com/tptx/test_tp_tx.c) distinguish four
monitored successes across a replacement from one final ACK. If only
two of three confirmations arrive by T9, expect one `PREFAILED` at T10.
Either late result releases the image at T12 without another report or
ACK. The next event still needs three successes.

Com samples the deadline at confirmation. For an inline success, publish
the result after PduR accepts the request and Com finishes MDT and
update-bit handling. Even without an ACK table, Dem can invoke a BSW
monitor callback synchronously (`SWS_Dem_01280`, `SWS_Dem_01282`).

The host adopts these interpretations where rules overlap.

- In `MIXED` keep monitoring through the last required confirmation.
  A replacement event keeps the current deadline. The reset rule explicitly
  names `DIRECT`. [Section 7.2.3.4][repeat]
- A mode change preserves explicit sends and retries while dropping obsolete
  mode requests. Switching to `NONE` suppresses automatic sends and disables
  monitoring, so a rejected retry can persist indefinitely.
  The [last group stop][stop]
  cancels Com requests and timers. Frames already accepted by the driver
  remain outstanding. Ignore confirmations while stopped.
- At expiry stop the sequence, release MDT and notify once. With Retry on,
  expire all previously pending requests before considering new work.
  Otherwise submit any independent MDT-delayed request immediately.
  Never revive an expired repetition. A fresh submission can start a new
  deadline. [SWS_Com_00392][retry], [SWS_Com_00775][retry],
  [SWS_Com_00812][reload]

## Acceptance contract

Observe submission ticks, return values, confirmations and timeout callbacks.
Use one `Com_MainFunctionTx_Host` call per tick. Unless specified, disable
Retry and allow enough time for the sequence to complete.
Use [the existing host routes](../config/host-three/src/Com_Cfg.c).
For FD repetitions use a separate configuration without update bits.

| Case | Expected observation |
| --- | --- |
| MDT-01 | Zero delay preserves the baseline. |
| MDT-02 | Several blocked events yield one send with the latest data. |
| MDT-03 | MDT 3, send at 0, confirm at 1, request at 2 yields a send at 4. |
| MDT-04 | A late success leaves expired MDT idle. |
| MDT-05 | Delaying tick 10 to 12 preserves tick 20. |
| MDT-06 | Cycles and repeats start or reload MDT only when enabled. |
| MDT-07 | A mode switch or pull cannot shorten or restart MDT. |
| MDT-08 | Tx timeout releases deferred work. Stop and restart discard it. |
| NT-01 | N of 0, 1, 2, 255 requires 1, 2, 3, 256 successes on a clean bus. |
| NT-02 | For N=2 only the third success ends the sequence. |
| NT-03 | A new event resets the DIRECT deadline but keeps the MIXED one. |
| NT-04 | A MIXED collision gives one submission and one credit on success. |
| NT-05 | Neither rejection nor a failure confirmation earns credit. |
| NT-06 | Expiry ends repetitions and produces one timeout per binding. |
| NT-07 | Reject repetitions with update bits in either mode. |
| NT-08 | Stop after a delayed MIXED cycle and one or two inline successes. Only the second case completes all three confirmations. |
| NT-09 | Hold the first FD frame. With cyclic MDT off, three inline successes finish at T8. With it on, expiry at T10 prevents the third. Only the latter stop reports an error. Returning the old frame before or after stop adds no success. |
| NT-10 | Confirm a standalone explicit request at T2. The MIXED event still needs T1, T3 and T5 for its own notification. |
| NT-11 | Hold the pure T5 cycle after T1, T2 and T4. Confirm it after switching to NONE, expiry at T8 or the final inline success at T6. Each success adds one notification. A late failure adds none. |
| NT-12 | An initial value leaves only the MIXED cycle. Equal writes keep the T2, T4 and T5 credits. |
| NT-13 | Replace the merged T1 event with a single request. A second equal write requests one more frame. |
| NT-14 | A late single success earns its own notification. The newer event still needs three successes. |
| NT-15 | Grow the FD tail from 0 to 63 bytes and shrink it to 0. At each nonzero length, change only the last byte. Check the prefix, payload and padding of both frames, equal writes, rejection of 64 bytes and invalidation. |
| NT-16 | Commit the excluded leader without triggering. A selected tag or mode change starts N+1. |
| NT-17 | Copy padding without triggering or restarting NT-01. A fixed array member change starts the sequence. |
| NT-18 | A changed fixed array replaces repetitions with one send. Compare signed zero by its stored bits. |
| NT-19 | A stopped write survives a preserving restart. An initialized restart restores the comparison baseline. |
| RET-01 | With Retry off, rejection adds no attempt. |
| RET-02 | Rejection leaves MDT idle. Retry next tick until accepted. |
| RET-03 | Update 64 to 9 to 5 bytes. The accepted retry carries 5. |
| RET-04 | Retries at 1 and 2 preserve repetitions at 5 and 10. |
| RET-05 | Retries never extend the deadline. Expiry clears pending work. |
| RET-06 | A retry survives a switch to NONE until the last stop. A pure cycle can still notify. A retired event or repetition cannot. |
| RET-07 | Retry one rejected group send across a mode switch. The next unchanged commit also sends once despite N=2. |
| RET-08 | With N=1, a serialized group change sends once. Padding alone and repeated invalidation send nothing. |
| RET-09 | An unchanged dynamic write sets the update bit. The first explicit send consumes it. |
| RET-10 | A hook replaces a merged MIXED repetition sequence with a single send. Check hardware and inline confirmation. Only a separate explicit request can acknowledge the old frame. |
| RET-11 | A hook writes a second single. Confirm both images once, with and without a cycle in the first slot. |
| RET-12 | Veto a single and the cycles through T13. No submission or timeout occurs. Accept the same value afterward. |
| RET-13 | With a one-tick first window, reject the FD array group at T1, cancel its retry at T2 and recover on a new change. |
| RET-14 | A rejected FD single starts DIRECT monitoring at T1 and expires at T18. A single write at T4 resets an active window to T21. Both paths accept the next commit. |
| RET-15 | Replace the Classical CAN MIXED event at T4. Both monitored signals time out at T12 without another Command attempt. |
| RET-16 | Bus-off fails the old MIXED frame after replacement. After recovery, confirm the new single at T4 with its updated payload. The next cycles arrive at T7 and T9 with cyclic MDT off, or T7 and T10 with it on. Each frame notifies once. |
| INT-01 | Merge cycle and repeat after MDT. On rejection retry next tick. |
| INT-02 | Inline success retires the retry. If Dem restarts VehicleTx at T1, the new FD group commit goes out at T2 without the previous MDT. |
| INT-03 | A late MIXED cyclic success can credit a new sequence. |
| INT-04 | Mailbox contention permits Retry. Bus-off failure does not. |
| INT-05 | Check Classical CAN, short FD, 9 bytes padded to 12 and 64. |

[once]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=35
[inline]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[explicit]: com-explicit-send.md
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=46
[reload]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=47
[cycle]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=39
[phase]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=218
[repeat]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[ntdm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[direct]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=43
