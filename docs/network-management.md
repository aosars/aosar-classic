# CAN network management

English | [简体中文](network-management.zh-CN.md) | [Architecture](architecture.md)

[CanSM](cansm.md) defines CAN network modes and bus-off recovery.
[Nm][nm] dispatches requests by network handle. Each [channel][bus] selects
one BusNm. CanNm is a standard binding. Direct OSEK NM uses the generic
binding as an extension. For [native ComM](comm.md), initialize Nm
with `&Aosar_ComMNmCallbacks` to forward network start and mode changes.
The default configuration keeps application observers.

## ECU configuration

The default ECU omits NM. The `host-three` ECU shares one simulated controller
and one mailbox between application traffic and two logical networks.

| Channel | Handle | BusNm | Tx | Rx |
| --- | ---: | --- | --- | --- |
| Body | 3 | CanNm | `0x511` | `0x512` |
| Legacy | 7 | OsekNm | `0x621` | `0x622` |

1. Enable the required [implementations][switches] with
   `NM_BUSNM_CANNM_ENABLED` and `NM_BUSNM_OSEKNM_ENABLED`.
2. Set the [channel][config] to `NM_BUSNM_CANNM` with `Timing.Can` or
   `NM_BUSNM_GENERICNM` with `Timing.Osek`. Timers count main function calls.
3. Match the LSduR route to that binding and the CanIf filter and Tx PDU
   to the network. Each table index is a local PDU handle. [Build checks][check]
   reject inconsistent routes, duplicate handles and invalid timers.

NM frames use eight bytes of Classical CAN. LSduR routes data and confirmations
directly between CanIf and BusNm, bypassing PduR and Com.

## Serial execution

After [host preparation](host-runtime.md), call `Nm_Init`, then
`CanNm_Init` and/or `OsekNm_Init` for the configured protocols. Start the
controller and set `CANIF_ONLINE`. Call `CanNm_MainFunction` and
`OsekNm_MainFunction` periodically for the enabled protocols. Passive mode
confirms sends inline. Before reset, complete pending hardware writes
asynchronously or stop the controller to fail them. There is no independent
lost-confirmation watchdog.

Use `Nm_NetworkRequest` to stay awake, `Nm_NetworkRelease` to allow sleep
and `Nm_GetState` to observe the channel. A frame in bus sleep signals network
start. The upper layer decides when to call `Nm_PassiveStartUp`.

For CanNm, repeat time must be a positive multiple of the message cycle.
`Nm_RepeatMessageRequest` sets the local bit only in normal operation or
ready sleep. `Nm_GetPduData` returns the last eight received bytes,
`Nm_GetNodeIdentifier` its source and `Nm_GetLocalNodeIdentifier` the local ID.
These four services return `E_NOT_OK` on OsekNm. A failed CanNm confirmation
calls `Nm_TxTimeoutException` without restarting the network timeout.

## Host acceptance

Run `cmake --workflow --preset host-three` for the [protocol tests][test]
and `cmake --workflow --preset host-debug-det` for [mode indications][mode].

- [CanNm][can] sends the node ID and control bit vector in bytes 0 and 1.
  Check repeat messages, normal operation, release, timeout reporting,
  preparation for sleep and wakeup. Partial networking remains open.
- [Direct OSEK NM][osek] uses a fixed two-node ring. Byte 0 is the destination,
  byte 1 the opcode and bytes 2–7 carry ring data. Verify Alive, Ring,
  sleep indication and acknowledgement, token loss, LimpHome
  (`NM_STATE_OFFLINE`) and rejoin. A peer veto cancels even a pending
  sleep acknowledgement. The first LimpHome frame waits for TError, and
  its confirmed sleep indication starts a TMax observation period.
  Dynamic membership and indirect NM remain open.
- Check independent states, invalid handles, mailbox contention and retry
  after a failed confirmation. Hardware timing and interoperability with
  external nodes require separate qualification.

### OsekNm

These project requirements apply to the Legacy channel only.

- `AOSAR_OsekNm_01` Exchange Alive and Ring frames, then require peer
  agreement before sleep. A veto cancels the pending transition.
- `AOSAR_OsekNm_02` On token loss, enter LimpHome and rejoin the ring
  when the peer returns.
- `AOSAR_OsekNm_03` Preserve channel isolation on mailbox contention and
  resume after [Bus-off recovery](../tests/acceptance/test_cansm.c).

[nm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=15
[bus]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=122
[can]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=21
[osek]: https://ptacts.uspto.gov/ptacts/public-informations/petitions/1479915/download-documents?artifactId=RcekDlI5iU4rHkeXxrmFCXmc0hIxR2SaItLj5Gw2Cwnue1hw0BhuDGE#page=29
[config]: ../config/host-three/src/Nm_Cfg.c
[switches]: ../config/host-three/include/Nm_Cfg.h
[check]: ../config/check_config.c
[test]: ../tests/integration/test_nm.c
[mode]: ../tests/integration/test_canif_com.c
