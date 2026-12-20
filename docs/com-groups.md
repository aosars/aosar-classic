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
- A stop during a Tx timeout callback revokes unsent snapshots. Complete all
  notifications already due and leave accepted writes with the driver.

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

[GRP-01 through GRP-08](../tests/acceptance/test_com_groups.c) run as
`com_groups` on `host-three`. Two Rx groups share a Classical CAN I-PDU.
Two Tx groups share a CAN FD I-PDU.
[DM-01 through DM-12](../tests/acceptance/test_com_rx_timeout.c) run as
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
