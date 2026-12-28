# ComM users and CAN channels

English | [简体中文](comm.zh-CN.md) | [CanSM](cansm.md) |
[Nm](network-management.md) | [Requirements](bsw-requirements.md#comm)

[ComM](../bsw/communication/ComM/include/ComM.h) arbitrates direct users
on serial CAN networks. Follow the [R26-11 ComM specification][sws] and
the host limits below. For example, a diagnostic user can request both
networks while a second user keeps only the powertrain awake.

## Build and ownership

Enable `AOSAR_ENABLE_COMM=ON` for an ECU supplying [ComM_Cfg.h][cfg] and
[ComM_Cfg.c][table]. Link the application with `AOSAR::Host`, which then
includes `AOSAR::ComM`. Remove the application's ComM implementation
and its `ComM_CanSM_ModeIndication` definition. Keep the BswM callback.
The default OFF setting leaves the indication with the application.
Use the public `ComM.h` through the build targets. Its former location
under `adapters/host/include` has moved to the BSW module.

```sh
cmake -S . -B .build/comm -G Ninja -DAOSAR_ENABLE_COMM=ON
cmake --build .build/comm --target aosar_comm aosar_check_config
```

The default ECU supplies one LIGHT channel. The alternate `host-three`
ECU needs a ComM table before enabling this option. For external inputs,
follow the [ECU trust and validation rules](../config/README.md).
Set `AOSAR_COMM_DEV_ERROR_DETECT=ON` to report development errors.
With reporting off, invalid requests still fail without changing votes
and failed queries preserve the caller's output.

## Request, indication and query

1. Initialize the lower stack and call `ComM_Init` before the first CanSM
   indication. Pass `NULL_PTR` or two optional channel and user observers.
   ComM copies the callbacks. All requests and modes start at No, without
   notifications. For FULL channels pass `&Aosar_ComMNmCallbacks` to
   `Nm_Init` and initialize the selected BusNm before scheduling.
2. Use `ComM_CommunicationAllowed` from [ComM_BswM.h][bswm] per logical
   channel. Permission defaults to false. Revoking permission blocks a
   pending start and leaves an active channel running.
3. `ComM_RequestComMode` replaces the user's last No or Full request.
   `ComM_GetRequestedComMode` reads that request immediately. Any Full
   vote wins on each linked channel. Call [Aosar_ComMMainFunction][main]
   once per **physical CanSM handle** per configured period, then run
   CanSM and the due BusNm functions. Retry rejected commands on later
   ticks while the demand remains valid.
4. CanSM confirms actual modes asynchronously. A channel change triggers
   its observer. The user sees the lowest mode across all associated
   channels, both on a change and when `ComM_GetCurrentComMode` queries
   CanSM. A Bus-off can lower the result to Silent while the request stays
   Full. Serialize calls. Observers may issue requests and queries.
5. Release the last vote, complete shutdown and call `ComM_DeInit`.
   Pending starts, active modes and outstanding requests prevent shutdown.

| Channel | Start | After the last release |
| --- | --- | --- |
| LIGHT | Start the minimum Full timer with the accepted request | Finish the minimum, then wait the LIGHT timeout. A new vote during the hold starts a fresh minimum. |
| FULL | Wait for actual Full before `Nm_NetworkRequest` or passive startup | Release Nm at Ready Sleep. Prepare requests Silent. Network Mode can resume Full until Bus Sleep commits No. |

If CanSM rejects Full while a shared bus is Silent, the sleeping LIGHT
channel stays at No. Its timer stays idle and the sibling keeps Silent.
ComM rechecks permission and demand before retrying.

When a passive wake and a direct vote coincide, ComM calls
`Nm_PassiveStartUp` first and then `Nm_NetworkRequest`. Each entry to
Ready Sleep requires one successful `Nm_NetworkRelease`, including a
return from Silent on Network Mode. A repeated indication adds no release.
If Bus Sleep arrives before release, ComM requests No and retries the
release and the CanSM request independently, even after permission is
revoked.

During Prepare Bus Sleep a direct user can request Full. Once CanSM
accepts and confirms Full, ComM rechecks the vote after the mode observers
return. A remaining vote reaches Nm before the next CanNm tick, even on
the last tick of the sleep timer. A withdrawal before Nm accepts the
restart restores Silent on the next ComM step and keeps reception enabled.
A committed Bus Sleep still takes precedence.

Once CanSM accepts physical No, a pending vote needs a new Full request
and a Full indication for that start. ComM accepts an indication during
the call or later. A cached Full or one repeated before that call cannot
start Nm, even if CanSM skips the intervening No indication. When a
sibling holds a shared bus at Full, the bus never shuts down and the
existing indication remains valid.

## Direct ECU tables

- User IDs are strictly ascending in 0–65534. ID 65535 is reserved.
  The single-channel form embeds the IDs in `Aosar_ComMChannel.Users`.
  Both builds check the actual table fields before conversion. Use
  `NetworkHandleType` for the channel and `uint32` for both tick counts.
  With a 10 ms period, 25 ms and 15 ms round up to three and two ticks.
  The native and Generic checks require the same values when the period
  is written as `1000u * 10u` in microseconds. They reject 241 and 141 ticks.
  The LIGHT minimum is 1 ms to 65 s. The timeout is positive and at most 255 s.
- The [indexed form][example] uses unique 8-bit handles and up to 256
  channels. Each channel selects 1–255 ascending **slots** in the user
  table through its contiguous slice of `Aosar_ComMMembers`. Slices
  partition the list. Every user has at least one membership. LIGHT
  channels share one minimum. FULL rows have zero timer fields.
- Each CanSM handle must have a channel. Separate networks use their own
  handles. With a single CanSM network, `AOSAR_COMM_BUS_HANDLE` may anchor
  several logical channels. The handle must fit in 0–255 before conversion.
  Counts may use C enumeration constants. The host requests the highest
  target and limits each logical indication to the lower of its target and
  the actual bus mode. A sleeping sibling therefore stays at No.
- The [checker](../config/check_config.c) matches each FULL channel to
  one Nm network and checks its Rx and Tx controller ownership. Nm uses
  eight-byte Classical CAN frames alongside Classical CAN and CAN FD
  application traffic. The Generic build also compares layout selection,
  counts, period and applicable single-channel settings against the native
  checker. Table contents must be identical on host and target.

[Runtime tests][tests] cover separate and shared buses, callbacks,
timers and recovery. [Peer tests][peers] exercise rejection and retry.
Once Nm accepts startup, a late Network Mode indication or an early user
release must leave shutdown under Nm control. [External builds][external]
verify a C99 client, header and source version agreement, field types,
missing Nm bindings, invalid membership slices and recovery. They reject
misplaced Nm routes even when Rx and Tx agree on a valid controller.
The same build directory can switch back to application ownership even if
CanSM includes the ComM configuration to share channel IDs.
Native ComM rejects PNC and inhibition layouts. Keep the application
adapter for those configurations. Generated per-channel task names,
Dcm requests, persistent inhibition, RTE and BswM integration, concurrent
execution and MCU timing remain open.

[sws]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf
[cfg]: ../config/host/include/ComM_Cfg.h
[table]: ../config/host/src/ComM_Cfg.c
[bswm]: ../bsw/communication/ComM/include/ComM_BswM.h
[main]: ../bsw/system/SchM/include/SchM_ComM.h
[example]: ../tests/integration/comm/ComM_Cfg.c
[tests]: ../tests/integration/comm/test_comm.c
[peers]: ../tests/integration/comm/test_peers.c
[external]: ../tests/integration/comm.cmake
