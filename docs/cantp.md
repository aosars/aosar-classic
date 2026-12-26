# CanTp segmentation and flow control

English | [简体中文](cantp.zh-CN.md) |
[Addressing](cantp-addressing.md) |
[Configuration](bsw-configuration.md#cantp) |
[Coverage](bsw-requirements.md#cantp)

The [CanTp interface](../bsw/communication/CanTp/include/CanTp.h) targets
AUTOSAR CP R26-11. [Com TP](com-tp.md) connects through PduR on ECUs
with transport routes for Classical CAN or CAN FD.
[CanTp][sws] applies ISO 15765-2 unless explicitly excluded (00033).

## Lifecycle

An enabled CanTp exports all five router entries even without transport
tables. Omit the missing N-SDU direction's state machine, keeping both
frame callbacks for reverse FC on one-way routes (00076, 00078).
Check initialization before handles. With DET on, development errors
stop the host. With DET off, reject without side effects. Cancelling a
valid idle N-SDU always reports `CANTP_E_OPER_NOT_SUPPORTED` and returns
`E_NOT_OK` (00254, 00260).

Run all host calls on one task. Different IDs may nest synchronously
where allowed. Concurrent tasks and direct ISR calls are unsupported.
Pass a checked configuration to `CanTp_Init`. Drain confirmations and shut
down before initializing again (SWS_BSW_00231). Shutdown silently releases
the configuration (00030, 00202). The main function ignores calls while
off. Each tick decrements active Rx and Tx timers independently by
`PeriodUs`, saturating at zero (00122).

[ADR-29](cantp-addressing.md#acceptance-contract) checks duplicate route
handles before resetting any connection. With DET off a rejected table
leaves the active configuration, parameters, timers and queue intact.
A valid repeat resets all connections to idle (00111, 00273). With DET
off it returns. With DET on the host stops after reporting the error.
CanTp 00293 assigns no duplicate-init value. AOSAR assigns one under
SWS_BSW_00264 and SWS_BSW_00073.

| Development error | Value | Trigger |
| --- | --- | --- |
| `CANTP_E_INIT_FAILED` | 0x04 | Invalid configuration, checked first |
| `CANTP_E_ALREADY_INITIALIZED` | 0x21 | Valid repeat after reset to idle |
| `CANTP_E_UNINIT` | 0x20 | Router call or shutdown while off |
| `CANTP_E_INVALID_TX_ID` | 0x30 | Unknown Tx N-SDU or confirmation ID |
| `CANTP_E_INVALID_RX_ID` | 0x40 | Unknown Rx N-SDU or indication ID |

[Lifecycle tests](../tests/unit/CanTp/test_lifecycle.c) seed deadlines.
[Frame tests](../tests/integration/cantp/test_frames.c) use a Com peer,
both routers, CanIf and the host mailbox. On BUSY retry once per tick
before N_Cs expires. Start N_As at submission. A request started by a
completion callback first ages on the next tick. Drain submitted frames
before planned offline transitions.

## Receive parameters

`CanTp_ChangeParameter` and `CanTp_ReadParameter` take a local Rx N-SDU ID.
Use the same ID for `CanTp_CancelReceive`. In the [ADR-28 loopback](cantp-addressing.md#acceptance-contract)
ID 65535 selects the fifth route. Passing its callback index 4 instead
must leave reception intact with DET off.
In ADR-46 the same route uses Rx ID 65534 and Tx ID 65535. Only
65534 selects its BS. Cancelling Rx releases the parameter lock
even while Tx is still waiting for the next CTS.
Cancelling Tx leaves an active reception locked. In
[ADR-47](cantp-addressing.md#acceptance-contract) the next reception
uses the updated BS for both the CTS byte and the block boundary.
If the last CF also ends a block, reception finishes without another
CTS. Once N_Cr starts for that last CF, cancellation must fail and
BS remains locked until reception ends (ADR-48).
While the CTS for that last CF still awaits confirmation, cancellation
can succeed. A late confirmation must preserve any subsequent BS change
and must not restart reception. The next generic connection on the
same N-SDU uses the updated BS for its grants and block boundaries
(ADR-49).

Enable parameter changes and reads independently per ECUC_CanTp_00299
and 00300. Use 00300 for reads despite the repeated change switch in
§8.3.7. Read-only builds return the configured values. With changes
enabled, reserve one pair per Rx route. Standalone builds without routes
use `CANTP_CHANNEL_CAPACITY` as the receive row limit.

BS is 0–255. Use wire codes 0x00–0x7F or 0xF1–0xF9 for STmin with the
[static N_Cr limit](bsw-configuration.md#cantp). During reception reads
remain available and changes to that N-SDU return `E_NOT_OK` immediately
without DET. A valid replacement FF already protects its row while the old
reception notifies PduR and Det. Changes apply to all addresses of the row until
reinitialization restores the defaults. Invalid calls preserve the parameters
and output. With DET enabled they report a development error and stop.

## Routes and ownership

- PduR routes one N-SDU to one upper layer. Forward the [five TP callbacks][com]
  with the callee's handle, lengths, capacity and result. Com owns the Rx
  buffer and frozen Tx image. Neither router nor CanTp stores a second SDU.
  Use TP callbacks even for SF. Never invoke Com_TriggerTransmit per frame.
- [LSduR][ls] routes data and reverse flow control (FC) frames between
  CanTp and CanIf. `LSduR_CanTpTransmit` returns the CanIf result.
  `CanTp_RxIndication` and `CanTp_TxConfirmation` handle individual frames.
  Reserve the frame before calling out and recheck ownership on return.
  Inline confirmations must not advance twice or send the rest recursively.
  If a copy cancels and resubmits its ID, defer the new copy until the
  old one returns, with or without the pending queue (00256).
- Keep independent Rx and Tx state per channel. Reject a duplicate active
  N-SDU. A busy Tx channel rejects new requests by default (00123, 00389).
  The optional [Tx queue](cantp-pending-tx.md) accepts other N-SDUs
  in FIFO order (00384–00388). Serialize a
  shared Tx N-PDU until confirmation, even after N_As expires (00075, 00248).
  A late result only releases the old frame. Drain before shutdown, which
  closes connections without notifying Com (00200, 00202).

## Reception

Derive RX_DL from the first CAN frame, with a minimum of eight bytes.
Validate addressing, PCI, length and padding before copying. Offer the
single or first frame (SF/FF) payload and address to [StartOfReception][rx].
Offer a valid SF even when it exceeds the upper buffer (00079, 00353).
Physical routes without a reverse FC slot can complete only SF.
Still offer a valid FF (00079). On NOT_OK stop silently. On OVFL
report `CANTP_E_COM` without an upper indication. On OK release the
grant once with E_NOT_OK and report the same error. Never copy FF
data or wait for FC on these routes. Leave N_Br inactive. SF-only
routes need no N_Br or N_Ar configuration.
Copy accepted payloads once via CopyRxData, excluding addresses, PCI and
padding.

- On NOT_OK stop without FC. On OVFL reply only to FF with an FC route.
  Neither refusal opens an upper session. If accepted but even the first
  payload does not fit, finish with failure.
- Send FC(CTS) when the next block fits. Keep BS and STmin fixed for the
  reception. BS counts consecutive frames (CF), zero permits all remaining
  CFs. Check the sequence number before each copy. Request another block
  only if data remains. Ignore a mismatched address. A wrong sequence
  aborts even if a shorter final CF arrives early. A correct sequence
  with an inconsistent DLC cannot refresh N_Cr.
- Finish each accepted reception once. A copy error, wrong sequence,
  failed FC transmission or terminal timeout gives E_NOT_OK. Notify PduR
  before terminal diagnostics so hooks can set the next grant. Only a
  complete success resets Com's shared Rx deadline. Apply the existing
  [invalid, deferred and update-bit rules](com-tp.md#reception).

## Transmission

Read only the length for specific connections. For generic connections,
also copy the address from metadata (00299). Request each SF, FF or
CF from [CopyTxData][tx] with a null retry pointer. Retry BUSY within N_Cs.
A copy error, lower rejection after acceptance, negative frame result,
overflow or invalid flow status ends the transfer with failure. Process
FC only while awaiting it on the reverse route with the matching address.

- Each CTS grants a new BS and STmin. BS zero releases all remaining CFs.
  WAIT only restarts N_Bs. Ignore its BS and STmin. WFTmax limits the
  receiver sending WAIT.
- CF1 can follow CTS immediately. Measure subsequent gaps from the last
  CF confirmation, including time across block boundaries and WAIT.
  A reserved STmin selects 127 ms for the rest of this SDU.
- The serial host delivers confirmations at tick boundaries. Round gaps
  up to whole periods. An asynchronous port must measure elapsed time
  or exclude the partial first tick. Never chain CFs from confirmation.
- Start N_Cs on CTS or the preceding in-block CF confirmation
  (ISO 15765-2:2024, Table 22). The remaining gap, shared slot and copy
  share this deadline. On the last tick allow a first attempt only if
  STmin is met. Cancellation during that copy still stops the CF.
  Fail if the gap, slot or copy still blocks submission. Never retry at
  expiry. BUSY consumes neither sequence nor block credit.

Only SF or final CF success completes the SDU. Intermediate confirmations
cannot clear Com update bits, reload MDT or credit N-Times. Com Retry
covers immediate request rejection. Preserve the [snapshot and deadline][dm]
through WAIT and BUSY. Successful cancellation reports one failure, possibly
inline. Each Tx N-SDU has a static CanTpTc switch (00242, ECUC 00282).
When enabled, cancel an active transfer (00243). When disabled, return
E_NOT_OK for an active or queued request and leave its deadline, data
and position intact. The rejected call generates no confirmation.
A cancel request for an idle ID returns E_NOT_OK (00254).
Reject Rx cancellation during SF or once N_Cr starts for the last CF.
An accepted Rx cancellation ends with one failure indication (00262, 00263).

## Timing and diagnostics

`CanTp_MainFunction` services six deadlines and STmin (00164).
Test protocol time independently of Com deadlines.

| Timer | Start or restart | Expiry |
| --- | --- | --- |
| N_As | Submit SF, FF or CF | Fail Tx and hold the frame ID |
| N_Ar | Submit FC | Fail active Rx |
| N_Bs | Confirm FF or nonfinal block, receive WAIT | Fail Tx |
| N_Br | FF, nonfinal block or WAIT below limit | WAIT or abort |
| N_Cs | SDU start, CTS or in-block CF result | Fail if still blocked |
| N_Cr | CTS confirmed or another CF due in block | Fail Rx |

Once the tick expires N_Bs or N_Cr, ignore late FC or CF respectively,
even inside a synchronous hook. Late data confirmations after N_As and
late CTS or WAIT confirmations after N_Ar only release the frame.
CanTp still reports successful OVFLW transmission (00370).
Reject cancellation after N_Ar or N_Cr expires.
Once N_As, N_Bs or N_Cs expires, reject cancellation with `E_NOT_OK`
and leave the single failure confirmation and diagnostics to the main
function. Cancellation during STmin is allowed while N_Cs is live.
A same-address restart without frame metadata (00124) fails the old
reception before the new offer. For accepted receptions, notify PduR
before reporting N_Ar or N_Cr so the timeout hook can reuse the Com buffer.
An OVFLW has no upper grant (SWS_Com_00818). Its N_Ar expiry reports
the timer error and RX_COM without notifying PduR, even when a new FF
at the same address already owns the buffer.
Main reports each timeout once without failing the replacement
(00311, 00313, 00362, 00366).
In the ADR-50 fixture, confirmation one tick after the third CTS
starts a full seven-tick N_Cr. The tick spent waiting for confirmation
counts only toward the two-tick N_Ar.
ADR-51 confirms that a full or one-byte final CF is still accepted
six ticks into N_Cr. Either timeout releases the BS lock. A CTS
confirmed after N_Ar expiry cannot undo the new setting.
ADR-52 separates CF4 and CF5 by one tick to check the N_Cr restart.
After cancellation or N_Ar expiry, the old CTS can succeed or fail.
The next reception can use the handle as soon as confirmation returns
and the controller is online, without waiting for another CanTp tick.
ADR-53 checks the last live tick and expiry after CF5. The seventh
tick is measured from CF5 with BS 3 or from the next CTS confirmation
with BS 1. After a one-tick or ten-tick delay, the next FF follows
the old CTS result and controller recovery in the same CanTp tick.
ADR-54 covers all six live CF5 spacings. Missing CF6 has the same
deadline whether one or two CFs remain. The old CTS can return up to
255 ticks late in these tests. The handle still requires a callback
for release.
ADR-55 varies the two CF gaps independently. On tick six of N_Cr,
two pending CFs still allow cancellation. One pending CF requires
rejection. After a late CTS callback, the original and second
addresses must both use the new BS on their first transfer.
ADR-56 checks N_Cr expiry after CF6 for all 36 spacing pairs.
It also exercises OVFLW on Classical CAN and 12-byte CAN FD.
The replacement FF arrives on tick one of the old N_Ar. Bus-off
on that tick reports only CANTP_E_COM. Once N_Ar expires on tick two,
a failed confirmation adds no error to the timeout reports. Only a
successful confirmation adds CANTP_E_FC_OVERFLOW_TRANSMITTED.
In all three cases the new reception completes once with its own
payload.

ADR-57 uses the same OVFLW route on Classical CAN and 12-byte CAN FD.
Count from the refused FF. Inject bus-off on tick zero, or submit a new
FF on tick 12, ten ticks after the old N_Ar expired, before returning
the old success or failure. A pending write still owns the mailbox.
If the new FF arrives on tick zero or one and the old write stays
pending, the two-tick N_Br expires on tick two or three. Report N_Ar
before N_Br, each followed by RX_COM. Only the new FF owns an upper buffer,
so PduR receives one failure. After the old confirmation, retry on the
same tick with a distinct first payload byte and require one delivery.

ADR-58 combines 31 distinct pairs of replacement FF and OVFLW
confirmation ticks with both results on Classical CAN and 12-byte
CAN FD (124 cases, including ADR-56 and ADR-57). Count from the
refused FF. Inject the new FF at tick 0, 1, 2, 3, 12, 253, 254 or 255.
Confirm the old write on that tick, one to three ticks later or at
tick 255. Drop duplicates and offsets beyond 255. Each case starts
with a fresh ECU. At the PduR/Com boundary, check one empty poll
per active N_Br tick through expiry, the Com destination and the null
data pointer (00222). The old confirmation must not trigger a poll.
Check that polling stops after expiry and after CTS submission.
When the new FF arrives on the old N_Ar deadline (tick 2), wait one
tick before confirming the CTS and one more before sending the final
CF. Neither the new N_Ar nor N_Cr interval may add a poll.

ADR-59 checks the timer at the entry to the synchronous Com test
callbacks reached through PduR. With reverse FC, both rejected and
accepted FF offers already have the full local N_Br budget. The FF
copy and the last CF of a non-final block see that same budget
(00166). Classical CAN uses BS 1 and 1700 µs. Mixed 29 CAN FD uses
12-byte frames, BS 2 and 2250 µs. After a tick of the old N_Cr, the
first CF inside the FD block reloads 3000 µs (00312). The final CF
on either bus sees zero. Only the controlled peer reads private state.

The Com loopback checks 16 base budgets at a 1 ms task period. Subtract
N_Ar from CanTpNbr before rounding either interval up to ticks.

| CanTpNbr (µs) | N_Ar (µs) | Local N_Br (µs) | N_Ar ticks | N_Br ticks |
| ---: | ---: | ---: | ---: | ---: |
| 2000 | 1000 | 1000 | 1 | 1 |
| 2000 | 999 | 1001 | 1 | 2 |
| 3000 | 900 | 2100 | 1 | 3 |
| 4000 | 999 | 3001 | 1 | 4 |
| 2000 | 1001 | 999 | 2 | 1 |
| 4000 | 2000 | 2000 | 2 | 2 |
| 3002 | 1001 | 2001 | 2 | 3 |
| 4002 | 1001 | 3001 | 2 | 4 |
| 3200 | 2500 | 700 | 3 | 1 |
| 3002 | 2001 | 1001 | 3 | 2 |
| 4002 | 2001 | 2001 | 3 | 3 |
| 5002 | 2001 | 3001 | 3 | 4 |
| 4000 | 3001 | 999 | 4 | 1 |
| 4002 | 3001 | 1001 | 4 | 2 |
| 5350 | 3100 | 2250 | 4 | 3 |
| 8000 | 4000 | 4000 | 4 | 4 |

`cantp_stack` runs all 32,896 pairs of replacement FF and old
OVFLW confirmation ticks with 0 ≤ FF ≤ confirmation ≤ 255. Sixteen
budgets, two buses and two results give 2,105,344 cases. If N_Br
expires first, only the new reception fails. A failed old write
before N_Ar expiry still reports CANTP_E_COM. On a tie, report N_Ar
before N_Br. When N_Ar lasts one tick, confirm the new CTS immediately.
The 124 ADR-58 cases remain in the applicable loopbacks.

ADR-60 adds local N_Br values of 1001 µs on Classical CAN and
1999 µs on CAN FD. Both round up to two ticks. The callback checks
the exact interval. With BS 2, a 29 or 49 byte FD message ends at
CF2 or CF4. The timer must be zero even at a full block boundary.
A 50 byte message starts N_Br again at CF4, then ends with one byte
in CF5. Check each payload byte and require CTS only for blocks
that have data left.

ADR-61 checks three to seven full blocks with and without a
one-byte tail. Test 69/70, 89/90, 109/110, 129/130 and 149/150
bytes. At 149 bytes, CF14 ends the message with zero time left.
At 150 bytes, CF14 starts N_Br before the copy. A further CTS
allows CF15 to deliver byte 150. Check the notification count
after each CF. The local N_Br values are 999 µs on Classical CAN
and 2001 µs on CAN FD. The callbacks must see the raw values.

ADR-62 binds each FD length range, both local N_Br values and
the FD wait in one table. Keep the 14 one-tick cases. For every
length from 10 to 160 bytes, pair a 14-byte Classical CAN message
(1000 µs) with a Mixed 29 FD message (2000 µs). Wait two ticks
before each FD CF. At the copy callback, expect a fresh 3000 µs
N_Cr inside a block, N_Br at a nonfinal block end and zero on the
last CF. At 160 bytes CF15 reloads N_Cr and CF16 delivers one byte
with SN 0. A tail of seven to ten bytes needs a 12-byte frame
including address and PCI. Check that no filler reaches the peer.

With CanTp DET off, `cantp_sweep_edges` completes two grids at a
1 ms period. Pair each N_Ar with every local N_Br in the same set,
first {1, 1001, 2001, 3001} µs, then {1000, 2000, 3000, 4000} µs.
Nine pairs already appear in the table. The remaining 23 add
3,026,432 cases, for 5,131,776 across the two tests. Both use the
same polling, diagnostic order and recovery checks. With DET on,
`cantp_stack` still checks all 16 rounded deadline pairs.

ADR-63 exchanges the local N_Br values between buses. The new
Classical CAN / CAN FD pairs in µs are 2001/999, 1999/1001,
2250/1700 and 2000/1000. Each pair covers 10 to 160 FD bytes
with both one and two ticks before each FD CF. These 1,208 cases
bring the table to 1,373 cases per frame profile. Check the raw
timer at the FF offer and each copy, including zero on the final CF.

With CanTp DET off, `cantp_sweep_mixed` crosses the lower endpoints
of N_Ar with the upper endpoints of local N_Br and vice versa.
For example, 1/2000 and 1000/1001 µs share a total of 2001 µs and
both require one N_Ar tick and two N_Br ticks. Each of the 32 new
pairs runs all 32,896 ordered offsets on both buses with successful
and failed confirmations. This adds 4,210,688 cases, bringing the
three sweeps to 71 budgets and 9,342,464 cases. Check every poll,
the order of timeout reports and reuse after the old confirmation.

ADR-64 applies the same length and wait ranges to the original
1700/2250, 1001/1999, 999/2001 and 1000/2000 µs pairs. Replacing
the original 165 cases with 1,208 gives 2,416 distinct cases per
profile across both orders. The 14-byte Classical CAN transfer
keeps BS 1 and a one-tick wait. For Mixed 29 FD with BS 2, check
N_Br before each non-final block copy, the full 3000 µs N_Cr
inside a block and zero on the final CF, including CF16 at SN 0.

With CanTp DET off, `cantp_sweep_inner` moves each mixed endpoint
one microsecond inward. For example, 2/1999 and 999/1002 µs still
give one N_Ar tick and two local N_Br ticks at a 1 ms period.
These 32 pairs add 4,210,688 cases with the same poll, diagnostic
and recovery checks. The four sweeps cover 103 distinct pairs
and 13,553,152 cases.

ADR-65 uses a common length loop for all eight N_Br pairs. The
two fixed waits still cover 10 to 160 FD bytes. Alternate one and
two ticks before successive CFs, starting with either wait. Start
these cases at 20 bytes because 10 to 19 bytes need only CF1.
The 2,256 additional cases bring each frame profile to 4,672.
Before each CF on either bus, check that N_Cr has 2000 µs left
after one tick or 1000 µs after two. Classical CAN keeps its
one-tick wait. The callback checks then observe the reloaded
timer or zero on the final CF.

With CanTp DET off, `cantp_sweep_inner_same` pairs the two lower
values one microsecond inside their intervals, then the two upper
values one microsecond inside. For example, 2/1002 and 999/1999 µs
both give one N_Ar tick and two local N_Br ticks. Alongside the
mixed pairs, this covers all 64 combinations of the eight inner
values. The 32 new pairs add 4,210,688 cases across both buses and
both confirmation results. The five sweeps cover 135 distinct
budget pairs and 17,763,840 cases. Each checks the polls, timeout
order and recovery after the old OVFLW confirmation.

ADR-66 lets odd and even FD CFs each wait zero, one or two main
cycles. Zero means no main function call since CTS confirmation
or the preceding CF. N_Cr must still hold 3000 µs before the CF.
The three fixed waits cover 10 to 160 bytes and the six alternating
waits cover 20 to 160 bytes. Across eight N_Br pairs this adds
5,720 cases for a total of 10,392 per frame profile. ADR-66 uses
a one-tick wait on Classical CAN.

With CanTp DET off, `cantp_sweep_midpoint` exchanges 500 and 501 µs
in the last tick of N_Ar and local N_Br. For example, 500/1501 and
501/1500 µs share a 2001 µs budget. Both require one N_Ar tick
and two local N_Br ticks. The two orders across all 16 deadline
pairs add 4,210,688 cases. The six sweeps cover 167 distinct
budget pairs and 21,974,528 cases across both buses and both
confirmation results. Each checks polling, diagnostic order
and reception after the old OVFLW confirmation.

ADR-67 lets Classical CAN CF1 and CF2 each wait zero, one or two
cycles after their own CTS confirmation. Pair all nine combinations
with the 10,392 FD cases above for 93,528 traces per frame profile.
Check N_Cr before each CF (3000, 2000 or 1000 µs). At the copy
callback, expect local N_Br at a nonfinal block boundary, a fresh
N_Cr inside a block and zero at completion.

The same `cantp_sweep_midpoint` test adds 32 pairs with equal offsets
of 500/500 or 501/501 µs. Keep all earlier cases. For these new pairs,
inject the next FF at ticks 0 through 5, 254 and 255. This covers every
N_Ar expiry tick, the following tick and the last one-tick interval.
Confirm the old OVFLW at every tick from that FF through 255. The
1,524 ordered tick pairs per budget, bus and result add 195,072 cases.
The default DET-off run covers 22,169,600 cases across 199 budget pairs.

To check every FF arrival for the new pairs, run the following from
the repository root after a Linux host Release build. This covers
4,210,688 cases including the 195,072 above. Together the runs cover
26,185,216 distinct cases. An unknown selector or extra argument fails
the sweep executable.

```sh
.build/Linux/host-release/tests/test_cantp_stack sweep-midpoint-same
```

ADR-68 repeats the 93,528 cases with three N_Cr pairs in µs
(Classical CAN / FD). Keep 3000/3000 and add 2001/2999 and 2999/2001.
All three expire on the third 1 ms tick. After two ticks the receiver
must still have 1000, 1 or 999 µs, according to its own route.
Check the idle channel, all 14 Classical CAN bytes and the full FD
payload. Each frame profile covers 280,584 paired traces. The
two receptions run in sequence, with one active channel at a time.

Separate tests use the same budgets and withhold the next CF after
CTS or a mid-block FD CF. Expect no early failure or diagnostic.
On tick three, notify PduR of the failure once, then report the N_Cr
timeout and `CANTP_E_RX_COM` to Det before any bound IdsM event.
Check the same 6, 9 or 19 payload bytes before the wait and after the
late CF. Neither expiry nor the late CF may cause another buffer offer,
write or zero-length poll. Late data must not trigger a second result.
These checks leave the OVFLW grids unchanged.

ADR-69 adds 2500/2501 and 2501/2500 µs in `cantp_frames`. With 500
or 501 µs left after two ticks, a one-microsecond error is visible
even when both deadlines expire on tick three. Run 467,640 paired
traces there and retain 280,584 in each of the five event variants.
The extra 187,056 traces run once per invocation of the `cantp_frames`
CTest case. Coverage runs it in both `host-debug` and `host-debug-det`
(374,112 extra traces in total). The `host-three` preset omits it.

ADR-69 also introduced 42 overlap cases in each of the six variants.
Use the three ADR-68 pairs plus 2001/3001, 3001/2001, 3000/4001
and 4001/3000 µs. Confirm either CTS first and the other zero, one
or two ticks later. Check each FF prefix and N_Br at callback entry.
Count from each CTS confirmation. Check the remaining N_Cr every tick
while both waits overlap and after either expires. Each expiry releases
only its own buffer and notifies PduR before its Det reports. Inject
a late CF1 on that tick. Compare both timers immediately before
and after delivery. A changed remainder can still expire on the
same tick. Expect no extra copy, poll, result or FC. These are
serial callbacks.

ADR-70 gives Classic and Mixed 29 FD separate Com buffers. Check
the Classic payload (1–14) and FD payload (0x81–0x9D) byte by byte.
The original three sets per variant run outside the large timing
and OVFLW sweeps. The 42 earlier cases count towards the first set.

- Let both routes time out. Cross ten N_Cr values per route (2001,
  2499, 2500, 2501, 2999, 3000, 3001, 3999, 4000 and 4001 µs) with
  both CTS orders and gaps of zero to two ticks. Of 600 cases, 146
  expire together and 454 expire on different ticks.
- Repeat the 454 staggered cases. After the late CF1 on the expired
  route, complete the other message on the same tick. The first
  grant has the earlier deadline in 388 cases and the later deadline
  in 66. Verify that the failed route keeps its FF prefix and reports
  no further errors.
- Complete both messages in 120 cases. Use all five ADR-69 budget
  pairs and three gaps. Choose the lead bus independently for FF,
  CF1 and CF2. Deliver both CF1s two ticks after the first grant and
  both CF2s two ticks later. Classic CF1 ends a block and needs a new
  CTS. FD CF1 reloads N_Cr within the block. Check the other timer
  after each reload and after the first completion.

In both sets with a successful reception, allow six idle ticks after
completion to catch extra callbacks.

ADR-71 uses one receive buffer per Com I-PDU for both single and
overlapping transfers. Check the accepted length, committed bytes and
one terminal indication per grant. Through ADR-71 each of the six
variants covers 3,376 overlap cases, including the ADR-70 timings.

- Run the 600 deadline combinations twice. Stagger the initial CTS
  confirmations to withhold CF1, then stagger CF1 on two live routes
  to withhold CF2. Check both N_Cr values immediately before and after
  each late frame. On a CF2 timeout, Classic keeps 13 bytes and FD
  keeps 19. Classic times from its new CTS, FD from its in-block CF1.
- For each of the 454 staggered deadlines, run four more cases.
  Finish the survivor immediately after a late CF1 or CF2. In the
  other two cases, deliver the survivor's CF1 after its peer expires.
  Finish one tick before the reloaded N_Cr expires or let it expire
  and inject both late CF2s. Check the live timer on every tick,
  including a remainder of 1 µs, and keep the failed prefix intact.
- In the 120 successful interleavings, send the first final CF zero,
  one or two ticks after CF1. Repeat it on each tick from completion
  through tick two before delivering the other final CF. All 360 cases
  must finish with two successes, six copies and no extra FC or error.

For physical SF-only routes, run both buses with zero budgets and
again with nonzero settings. Subtracting N_Ar from CanTpNbr would
give 1,700 µs on Classic and 2,250 µs on FD. With no reverse FC,
N_Br must still be inactive at the FF offer. Check refusal, overflow
and acceptance followed by failure. Only an accepted offer needs
a failure indication. Check the offered total (8 or 161 bytes) and
verify that the channel is idle when the indication begins.

Neither route may copy FF data, poll, send FC or report an IdsM
event. Check the expected Det errors, then accept a fresh SF on each
bus without further reports. The host exceptions to 00166 and 00318
remain open.

Through ADR-77 each of the six frame variants runs 11,732 overlapping
receptions. These include 3,572 deadline cases, the 360 interleavings
above and the two groups below. The tests round each positive N_Cr up
to 1 ms ticks. An exact multiple keeps its tick, so 3,000 and 3,001 µs
expire one tick apart.

ADR-75 adds 68 cases to the original 3,016 deadline checks. Keep the
initial CTS gaps at zero to two ticks. For CF1, 16 ordered budget pairs
allow a three-tick gap and one also allows four ticks. For each gap
try both CF1 orders. Let both waits expire or finish the survivor on
the first timeout tick. Each route receives exactly one CF2, including
late frames. Classic reloads N_Cr on CTS confirmation and FD on CF1.

ADR-76 adds 34 cases for the same three- and four-tick CF1 gaps.
From the first timeout, replay the late CF2 on every tick while the
other receiver is live. Check that its N_Cr retains the time already
spent since CF1. On the last live tick, complete that receiver and
repeat its CF2, then the late CF2. Expect one failure, one success,
five data copies and no further reports through six idle ticks.

ADR-77 adds 454 cases with zero to two ticks between CF1s. Compute
each deadline from its own start tick plus its rounded N_Cr. In 66
cases the first CF1 belongs to the route that expires **later**,
including 12 with a one-tick lead. Replay the late CF2 once per tick
from the earlier deadline to the last live tick of the other route.
Complete that route, then repeat the late CF2 before the successful
one. Together with ADR-76 this gives 488 last-tick finishes. Each
case supplies seven frames plus the absolute difference in deadlines
in ticks. Joint expiry leaves no receiver to finish.

- **1,944 same-tick reuses.** Of the ten N_Cr values, 27 shorter/longer
  pairs expire on different ticks. Vary the FF order and whether each
  route received CF1. On the expiry tick, replay the missed CF once
  before the new one-byte SF, once after it, or once on each side.
  Each order covers 324 missed CF1s and 324 missed CF2s. Count frames
  at the CanIf input since ignored CFs produce no upper callback.
  Only a missed CF1 gets a separate old CF2 on that tick. Repeat CF2
  on each later tick while the other route remains live.
  Reuse Classic or Mixed 29, or change both node addresses and N_AE
  on FD. Check the new payload and FD metadata after each old CF2
  that follows the SF. The other route keeps its remaining time and
  finishes with its own bytes.
- **5,856 repeated final frames.** Start both CF1 waits together.
  Separate the CF1s by zero to four ticks while both waits are live.
  These gaps give 2,536, 1,952, 1,200, 160 and 8 cases respectively.
  Choose the first CF2 independently of CF1 order even at zero gap.
  Try every first completion tick before either deadline. Repeat
  that CF2 on each remaining live tick of the other route. Finish on
  its last live tick or let it expire and replay both CF2s. Only a
  timeout adds Det reports and a configured N_Cr event, after the
  upper failure indication.

Test Rx configuration rejection separately at 317 points while both
routes await CF2. The 54 ordered pairs with staggered deadlines give
168 live ticks. The 46 pairs expiring together add 149, including
unequal budgets that round to the same tick. Test three rejections on
each row at every point. With STmin of 100 or 1,000 µs, accept N_Cr
of 112 or 1,112 µs respectively and reject 1 µs less. With 7 ms for N_Br
and 2 ms for N_Ar, accept a peer N_Bs of 10,001 µs and reject 10,000 µs
at exactly 90%. Repeat the rejection with zero BS and STmin.

For Tx candidates, deliver Classic first and vary one row at a time.
Keep the 149 joint expiry points with zero jitter. ADR-77 also covers
all 317 points with 1 µs of jitter per timer. Round N_Cs and N_As up
separately to 1 ms ticks and add the two jitter allowances. The result
must stay strictly below 90% of the peer N_Cr. Accept each minimum
below and reject 1 µs less. At 7,780 µs the 7,002 µs total hits 90%.

| N_Cs (µs) | N_As (µs) | Ticks | Min peer N_Cr, no jitter (µs) | Min peer N_Cr, 1 µs each (µs) |
| ---: | ---: | ---: | ---: | ---: |
| 3,000 | 2,000 | 5 | 5,556 | 5,558 |
| 3,000 | 2,001 | 6 | 6,667 | 6,669 |
| 3,001 | 2,000 | 6 | 6,667 | 6,669 |
| 3,001 | 2,001 | 7 | 7,778 | 7,781 |

Restore the original row before testing zero N_As and zero N_Cs
individually. Six rejections per row across two rows and 466 Tx
cases give 5,592 rejected Tx tables in addition to 1,902 Rx tables.

When parameter changes are enabled, start the live table with BS 4
and 5. Before either FF, set Classic BS and STmin to 1 and `0xF2`,
and FD to 2 and `0xF9`. Otherwise use 1 and `0xF1`, and 2 and `0x01`.
Check the CTS bytes and, when available, read back both parameters
after each rejection and after six idle ticks. Both DET modes check
the validator. With DET off also pass each rejected table to Init.

Check both prefixes, timers and reports through the original first
deadline. At joint expiry require one failure per route, then replay
both CF2s in CF1 order, FD first for Rx candidates and Classic first
for Tx. At separate expiries finish the survivor immediately for Rx.
For the 168 Tx cases, repeat the late CF2 on every remaining live
tick, finish on the last one and repeat both CF2s as in ADR-76.

On each bus, fail a functional SF or a physical FF, CF1 or final CF2.
The original 3,060 segmented cases inject all 255 nonzero result bytes
at each stage. Check 2,000 µs of N_As at submission and 1,000 µs when
delaying the failure by one tick. Only `E_NOT_OK` is the specified
failure. Other values exercise host normalization. Check immediate
handle release, a cleared Tx timer, one upper failure and one
communication error.

ADR-76 expands the 30 swapped-budget cases to 78. Choose the delay
before `E_NOT_OK` and the delay before confirming the new SF
independently. A 2,000 µs N_As allows ticks zero and one. At 2,001 µs,
tick two is also live with 1 µs left. Each budget order gives four
delay pairs on one route and nine on the other for each of the three
segments. Eight functional SF cases use `E_NOT_OK` or `0xFF` on
either bus, with both confirmations immediate or delayed one tick.

Drain the late success before submitting a new SF on the same handle.
Check CAN ID, N_AE where present, frame length, PCI and every payload
byte, including the single byte in CF2. The new SF uses an independent
0x80 payload marker and the full N_As of its own route. Check the
remaining time, busy handle and unchanged callback and error counts
on every live tick. Only the new SF's own confirmation may complete it.
The CopyTxData retry pointer remains null. GCC and Clang compile the
six frame test libraries with `-Wconversion` outside MSVC mode.

ADR-77 adds 60 cases in which the new SF itself times out. For each
N_As assignment, fail the FF, CF1 or CF2 on any live tick and leave
the new SF unconfirmed. On expiry require one more upper failure,
the N_As diagnostic followed by `CANTP_E_TX_COM`, and a cleared timer.
Before confirmation, call `PduR_ComTransmit` again on the same route.
Require `E_NOT_OK`, a busy handle and no new copy, callback or report
(00075). A late success or failure frees the handle without another
upper notification. Drain the mailbox and immediately submit an SF
with marker `0x40`. Verify its full N_As, payload and single success.
Six idle ticks must add no copies or reports.

CI and coverage default to four CTest workers. On Linux, CTest starts
two [independent cross builds](bsw-configuration.md) first, each
with two build jobs. Two of the four large sweeps can start alongside
them. Without the cross builds all four sweeps can start together.
Set `CTEST_PARALLEL_LEVEL=1` for serial coverage. Linux and Windows
host jobs and Linux coverage each have a 30-minute limit.

Linux release CI runs `cantp_cross_config` and `cantp_cross_sparse`
in Debug. Their Generic builds use the same compiler and sources
and do not inherit the host build type. After Debug succeeds, the
Release step skips only those two tests. Standalone `host-release`
retains both. Windows runs its full workflow.

The loopback pairs each N_Ar duration of one to four ticks with
each N_Br duration in that range. For example, the same 4002 µs
total yields 2/4, 3/3 or 4/2 ticks after independent rounding.
On a sweep failure, Unity prints the bus, confirmation result,
N_Ar and local N_Br in microseconds. `firstTick` and `confirmTick`
count from the refused FF at tick zero.

[cantp_sweep_failures](../tests/integration/cantp/stack/check_sweep.cmake)
runs a separate process with three expected failures. Only the FD
timing failure carries the tick pair. The next, unrelated failure
has no OVFLW details. A rejected Classical CAN budget shows raw
N_Ar and CanTpNbr before any subtraction. The fixture shuts down
before checking the stop result, so the final Classical CAN
reception must pass even with development checks enabled.

On routes with reverse FC, start [N_Br][br] before calling the upper
layer at FF or a block boundary (00166).
Query capacity each tick with length zero and a null data pointer. Send CTS
when ready. If space still falls short at expiry, report N_Br (00364).
At WFTmax zero abort with E_NOT_OK and CANTP_E_RX_COM without sending WAIT.
Otherwise send WAIT and monitor only N_Ar until confirmation (00311).
AOSAR counts successful confirmations. Below the limit restart N_Br
(00341). At the limit immediately end Rx with E_NOT_OK and CANTP_E_COM
(00223, 00229), even if space returned in flight. Do not poll again.
BUSY retries never extend the current segment's N_Cs.

[CanTpNbr][nbr] budgets N_Br + N_Ar together. Include scheduling jitter
and check N_Br + N_Ar < 0.9 × N_Bs and N_Cs + N_As < 0.9 × N_Cr.

Keep polling accepted receptions while CTS waits for a shared handle.
On the final poll, release a BUSY copy reservation on that handle if
N_Cs has also expired. Retain the Tx failure and serve older OVFLW replies
before CTS or WAIT. A submitted frame still requires confirmation.
An SDU [promoted from the queue](cantp-pending-tx.md#dispatch-and-cancellation)
yields the same handle to each final poll until its first copy, even
after WAIT restarts N_Br. This never restarts N_Cs.
Abort if the handle is still busy at N_Br expiry. Recheck ownership
after reporting expiry before sending WAIT. Start N_Ar on submission.
Release Rx immediately on overflow. Each pending OVFLW retains its FF's
address, BS, STmin and N_Br deadline (00318). Serve replies in order per
handle before new data, CTS or WAIT. Different handles keep channel
order when competing for the same mailbox. A new refusal on a released
handle can submit the oldest reply and reuse its place between ticks.
Recheck blocked replies after Tx dispatch before declaring N_Br expired.
One FIFO preserves order across channels sharing a handle. Each channel
has an independent [quota](bsw-configuration.md#cantp) (00122, 00248).
If another channel's oldest reply releases the handle inline while our
quota is full, continue in FIFO order until a slot opens. Stop on lower
rejection, an outstanding confirmation or a new refusal queued by a hook
on this handle. Keep earlier deadlines and report `CANTP_E_COM` for the
unsaved reply. Shutdown clears the FIFO. Without an FC route or a free
slot, the host cannot guarantee the reply required by 00318.
After submission, N_Ar and late confirmations belong to the frame alone.

The four-bit sequence cannot distinguish all losses from reordering.
For diagnostics classify a forward gap of 1–7 as loss and 8–15 as
reordering, including duplicates. Both end the reception (00314).

[Table 00352 and 00361–00370][errors] specify runtime reports. Keep them
with DET checks off. For an aborted timeout the project treats RX_COM
and TX_COM as runtime errors per the table despite the wording of 00229.
Report CANTP_E_COM for other protocol aborts (00229). Check diagnostics
separately from the single terminal callback.
See [security events](cantp-security-events.md) for the
independent IdsM reporting rules.

## Acceptance contract

Use simulated CAN in both directions with DET on and off. Assert wire bytes,
callback order and counts, diagnostics, untouched outputs on rejection and
recovery. Frame counts exclude FC. Use physical Normal addressing unless
specified. Host timing cannot establish MCU timing.

The [loopback](../tests/integration/cantp/stack/test_stack.c) returns
completed data and FC frames through CanIf. Both ends use Com, PduR,
CanTp and LSduR. The host reports wire bytes in place of encoded DLC.
The [one-way tests](../tests/unit/CanTp/test_endpoints.c) check length
before CanIf. Controlled peers inject BUSY, capacity changes and cancel
refusal. Run `cantp_stack` and `cantp_layout` with the reference host.

### TP-33 Classical CAN

- At 7/8/13/14 bytes expect SF, 6+2, 6+7 and 6+7+1. Check fixed 12-byte
  arrays and CF sequence wrap from 15 to 0. Functional addressing permits
  SF only. Reject segmented requests and FF with INVALID_TATYPE.
- Exercise both buffer refusals and insufficient initial capacity.
  On a busy Rx channel a new SF/FF without frame metadata and with the
  same N_AI fails the old reception before restart. Ignore a different
  N_AI or a new SF/FF with metadata ([00124, 00337][restart]).
  TP-07 exercises a second request directly at Com.

### TP-34 CAN FD

At TX_DL 64, check both SF encodings at 7/8 bytes. At 62/63/64/125/126/520
bytes expect 1/2/2/2/3/9 frames. A two-byte FF header leaves 62 data bytes.
A full CF carries 63. Check TX_DL 8, 12, 16, 20, 24, 32, 48 and 64,
the extra address byte where used,
and the [two/six-byte FF header][pci] at 4095/4096 with a suitable peer.
Reject malformed PCI and inconsistent nonfinal CF lengths before copying.

### TP-35 Padding

At TX_DL 64, send 72 bytes. The last CF has PCI, ten data bytes and one
configured nonzero pad. Assert 12 bytes **before** CanIf, DLC 9 on the bus
and exactly 72 bytes at Com. Check [rounding][pad] across every FD length
step even with optional padding off. With padding on require eight bytes
for short SF, final CF and FC. Report PADDING on short input. Reject SF
before opening a session. A short final CF fails Rx and a short expected
FC fails Tx immediately, once each (00345, 00346, 00349).

At the LSduR boundary, loop Normal Fixed on Classical CAN and Mixed 29
on CAN FD. Switch short-frame padding off and on. With it on, check
every unused SF, FC and final CF byte with `PaddingByte` set to 0x00
and 0xFF in turn (00059, ECUC 00298). On FD, ten used bytes still
require twelve wire bytes with either setting. Change the fill before
reception and check the payload, address and terminal results (00116).

### TP-36 Flow control and recovery

- Check sparse IDs, nonzero read-only defaults, invalid calls and reset.
  During a same-address restart reject writes from the old indication and
  diagnostic hook. Keep other rows on the same channel writable.
  Verify capacity for BS zero on Classical CAN and inspect each
  FC across address changes on a generic FD connection.
- Test CTS, WAIT, OVFLW, invalid and unexpected FC, BS 0/1/2/255, exact
  block ends, STmin 0/1/127 ms and 100/900 µs. Measure CF spacing from
  completion using a controlled clock. Drop, repeat and swap CFs.
  Repeat a CF before the next CTS confirmation and expect failure.
  Revoke capacity while CTS waits, cancel from the timeout hook and
  receive from a new source while OVFLW awaits confirmation.
  While OVFLW awaits submission, deliver a new SF on both buses.
  Change BS and STmin. Verify the original reply address and parameters,
  priority over new data and CTS across channels, and expiry without an
  upper indication. Release the handle before and after a second refusal.
  Check both replies in order, including distinct Mixed 29-bit peers.
  Test independent expiry, simultaneous N_Cs and N_Br expiry and shutdown.
  On both buses align a BUSY copy's N_Cs with N_Br. Expect one Tx failure
  and either CTS or WAIT on that tick. Restore capacity after WAIT.
  Confirm the FC before reusing its handle and finish Rx once.
  Fill eight FD slots, reject the ninth and serve Classical CAN separately.
  After nine ticks in the queue, give the last FD reply ten full N_Ar
  ticks. Check expiry and late confirmation without an upper indication.
  On a shared handle, releasing one channel's slot cannot increase another
  channel's quota. Verify inline drain on the final N_Br tick.
  On both buses queue two replies behind one or two from another channel.
  Confirm inline until one slot opens. Check BS order and that two replies
  remain for the next tick. Check diagnostics for delayed confirmation,
  lower rejection and a nested refusal.
  On both buses expire an OVFLW during a new same-address FF. Confirm
  late, send CTS on the final N_Br tick and complete only the new SDU.
  A late negative result releases the handle without another error
  or a successful transmission report.
  After a previous channel releases the handle, inline OVFLW
  confirmation must allow CTS on that
  same tick. If no more frames arrive, a refusal injected during inline
  confirmation waits until the next tick.
  With different handles sharing one mailbox, let channel zero's Classical
  CTS compete with channel one's FD OVFLW. Complete the eight-byte reception.
  Expect one lower rejection for OVFLW and no later N_Ar timeout.
  Release both copy reservations together with refusals in reverse channel
  order. Channel zero still goes first. With a single shared handle, confirm
  channel one's OVFLW inline before channel zero's last-tick CTS or first
  copy of a promoted request.
- At zero STmin compare N_Cs within a block and after CTS. On both buses
  let STmin consume two of three ticks, return BUSY and reject retry on
  tick three. Check a shared slot after WAIT and reject cancellation
  when N_Cs expires before STmin. Start a fresh N_As after submission
  on the last tick. Inject WAIT,
  CTS and a final CF result from a simultaneous N_Br timeout hook.
  Try to cancel after the late CF result. Preserve N_Bs and N_As expiry.
- Cancel from the N_Cr hook at N_As, N_Bs and N_Cs expiry. Check no Tx
  confirmation inside the hook, then one failure and both Tx reports.
  Allow cancellation before expiry, including during STmin.
- With zero STmin and a one-tick N_Cs, cancel through PduR inside the
  first copy of CF2. Check one failure and no CF2 on Classical CAN and FD.
  With three ticks, resubmit the same ID inside that copy. Return BUSY
  for the new SF, then verify only its bytes and one success on retry.
- From the N_Bs hook deliver a CTS result at N_Ar expiry or the final CF
  at N_Cr expiry. Check one failure, no late copy and successful reuse
  one tick before each deadline. At simultaneous OVFLW and CF timeouts,
  reject cancellation, accept a new SF and retain both diagnostics.
- Inject a same-address SF from the receiver's own N_Ar and N_Cr hooks
  on Classical CAN and CAN FD. Check one Com delivery, the new byte,
  both diagnostics and the late CTS confirmation.
- Isolate each timer just before and at expiry. Stub BUSY then recovery
  or expiry, and enough room for FF but not the next block. Count queries
  and WAITs at limits 0, 1, 2 and 65535. No CTS before confirmation.
  Below the limit measure the next WAIT from confirmation. At the limit
  check immediate failure, no further query and no extra N_Br expiry.
  Reject FC at LSduR. After N_As expiry, block reuse until the old
  confirmation releases the frame ID.
- Exercise all [address layouts](bsw-configuration.md#cantp). For Normal
  Fixed and Mixed 29 use distinct A → B data and B → A FC addresses.
  Mismatched CF and FC must not advance the session. Check metadata bytes
  in both directions, including a nonzero fifth byte for Mixed 29. Reject
  truncated layouts and addresses outside the wire range.
- Interleave channels sharing a Tx frame. Accept distinct Extended Rx
  addresses on one frame ID. Reject ambiguous FC keys and cross-channel
  sharing of a Normal Rx frame without metadata.
- With CanTp repeat TP-23–29 and TP-31/32, including inline confirmation,
  group restart and Bus-off. For TP-30 inject refusal at the router
  boundary to test Com's lock. With cancellation enabled on an active
  CanTp route expect a single failure confirmation. Check idle cancellation,
  Rx cancellation limits and silent shutdown. Exercise SF and FF on both
  11-bit and 29-bit IDs for Classical CAN and CAN FD.

### TP-37 Channel ownership and unexpected frames

Controlled peers exercise [Table 1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=43)
(00057) on Classical CAN and CAN FD.

- Ignore unknown PCI types, CF without an active reception and FC outside
  the wait for a grant. While Tx waits for FC, accept an SF and then an FF.
  Inject unknown types just before N_Bs and N_Cr expire. Check the original
  deadlines, one failure per direction and a successful subsequent SF.
- For an active reception, check CF sequence numbers. A valid SF or FF
  with the same N_AI and no metadata fails the old reception and starts
  another. With metadata, ignore the new start (00124, 00337).
- Let each of two physical routes own the same Rx channel in turn.
  The other route cannot copy data, replace the owner or obtain an upper
  buffer until release (00288). After the routes swap roles, traffic from
  the previous owner must leave the last N_Cr tick intact. The Mixed 29
  timing fixture reuses PF `0xCD`. The stack and configuration tests check
  the physical PF `0xCE` separately.
- Reject a second Tx request for an occupied ID even with a different
  address (00206, 00287). Rx and Tx use separate
  ID spaces. After a refused cancellation, check that the original FD SF
  still receives one successful confirmation.

### TP-38 Block size and consecutive WAITs

- With BS zero, one CTS grants all remaining CFs. With BS 255, count
  through sequence number wraps. On Classical CAN, six FF bytes plus
  255 seven-byte CFs carry 1791 bytes. With a 64-byte FD frame and the
  extended FF length, 58 plus 255 times 63 gives 16123 bytes. Neither
  exact block needs another CTS. Add one byte and require a second CTS
  immediately after CF 255, then one successful indication (00278).
- On both buses, confirm 65535 consecutive WAITs inline. Require a
  single failure on the last confirmation. WFTmax stays local.
  A confirmed CTS resets the count (00223, 00341). For Mixed 29 with
  RX_DL 12 and BS 2, require 20 free bytes for the first block and only
  one for the final byte. Check BS and STmin on both WAIT and CTS (00067).

### TP-39 Offline updates and nested reception

The [controlled peer](../tests/integration/cantp/test_pending.c) checks
both buses, including an eight-byte FD first frame.

- Drain confirmations, shut down and select tables A, B, then A again
  (00169). Keep IDs, frame formats and capacities fixed. In each run,
  check the CTS and finish the SDU. BS and STmin must follow the table
  (0/0, 3/0xF3, 0/0) even after a local BS override.
- Before confirming CTS for frame 5, indicate an FF on frame 4 (00214).
  Its OVFLW must wait for the shared slot. Check one overflow report and
  one successful completion for the original reception.

TP-39 and PTX-17/20 use bounded reentry in the serial test peer to
exercise different IDs. Keep these hooks out of production bindings.
Review each ECU callback graph for indirect recursion under MISRA C:2025
R17.2. ISR preemption remains untested.

### TP-40 Sequence wrap and recovery

[Lifecycle tests](../tests/unit/CanTp/test_lifecycle.c) compare all 16
runtime error values with table 00352. With DET off, invalid initialization
leaves the module off and a failed replacement keeps it on (00008).

On Classical CAN and Mixed 29 CAN FD, the [frame tests](../tests/integration/cantp/test_frames.c)
send CFs 1 through 15 and try every SN at wrap. With zero expected,
1–7 report a gap (0xD7) and 8–15 report reordering (0xDA). Each error
ends the reception once before Det reports the sequence error and COM.
A late CF0 cannot write data or trigger a second completion. Without
reinitialization, a fresh reception expires on the third 1 ms tick and
the next completes with CF0. This checks that the module stays on.
The first wrong SN alone cannot distinguish a missing frame from a
delayed one. Keep 00367 and 00368 partial.

### TP-41 Public configuration and channel timing

Neither built-in host ECU supplies CanTp tables. For each public include
path and set of compile definitions, the [caller](../tests/unit/CanTp/public.c)
adds `AOSAR_CANTP_TABLES` to simulate an ECU with tables. Using only
`CanTp.h`, it passes `&CanTp_Config` to `CanTp_Init` and checks that
neither private header is discoverable. Separate probes must fail to size
the opaque structure, name the channel type or access runtime storage.
These syntax checks use C99 (C11 on MSVC) and cover the public header
boundary (00285, 00296, 00340). ECU integration still needs the table
layout. Linker symbol visibility is outside this test.

On Classical CAN and eight-byte CAN FD, the [peer](../tests/integration/cantp/test_pending.c)
starts two segmented sends by N-SDU IDs 61 and 5. Both await FC after
confirmation of their FFs. With a 1 ms tick, N_Bs of 2500 and 6000 µs
expire on ticks 3 and 6. Shut down and swap just these budgets. Check
the reversed order, one failed confirmation per sender and both Det
reports at each expiry. The caller supplies no channel or timeout (00286).

### TP-42 Task period and deadline rounding

The TP-41 peer advances a simulated free-running timer in 250 µs steps.
It calls `CanTp_MainFunction` only at 1 ms task boundaries and checks
both channels between calls (00164, 00300). With DET off, trying to
install a 500 µs table at 2 ms preserves both deadlines. On both buses
reject the table while waiting for CTS confirmation and again while
waiting for a CF. Complete reception once, read back BS 7 and STmin
`0xF2`, then check the queued sender starts at the original 6 ms N_Bs
expiry. With DET on, the period mismatch reports
`CANTP_E_INIT_FAILED` before the repeated initialization check.

With a 700 µs period, the [frame tests](../tests/integration/cantp/test_frames.c)
exercise Classical CAN and Mixed 29 CAN FD. Each 2 ms N_Br and N_Ar
interval takes three ticks, including WAIT followed by a missing
confirmation. Align N_Ar or N_Cr with N_Bs and check both failures.
The expected N_Bs, N_Ar and N_Cr counts are 4, 2 and 3 at 1 ms and
6, 3 and 5 at 700 µs. A 2 ms STmin allows the next CF copy on tick
three. A BUSY retry on tick four can start a fresh three-tick N_As.
If still busy, fail on tick five at N_Cs expiry without copying again.

The [budget tests](../tests/unit/CanTp/test_config.c) round 1401 and
2799 µs separately to seven ticks in total. With 700 µs jitter per phase
the total reaches 6300 µs. Reject equality with 90% of a 7000 µs peer
timeout in either direction. Accept 7001 µs. These are logical times.
Target task latency and clock accuracy still need measurement.

### TP-43 Extended first frame lengths

On Classical CAN and CAN FD the [controlled peer](../tests/unit/CanTp/test_limits.c)
checks the six header bytes for FF_DL `0x81234567` and `0xFFFFFFFF`
against fixed vectors. Before any copy, one StartOfReception call must
see the full length and the first two or six payload bytes in 8- or
12-byte frames. With BS zero, offer just the low 16 bits of the remaining
length after the FF. Both N_Br polls use zero length and a null data
pointer. Hold CTS when one byte short on the first tick and send it
on the second, final tick with exactly enough space. Check the first CF
and cancel each direction once. The peer generates bytes on demand.
This exercises the length field without transferring gigabytes.

The [stack tests](../tests/integration/cantp/stack/test_stack.c) ignore
an escaped 4095 and let Com refuse `0x01000008`. Start a valid reception
on the same handle 1 ms later. At 2 ms the old OVFLW reaches N_Ar.
Check the timeout and Rx communication reports, then the overflow
report on late confirmation. The refused FF owns no upper buffer.
Only the new reception gets a terminal indication. Check CTS, all
reassembled bytes and silence for a further N_Cr interval.

### TP-44 Timing budgets and sequence errors

On Classical CAN and CAN FD the [configuration tests](../tests/unit/CanTp/test_config.c)
accept 3,600,000,000 µs against a peer timeout of 4,000,000,001 µs.
Reduce either peer timeout by 1 µs and reject equality at 90%. With the
original timeout, even 1 µs of jitter per phase exceeds the budget.
Double the jitter and round N_Br, N_Ar, N_Cs and N_As past 32 bits
in separate cases. Each excessive budget must still fail validation.
These are arithmetic checks.
The [cross build](../tests/integration/cantp/cross.cmake) also rejects
an Rx budget at 90% and an N_Cs of `UINT32_MAX` µs during channel derivation.

With BS one, STmin `0xF9` (900 µs) reaches 90% of a 1000 µs N_Cr.
Check the transition from one possible CF to two at 13/14 bytes for
Standard and 11/12 for Mixed 11, even with a 64-byte FD data slot.
Raising N_Cr to 1001 µs admits 14 bytes for Standard and 12 for Mixed 11.

The [pending tests](../tests/integration/cantp/test_pending.c) try a
9 ms Rx budget while CTS awaits confirmation. While waiting for a CF,
two 650 µs jitter allowances bring Tx to 6.3 ms. Each replacement
reaches exactly 90% on one side. With DET off, preserve the receive
parameters, finish Rx and start the queued sender at the original 6 ms
N_Bs deadline. With DET on, each invalid table must stop at
`CANTP_E_INIT_FAILED` before the repeated initialization diagnostic.

With DET off, repeat the rejected replacements one tick before N_Ar
and N_Cr expire. Expect one failed indication at the original 3 ms and
7 ms deadlines respectively, followed by the timer diagnostic and
`CANTP_E_RX_COM`. Check the corresponding IdsM event when bound.
A late CTS confirmation must only release the frame.

The [frame tests](../tests/integration/cantp/test_frames.c) inject all
15 wrong SNs with 15 expected one tick before N_Cr expiry, then again
with zero expected after wrap. With 15 expected, SN 6 means a forward
gap of seven and SN 7 a gap of eight. Verify the respective loss and
reordering reports, one failed indication before Det and no further
copy or timeout after the correct CF arrives late.

[sws]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=22
[com]: com-tp.md#routing-and-ownership
[ls]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=24
[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=27
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[dm]: com-tp.md#deadlines-and-shutdown
[nbr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=89
[br]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=30
[errors]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=45
[restart]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[pci]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=28
[pad]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42

<!-- SPDX-License-Identifier: Apache-2.0 -->
