# Com I-PDU groups and reception deadline monitoring

English | [简体中文](com-groups.zh-CN.md) | [Architecture](architecture.md) |
[Configuration](bsw-configuration.md#com-groups-and-reception-deadlines) |
[Roadmap](roadmap.md)

The [host-three ECU](../config/host-three/src/Com_Cfg.c) implements group
control and reception deadline monitoring for AUTOSAR CP R26-11.

## Group control

[Com.h](../bsw/communication/Com/include/Com.h) exposes the [start and stop
services][api]. All four services below take `Com_IpduGroupIdType`
(`uint16`). Only `Com_IpduGroupStart` also takes `initialize`.
Serialize calls for the same group.

| Service | ID | Effect |
| --- | --- | --- |
| `Com_IpduGroupStart` | `0x03` | Start the group |
| `Com_IpduGroupStop` | `0x04` | Stop the group |
| `Com_DisableReceptionDM` | `0x05` | Suspend monitoring |
| `Com_EnableReceptionDM` | `0x06` | Enable monitoring |

[All groups are initially stopped][init]. One started group keeps an I-PDU
active. An ungrouped I-PDU stays active without reception monitoring.
Repeated starts and stops have no effect.

- On [activation][start], `TRUE` restores initial values and `FALSE` retains
  buffered values. [Tx monitoring](tx-contract.md#transmit-deadline-monitoring)
  starts on activation for `NONE`-only I-PDUs or on submission for ordinary
  single sends.
  Starting another group preserves active data and running timers.
- On [last stop][stop], cancel deadlines and pending Com requests. Ignore
  incoming data and confirmations while stopped. Reads still copy the last
  or initial value. Writes update the buffer without queuing a trigger.
  Both return `COM_SERVICE_NOT_AVAILABLE`. `Com_DeInit` stops all groups.
- A stop during a Tx timeout callback revokes unsent requests. Complete all
  notifications already due and leave accepted writes with the driver.

## Unconfirmed Tx triggers

On the last stop, Com reports each configured signal or signal group with
an unconfirmed user trigger once (`SWS_Com_00479`, `SWS_Com_91017`).
It consumes the trigger under the Tx lock and calls the application
synchronously after releasing the lock. A write to a shadow member alone
does not trigger the group. A commit or an array send can trigger it.

A rejection, veto or failed transmission leaves the trigger outstanding.
For a single send, inline success confirms the sampled image. A hardware
success confirms the previously accepted image, even after a mode switch.
Neither consumes a later write. For [N-Times](com-tx-timing.md), only
the last required success confirms the sequence. A pure MIXED cycle
can supply it (`SWS_Com_00494`).

The serial host permits one outstanding hardware frame per route.
A callback can start another group that shares a stopped I-PDU and write
a new value. The stop retains its own notification bitmap, so the earlier
notification is delivered and the new trigger survives. Serialize calls
for the same group (`SWS_Com_91001`, `SWS_Com_91002`).

## Reception deadlines

Monitoring is independent of group activity. Start
configured monitoring on Rx activation regardless of `initialize`. Keep it
running while another active group enables it. Ignore repeated requests and
monitoring calls on Tx groups.

[Enable monitoring][enable] on an active I-PDU to load `ComFirstTimeout`.
For a zero first interval, the host suppresses that signal's timeout actions
and notifications until first reception, even on a shared timer. Disabling
monitoring leaves reception active.
For a started I-PDU, a valid `Com_RxIndication` [reloads][reload] the shared
`ComTimeout` before the [Rx callout](com-callouts.md), even on a veto
or unchanged data. Only complete fields of admitted frames update.
A frame rejected upstream never reaches this step. Closing host ingress or
bus-off alone leaves Com group and timer states unchanged.

For [retained IF reception](bsw-configuration.md#retained-if-buffers),
the shared timer can expire during the copy. Com preserves the timeout
action only for fields that were monitored at expiry. A field with
`ComFirstTimeout` set to zero can still receive the copied value if no
monitored reception has started its deadline. Restarting monitoring
cannot undo an earlier expiry. Unmonitored fields and fields with
independent update bits still follow normal processing.
If monitoring starts or restarts during the copy, completion can deliver
data but cannot refresh a new interval or report Dem recovery for it.

A cleared update bit preserves the signal and its independent deadline.
With the bit set, a [filter miss](rx-contract.md#signal-filtering) leaves
the independent deadline running. Accepted values and invalid notifications
reload it. If a short frame contains the whole signal but omits its update
bit, [treat it as set][partial].

[SchM_Com.h][main] declares `Com_MainFunctionRx_Host` (`0x18`). Each call
via `host_comm_tick` advances one Rx period. A load of N expires on the Nth
subsequent call. Before initialization or after shutdown, return silently.
Commit data and timer changes under SchM protection. Release it before
calling users or Dem.

On expiry, reload the regular interval even if no frame arrived.
[Apply the action first][order]. `NONE` keeps the value, `REPLACE` restores
the initial value and `SUBSTITUTE` writes the configured substitute.
Then invoke any [`COM_RX_TOUT` callback][cbk] with its `CbkHandleIdType`
handle. With `COM_E_TIMEOUT` configured, report `PREFAILED` to [Dem][dem]
after notification and `PREPASSED` on monitored reception.

## Acceptance contract

[GRP-01 through GRP-19](../tests/acceptance/test_com_groups.c) run as
`com_groups` on `host-three`. Two Rx groups share a Classical CAN I-PDU.
Two Tx groups share a CAN FD I-PDU.
[DM-01 through DM-17](../tests/acceptance/test_com_rx_timeout.c) run as
`com_rx_timeout` with a Dem test double.

| Case | Expected host behavior |
| --- | --- |
| GRP-01 | After init only ungrouped I-PDUs exchange data. |
| GRP-02 | Restart with `FALSE` retains data, `TRUE` restores initial values. |
| GRP-03 | Starting a second group leaves active data and deadlines intact. |
| GRP-04 | Rx continues until the last group stops, then ignores new data. |
| GRP-05 | Stopped reads copy 8/16/32/64-bit values and report unavailable. |
| GRP-06 | Stopped writes report unavailable. Restart sends no stale request. |
| GRP-07 | Tx stop clears pending work. Ignore confirmations while stopped. |
| GRP-08 | After reinit all groups are stopped. No notifications remain. |
| GRP-09 | Stop with only a shadow write and an outstanding MIXED cycle. Expect no callback. After restart, notify committed groups and triggered signals on their last stop. |
| GRP-10 | An old confirmation leaves a newer rejected write outstanding. A later accepted image can cover it. |
| GRP-11 | An inline result leaves the older hardware write outstanding. Its late result cannot clear a new trigger after restart. |
| GRP-12 | Command and FdData start at five ticks. Their regular intervals are three and seven. Changing owners preserves the FD timer. A full restart restores five, then seven. |
| GRP-13 | Switch from a single send to repetitions. Confirm the old frame and stop before the next submission. No error is due. |
| GRP-14 | Bus-off fails the FD transmission. The last stop reports it once. Restart alone creates no new trigger. |
| GRP-15 | The Command callback starts DiagnosticTx and rewrites FdByte. Each stop reports its own unconfirmed write. |
| GRP-16 | Write CommandByte twice. The busy second write survives the old success and causes one stop error. Resend its retained byte after restart. |
| GRP-17 | Confirm a second FdByte inline before the older hardware success. Expect two successes per binding and no stop error. |
| GRP-18 | Bus-off fails FdByte. After recovery an explicit resend confirms the original byte once and leaves no stop error. |
| GRP-19 | Drain the old FD success after restart. A failed independent pull result and a duplicate earn no acknowledgement. Reuse the handle immediately. |

For `BatteryIPdu` use a 10 ms tick. Set first/regular intervals in ticks
to 10/5 for `BatteryState`, 20/10 for `BatteryVoltage` and 15/8 for
`BatteryByte`. Use [frame `0x777`][frame] with `A5 3C 7E`. Select `NONE`,
`REPLACE` and `SUBSTITUTE` respectively.
For DM-11 receive both frames at tick zero, then inject bus-off.
On `FdTailIPdu`, `FdTailValue` expires after three ticks and `FdSample`
after five. Both wait for their first reception.

| Case | Expected host behavior |
| --- | --- |
| DM-01 | Zero or absent timeout disables DM even with a first timeout. |
| DM-02 | With no frames, the shared timer expires at ticks 10, 15 and 20. |
| DM-03 | Zero first intervals. First expiry is five ticks after first Rx. |
| DM-04 | Receive at tick 0 and again after tick 4. Expire at tick 9. |
| DM-05 | Filter misses and CanIf length failures never reload a timer. |
| DM-06 | Direct partial Rx reloads the timer. Only complete fields update. |
| DM-07 | DM off allows Rx. Only the first enable reloads the timer. |
| DM-08 | Disable DM in one group. The other keeps the timer running. |
| DM-09 | On expiry read `0x5`, zero and `0xA5` in the order above. |
| DM-10 | Callbacks read updated values outside SchM. Optional Dem follows. |
| DM-11 | During bus-off, expire 64-byte FD at tick 3 and Classic at 5. |
| DM-12 | A clear update bit leaves the independent timer running. |
| DM-13 | Report FD group event 65535 once per update and at expiry. A clear update bit does not reload the timer. After rejection and restart, suppress reports with monitoring off. Re-enable monitoring and receive the FD group two ticks after the battery frame. Both time out together. Rejecting battery event 1 must leave event 65535 intact. |
| DM-14 | Reject FD reports for 15 ticks. At tick 3 capture all three FD group members inside Dem and verify their initial values. Check battery event 1 every five ticks and FD event 65535 every three, including both at tick 15. Receive fresh data, deinitialize with one FD tick left and initialize again. After group start, the battery waits ten ticks and the FD group waits for its first update. |
| DM-15 | Refresh the battery at tick 2 and the FD group at tick 4. Both expire at tick 7 despite rejection of the FD report. Switch rejection to battery. Refresh FD at tick 9 and battery at tick 11. Only FD expires at ticks 12 and 15, then battery at tick 16. |
| DM-16 | Disable monitoring for VehicleRx with one tick left on both timers. BatteryRx keeps the battery deadline running. The FD group still publishes updates without reporting to Dem. After both owners stop monitoring, re-enable VehicleRx. Battery waits ten ticks. Update FD at tick 7 and repeat enable at tick 9. Both expire at tick 10 even when Dem rejects the battery report. |
| DM-17 | Switch monitoring with one to five battery ticks left. Overlap keeps the remaining time. A gap restarts the ten-tick first interval. Reject either Dem event and check both timers every tick from the first simultaneous expiry to the next, 15 ticks later. |

[partial]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[frame]: ../config/README.md#multi-signal-reception
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=88
[init]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=30
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=43
[enable]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=50
[reload]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=49
[main]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[order]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=76
[cbk]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=122
[dem]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
