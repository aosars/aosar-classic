# BSW configuration and CMake integration

English | [简体中文](bsw-configuration.zh-CN.md) | [Architecture](architecture.md) |
[Receive configuration](../config/README.md) | [Roadmap](roadmap.md)

Set `AOSAR_CONFIG_DIR` to an ECU directory with the same layout as
[the host configuration](../config/host/). Link `AOSAR::Host` for serial host
use, including with `BUILD_TESTING` off. When cross-compiling Det, supply
`Det_Platform.h` through `AOSAR_DET_PLATFORM_DIR`. Bind SchM in the target
integration project. CanIf requires the MCAL `Can.h` and driver
services `Can_SetControllerMode` and `Can_GetControllerMode`, plus `Can_Write`
for transmission. Bind mode and bus-off callbacks in `CanIf_Cfg.h`. Select
confirmation polling with `CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT`.

For cross builds, set `AOSAR_MEMMAP_DIR` to the directory containing
`<Module>_MemMap.h` for each compiled module. The host uses default sections.
`Aosar_Version.h` publishes [R26-11][release] as `4.12.0` and the software
version as `0.0.0`.

## Ownership

| Owner | Responsibility |
| --- | --- |
| BSW | Public API, configuration types, table declarations, private state |
| ECU | `ComStack_Types.h`, switches, capacities, symbols, read-only tables |
| Platform | Det termination and recursion guards, SchM exclusive areas |
| Tests | Simulated devices, tracing, fault injection, invalid configurations |

The host uses handwritten pre-compile configuration in `config/host/`.
Use `<Module>_Cfg.h` for parameters and symbols and `<Module>_Cfg.c` for tables.
Keep table layouts private to their owners and ECU integration. Nm and its
BusNm implementations share one read-only channel table. Count Com I-PDUs
and signals independently. Declare external arrays with their ECU bounds.
Count dense CanIf, CanSM and Com tables without indices or bounds in the
unlinked pass, including cross builds. Use `AOSAR_TABLE_CONST` with
`AOSAR_TABLE(name, count)` and assert the inferred length, or count a
compound literal as for Com signal groups. Only the count pass omits
the dense array declarations and their dependent validators. Otherwise
the declared bounds could hide missing rows in existing ECU tables.

Only the unlinked Clang count pass uses `__attribute__((used))`
([MISRA C:2025 D1.2](../bsw/README.md#host-and-build-deviations)).
Linked tables use standard C11.

Set the CMake option `-DAOSAR_COM_DEV_ERROR_DETECT=ON` or `OFF`.
CMake also accepts `TRUE/FALSE`, `YES/NO`, `Y/N` and `1/0` regardless of
case. Other inputs, including `STD_OFF`, fail configuration. CMake would
otherwise treat that token as true.

The build defines the **C macro** `COM_DEV_ERROR_DETECT` as `STD_ON` or
`STD_OFF`. Guard any fallback in `Com_Cfg.h` with `#ifndef`.
The [shared header](../bsw/communication/Com/config/Com_Config.h)
checks the preprocessor and C values. The
[ECU check](../config/check_metadata.c) also rejects a header that changes
the selected value. Native and cross tests switch from ON to OFF in the
same build directories, reject both opposite overrides and verify recovery.
The switch controls development reports. Argument checks and TP runtime
reports remain active with it off. Com exposes both runtime error codes
in every build. Use `COM_TX_TP_COUNT` to check for TP transmission support.

The handwritten LSduR and PduR maps check the count and each source bit
at compile time. This host check supports up to 64 sources per map.

Boolean switches must evaluate to the same `STD_ON` or `STD_OFF` value in
the preprocessor and in C. Define derived switches using integer literals
and defined macros. The preprocessor cannot resolve enum constants.

Adding `Nm_Cfg.h` enables [network management](network-management.md).
Reconfigure CMake after adding or removing it.

The four PDU modules and CanSM use `Init(NULL_PTR)`. The router types
[`LSduR_PBConfigType`][lsdur] and [`PduR_PBConfigType`][pdur] remain opaque.
Consider Link-Time (`*_Lcfg.c`) when a prebuilt module must accept new data
without recompilation. Post-Build sets may be selectable or independently
loadable. Initialization takes a pointer to the data in `*_PBcfg.c`.
Assess changes to values and instance counts separately. See R26-11
[BSW General §5.1][files], [§10][variants] and [ECUC §2.3.4.3.2][ecuc].

## Optional NORMAL routes

The host counts NORMAL routes separately for Rx and Tx. Match
`LSDUR_RX_ROUTE_COUNT` with `PDUR_RX_ROUTE_COUNT` and the corresponding
Tx counts with each other. Each pair must agree in the preprocessor
and in C. Both must select the same empty or nonempty layout. The
combined slots in each direction must fit the 16-bit handle space.
[Compile-time checks](../config/check_metadata.c) apply independently
on host and target. In each direction the CanIf count equals NORMAL,
NM and TP frame slots combined. The Com count equals NORMAL plus TP
I-PDUs, with one PduR route per I-PDU. The native checker also reads
the actual Rx counts before indexing any map.

- With zero NORMAL Rx routes, set `LSduR_RxDestinationCount` and
  `PduR_RxDestinationCount` to zero. Omit both `*_RxDestinations` arrays.
- With zero NORMAL Tx routes, omit both routers' NORMAL destination
  and confirmation arrays. Keep TP requests and confirmations. If
  CanIf still transmits, disable `CAN_TRIGGER_TRANSMIT_ENABLE` and all
  four `*_TRIGGER_TRANSMIT_SUPPORT` switches together. This host supplies
  the LSduR pull callback only for NORMAL Tx.
- In each LSduR direction, TP starts after NORMAL and NM. With neither,
  TP starts at slot zero. Count reverse flow control (FC) in the
  opposite direction. At PduR, the TP Tx source ID follows the NORMAL
  Tx sources only. Resolve Com IDs and callback handles through their
  own maps.

The [external_tp_routes test](../tests/integration/tp_routes.cmake)
keeps five Rx and four Tx N-SDUs, eight TP frame slots each way and
no NM. With DET off, it switches profiles in place and returns to pure
TP. With DET on, it repeats both profiles without NORMAL Rx.
Two pure TP transitions change only the metadata switches. With the API
on, zero slots and DET off, exercise all four NORMAL combinations.
Six builds disable cancellation and six enable it. Both sets cover all
four NORMAL combinations. They check Tx deadline events without user
timeout callbacks. In pure TP, check the global switch and then remove
`CanTpTc` separately from each of the two segmented routes requesting
timeout cancellation. The single-frame route reporting event `0x604`
uses monitoring alone. In mixed builds, reject duplicate NORMAL and TP
sources separately. Enable cancellation on just one segmented route,
then exchange roles. Check the mapped peer even when its confirmation
ID differs from its N-SDU ID. Reject a missing capability or an extra
request and compare the restored native and Generic objects on Linux.

| NORMAL Rx / Tx | Com I-PDUs Rx / Tx | CanIf frames Rx / Tx |
| --- | --- | --- |
| 0 / 0 | 5 / 4 | 8 / 8 |
| 0 / 2 | 5 / 6 | 8 / 10 |
| 2 / 2 | 7 / 6 | 10 / 10 |
| 2 / 0 | 7 / 4 | 10 / 8 |

[Loopback](../tests/integration/routes/test_routes.c) transfers 8 and 10
bytes on Classical CAN and 69 bytes on CAN FD. It checks the application
handle and counts notifications before and after reinjection. Only
confirmation of the last data frame may notify Com of success. For frame
index `i` the local TP slots are `i+1` for Rx, `i+3` for Tx and `i+5` for
confirmation, modulo eight. The 8-byte transfer receives FC at slot zero.
A separate 1-byte Tx uses confirmation slot zero. Without NORMAL Rx
the single-frame filter retains `0xD5` after receiving `0x55`. With NORMAL
Rx both samples pass.

Ninja tracks ECU header content for interface, public header and route
checks. On Linux the two builds use the same compiler, ABI and base
`CFLAGS`. The Generic build adds a test marker for target-only changes.
Each profile rejects a swapped LSduR confirmation map and checks the
restored map before testing PduR. Rebuild and compare again after the
PduR repair. The checker examines PduR first, so its error could hide
a stale LSduR map. The test also removes two NORMAL routes on the
target alone, leaving the Com total, CanIf total or both unchanged in
each direction. Each mismatch must fail twice. After each repair Linux
compares six native and Generic objects including relocations, without
executing target code.

## Com table contract

The [external ECU](../config/README.md#default-ecu-and-external-configuration)
provides `Com_Cfg.h` and `Com_Cfg.c`. Keep the layout headers private.
Use [the same table helpers](../config/config_table.h) as the two bundled
ECUs. In the `AOSAR_COUNT_ROWS` pass, `AOSAR_CHECK_TABLE(name, count)`
checks the actual number of rows. In the linked pass, `AOSAR_AT(handle)`
selects a row by its configured ID. Write references in list order.

| Arrays in each direction | Count | Index |
| --- | --- | --- |
| `Com_RxIPdus`, `Com_TxIPdus` | Corresponding I-PDU count | Direction-local handle |
| `Com_RxSignalRefs`, `Com_TxSignalRefs` | Corresponding signal count | `SignalCount` entries starting at `FirstRef` |
| `Com_RxSignalConfigs`, `Com_TxSignalConfigs` | Corresponding signal count | Rx ID or (Tx ID − `COM_RX_SIGNAL_COUNT`) |

Publish `Com_RxIPduCount` and `Com_RxSignalCount` as `const uint32`.
References hold global signal IDs. Rx starts at zero and Tx follows Rx.
The combined capacity is 65536 (`SWS_Com_00820`, `ECUC_Com_00165`).
The profile requires at least one Rx I-PDU and one signal per I-PDU.
That minimum is local to this implementation (`ECUC_Com_00518`).
The build and `Com_Init` both reject an empty Rx or Tx I-PDU, even
if another I-PDU owns every signal and both reference indices are valid.
Omit Tx arrays when the Tx counts are zero. The
[interface checks](../tests/communication_interfaces.c) cover array bounds,
element types and the 32-bit layout indices.

Set `Com_TxIPdus[id].UnusedAreasDefault` to the byte pattern for each
NORMAL or TP Tx I-PDU. [ECUC_Com_00017](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=166)
specifies 0–255 at pre-compile time, with no AUTOSAR default. Existing
designated initializers that omit the field get zero from C initialization.
The private table stores a `uint32` so the build and `Com_Init` can reject
256 before it becomes a byte. Validate source values before converting
them to C types. Update positional initializers for the new member before
`ModeFalse` and rebuild Com and the ECU tables together. The
[transmit contract](tx-contract.md) covers initialization and group restart.

## ECU validation in the build

Native and cross builds run a host checker linked with the ECU objects.
For any directory outside the two bundled profiles, configuration requires
`AOSAR_TRUSTED_CONFIG_DIR` to match the resolved path of `AOSAR_CONFIG_DIR`.
Review the sources and their dependencies before
[approval](../config/README.md#default-ecu-and-external-configuration).
Keep the approved path independent of the input selection in CI.

CMake caches the approval for that directory. Changing the selected ECU
requires a matching approval. Use `-UAOSAR_TRUSTED_CONFIG_DIR` to clear it
when reconfiguring. Approval does not verify file contents or isolate the
checker. Recheck changes in place and use an isolated build environment.
The nested native build inherits the approved path. All table checks still
apply, including when `BUILD_TESTING=OFF`.

On MSVC, the build [renames the old checker](../config/retire_checker.cmake)
before linking the next one. Windows can still have the previous image
mapped after a check. If a reader blocks the rename, the build waits
one second and retries the rename once. A second failure stops the build.
The link and validation must both succeed on the first attempt.

Build `aosar_check_config` natively or `aosar_host_config` in a cross
build. Even an IF-only cross build now needs Ninja and a native C
compiler to validate the same ECU directory, build type and DET switches.
Keep table values in ECU sources. Target-only flags and compiler macros
do not reach the host checker. Both builds check the controller partition
and every CanSM network. A single-controller cross build can still choose
its own HTH number. If any network polls for Tx confirmation during bus-off
recovery (`ECUC_CanSM_00339`), CanIf must enable that service
(`ECUC_CanIf_00733`). The target compiler also checks the
[communication types](foundation-types.md) and row counts.

After validating the ECU, the native checker supplies the settings for
a private [`Aosar_CheckedCom.h`](../config/check_com.cmake). The target
compiler compares the controller counts, default controller, HRH count,
HTH count or single HTH, polling support, network count and optional
default network handle. Keep the same table contents in both builds.
These scalar checks cannot compare target-only changes inside C arrays.
The compiler also compares the evaluated Rx and Tx time bases, reception deadline
monitoring, metadata support and slot counts (including deferred and
shadow storage), timeout reporting switches and optional event count.
With generated Dem tables it also checks the event and class counts and
both debounce switches. Equivalent integer expressions are accepted.
Omitting a time base keeps tick-only checks for that direction. Omitting
the event count permits numeric IDs, whereas zero permits no bindings.
The two compilers must agree on macro presence as well as values.
A C enumerator cannot enable a table selected by `#ifdef`.

For the optional Dem adapter, the [native checker](../config/ComSettings.h.in)
also records the values of active `DemConf_DemEventParameter_*` macros
declared directly in `include/Dem_Cfg.h`. Use the configurator's format
with one object-like definition per line. CMake collects the names.
The two C compilers evaluate the expressions, including typed IDs from
`Dem.h` when supplied. The target must keep the same IDs even if the
event count and sort order would still be valid. This check does not
discover aliases declared only in other headers.

Keep these settings and their tables together when regenerating the ECU.
A target-only difference in a checked value stops compilation. Restore
the matching settings and rebuild in the same directory. The checker
reads the native tables. It cannot compare arbitrary target-only C
initializers or run the target binary.

Ninja tracks the content of each selected table source. The configuration,
primary communication libraries and host CAN driver independently track
files under `include/` and `*.h` under `src/`. This extends
[ADR-45](cantp-addressing.md#acceptance-contract) to ECUs without CanTp.
Even after a backward clock step in WSL, building one library cannot
consume another target's pending header change. Only changed digests
update the corresponding stamps in the build tree.

Reconfigure when adding or removing modules. Use a clean build for
backdated dependencies outside this layout, other consumers or non-Ninja
builds. Correct future timestamps before building.

## Module boundaries and validation

- Dispatch with the [callee's handle][canif]. Each CanIf filter selects
  an explicit LSduR input, independent of its table index. LSduR and
  PduR resolve routes through destination symbols without reading downstream
  private tables. Callers use [configuration symbols][symbols] such as
  `ComConf_ComSignal_StatusByte`.
- Native and cross builds [check selected tables](../config/check_config.c)
  for duplicate keys, invalid routes and signal layouts. Verify resources
  at startup and local configuration at module initialization. Check state,
  handles and actual lengths at runtime.
- CMake applies `AOSAR_<MODULE>_DEV_ERROR_DETECT` to modules and callers
  explicitly. Detection defaults to off. [Runtime errors][errors] still apply.

## CanSM networks

### CanIf controller ownership

Omit `CANIF_CONTROLLER_COUNT` or set it to one to keep the existing
`CANIF_CONTROLLER_ID` and, for Tx, `CANIF_HTH`. For multiple controllers
use a single CanIf and a single driver. Keep PDU and confirmation handles
global. In `CanIf_Cfg.c` supply two `uint8` tables using `AOSAR_TABLE`
with the same row-count assertions as the other ECU tables.

| Table | Size | Example |
| --- | --- | --- |
| `CanIf_ControllerIds` | `CANIF_CONTROLLER_COUNT` | `{0, 9}` |
| `CanIf_HohControllers` | `CANIF_HRH_COUNT + CANIF_HTH_COUNT` | `{0, 9, 9, 0}` |

- The simulated driver accepts sparse IDs such as 0 and 9 as a **host
  extension**. It shares IDs with CanIf. List distinct IDs (0–255) in
  state slot order, including `CANIF_CONTROLLER_ID`. Each controller owns
  at least one object. For a standard ECU, number controllers from zero
  without gaps within each driver ([ECUC_Can_00316][driver-id]). Resolve
  [CanIf controller references][if-id] separately when generating the tables.
- Number HRHs from zero and HTHs immediately after them, at most 255
  objects in this profile. Supply at least one HRH. Set `CANIF_HTH_COUNT`
  independently, zero exactly when there are no Tx PDUs. A controller
  can own just Rx or just Tx objects. In this example HRH 1 and HTH 2
  both belong to controller 9. Set each Tx row's `Hth` explicitly.
- A received controller and HRH must match. Keep NM Rx and Tx together,
  and keep each TP data frame and its reverse FC on the same controller.
  For [CanSM](cansm.md), concatenate the controllers in network order in
  `CanSM_ControllerIds`. Each network consumes `ControllerCount` entries.
  Cover the CanIf IDs exactly once. Network handles may be sparse. If
  supplied, `CANSM_NETWORK_HANDLE` names the first row for the example app.
- Bind `CANSM_CONTROLLER_TX_DRAIN` to `Aosar_HostCanDrainController`
  through `CANSM_TX_DRAIN_HEADER` to finish pending frames before Silent.
  The optional legacy `CANSM_TX_DRAIN` hook accepts only a single controller.
  Choose at most one hook. Hold writes through the BswM notification,
  even when the mailbox is empty. Release with `FALSE` after all Tx gates
  close or on cancellation.

[driver-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=111
[if-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=213

### Reference networks

Both profiles bind network 0 to controller 0. The [state machine](cansm.md)
runs every 10 ms and retries every 20 ms. It reports the first excess
attempt after two retries per controller and step, then keeps retrying.

Set `CANSM_SINGLE_NETWORK` or `CANSM_SINGLE_CONTROLLER` to `STD_ON` only
when the corresponding count is one. The compiler verifies each declaration.
Omit a switch or set it to `STD_OFF` to retain that duplicate check.

Both use 20 ms for L1 and 50 ms from the second consecutive fault.
[`host`](../config/host/src/CanSM_Cfg.c) checks transmission for 30 ms.
[`host-three`](../config/host-three/src/CanSM_Cfg.c) polls for confirmation
and uses the same timer when polling is disabled. Neither binds a Dem event.

Both profiles default to no transceiver. Set `CANSM_TRCV_SUPPORT` to `STD_ON`
for the ECU and application to enable PN. Supply the [host bindings](../adapters/host/include/Aosar_HostCanPn.h)
as in the [C99 example](../tests/support/host_pn.c).

Both hosts enable `CANSM_SET_BAUDRATE_API`, `CANIF_SET_BAUDRATE_API` and
`CAN_SET_BAUDRATE_API`. Each layer requires the one below. Select the same
[driver profile](../adapters/host/include/Can_Cfg.h) ID on every controller
of a network. The host starts at 500 kbit/s nominal and 2 Mbit/s FD data.
Switching to 4 Mbit/s data works online. Selecting 250 kbit/s nominal with
2 Mbit/s data requires a stop. The simulator records the profile on each
accepted frame without modeling wire timing.

[ECUC §10.2][sm-ecuc] defines the following parameters.

- Set `CanSMMainFunctionTimePeriod`, `CanSMModeRequestRepetitionMax` and
  `CanSMModeRequestRepetitionTime` globally. The host rounds up to whole
  periods, preserves zero delay and rejects overflow. Require a positive
  period. Configure development checks per ECU.
  Both hosts enable `CANSM_TX_OFFLINE_ACTIVE_SUPPORT`, which requires
  `CANIF_TX_OFFLINE_ACTIVE_SUPPORT`. Disable the former to omit `CanSM_SetEcuPassive`.
  `CanSMPncSupport` requires `ComMPncSupport`.
- Each `CanSMManagerNetwork` uses `CanSMComMNetworkHandleRef` to reference one
  channel, at least one `CanSMControllerId`, at most one `CanSMTransceiverId`
  and an optional `CANSM_E_BUS_OFF` event. Reject duplicate handles, unknown
  references and controllers shared across host networks.
- Set `CanSMBorCounterL1ToL2`, `CanSMBorTimeL1` and `CanSMBorTimeL2` per network.
  `CanSMBorTxConfirmationPolling` selects CanIf polling or `CanSMBorTimeTxEnsured`.
  Both builds require CanIf polling support and a Tx PDU on every
  polling member. An unused HTH cannot provide a confirmation. Select
  the timer for receive-only members or when traffic is not guaranteed.
  With `CanSMEnableBusOffDelay` enabled, bind
  the delay function and its header.

The two NM channels in [`host-three`](network-management.md) share a controller
for protocol and mailbox contention tests. The [network tests](../tests/integration/networks/test_networks.c)
use two independent networks and then one network with both controllers.

## Com groups and reception deadlines

[Com_RxIPduConfigType](../bsw/communication/Com/config/Com_RxConfig.h)
pairs `Layout` with `SignalProcessing`
([ComIPduSignalProcessing][processing]). Select `COM_IMMEDIATE` or
`COM_DEFERRED` per I-PDU. On `host-three`, `AOSAR_HOST_RX_ACK` enables the
optional `Com_RxAckCallbacks` table. Each binding selects a function and a
user handle independently of timeout notifications.

Rx success, invalid and timeout notifications each have a separate table.
Like Tx success and timeout tables, each accepts 0–65536 entries. Omit an
unused count or set it to zero. A bound `CallbackIndex` must be smaller
than its own table size. `Handle` can be any 16-bit user ID, including zero.
Clear both fields when `Notify` is false or the invalid action does not
select a notification. When migrating an ECU, remove any such stale fields.
The build checks the bindings. `Com_Init` also checks every application
function pointer in the configured tables.

Set `HasInvalidValue` and `InvalidValue` on Tx signals. With
`COM_RX_INVALID` enabled, `Com_RxInvalid` pairs each Rx invalid value with
`COM_INVALID_REPLACE` or `COM_INVALID_NOTIFY`. The latter requires a bound
`Com_RxInvCallbacks` entry. Both directions validate the field width.

[Reception filtering](rx-contract.md#signal-filtering) defaults to off.
On `host-three`, set `COM_RX_FILTER` to `STD_ON` to enable it. `Com_RxFilters`
selects one algorithm per signal. Omitted entries pass all samples.
For Rx and Tx filters, leave unused parameters at zero. A zero mask and
the range `[0, 0]` are valid.
Use a period of at least two and an offset smaller than the period.
Validate [`Mask`, `X`, `Min` and `Max`][filter-limits] against
−2147483648 through 4294967295 before taking the low `ComBitSize` bits.
For a 64-bit field, `-1` sets all bits while `0xFFFFFFFF` sets only the
low 32. Compare range limits using the signedness of the field.

Initial, invalid and timeout values must fit the field without truncation.
`COM_BOOLEAN` uses one bit. Extend integers to `Com_SignalValueType`
with zero or sign extension. For `COM_FLOAT32` and `COM_FLOAT64`, resolve
`BitSize` from the type and store the exact IEEE 754 bits in the low 32
or 64 bits. For example, binary32 −1.0 is `0xBF800000`. The host requires
floats and integers of equal size to share byte order.
`COM_OPAQUE` accepts byte-aligned floats and preserves their object bytes.
Signal services read or write one object of the configured application type.

**Migrating signal tables.** Clear `UpdateBitPosition` when
`HasUpdateBit` is false in either direction. With the flag set, bit zero
is a valid position. Clear the scalar Tx `InvalidValue` when
`HasInvalidValue` is false. Each Rx `SubstituteValue` must fit its own
field even when the group selects another action. For a signed seven-bit
field, store −1 as `UINT64_MAX`. The wire pattern `0x7F` alone would mean
+127 in the table. Leave scalar slots zero for byte arrays.

For `COM_UINT8_N`, `Array.Length` maps to `ComSignalLength` in bytes.
Use `COM_ARRAY_VALUE` with a `uint8` array of exactly that length.
Omitted initial and substitute values default to zero. Invalidation
requires explicit bytes. Size `COM_RX_ARRAY_BYTES` for one copy per
immediate array and two per deferred array. The budget may use enum
constants. Only a zero budget permits `COM_RX_ARRAY_STORAGE` to be set to
`STD_OFF` to omit offset setup and deferred array publication.

For `COM_UINT8_DYN`, reserve the maximum `Array.Length` for each copy.
Place one byte-aligned `COM_OPAQUE` tail after all fields and update bits.
On host CAN Tx routes, reserve at least one prefix byte so an empty tail
still produces a nonempty payload.
Initial, invalid and substitute values may be shorter. Omitted initial
and substitute values have length zero.

`Com_RxSignalGroups` and `Com_TxSignalGroups` each select a nonempty
range in one I-PDU's reference list. Ranges cannot overlap. The first
reference holds the group update bit, callbacks, timing and transfer policy.
Members may use different invalid values. Each Rx member with an invalid
value must use the first member's action. For `COM_INVALID_NOTIFY`, leave
`CallbackIndex` and `Handle` zero on later members. Only the first reference
selects the function and handle, even if another member detects invalid data.
The host reserves group index zero internally for standalone signals.
Either direction can use all 65535 groups with shadow access, array
access or both. The combined limit is still 65535. Size
`COM_RX_MAX_GROUP_SIGNALS` between the largest Rx group and the total Rx
signal count. Without Rx groups it defaults to one.

Within each direction, shadow groups come first (`COM_RX_SHADOW_COUNT`,
`COM_TX_SHADOW_COUNT`). The preprocessor and C must agree on the presence
of shadow and array groups in each direction. Receive-only ECUs can omit
`COM_TX_SHADOW_COUNT`. A nonzero Tx group count requires Tx signals.
Set `COM_ENABLE_SIGNAL_GROUP_ARRAY_API` to `STD_ON`
for [array access][group-array]. `ArrayStart` and `ArrayLength` select the
exact byte-aligned span of fixed members, independent of reference order.
Both are zero for shadows. An array group owns the whole span, including gaps.
Keep other signals and update bits outside. Exclude range filters.
Count the span once in `COM_RX_ARRAY_BYTES`, twice for deferred reception.

[group-array]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=56

[filter-limits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=153
[processing]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=160

[Com groups](com-groups.md) use `Com_IpduGroups` and `Com_IpduGroupMembers`.
The build and `Com_Init` [validate membership][members]. Com tracks active
groups per I-PDU. `Com_RxPolicies` binds each receive signal to its
timing, update bit and action. `host-three` uses 10 ms ticks.
`AOSAR_HOST_RX_NOTIFICATIONS` enables the `Com_RxTimeoutCallbacks` table.
`COM_RX_TIMEOUT_DEM` requires a [Dem binding](#com-timeout-events).
Both switches default to off.

[members]: ../bsw/communication/Com/config/Com_GroupConfig.h

**Deadline units.** In `Com_Cfg.h`, define `COM_MAIN_RX_TIME_BASE_US`
and `COM_MAIN_TX_TIME_BASE_US` independently for the corresponding main
function. Use a positive integer number of microseconds up to `UINT32_MAX`.
`host-three` declares 10000 for Rx. Omit either definition to keep a
tick-only table for that direction. Only an enabled validator needs
the internal default. An explicit zero is invalid even with Rx
monitoring off or no Tx I-PDUs.
The definitions describe the configured schedule and do not drive it.

The build and `Com_Init` check both intervals for each monitored signal
or group before selecting a minimum. With a declared time base, each
tick count times the period must fit 3600 seconds inclusive. Both factors
are 32-bit values and the product uses 64 bits. Without a time base, only
tick-level checks apply. The independent configurator must check source
seconds, references and representability before narrowing. The current
exchange profile requires whole ticks.

- Each group has one direction. An I-PDU may [reference several groups][groups].
  Reject duplicate or unknown references and mixed directions. Require an Rx
  group for monitored I-PDUs in the host configuration.
- Configure `ComTimeout` and `ComFirstTimeout` per signal.
  Omit entries with zero or missing `ComTimeout` from both calculations.
  Without update bits, derive one pair per I-PDU by taking the
  [minimum positive value][disabled] of each parameter separately. Use zero
  when no positive value exists. Each monitored entry with an update bit
  has its own timer.
- Convert seconds to ticks of the assigned [`ComMainRxTimeBase`][rxbase].
  Reject a fractional tick, overflow or an ambiguous scheduler binding.
  A zero first interval waits for reception. Enabling an already active
  monitor preserves the remaining time.
- Bind [`ComRxDataTimeoutAction`][timeout] independently of the optional
  `COM_RX_TOUT` notification. Default to `NONE`. For `SUBSTITUTE` check
  `ComTimeoutSubstitutionValue` against the signal type and width. Validate
  callback indices and functions. Keep user handles separate from signal IDs.

[groups]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=161
[rxbase]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=149

## Transmit update bits

Set `HasUpdateBit` and `UpdateBitPosition` per signal. Reserve bits in the
same mask as payload fields. Reject overlaps and out-of-range positions.
For I-PDUs carrying update bits, select a [clearing event][policy] in
`ClearUpdateBit`. Otherwise use `COM_NO_UPDATE_BITS`.

`ModeTrue` defaults to `DIRECT`. Supply `ModeFalse` whenever the configured
`Filter` conditions can all be false. `PERIODIC` and `MIXED` require positive
`PeriodTicks`. `OffsetTicks` defaults to zero for the next tick. Both timers
are zero in other modes. The `host-three` mode tests enable
`AOSAR_HOST_TX_MODES`.

[policy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=166

## Transmit timing

The [timing contract](com-tx-timing.md) uses these pre-compile parameters.
MDT and repetitions default to zero. Set `COM_RETRY_FAILED_TRANSMIT_REQUESTS`
to `STD_ON` to retry synchronous rejections. On `host-three`,
`AOSAR_HOST_TX_MDT`, `AOSAR_HOST_TX_N_TIMES` and `AOSAR_HOST_TX_RETRY`
select separate acceptance tables.

| Scope | AUTOSAR parameter | Host mapping |
| --- | --- | --- |
| ComGeneral | [`ComEnableMDTForCyclicTransmission`][cmdt] | Default on |
| ComGeneral | [`ComRetryFailedTransmitRequests`][cretry] | Default off |
| ComTxIPdu | [`ComMinimumDelayTime`][mdt] | `MinimumDelayTicks` |
| ComTxMode | [`ComTxModeNumberOfRepetitions`][count] | `NumberOfRepetitions` |
| ComTxMode | [`ComTxModeRepetitionPeriod`][gap] | `RepetitionPeriodTicks` |

Use `uint32` ticks and a `uint8` repetition count (0–255).
Check `ModeTrue` and `ModeFalse`. Only `DIRECT` and `MIXED` allow positive
counts. If either repeats, [reject all update bits][exclude] on the I-PDU.
The N-Times variant omits transmit update bits on all three FD routes.

Convert seconds using `ComMainTxTimeBase` before writing the tables.
Reject overflow and positive times that round to zero. Set the repetition
period to zero when disabled and at least one tick otherwise.
The build checks both deadlines when a signal, group or switch into DIRECT
can start repetitions. A mode with only single sends and no such switch
needs no repetition window. Assume immediate confirmation and allow one
tick before the first send and up to a full MDT for subsequent events.
Expiry on the final send tick also triggers a warning.

[cmdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=144
[cretry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=145
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=165
[count]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=185
[gap]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=186
[exclude]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202

## Explicit send

[Explicit sends](com-explicit-send.md) use the local Tx
[`ComIPduHandleId`][tx-handle] and existing timing settings. Fixed-ID
routes need no new parameters. [`ComMetaDataSupport`][cretry] defaults to off.
`host-three` enables `COM_META_DATA_SUPPORT` with the matching PduR, LSduR and
CanIf switches. Each selected route carries one four-byte `CAN_ID_32` in
[platform byte order][pdu-info]. Command uses the full ID (default `0x421`).
FdStream keeps the FD flag and upper bits with mask `0xFFFFFF00` (default
`0x423`). The host HTH accepts standard and extended IDs. The mask can
fix IDE and FD independently. Validate the resolved default and each
transmission against the selected ID width and payload limit.

[pdu-info]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=16

For metadata routes, match item order and length across Com, PduR, LSduR
and CanIf. Supply [one default per item][defaults]. Reserve separate
storage only on those routes. Metadata never contributes to `SduLength`.

With [`CAN_ID_32`][id-mask], masked bits come from the configured CAN ID
and the other bits from metadata. Omit both ID and mask to take the whole
ID from metadata. Without `CAN_ID_32` ignore the mask.

[tx-handle]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=159
[defaults]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=207
[id-mask]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=32

## Metadata

Omitting `COM_META_DATA_SUPPORT` selects `STD_OFF` in `Com.h`
(`ECUC_Com_10004`). When off, omit both `COM_RX_METADATA_COUNT` and
`COM_TX_METADATA_COUNT` or set them to zero. Remove stale nonzero
counts before rebuilding. Both preprocessing and C must see zero.
When on, define both counts. Zero in both directions still exposes
the enabled APIs. A fixed route ignores the non-null temporary item
on an explicit trigger. Keep the four module switches consistent.

For NORMAL I-PDUs the [host profile](com-metadata.md) admits one
four-byte `CAN_ID_32` at offset zero. For buffered TP use the
[CanTp address tuple](#cantp). Com requires a typed [default][md-item]
for every slot. For NORMAL routes the checker follows [PduR][pr-meta]
and [LSduR][ls-meta] and requires the same item at CanIf. The routers
cannot reorder or resize it.

For CAN TP, `Com_Init` and the build check the same ordered items and
defaults. Extended uses a 16-bit target. Normal Fixed and Mixed 29 use a
16-bit source followed by a 16-bit target. Each Tx address must fit one
octet in the frame. Encode items in platform byte order. Mixed 11 and
Mixed 29 use a separate 8-bit extension. Only check bytes belonging to
the configured items. An Rx default is a local value before reception
and retains all 16 bits of each address.
See [META-29](com-metadata.md#acceptance-contract).

`host-three` receives actual IDs on ExtGroup and ExtWindow. The Rx tests
also cover deferred and grouped data. The MDT test tables apply
FdStream's mask to FdData and FdPage for shadow and array group sends.

- For custom ECUs with metadata enabled, replace `Com_TxMetaDataConfigType`
  with `Com_MetaDataConfigType`. Point `DefaultValue` at a static
  `Com_MetaDataValueType`. Frame-only ECUs can keep `Com_CanId32Type`.
  Define both counts, including zero for an unused side.
- Check switches even on Rx-only cross builds. Count dense, unique slots
  separately with `COM_TX_METADATA_COUNT` and `COM_RX_METADATA_COUNT`.
  Omit unused storage. Array APIs with
  metadata also require `ComEnableSignalGroupArrayApi`.
- Count only metadata-bearing shadows in `COM_TX_METADATA_SHADOW_COUNT` and
  `COM_RX_METADATA_SHADOW_COUNT` (default zero). For each nonzero count
  supply `Com_TxShadowSlots` or `Com_RxShadowSlots` by local shadow handle.
  Use zero for fixed IDs and consecutive slots from one in I-PDU order,
  then group order. Serialized groups have no shadow.
- Set `COM_RX_METADATA_DEFERRED_COUNT` (default zero) to the number of
  deferred I-PDUs with metadata. If nonzero, assign their `DeferredSlot`
  from one in I-PDU handle order. Leave other entries at zero.
- [Dynamic Rx][rx-id] requires software filtering by mask or range.
  Preserve the actual 11-bit or 29-bit ID and both [format bits][id-type].
  Keep metadata separate from FD padding and signal byte order.

[md-item]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=163
[rx-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=33
[id-type]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=54
[pr-meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=30
[ls-meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=20

## I-PDU callouts

Bind [synchronous callbacks](com-callouts.md) by [local Com
handle][tx-handle] in the read-only tables. Each pre-compile name is
optional, at most one per I-PDU. Omission skips that hook.

- [ComIPduCallout (00387)][hook] selects the `Com_RxIpduCallout` or
  `Com_TxIpduCallout` signature by direction.
- [ComIPduTriggerTransmitCallout (00765)][pull-hook] uses the Tx
  signature for pulls only and can coexist with the ordinary Tx hook.

An external ECU can select either or both declaration headers in
`Com_Cfg.h`. Omit both macros to keep an existing binding unchanged.

```c
#define COM_USER_CBK_HEADER_FILE "app/receiver_hooks.h"
#define COM_USER_HEADER_INCLUDE "app/receiver_notify.h"
```

- [ComUserCbkHeaderFile (10001)][hook-header] selects the Rx, Tx and pull
  declarations. Use a quoted file name of 1–32 ASCII bytes, excluding
  the quotes and terminator. For multiple files, select a collection
  header and include each file there. The configurator must check each
  original name before collecting the declarations.
- [ComUserHeaderInclude (10032)][user-header] selects the user's signal
  and group declarations. It has no 32-character cap. Collect the optional
  headers of several users in one ECU header if needed.

Keep guarded, self-contained headers under the ECU's `include/` directory.
The example uses an `app/` subdirectory so a quoted include cannot pick
up a same-named template beside the application source. Count the prefix
in the callout file name limit.
Private Com code and the table checker include them through `Com_Config.h`.
Public `Com.h` exposes only the types and table declarations. Include the
selected headers in the [application bindings](../tests/consumer/bindings.c)
and in the implementations so the compiler sees the same prototypes.
Link each configured function. The [stop callback](#tx-stop-callbacks)
is a direct ECU table reference and must also resolve in the checker.
The checker does not execute application callbacks.

Set `COM_RX_CALLOUT_COUNT` and `COM_TX_CALLOUT_COUNT`
to the number of application hooks per direction (default zero). When
enabled, `CalloutSlot` selects a one-based entry in `Com_RxIpduCallouts`
or `Com_TxIpduCallouts`. For pulls, `TriggerTransmitCalloutSlot` selects
an independent entry in the same Tx table. Zero skips that hook only.
The native checker validates slots. The application links typed tables
and `Com_Init` rejects null entries.

Rebuild custom tables with designated initializers. Remove the reserved
Tx `Callout` and `TriggerTransmitCallout` fields. Omit unused slots.
The Tx hook type and table are available only with a nonzero count.
Large Data Path excludes hooks.

[hook]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=158
[pull-hook]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=160
[hook-header]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=146
[user-header]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=196

## Routed pulls

For each [pull route](com-trigger-transmit.md), derive one delivery
choice per path from [CanIfTxPduTriggerTransmit][pull-pdu] (default false).
Propagate it to Com and both routers. The optional Com hook slot selects
processing independently. A shared HTH still accepts direct writes.

[Host-three](../config/host-three/src/TxProvision.h) pulls FdStream and
FdPage by default. Set the four module `*_TRIGGER_TRANSMIT_SUPPORT`
switches and `CAN_TRIGGER_TRANSMIT_ENABLE` together. The host binds one
Tx partition per module. Set matching `*_TX_PARTITION` values.
Set `CAN_OBJECT_PAYLOAD_LENGTH` to the HTH capacity in bytes. When
enabled, both routers need `*_TxPullSources` and `*_TxPullDestinations`.
Direct-only tables leave `TriggerTransmit` false and omit pull maps.

- Require [PduRTriggertransmit][pull-pdur] for both adjacent bindings,
  [CanIfTriggerTransmitSupport][pull-if] and the HTH's
  [CanTriggerTransmitEnable][pull-can]. Keep NM direct.
- Validate [PduR][pull-path] and [LSduR][pull-part] partition equality,
  matching metadata types and frame size limits. If configured,
  [CanObjectPayloadLength][pull-can] must fit [every PDU on the HTH][pull-size],
  including direct and NM traffic.
- Trace each reverse mapping to its original Com handle. Share
  [PduRDestPduHandleId][pull-dest] with confirmation. The gateway setting
  [PduRDestPduDataProvision][pull-gw] does not apply to local Com sends.

[pull-pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=115
[pull-dest]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=128
[pull-if]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=184
[pull-pdu]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=193
[pull-can]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=127
[pull-size]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=128
[pull-gw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=127
[pull-part]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=30
[pull-path]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=64

## Retained IF buffers

The CAN hosts borrow each payload through return.
[CanIf constraint 00017][keep-can] reserves `KeepLocalPduBuffer` for CAN XL.
Both the native and target checks reject a nonzero retained count in
either direction or an enabled PduR release binding on these routes.
[Com constraint 00960][tp-copy] also excludes TP in both directions.

The [standalone Com test](../tests/unit/Com/retained/test_copy.c) uses a
serial IF peer with its own PduR bindings. Only this profile exercises
[buffered asynchronous copying][copy-com]. It has no CAN XL driver.

- `COM_RX_RETAINED_COUNT` and `COM_TX_RETAINED_COUNT` default to zero.
  When enabled, number `Retention.Slot` from one in Com handle order,
  without gaps or duplicates. Each direction must use exactly its count.
  The retained count plus the TP count must fit that direction's I-PDU
  count. The compiler checks this before `Com_Init` checks the slots.
  The mixed fixture fills all four Rx and three Tx positions with one
  TP route per direction and three Rx and two Tx retained IF routes.
  Set both slot and alignment to zero on a borrowed route. Retained
  I-PDUs require direct NORMAL delivery, no metadata and no routed pull.
  An independent `Com_TriggerTransmit` copies into caller storage and
  reserves the next result. A scheduled submission or outstanding result
  blocks a competing pull without changing its output. Return exactly
  one result per accepted transfer, including after a stop. For cyclic
  or repeated traffic the peer must confirm before the next due slot.
  The serial peer cannot sustain overlapping transmissions on one handle.
- Supply the resolved `Retention.Alignment` in bytes. This profile
  supports 1, 2, 4 and 8 (ECUC default 2). The core's
  `COM_DMA_THRESHOLD` must be 1–65535 bytes whenever either count is
  positive (`ECUC_EcuC_00087`, `ECUC_EcuC_00088`, `ECUC_EcuC_00094`).
  Keep the retention and alignment settings consistent along the route.
- The descriptor expires on return. The Tx image stays stable through
  confirmation or final stop. After stop, the peer must cease access.
  A rejected request never owns the image.
- For Rx, set `PDUR_COM_RELEASE_RX_BUFFER` to `STD_ON`. Supply
  `PduR_ComReleaseRxBuffer` and `Aosar_ComStartRxCopy`. Keep one readable
  source per Com destination until release. Com processes lengths up to
  the threshold synchronously. Above it the adapter receives only the
  configured prefix length. Com sets `finishInline` for DEFERRED reception
  or any configured Rx ACK on the I-PDU. Return the final result in that
  call with no callback. Reject if the copy cannot finish in time.
  Otherwise, when `finishInline` is false, call `Aosar_ComRxCopyComplete`
  exactly once for an accepted copy, inline or later, after all accesses
  end. Never call back on rejection. Shared deadline expiry does not
  release the source. Complete the copy so Com can process independent
  fields and return the source once. See [DIAG-07](host-runtime.md#com-diagnostics).
  The destination reserves 64 bytes plus seven for alignment. The
  provider handles unaligned portions and cache maintenance
  ([BSW General §7.1.21][copy-bsw], draft). Finish copies and drain or
  abort transmissions before teardown. Serialize completions with Com.

[keep-can]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=232
[copy-com]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=65
[copy-bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=53

## Buffered TP

Rebuild Com tables for 32-bit signal and update bit positions and group spans.
Use designated initializers for Rx entries. `SignalProcessing` now comes last.
Set `Layout.Type` to `COM_NORMAL` (default) or `COM_TP` ([ComIPduType][tp-type]).
The layout check packs TP maxima in table order against separate Rx and Tx
budgets. Both CAN hosts retain a zero TP budget. The [test ECU](../tests/unit/Com/tp/Com_Cfg.h)
routes SDUs from a test peer through PduR to [Com](com-tp.md).

Set `PDUR_TP_RX_ROUTE_COUNT` to `COM_RX_TP_COUNT` (default zero).
Index `PduR_TpRxRoutes` by local CanTp callback ID, separately from LSduR.
No two sources may target the same Com I-PDU. Only start needs the address.

The [host checker](../config/tp_routes.h) indexes `Aosar_TpRxBindings`
and `Aosar_TpTxBindings` by the peer's N-SDU handles. Leave spare rows
zero. Match SDU maxima, address widths and callbacks. The peer uses normal
addressing for zero address bytes. Reserve one PCI byte for 8-byte frames,
two for longer frames, and one address byte for Extended and Mixed.
Beyond one frame, require Tx FC for Rx data and Rx FC for Tx data.
Validate the actual frame endpoints separately.

Set `COM_RX_TP_COUNT` to the number of TP entries (default zero). Number
`TpSlot` from one in handle order. NORMAL entries use zero. Size
`COM_RX_TP_BYTES` for the sum of maxima and `COM_RX_TP_MAX_LENGTH` for
the largest SDU.

Where present, set `TpAddressLength` to zero for NORMAL and unaddressed TP.
Otherwise use 1, 2, 4 or 5 bytes per [CanTp layout](#cantp).
Replace old three-byte Mixed 29 tuples with two 16-bit addresses and the
extension. Rebuild all tables. Com checks the total and copies only that
many bytes. A direction with both TP and metadata enables five-byte slots
for the ECU. NORMAL still exchanges four bytes.

The [Tx ECU](../tests/unit/Com/tptx/Com_Cfg.h) uses the same slot and
address rules. Set `COM_TX_TP_COUNT` (default zero), `COM_TX_TP_BYTES`
per live and frozen pool and `COM_TX_TP_MAX_LENGTH` for the largest SDU.
Budget a maximum image per shadow and per nested explicit hook preview.
The precompile switch `COM_CANCELLATION_SUPPORT` defaults to `STD_ON`
(`ECUC_Com_10000`). `STD_OFF` removes Com's call to
`PduR_ComCancelTransmit` and rejects any `CancelOnTimeout` request.
The per-I-PDU flag defaults to false. Set it only on a monitored TP Tx
I-PDU with `CanTpTc` enabled on the mapped N-SDU. The checker follows
the return map, even when the lower ID differs from the Com handle.
The current CanIf path cannot cancel a NORMAL frame. Com does not
request cancellation when an Rx deadline expires. The Tx deadline
rule in `SWS_Com_00708` applies to transmission.

Each Com Tx I-PDU must own a distinct `PduRId`. NORMAL sources come
first, followed by TP sources, regardless of Com table order.
`Com_Init` checks the range, type and uniqueness before loading Tx data.
It reuses the signal assignment flags after checking every signal.
The build also checks the round trip through the lower layers.
Map each TP source to one CanTp N-SDU and map the return
handle separately. Set `RequiresMetaData` for addressed routes. The test
ECU checks the peer's return handle and address requirements before
startup. Drain old results before reusing a stopped route.

Buffered TP requires `ComIPduLargeData` and [KeepLocalPduBuffer][tp-copy]
both disabled.
Neither length nor UINT8_DYN selects the interface. Preserve any configured
NORMAL routes. Exclude pull hooks and TRIGGER_TRANSMIT clearing on TP.
Reject update bits with repetitions in DIRECT or MIXED (CONSTR_00310).

Allocate disjoint static slices by configured SDU maximum only for TP.
Check sums, bit positions, group spans and offsets before narrowing.
Allow at most one byte-aligned dynamic tail after all other fields and
update bits.

## CanTp

Providing `include/CanTp_Cfg.h` enables the runtime. An IF-only ECU may
omit it. A configuration source without the header is rejected.

`CANTP_CHANNEL_CAPACITY` bounds the pool (1–65535, default 1). Both host
profiles reserve two slots without enabling TP routes.

In `src/CanTp_Cfg.c`, include `<CanTp_Channels.h>` and replace any literal
count with `.ChannelCount = AOSAR_CANTP_CHANNEL_COUNT`. Assign each Rx and
Tx N-SDU a `Link.Channel`. Use consecutive indices starting at zero.
The native tool compiles the same tables with a zero placeholder and
counts shared indices once across both directions (SWS_CanTp_00289).
The probe links all selected ECU tables. If another configuration file
defines an array, declare it with its full bound in a shared header.
An empty map, a gap or an index outside the pool fails the build.
The generated header stays in the build tree. Use the macro only for
`ChannelCount`. Keep routing independent of the result.

`CanTp_Init` rechecks the generated count against the routes along with
the period, table bounds and frame references. Keep the selected tables
immutable until shutdown or successful reinitialization. Rejection preserves
the old state with DET off.
With DET on, [lifecycle errors](cantp.md#lifecycle) stop the host.

With TP Rx routes and Tx frames, `AOSAR_CANTP_OVFLW_QUEUE_DEPTH`
(1–65535, default 2) reserves unsent OVFLW replies per channel.
Size it for the largest burst before a handle becomes available.
Channels can no longer borrow idle slots. Check static RAM and ensure
each reply can start within N_Br. Submitted frames use N_Ar separately.

When the ECU supplies `src/CanTp_Cfg.c`, the
[build checks](#ecu-validation-in-the-build) also cover
[`CanTp_Config`](../bsw/communication/CanTp/config/CanTp_Config.h)
and derive the channel header. Without these tables, both LSduR TP frame
counts must be zero in preprocessing and in C. `CanTp_Init` rechecks the
compiled capacities and timing before changing state.

Bind each complete frame and N-SDU array
with `CANTP_TABLE(array)` so its size follows the rows. Omit empty tables.
Set `CANTP_CHANGE_PARAMETER_API` and `CANTP_READ_PARAMETER_API` independently
in `CanTp_Cfg.h` (both default to `STD_ON`). Each must select the same
`STD_ON` or `STD_OFF` in preprocessing and C, even without tables.
In the same header, set `CANTP_RX_NSDU_COUNT` and `CANTP_TX_NSDU_COUNT`
to the size of each local ID space, including holes. Use zero for an
empty direction. The largest legal ID, 65535, requires a count of 65536
(ECUC 00301, 00268). A hole does not create a route. PduR checks Tx
destinations with one bit per possible ID, rounded to 32-bit words.
At 65536 slots the bitmap alone uses 8 KiB of stack. Measure the full
initialization call chain in the target build, including other local
arrays and any interrupts sharing that stack. Use compact IDs when
stack space is limited.
With ECU tables, channel derivation and initialization check each `Id`
against its declared N-SDU count and each `CallbackId` against the PduR
TP route count for that direction. An omitted PduR count means zero
callbacks, even when LSduR carries reverse FC. Check `LSduRId` against the frame
count, including spare rows. Standalone test peers without an N-SDU
count can use the full `PduIdType` range.

For example, [ADR-46](cantp-addressing.md#acceptance-contract) uses five
routes each way. Rx IDs 0–3 and 65535 need 65536 slots. Tx IDs 0–4
need only five. Reversing the two sets also reverses the required
counts. The PduR destination bitmap follows the Tx count alone.

[ADR-47](cantp-addressing.md#acceptance-contract) crosses a bitmap word
boundary with Tx IDs 31 and 32. These require 32 and 33 slots respectively.
The Linux fixture uses the same x86-64 ABI for Generic and native builds
so it can read both table objects after each header correction.

In [ADR-48](cantp-addressing.md#acceptance-contract), decreasing the
Tx count from 65 to 64 leaves ID 64 out of range. Moving the fifth
Tx ID and its PduR destination together to 63 restores a valid binding.
The Rx ID stays unchanged. The same check runs in the other direction.

[ADR-49](cantp-addressing.md#acceptance-contract) also checks uniqueness
after a capacity change. With five slots and IDs 0 through 3 already
assigned, only ID 4 can replace ID 5. The check runs for Rx and Tx
independently and reads the native and Generic tables after recovery.

[ADR-50](cantp-addressing.md#acceptance-contract) checks the same
collision rule for sparse IDs. Reducing the capacity from 1025 to
1024 moves the last valid ID from 1024 to 1023. Reducing it from
64513 to 64512 moves ID 64512 to 64511. These repairs cross the
first and last boundaries between 1024-ID groups. IDs 0 through 3
stay occupied on both sides of each boundary.

[ADR-51](cantp-addressing.md#acceptance-contract) places occupied IDs
in bitmap groups 0, 1 and 62. At capacity 64514, shrinking by one
moves the last valid ID from 64513 to 64512. ID 64511 remains
occupied in group 62. The repaired ID belongs to group 63. Callback
IDs keep their original values throughout the test.

[ADR-52](cantp-addressing.md#acceptance-contract) keeps IDs 64512 and
65533 occupied in group 63. Shrinking either full range by one leaves
65534 as the last valid ID. Both the native and Generic objects must
retain callback IDs 0 through 4 in both directions, including after
restoring ID 65535.

[ADR-53](cantp-addressing.md#acceptance-contract) puts two IDs from
group 63 in descending order. Both directions must reject duplicates
regardless of row order. Shrinking from 65535 or 65536 slots leaves
65533 or 65534 respectively as the last valid ID.

[ADR-54](cantp-addressing.md#acceptance-contract) places 65504 before
65503 across a 32-bit word boundary with Rx/Tx capacities 65507/65536
and 65536/65507. With both capacities at 65536, place 64512 before
64511 across groups 63 and 62. Shrink each side by one and repair
only its fifth ID to 65505 or 65534. Check all five bindings and
callback IDs in both native and Generic objects after each change
that builds successfully.

[ADR-55](cantp-addressing.md#acceptance-contract) places 65472 before
65471 in group 63 and 63488 before 63487 across groups 62 and 61.
Pair 65475 or 63491 slots respectively with 65536 in both Rx/Tx
orders. After shrinking either side, reject all four occupied IDs.
Repair only row five to 65473, 63489 or 65534 as appropriate.
Read back both objects after each repair and restoration.

[ADR-56](cantp-addressing.md#acceptance-contract) orders 65503 before
65504 with 65507 slots and 61440 before 61439 with 61443 slots.
Pair each with 65536 slots in both directions. After shrinking one
side, reject each occupied ID and repair only its fifth binding to
65505, 61441 or 65534. Check all five rows and callbacks in both
objects and the PduR Tx targets after repair and restoration.

[ADR-57](cantp-addressing.md#acceptance-contract) checks the reverse
orders of two earlier pairs. Place 61439 before 61440 with 61443 slots
and 65471 before 65472 with 65475 slots. Pair each with 65536 in both
directions. After shrinking one direction, reject all four occupied IDs
in turn and repair only row five to 61441, 65473 or 65534. Read back
both objects after each repair and restoration as in ADR-56.

[ADR-58](cantp-addressing.md#acceptance-contract) places 60415 before
60416 with 60419 slots and 65439 before 65440 with 65443 slots.
Pair each capacity with 65536 in both directions. Shrink one side,
reject the four occupied IDs in turn and repair only its fifth
binding to 60417, 65441 or 65534. Check both linked objects after
repair and restoration as in ADR-56.

[ADR-59](cantp-addressing.md#acceptance-contract) reverses each pair
to 60416/60415 and 65440/65439. Keep the capacities and repair IDs
above. In each direction the four occupied IDs must still be rejected.
Read back N-SDU IDs, callback handles and PduR targets from the native
and Generic builds after repair and restoration.

[ADR-60](cantp-addressing.md#acceptance-contract) checks descending
IDs 59392/59391 across a 1024-ID group boundary and 65408/65407
across a 32-bit word boundary. Pair capacities 59395 or 65411 with
65536 in both directions. After shrinking one side by one slot,
reject all four occupied IDs. Repair with 59393, 65409 or 65534
according to the original capacity. Verify both builds after repair
and after restoring the original table and capacity.

[ADR-61](cantp-addressing.md#acceptance-contract) puts the same IDs
in ascending order, 59391/59392 and 65407/65408. Keep the capacities
and repair slots above. Shrink Rx and Tx separately, reject each
occupied ID and verify both sets of objects after repair and after
restoration. Only the N-SDU IDs and PduR targets move. Callback
handles remain dense.

[ADR-62](cantp-addressing.md#acceptance-contract) descends across
58368/58367 (1024-ID groups) and 65376/65375 (32-bit words).
Pair initial capacities 58371 or 65379 with 65536 in both Rx/Tx
orders. Shrink one side at a time to 58370, 65378 or 65535.
Reject the old fifth ID and each of the four occupied IDs. Repair
the fifth binding to 58369, 65377 or 65534 respectively. Read back
native and Generic objects after repair and after restoring the
original table and capacity. Finally verify the dense bindings.

[ADR-63](cantp-addressing.md#acceptance-contract) repeats ADR-62
with ascending IDs 58367/58368 and 65375/65376. Keep the same
initial capacities, one-slot reductions and repair IDs. In both
directions, verify rejection of each occupied ID and read back
N-SDU IDs, callback handles and PduR targets from both builds
after repair and restoration.

[ADR-64](cantp-addressing.md#acceptance-contract) crosses a bitmap
group at 57343/57344 and a word at 65343/65344. Pair each initial
capacity (57347 or 65347) with 65536 in both Rx/Tx orders. Shrink
one side by one slot. Reject its old last ID twice and reject each
occupied ID (0, 1023 and both boundary IDs). Repair only the last
ID on that side with 57345, 65345 or 65534 respectively. After
repair and restoration, read back the N-SDU IDs, callback handles
and PduR targets from the native and target objects.

[ADR-65](cantp-addressing.md#acceptance-contract) reverses the
third and fourth bindings to 57344/57343 and 65344/65343. The
first two IDs stay at 0 and 1023. In both Rx/Tx orders, reduce
57347, 65347 or 65536 by one slot on one side at a time. Reject
the old last ID twice and all four duplicates, then repair the
fifth binding with 57345, 65345 or 65534 respectively. Check the
N-SDU IDs, dense callbacks and PduR targets in both objects after
repair and restoration.

[ADR-66](cantp-addressing.md#acceptance-contract) keeps 0 and
1023, then binds 56320/56319 across a 1024-ID group boundary or
65312/65311 across a 32-bit word boundary. Pair the smaller space
with 65536 in both Rx/Tx orders. Shrink just one capacity from
56323, 65315 or 65536 to 56322, 65314 or 65535. Reject the old
last ID twice and each occupied ID, then repair the fifth ID with
56321, 65313 or 65534 respectively. Read back the N-SDU IDs,
callback handles and PduR targets from both native and Generic
objects after repair and again after restoring capacity.

[ADR-67](cantp-addressing.md#acceptance-contract) adds the ascending
orders 56319/56320 and 65311/65312 with the same capacities and
repair IDs as ADR-66. In both Rx/Tx orders, the incremental build
still rejects the old ID twice after a one-sided reduction, builds
the repair, rejects the old ID again and restores the capacity.

For every binding above, the [readback check](../tests/integration/cantp/stack/check_pdur.c)
copies both five-row tables from each linked object. It tries all four
occupied IDs on row five in each direction with
`CanTp_DeriveChannelCount`, then validates the restored copy. This
saves eight rebuilds per asymmetric sparse case. Dense and full-range
sparse cases retain duplicate checks through the build as well.
Readback also checks each PduR Rx `ComId` against its expected route.
Swapping the Classical CAN and FD destinations in the Generic object
alone must fail that check even though both IDs are in range and
unique. Restoring the table must pass.

[ADR-68](cantp-addressing.md#acceptance-contract) keeps IDs 0 and
1023 and crosses the next 1024-ID group at 55295/55296 or the next
32-bit word at 65279/65280. Pair each smaller capacity with 65536
in both Rx/Tx orders. Reduce one side from 55299, 65283 or 65536 to
55298, 65282 or 65535. Repair only the fifth ID to 55297, 65281 or
65534 respectively. Apply the same duplicate, rejection and recovery
checks as ADR-67. A readback failure names the object, four fixed IDs,
expected fifth Rx/Tx IDs and actual and expected exit codes.

[ADR-69](cantp-addressing.md#acceptance-contract) extends ADR-68
to every pair in both PduR tables. Read back all five Rx destinations
and Tx confirmations to the original Com I-PDUs after each successful
binding change. Only Normal Fixed and Mixed 29 require Rx address
metadata. Swap two Rx destinations or two Tx confirmations (ten pairs
each), or flip one of the five Rx metadata flags. Require the native
checker to reject each of the 25 changes. Repeat each change in the
Generic object alone. Native readback must pass. Target readback must
identify an Rx destination (2), Tx confirmation (3) or Rx flag (4)
error. Expect distinct target object digests even when two edits
return the same code. Restore the table and check both objects again.

[ADR-70](cantp-addressing.md#acceptance-contract) also rotates the
five Com IDs by one to four positions in either the Rx table or the
Tx confirmation table. All IDs stay unique and the metadata flags
stay in place. The same checks apply to all 33 edits, including the
eight rotations. Only `cantp_cross_config` runs these checks.
The sparse ID group does not repeat them.

Linux CTest runs `cantp_cross_config` and `cantp_cross_sparse` in
separate directories. The first covers configuration changes, dense
IDs, ADR-51 through ADR-56 and the mapping checks. The second runs
the sparse boundary cases from ADR-57 through ADR-69. Repeat ADR-68
with 55296/55295 and 65280/65279 in descending order, keeping the
same capacities and repair slots. Keep each shrink, repeated rejection
and recovery in one incremental build.
Both groups restore the dense bindings and read back native and
Generic objects. Without a group, `cross.cmake` runs both default
groups in sequence in one directory.

[ADR-73](cantp-addressing.md#acceptance-contract) compiles the
PduR readback checker once per original capacity pair. Each repair
uses a separately compiled checker. After restoring the headers,
reuse the original checker and rebuild PduR. Each readback still links
and runs against both current ECU objects. This saves two checker
compilations per pair across 92 pairs in the two default CTest groups.
The rejection, recovery and route checks run as before.

[ADR-71](cantp-addressing.md#acceptance-contract) provides a separate
Linux check for all five-route permutations. Start from the repository
root with GCC and Ninja on the host path.

```sh
mkdir -p .build/cantp-permutations
CMAKE_BUILD_PARALLEL_LEVEL=2 cmake -E chdir .build/cantp-permutations \
  cmake -Droot="$PWD" -Dcompiler="$(command -v gcc)" -Dgroup=permutations \
  -P "$PWD/tests/integration/cantp/cross.cmake"
```

The valid order is the control. For each table, reject the other
119 orders with the native checker. Keep the second table and all
metadata flags fixed. Repeat the change in the Generic object alone
and check the Rx or Tx error code. Require 238 distinct target
objects and restore both bindings. This group skips the ID sweeps
and runs only on request. CTest and CI keep the 33 ADR-70 checks.

With tables enabled, CanTp accepts at most 65536 PduR TP callbacks and
65536 LSduR TP frames per direction. A local data frame ID of 65535
uses row 65535. To select the same ID for reverse FC, set `FcSlot` to
65536. Zero means no FC. In an integrated ECU, reserve the IF and NM
prefixes first. The CanIf-facing LSduR input and confirmation tables
each have 65536 addressable slots in total. Check the remaining capacity
separately for Rx and Tx. For example, `host-three` reserves two NM
handles plus ten Rx and four Tx IF handles, leaving at most 65524 Rx and
65530 Tx slots for TP. Other modules can impose tighter limits.

Channel derivation, the [native checker](../config/check_cantp.c) and
`CanTp_Init` check three sets of handles independently for Rx and Tx.
Each N-SDU needs its own `Id` and singlecast PduR `CallbackId`. Each frame
row needs its own `LSduRId`, even if unused. To share a frame, reference
the same row from multiple connections. Numbers may repeat across sets
and directions. The CanTp check reuses a 128-byte bitmap for groups of
1024 handles, skipping gaps after the first pass. Each set needs at most
64 passes. Include the complete call chain in the target stack budget.
The native checker also verifies the actual routes across modules.
Omit the peer tables. Number channels densely
from zero. Index frames by indication or confirmation handle. `FcSlot`
is the reverse index plus one, zero for no FC.
Channel derivation, the native checker and `CanTp_Init` validate every
frame slot, including spares. Configure a capacity of 8 bytes for Classical
CAN. CAN FD allows 8, 12, 16, 20, 24, 32, 48 or 64 bytes and requires
`FlexibleDataRate` even at 8 bytes. Data and reverse FC must agree on FDF
but can have different capacities. These limits describe the configured
capacity. Shorter frames remain valid on the wire.

Keep the Rx ceiling separate from TX_DL. For example, an FD receiver
configured for 64 bytes can receive a 12-byte FF. With BS 2 the next
two full CFs need 22 payload bytes for Normal Fixed or 20 for Mixed 29.
For the last block, grant only the remaining payload. Exclude PCI, the
address prefix and DLC padding from the buffer calculation
([ADR-33](cantp-addressing.md#acceptance-contract)).

Match the CanIf output length to the routed CanTp **Tx** frame.
For FD with Rx 12 and Tx 64, the output must be 64 bytes. Reversing
those capacities requires a 12-byte output
([ADR-34](cantp-addressing.md#acceptance-contract)). The same rule applies
when both capacities are below 64. For Rx 16 and Tx 48, configure a
48-byte output ([ADR-35](cantp-addressing.md#acceptance-contract)).

Set `CANTP_FLEXIBLE_DATA_RATE_SUPPORT` in `CanTp_Cfg.h` (ECUC 00305,
default `STD_ON`). With `STD_OFF`, every table must set `FlexibleDataRate`
to false, even if all current slots are Classical CAN. With `STD_ON`,
each table still opts into FD independently. Channel derivation, the
native checker and `CanTp_Init` enforce this limit before accepting a
table. The switch leaves the table layout and shared frame code unchanged.

The native checker and `CanTp_Init` enforce the same SF limit without FC.
Physical Rx allows seven payload bytes, six with an address prefix, even
on CAN FD because a peer can start with an eight-byte FF. Configure a
reverse FC and its timers for larger physical Rx limits. Functional
routes require zero `FcSlot`. Functional Rx and local Tx can use the
configured SF capacity (62 or 61 bytes in a 64-byte FD frame).

Use all 32 bits of `Link.Length` for the N-SDU payload limit. Without
FC, 65537 bytes cannot fit even though the low word is one. With FC,
the native checker compares the full limit with the Com I-PDU length
in each direction. [TP-43](cantp.md#tp-43-extended-first-frame-lengths)
adds 65536 to one limit at a time while leaving frame capacities intact.

Set `LSDUR_TP_RX_ROUTE_COUNT` and `LSDUR_TP_TX_ROUTE_COUNT` to the
respective frame counts. For both PduR and LSduR, preprocessing and C
must agree on zero versus positive counts per direction. Include reverse
FC frames even for one-way data. CanIf indications and confirmations follow IF
and NM handles. `LSduRId` indexes the local TP table from zero.
Map Rx slots to CanTp frames and Tx slots to direct CanIf PDUs.
Map confirmations back to the originating frame. The CanIf Tx row and its
`ConfirmationId` can differ. Check that the latter belongs to the TP suffix
before subtracting the IF and NM counts. Use that slot in
`LSduR_TpTxConfirmations` for both data and reverse FC
([ADR-31](cantp-addressing.md#acceptance-contract)).
For an Rx N-SDU, `DataFrame` indexes `RxFrames` and a nonzero `FcSlot`
selects `TxFrames[FcSlot - 1]`. Reverse the tables for a Tx N-SDU.
The indices may differ even in loopback. Validate each frame against
its own table and both frames against the same bus type
([ADR-32](cantp-addressing.md#acceptance-contract)).
The [frame checks](../config/tp_frames.h) require Rx minimum length one,
exact fixed IDs and matching Tx capacity.

Replace scalar `Source`, `Target` and `Extension` with `NSa`, `NTa` and
`NAe` respectively. Use `{ value, TRUE }` for each
[required container](cantp-addressing.md#address-sources), including zero.
Omit unused fields. With DynId off, a static 29-bit data ID supplies any
omitted address octets. Explicit values and reverse FC must agree with it.
Check PF separately from priority, IDE and FDF. A dynamic Rx mask may
narrow the address only if CanIf still selects every required peer,
including reverse FC. For specific dynamic IDs set `DynId` and `CanId32`,
leave `Generic` off and supply both address octets plus `NAe` for Mixed 29.
Keep metadata on the frame path only.

For a fixed task, define `CANTP_MAIN_FUNCTION_PERIOD_US` in `CanTp_Cfg.h`
as a positive integer in microseconds that fits `uint32`. Use the same
constant for the scheduler and each table's `PeriodUs` (ECUC 00240).
Channel derivation, native validation and `CanTp_Init` reject a mismatch
before activation. Without the macro, the existing nonzero table period
applies. The integrator must match the task to the selected table.

Use microseconds for timers. `NbrUs` includes N_Ar. Round both intervals
up to ticks and add jitter once per interval before comparing strictly
against 90% of the peer timeout. Include residual STmin in N_Cs before
adding N_As. SF still needs N_Cs. Encode `STmin` as
on the wire. For physical reception, check FC and the CF gap at the
shortest possible RX_DL (8 bytes), even on FD. If two CFs are possible,
require STmin below 90% of N_Cr even with BS one. This local check
cannot verify the remote sender's clock or N_As. Each default Tx source
and target must fit one byte before encoding.

Keep [timing arithmetic](cantp.md#tp-44-timing-budgets-and-sequence-errors)
wide enough for tick rounding, twice `JitterUs` and the products in the
90% comparison. Compare the rounded budget with the peer timeout in
microseconds. Rounding the peer timeout up can hide a budget overrun.
For example, at a 1 ms period with no jitter, N_Br and N_Ar of 2 ms
each require a peer N_Bs of at least 4445 microseconds. Both 4444 and
4445 microseconds expire on tick five, but only the latter leaves the
required margin ([ADR-36](cantp-addressing.md#acceptance-contract)).
With `JitterUs` set to 1, add 1 microsecond to each timer. The local
budget becomes 4002 microseconds. It exceeds 90% of 4446 microseconds
but fits below 90% of 4447. The check applies to each Rx route
independently ([ADR-37](cantp-addressing.md#acceptance-contract)).

[ADR-38](cantp-addressing.md#acceptance-contract) checks equality too.
With 7 microseconds of jitter per timer, 4014 microseconds is exactly
90% of 4460. Each route must reject 4460 and accept 4461. A second
case uses 2 microseconds of jitter per timer. The first four routes
use 1999 and 2000 microseconds for N_Br and N_Ar, so four ticks plus
jitter fit a peer N_Bs of 4449 microseconds. The last route splits
4000 into 2001 and 1999. These take three and two ticks respectively.
Its 5004-microsecond budget requires 5561 microseconds from the peer.
Rounding the sum or borrowing either stored timer from the first route
would incorrectly admit 5560.

[ADR-39](cantp-addressing.md#acceptance-contract) moves that five-tick
budget through all five Rx routes in turn. For each route, test both
2001/1999 and 1999/2001 microseconds for N_Br and N_Ar. The other
four routes keep their four-tick budgets. With N_Ar at 1999, borrowing
3999 microseconds from a neighbour would shorten N_Br to two ticks.
With N_Ar at 2001, this error alone would leave the tick count unchanged.
The native checker also tests each interval at 1, 999, 1000, 1001,
1999, 2000, 2001, 2999 and 3000 microseconds with 0, 1, 2 or 7
microseconds of jitter per timer.
For a local budget of B microseconds, reject `floor(10 × B / 9)` and
accept one microsecond more. The explicit tick counts give 1296
checks across Classical CAN and CAN FD.

[ADR-40](cantp-addressing.md#acceptance-contract) applies the same
duration, jitter and boundary cases to Tx. This adds 1296 checks for
2592 across both directions. `NcsUs` excludes `NasUs`. Round each up
separately and charge jitter twice before comparing with `PeerNcrUs`.
The receiver uses its own `NcrUs`. The incremental cross build checks
each of five Tx routes. At 3000/2000 µs without jitter, reject a peer
timeout of 5555 µs and accept 5556 µs. Rotate 2001/1999 and 1999/2001 µs
through the five routes, keeping the others at 2000/2000 µs. With 2 µs
jitter per timer, 5004 µs equals 90% of 5560 µs. Reject equality and
accept 5561 µs.

[ADR-41](cantp-addressing.md#acceptance-contract) checks all STmin
bytes on an 8-byte Classical CAN route and a 64-byte FD route. For
the 137 valid codes (0x00–0x7F and 0xF1–0xF9), reject an N_Cr of
`floor(10 × gap / 9)` µs and accept one microsecond more. A zero gap
still requires positive N_Cr. Reject the other 119 codes even with
150 ms available. The incremental cross build accepts 0xF9 at 1001 µs,
rejects it at 1000 µs and distinguishes 0xF9 from 0xFA at 150 ms.
With STmin set to 0x7F, accept N_Cr values of 477218588, 477218589
and 4294967295 µs. The first two straddle the point where multiplying
N_Cr by nine exceeds 32 bits. The last is the maximum host value.

[ADR-42](cantp-addressing.md#acceptance-contract) keeps the local
`NcrUs` at 150000 µs while checking the Tx route's `PeerNcrUs`.
With N_Cs and N_As at 130000 and 2000 µs, reject 146666 µs and
accept 146667 µs. In the incremental cross build, adding 1 µs to
N_Cs invalidates that accepted pair. In the native check, move 1 µs
between the two timers in either direction. Rounding each timer up
to 100 µs raises their combined budget to 132100 µs. Reject 146777 µs
and accept 146778 µs. With the original split and 6 µs jitter per
timer, reject equality at 146680 µs and accept 146681 µs.

Under [ADR-43](cantp-addressing.md#acceptance-contract) the incremental
cross build checks each of the five Tx routes separately at a 1 ms
period. Lower only its peer timeout by 1 µs or raise only its N_Cs by
1 µs. Each edit must fail during channel derivation. Then set both the
header and table period to 100 µs and repeat the two rounding cases and
the jitter case above across the table. Restore the original period
and rebuild the valid table.

[ADR-44](cantp-addressing.md#acceptance-contract) applies the 100 µs
limits to each of the five Tx routes in turn. For each split and the
jitter case, first build with all five peer timeouts at the smallest
accepted value. Shorten only the selected timeout by 1 µs and require
the channel derivation diagnostic. Each of the 15 rejections starts
from the valid table. Failure labels identify the route, N_As and
jitter. The 1 ms rotation also names the N_Ar or N_As setting.

For [CanTp](cantp.md), the ECU check must validate each Com–PduR–CanTp
SDU separately from each CanTp–LSduR–CanIf frame. Check both directions,
callback IDs, shared channels and reverse FC for physical segmentation.
Do not equate route counts. Reject multi-frame functional routes.
Only Extended, Mixed or metadata-bearing Rx N-PDUs may span channels
([00248][share]). The FC frame handle and addressing information must
identify exactly one N-SDU ([00094][fc]).
For prefixed FCs the native checker compares both incoming and outgoing
bindings. On one handle, compare the Extended data source with the
other source or Mixed N_AE. Generic Mixed can supply any extension.
Choose a separate reply handle if these prefixes overlap. Different
data handles or CAN ID pairs alone cannot resolve the collision.
Check each table before initialization. Pairwise route checks stay in
the native checker.

For [shared inputs](cantp-addressing.md#acceptance-contract) with PCI at
different offsets, the fixed address byte must fall outside every
unprefixed role's PCI range. Reserve `0x00–0x2F` for data and `0x30–0x3F`
for FC, including invalid flow statuses. A wildcard overlaps both ranges.
Apply the FC range to shared outgoing replies as well. For Extended FC,
use the fixed data source even when the data target is generic.

Keep the standard/extended ID choice independent of Classical CAN/FD.
Mixed 11 requires standard IDs. Normal Fixed and Mixed 29 require extended
IDs. Channel derivation and initialization check static FC reversal and
enforce the ID limits in both directions, including spare slots. Excluding
IDE and FDF, the maximum is `0x7FF` for standard IDs and `0x1FFFFFFF` for
extended IDs. Every slot with `CanId32` requires `DynId` and
an extended ID. The native ECU checker also enforces the host PF mapping.

For generic connections, size `TpAddressLength` from the [ECUC items][items]
in the configured [order][order]. Match item types, order and widths at
each hop. In ECUs with TP address support, rebuild metadata bindings with
`Com_MetaDataConfigType.Items` in the order below. Fill trailing positions
with `COM_NO_ITEM`. Use `COM_CAN_ID_32` alone for a NORMAL frame ID.
Longer items precede shorter ones. The host orders equal-width addresses
source first. Use [platform byte order][info] within each item. Specific N-SDUs
use no metadata. PduR and LSduR forward the respective layouts unchanged.

| Format | N-SDU items | Bytes | Before PCI |
| --- | --- | ---: | --- |
| Normal | None | 0 | — |
| Extended | TARGET_ADDRESS_16 | 2 | N_TA |
| Mixed 11 | ADDRESS_EXTENSION_8 | 1 | N_AE |
| Normal Fixed | SOURCE_ADDRESS_16 + TARGET_ADDRESS_16 | 4 | — |
| Mixed 29 | Normal Fixed + ADDRESS_EXTENSION_8 | 5 | N_AE |

CanTp translates the [address][tuple] to frame fields. Only dynamic
Normal Fixed and Mixed 29 use CAN_ID_32 frame metadata. Swap source and
target for FC. Reject unencodable values before narrowing. Budget each
addressed SDU's defaults, pending and frozen copies for the full tuple.
Keep NORMAL CAN_ID_32 at four bytes.

Derive TX_DL from the frame PDU length. Check FD support, padding, BS,
STmin, WAIT limit, cancellation and all six timers against the configured
channel and scheduler. Round minimum delays up. Generic connections require
dynamic ID support. Bind Com timeout
cancellation only to Tx routes with CanTpTc enabled.

Set the [Tx queue](cantp-pending-tx.md) via the pre-compile switch
`CANTP_PENDING_TX_NSDU_SUPPORT` ([CanTpPendingTxNSduSupport][pending],
default `STD_OFF`).
Accept only `STD_ON` or `STD_OFF` with matching preprocessor and C values.
When enabled, reserve one entry per unicast Tx route
(`PDUR_TP_TX_ROUTE_COUNT`). Check capacity at configuration and
initialization. Index by table row, excluding handle holes.
Allocate nothing when disabled or Rx-only.

The [security event binding](cantp-security-events.md) maps
[CanTpEnableSecurityEventReporting][sev] to the pre-compile switch
`CANTP_ENABLE_SECURITY_EVENT_REPORTING` (default `STD_OFF`). Apply the
same switch checks as for the queue. When off, omit the IdsM dependency.
In CanTpGeneral, [CanTpEnableSecurityEventRefs][refs] is optional.
Bind each event to at most one IdsMEvent at compile time. Check enabled
references against IdsM symbols. A missing reference suppresses just that
event. [IdsM assigns consecutive local IDs][local], including valid ID 0.
In `CanTp_Cfg.h`, omit `CANTP_SECURITY_EVENT_REFS` for no bindings.
Otherwise define `CANTP_SECURITY_EVENT_REFS(bind)` with one row per event,
for example `bind(WRONG_SN, Sequence);`. Supply two bare short names.
CanTp resolves them to `CANTP_SEV_WRONG_SN` and the IdsM symbol
`IdsMConf_IdsMEvent_Sequence`. Duplicate decisions, unresolved names,
expressions and IDs outside uint16 fail compilation.

[local]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_IntrusionDetectionSystemManager.pdf#page=117
[sev]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=78
[refs]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=81
[pending]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=79

[share]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[fc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=39
[items]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=195
[order]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=198
[info]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=16
[tuple]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=28
[tp-type]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=161
[tp-copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=207

## Tx transfer properties

Set `TransferProperty` on a standalone signal or on the group's **first
reference** in `Com_TxSignalRefs`. Other members keep `COM_PENDING`.
All five [transfer properties][property] apply to DIRECT and to the event
part of MIXED. See [timing and confirmation](com-tx-timing.md#transfer-properties).

| Property | When to request an event | Successful transmissions |
| --- | --- | --- |
| `COM_PENDING` | Never from this write | 0 |
| `COM_TRIGGERED` | Every write | N+1 |
| `COM_TRIGGERED_ON_CHANGE` | Changed length or value | N+1 |
| `COM_TRIGGERED_WITHOUT_REPETITION` | Every write | 1 |
| `COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION` | Changed length or value | 1 |

N is the repetition count of the selected mode. With Tx groups configured,
rebuild Com and the ECU tables together. The new trailing member
`GroupTransferProperty` defaults to `COM_GROUP_INHERIT` in designated
initializers. Use it on a `COM_TRIGGERED_ON_CHANGE` group only.
By default, compare every member. To select the members that count,
set **each** one, including the first, to `COM_GROUP_TRIGGERED_ON_CHANGE`
or `COM_GROUP_PENDING` ([ECUC_Com_00560][member]). All values are committed.

The build and `Com_Init` reject unknown properties, partial selections and
member policies on standalone signals or other group policies. Change
detection requires each compared member or signal to have a nonzero
configured width or array capacity
([SWS_Com_CONSTR_00762][empty]). An excluded shadow member can have zero
capacity, even in the first slot. A dynamic sample may still be empty.
For arrays, the host stores capacity in bytes and leaves `BitSize` at zero.

[property]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=192
[member]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=179
[empty]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202

## Tx success callbacks

Set `COM_TX_ACK_CALLBACK_COUNT` in `Com_Cfg.h` to the number of application
functions in `Com_TxAckCallbacks`. Omit the count or set it to zero to keep
the existing tables and runtime layout. A positive count requires Tx
I-PDUs and supports up to 65,536 slots indexed by `uint16`. Use the same
header for Com, the ECU tables and the application. The build checks that
the preprocessor and C agree on disabled, partial or full capacity and on
the `host-three` switch `AOSAR_HOST_TX_ACK`. Index 65,535 is valid only at
full capacity. Group placement and function binding checks still apply.

For each participating signal, set `AckNotification` to a static
`Com_TxNotificationType`. Its `CallbackIndex` selects the function. Its
`Handle` supplies the application ID from 0 through 65,535
(`ECUC_Com_10033`). Leave the pointer null to skip the signal. For a group
use only its first entry in `Com_TxSignalRefs`. All five properties qualify,
even with monitoring and stop callbacks disabled.

The build and `Com_Init` reject indices outside the table and bindings on
other group members. Initialization also rejects null application functions.
The host uses one immediate [success binding](com-tx-timing.md#tx-success-notifications)
per signal or group. Large Data Path callbacks remain open.
The configurator must resolve function names and generate declarations.

## Tx stop callbacks

Set `COM_TX_ERROR_NOTIFICATION` to `STD_ON` to enable [last-stop
notifications](com-groups.md#unconfirmed-tx-triggers). The default is on
when both Tx TP and I-PDU groups are present, and off otherwise.
Enabling it requires Tx I-PDUs and groups. Use the same setting when
compiling Com and its private tables.

For `NORMAL` and `TP`, set `ErrorCallback` and the application
`ErrorHandle` on a triggering signal or the first referenced
member of a triggered group. To opt out, leave the function pointer null
and set `ErrorHandle` to zero.
The host rejects bindings on `COM_PENDING` entries. Monitoring and stop
notifications are independent. When enabled, Com stores one byte per Tx
signal for trigger state. Each call to `Com_IpduGroupStop` also reserves
one bit per Tx signal on the stack, rounded up to whole bytes. This bitmap
takes 3 bytes for the 23 signals in host-three and up to 8192 bytes at
the signal ID limit. Budget the whole call chain separately on the MCU.
The native checker must link the configured functions. It never invokes them.

## Transmit deadline configuration

The host uses
[handwritten tables](../config/README.md#handwritten-transmit-configuration)
for [transmit monitoring](tx-contract.md#transmit-deadline-monitoring).
Both the build checker and `Com_Init` derive the regular interval while
checking the signal references.

- Set `Com_TxSignalConfigType.TimeoutTicks` for each monitored signal.
  For a group, set it only on the first member in reference order.
  Other members must leave it zero. A missing or zero
  [`ComTimeout`][timeout] excludes that entry and its first interval
  ([`SWS_Com_00333`][disabled]).
- Use the [shortest positive interval][min] per I-PDU (`SWS_Com_00445`).
  Include every transfer property, even without notifications.
  If no entry participates, ignore `FirstTimeoutTicks` and disable the
  timer. Otherwise the host requires a common positive
  [`ComFirstTimeout`][first] in `Com_TxIPduConfigType.FirstTimeoutTicks`.
  The minimum rule applies only to the regular interval.
- The independent configurator must check both parameters in seconds
  (0–3600), check agreement on the first interval and convert to ticks
  using the assigned [`ComMainTxTimeBase`][base]. Reject overflow and
  fractional ticks before writing the tables. See the
  [time base settings](#com-groups-and-reception-deadlines).

**Migration.** Remove `TimeoutTicks` from each private Tx I-PDU initializer.
Use named fields and supply the individual periods on signal and group
rows. Rebuild the tables and Com together. The public C99 API is unchanged.

Allow one optional [`COM_TX_TOUT` callback][tout] per monitored signal
(`SWS_Com_91018`). Bind its function and [`ComUserCbkHandleId`][user] in
the ECU configuration. Pass the user handle as [`CbkHandleIdType`][cbk]
(`uint16` in `ComStack_Types.h`, `SWS_COMTYPE_91001`). Keep this handle
independent of the signal and routing IDs. Zero is valid.

Leave `TimeoutNotification` null to omit a binding. Otherwise `CallbackIndex`
selects an entry in `Com_TxTimeoutCallbacks`, supplied by the application at
link time. `COM_TX_TIMEOUT_CALLBACK_COUNT` accepts 0–65536 entries.
Omission or zero disables the table. Only a full table accepts index 65535.

The build and `Com_Init` [check](../bsw/communication/Com/config/Com_TxConfig.h)
the first interval and callback indices. They reject a binding on a disabled
entry even if another entry monitors the same I-PDU. Initialization also
rejects null function pointers.

## Com timeout events

Enable `COM_RX_TIMEOUT_DEM` with Rx monitoring or `COM_TX_TIMEOUT_DEM` with
Tx I-PDUs. Both default to `STD_OFF`. Bind [COM_E_TIMEOUT][timeout-event]
on a monitored signal or the first referenced member of a monitored group.
Set `TimeoutEvent` to the Dem ID, independently of the user callback, its
index and handle. Zero omits the reference. A different member's deadline
cannot enable a binding. Several owners can refer to the same event.
Serialize reports of the same ID as required by `SWS_Dem_00183`.

**Migration.** Recompile Com and the ECU tables together. The optional
field in `Com_RxPolicyType` and `Com_TxSignalConfigType` changed from
`uint16` to `uint32` so validation sees values such as 65537 before they
can alias ID 1. Keep existing numeric initializers. Leave the field out
when reporting is off. The public C99 API is unchanged.

The optional `COM_TIMEOUT_EVENT_COUNT` in `Com_Cfg.h` selects how the
[shared validator](../bsw/communication/Com/config/Com_Config.h) checks
membership during the build and `Com_Init`.

- Omit the count for pre-resolved numeric IDs. Com checks the local
  deadline and the [Dem ID range][event-id] of 1–65535.
- Set it to zero for an empty set. Omit the table and all bindings.
- For 1–65535 entries, enable at least one reporting direction. Supply
  `const uint32 Com_TimeoutEventIds[COM_TIMEOUT_EVENT_COUNT]` in
  `Com_Cfg.c`. List eligible IDs once in strictly increasing order.
  The [host-three table](../config/host-three/src/Com_Cfg.c) imports
  [symbolic IDs](../config/host-three/include/Dem_Cfg.h) through
  [`Dem.h`][event-symbols] so typed IDs can use `Dem_EventIdType`. This subset
  may have gaps. Com validates the order once and searches only during
  configuration checks. Reports use the validated ID directly.

When removing an ID, update both the table count and every owner. In
the [external ECU test](../tests/integration/com_callbacks.cmake), removing
50 leaves the Command byte referencing a missing ID. Binding it to event 1
restores a valid five-entry table. A separate Rx case removes 32768
and rebinds the FD group to typed Tx event 49. Sharing tests lookup only.
Choose the actual diagnostic event from the ECU's requirements.
Conversely, clearing a binding need not remove an eligible ID. Turning
off Retry clears the bindings for the two FD Tx groups and CommandState
in this fixture while keeping all six IDs.

With reporting enabled, supply `Dem.h` for Com and link
[Dem_SetEventStatus][event-api]. The runtime build checks the prototype,
unqualified `uint16` ID and `uint8` status types and the values of
`PREPASSED` and `PREFAILED`. The table checker does not call Dem.

For both handwritten and generated tables, resolve each reference to the
selected ECU's `DemEventParameter`. Check `DemEventId` before conversion.
Select [BSW events][event-kind] with `STANDARD_REPORTING` and counter-
or time-based debouncing by Dem. Com reports prequalified results.
With `DemDebounceMonitorInternal`, Dem must report
`DEM_E_WRONG_CONFIGURATION` for these results ([SWS_Dem_01408][debounce]).
Numeric IDs alone cannot establish the ARXML target or these properties.

### Generated Dem event tables

Install `include/Dem_Cfg.h` and `src/Aosar_Dem_Cfg.c` together in the
trusted ECU directory. The source selects the additional
[build check](../config/check_dem.c). Without it the existing numeric
and symbol-only contracts apply. The native checker links the adapter
privately when the application has not already supplied its tables.
With this adapter, MSVC relinks the checker in full so consecutive
archive updates use the latest events.
The application owns the runtime binding by default. With
[`AOSAR_ENABLE_DEM=ON`](dem.md), Classic links the tables and also checks
CanSM references, debounce parameters and optional storage slots.
A state-only block may omit the slot table if no event requests counter
storage. Generic builds run the native checker, compile the target type
and size checks and compare `CANSM_DEM_SUPPORT`. Both builds reject ECU
overrides of the Dem and NvM development error switches.

**Static event availability.** With runtime switching off, evaluate
`DemEventAvailableInVariant` (default true) and `DemEventAvailable`
before assigning row indices. If either is false, keep the EventId for
[availability queries](dem.md#event-availability) and omit the event
from all active tables. Keep at least one active event. Com and CanSM
references must still resolve to active BSW events.

- In `Dem_Cfg.h`, define `AOSAR_DEM_UNAVAILABLE_EVENT_COUNT` and declare
  an equally sized `const uint16 Aosar_DemUnavailableEvents[]`. Define
  it in `Aosar_Dem_Cfg.c` with the excluded IDs in strictly increasing
  order. IDs are nonzero and disjoint from `Aosar_DemEvents`. The total
  number of active and excluded events cannot exceed 65,535.
- Before dropping links, find each DTC with at least one member and
  no available member. In `Aosar_DemDtc_Cfg.h` declare
  `const uint16 Aosar_DemUnavailableDtcs[]` of length
  `AOSAR_DEM_UNAVAILABLE_DTC_COUNT`. In the matching source list its
  zero-based DTC indices in strictly increasing order. An active link
  to a listed code is invalid. The generator must check the original
  membership since the compiled tables omit excluded links.
- Omit each empty list and its count. No new DMC fields are needed.
  Rebuild indices, capacities and layout IDs when active membership
  changes. Do not reuse the old image if its layout is incompatible.

**Optional runtime availability.** For `DemAvailabilitySupport` set to
`DEM_EVENT_AVAILABILITY`, define `AOSAR_DEM_EVENT_AVAILABILITY` as
`STD_ON` in `Aosar_DemCycle_Cfg.h`. Omit the switch for
`DEM_NO_AVAILABILITY`. Enable native status. With RAM alone the DTC
mapping is optional. For NvM use ordered entries (DMC v9 through v26)
and start all switchable events available. Omit the initial exclusion
table in step 2. A saved entry could otherwise belong to a disabled
event on restart. Earlier block formats cannot use the switch.
See [request processing](dem.md#changing-availability-in-ram).

1. Keep `DemEventAvailableInVariant = false` events permanently excluded
   as above. Only permanently excluded members count toward static DTC
   suppression. Keep all runtime-switchable events in the active tables,
   including their DTC, cycle and callback bindings.
2. For switchable events with `DemEventAvailable = false`, define
   `AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT` and declare an equally sized
   `const uint16 Aosar_DemInitialUnavailableIndices[]` in the cycle header.
   Define it in the cycle source. List zero-based rows of `Aosar_DemEvents`
   in strictly increasing order. Omit both when all start available.
3. Allow two Boolean fields per event, one 16-bit count per DTC and,
   for live monitor data, one 16-bit owner per subscribing DTC. Check
   actual structure padding on the target. The switch adds no DMC fields.

For a synchronous [monitor FDC callback](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=527), define
`AOSAR_DEM_MONITOR_FDC_COUNT` in `Dem_Cfg.h` only if at least one
monitor supplies a counter. In ascending event ID order, assign consecutive
`ClassIndex` values starting at zero to those monitor-internal events.
Keep `AOSAR_DEM_NO_CLASS` for the others. Counter and timer class indices
retain their original meaning. The native checker rejects gaps, duplicates
and unused slots. Generic checks the same count.

Declare each function as `Std_ReturnType Name(sint8 *value)` in
[`Dem_Externals.h`](../tests/integration/dem/native/Dem_Externals.h) and
define `AOSAR_DEM_MONITOR_FDC_READERS` as a brace initializer of those
functions in slot order. Dem checks the length at compile time and rejects
null readers at PreInit. Link the functions with the application.
An R-Port without a C function is outside this profile. Do not assign
it a slot. See [monitor reads](dem.md#fault-detection-counter).

For native status add `AOSAR_ENABLE_DEM_STATUS=ON` and the
[cycle and optional DTC pairs](dem.md#select-the-binding). Check ascending
cycle keys, acyclic leading indices, nonzero confirmation thresholds and
the event ID at each position. DTC values must be ordered within each
memory. Verify attribute, memory and immediate indices before lookup.
A nonzero FDC threshold requires at least one event using that class
with an FDC entry or freeze frame trigger. Keep counter and timer indices
separate. Counter thresholds start at 1 and time thresholds at 1000 µs.
Neither may exceed the failed threshold. Deferred storage permits zero
(absent) when no aging or first-write rule depends on it. Each
FDC-triggered DTC with either rule needs thresholds for all linked
classes. Internal monitors report crossings directly.

For `DemGeneral/DemSuppressionSupport` (ECUC_Dem_00793), omit
`AOSAR_DEM_DTC_SUPPRESSION` for `DEM_NO_SUPPRESSION`. To select
`DEM_DTC_SUPPRESSION`, define it as `STD_ON` in
`Aosar_DemCycle_Cfg.h` so callers including `Dem.h` see the
[suppression services](dem.md#dtc-suppression). This requires a DTC
table. Match the definition across host and target. No DMC layout
change is needed.

[Event data change notifications](dem.md#event-data-change-notifications)
require native status, DTC mapping and freeze frames or external extended
records. Configure at most one
`DemEventParameter/DemCallbackEventDataChanged/DemCallbackEventDataChangedFnc`
per mapped event.

- In `Aosar_DemDtc_Cfg.h`, define `AOSAR_DEM_DATA_CHANGE_COUNT` (1 through
  the mapping count). Declare and define the corresponding
  `const uint16 Aosar_DemDataChangeIndices[]` in the DTC header and source.
  Use strictly increasing zero-based row indices into `Aosar_DemEventDtcs`.
  Event table indices and event IDs belong to different domains.
- In [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h),
  declare `Std_ReturnType Fn(Dem_EventIdType EventId)` and define a matching
  brace initializer `AOSAR_DEM_DATA_CHANGE_CALLBACKS` in the same order.
  Events may share a function. PreInit rejects null pointers.
  Omit both macros and the index table when unused.
- To pair a general listener with these event bindings, enable
  `DemGeneralInterfaceSupport` (`AOSAR_DEM_GENERAL_INTERFACE_SUPPORT` in
  `Aosar_DemCycle_Cfg.h`) and set `AOSAR_DEM_GENERAL_DATA_CHANGE` in
  `Aosar_DemDtc_Cfg.h`, both to `STD_ON`. In `Dem_Externals.h`, declare a
  function with the same signature and set `AOSAR_DEM_GENERAL_DATA_CALLBACK`
  to its name. This host adapter represents the `EventDataChanged` operation
  of `GeneralCallbackEventDataChanged`. Omit the data switch and callback
  macro for event-only dispatch, even when other general listeners are active.

Each sampled entry costs one scan of the binding table. The serial task
uses one update flag. DMC v9–v26 layouts remain unchanged.

[Primary DTC status change notifications](dem.md#primary-dtc-status-change-notifications)
require native status and DTC mapping. Define `AOSAR_DEM_DTC_CHANGE_COUNT`
(1 to 65535 bindings) in `Aosar_DemDtc_Cfg.h`.
In [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h),
declare each function from
`DemClient/DemCallbackDTCStatusChanged/DemCallbackDTCStatusChangedFnc`.
Define `AOSAR_DEM_DTC_CHANGE_CALLBACKS` as a brace initializer in client
0 configuration order. Functions return `Std_ReturnType` and accept a
`uint32` code and two `Dem_UdsStatusByteType` values in old, new order.
Counts must match and PreInit rejects null pointers. Omit both macros
when unused. Event notifications remain independent. DMC stays unchanged.

[Event UDS status change notifications](dem.md#event-uds-status-change-notifications)
require native status. Put switches and index declarations in
`Aosar_DemCycle_Cfg.h`. Declare functions and bind names in
[Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h).
The two bindings are independent. Omit unused settings.

- For general notification, set `AOSAR_DEM_GENERAL_UDS_CHANGE` to
  `STD_ON`. Define `AOSAR_DEM_GENERAL_UDS_CALLBACK` as the name of a
  C function returning `Std_ReturnType`. Its parameters are the
  `Dem_EventIdType` event ID followed by two `Dem_UdsStatusByteType`
  values in old, new order.
- For event callbacks, define `AOSAR_DEM_UDS_CHANGE_COUNT` (1 to 65535
  bindings) and declare
  `extern const uint16 Aosar_DemUdsChangeIndices[AOSAR_DEM_UDS_CHANGE_COUNT];`.
  List zero-based event indices in nondecreasing order in the cycle source.
  Repeated indices must be adjacent. Define `AOSAR_DEM_UDS_CHANGE_CALLBACKS`
  as a brace initializer in matching order and of equal length. Each
  function takes just the old and new bytes and returns `Std_ReturnType`.

Match switches and counts on host and target. PreInit rejects null
function pointers. The bindings add no DMC fields.

[Monitor status change notifications](dem.md#monitor-status-change-notifications)
require native status. Select the bindings in `Aosar_DemCycle_Cfg.h`.
Declare functions and bind their names in
[Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h).
Omit unused settings.

- General notification requires `DemGeneralInterfaceSupport` set to true.
  Define both `AOSAR_DEM_GENERAL_INTERFACE_SUPPORT` and
  `AOSAR_DEM_GENERAL_MONITOR_CHANGE` as `STD_ON`.
  Set `AOSAR_DEM_GENERAL_MONITOR_CALLBACK` to the name of a function such as
  `Std_ReturnType App_DemGeneralTriggerOnMonitorStatus(Dem_EventIdType id);`.
- For event notifications, define `AOSAR_DEM_MONITOR_CHANGE_COUNT`
  (1 to 65535 bindings) and declare
  `extern const uint16 Aosar_DemMonitorChangeIndices[AOSAR_DEM_MONITOR_CHANGE_COUNT];`.
  List zero-based event table indices in nondecreasing order in the cycle
  configuration source. Repeated indices bind several functions to one event.
  Define `AOSAR_DEM_MONITOR_CHANGE_CALLBACKS` as a brace initializer of
  matching length and order. A typical declaration is
  `Std_ReturnType Supply_DemTriggerOnMonitorStatus(void);`.

Keep switches and counts identical on host and target. PreInit rejects
null pointers. Notifications add no DMC fields.

[Monitor reinitialization](dem.md#monitor-reinitialization) requires
native status. Omit the following settings when no callback is bound.
For `DemCallbackInitMForEFnc`, define `AOSAR_DEM_INIT_MONITOR_COUNT`
(1 through the event count) in `Aosar_DemCycle_Cfg.h` and declare
`extern const uint16 Aosar_DemInitMonitorIndices[AOSAR_DEM_INIT_MONITOR_COUNT];`.
In `Aosar_DemCycle_Cfg.c` list zero-based event table indices in strictly
ascending order. Sparse event IDs cannot serve as indices.

In [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h),
include `Rte_Dem_Type.h` and declare functions such as
`Std_ReturnType App_DemInitMonitorForLow(Dem_InitMonitorReasonType reason);`.
Define `AOSAR_DEM_INIT_MONITOR_CALLBACKS` as a brace initializer in
matching order. The callback count must match. PreInit rejects null
pointers. The host fixes `DemTriggerMonitorInitBeforeClearOk` to true.
Each binding needs one pending reason byte. DMC stays unchanged.

[Event enable conditions](dem.md#event-enable-conditions) require native
status and work without a DTC table or NvM. Omit both macros and the
array when unused. Otherwise define `AOSAR_DEM_ENABLE_CONDITION_COUNT`
(1 to 32) and `AOSAR_DEM_ENABLE_INITIAL_MASK` together in
`Aosar_DemCycle_Cfg.h`. Assign consecutive IDs starting at zero. Set the
bit for each initially fulfilled condition. Match host and target values.

In the same header declare
`extern const uint32 Aosar_DemEnableMasks[AOSAR_DEM_EVENT_COUNT];`.
Define it in `Aosar_DemCycle_Cfg.c` in event table order. Encode the
referenced group as one mask per event. Zero means no group and `5u`
requires both conditions 0 and 2. All bits beyond the configured count
must be clear in both the initial and event masks. This pre-compile
profile supports at most 32 conditions.

**Event storage conditions.** For [runtime storage control](dem.md#event-storage-conditions), define
`AOSAR_DEM_STORAGE_CONDITION_COUNT` (1–32) and
`AOSAR_DEM_STORAGE_INITIAL_MASK` together in `Aosar_DemCycle_Cfg.h`.
Declare `extern const uint32 Aosar_DemStorageMasks[AOSAR_DEM_EVENT_COUNT];`
there and define it in `Aosar_DemCycle_Cfg.c`. Omit all three when unused.

Number conditions consecutively from zero. Set bit *i* of the initial
mask for a true `DemStorageConditionStatus` on ID *i*. In active event
table order, encode each `DemStorageConditionGroupRef` as the union of
its referenced bits. For example, `5u` requires IDs 0 and 2. Zero means
no group. Clear unused bits. Match host and target count and initial mask.

Use native RAM status with or without a DTC table. Both calculated and
configured snapshot numbers are supported. For configured numbers,
allow one extra Boolean per DTC to track the first failure of a batch.
Check structure padding on the target. Do not configure replacement
events. This profile rejects NvM, aging, occurrence and cycle counters
and external extended records with storage conditions.

[Control of DTC setting](dem.md#controlling-dtc-setting) always applies
to primary memory. It also applies to user memories with
`DemAffectedByControlDTCSetting` (ECUC_Dem_00993) absent or true.
Define `AOSAR_DEM_DTC_SETTING_EXEMPT_MASK` in `Aosar_DemDtc_Cfg.h`
only for explicit false values. Set one bit per zero-based memory
table index. For example, user ID 7 at index 1 uses `2u`. The checker
rejects zero, the primary bit and bits beyond the table. Counters and
timers use the existing `DemDebounceBehavior` (ECUC_Dem_00786).
The memory row layout stays unchanged.

[Clearing events without a DTC](dem.md#clearing-events-without-a-dtc)
requires native status and DTC mapping. When
`DemGeneral/DemClearEventsWithoutDTCEventMemoryRef` references the active
set's `DemPrimaryMemory`, define `AOSAR_DEM_CLEAR_UNMAPPED_EVENTS STD_ON`
in `Aosar_DemDtc_Cfg.h`. Omit the macro for an absent reference. The host
and target must agree. A full primary clear walks the sorted event and
mapping tables once without a separate index. DMC v9–v26 layouts stay unchanged.

[Event clear permission](dem.md#event-clear-permission) uses at most one
`DemEventParameter/DemCallbackClearEventAllowed` per mapped event.
Use a direct C `DemCallbackClearEventAllowedFnc` with the default
`DemClearEventAllowedBehavior` of `DEM_NO_STATUS_BYTE_CHANGE`. Reject
unsupported RTE bindings and `DEM_ONLY_THIS_CYCLE_AND_READINESS` at generation.

- Define `AOSAR_DEM_CLEAR_ALLOWED_COUNT` (1 through the mapping count)
  in `Aosar_DemDtc_Cfg.h`. Declare and define the corresponding
  `const uint16 Aosar_DemClearAllowedIndices[]` in the DTC header and source.
  Use strictly increasing zero-based row indices into `Aosar_DemEventDtcs`.
  Event IDs and event table indices belong to different domains.
- Declare `Std_ReturnType Fn(boolean *Allowed)` in `Dem_Externals.h`.
  Supply a matching brace initializer in `AOSAR_DEM_CLEAR_ALLOWED_CALLBACKS`
  in the same order. Functions may be shared. Write the decision on success
  and leave the output unchanged on failure. Calls are synchronous. PreInit
  rejects null pointers. With no bindings omit both macros and the table.

[DTC clear notifications](dem.md#dtc-clear-notifications) require native
status and DTC mapping. For `DemGeneral/DemEventMemorySet/DemClearDTCNotification`,
define `AOSAR_DEM_CLEAR_NOTIFY_COUNT` (total, 1 to 255) and
`AOSAR_DEM_CLEAR_START_COUNT` (0 through total) in `Aosar_DemDtc_Cfg.h`.
Declare each `DemClearDtcNotificationFnc` in
[Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h)
and define `AOSAR_DEM_CLEAR_NOTIFY_CALLBACKS` as a brace initializer.
Group by `DemClearDtcNotificationTime` with START before FINISH, retaining
configuration order within each phase. Each function returns
`Std_ReturnType` and takes `uint32`, `Dem_DTCFormatType` and
`Dem_DTCOriginType` in that order. Counts must match at compile time.
PreInit rejects null pointers. Omit all three macros when unused.
DMC layouts stay unchanged.

For `DemGeneral/DemClearDTCLimitation` (ECUC_Dem_00790), omit
`AOSAR_DEM_ONLY_CLEAR_ALL_DTCS` for the default `DEM_ALL_SUPPORTED_DTCS`.
For `DEM_ONLY_CLEAR_ALL_DTCS` define it as `STD_ON` in
`Aosar_DemDtc_Cfg.h`. The native and target definitions must agree.
This precompile option limits [clear requests](dem.md#dtc-selection-results)
to `0xFFFFFF` in the selected origin. It changes no table or DMC field.

With [DTC entries](dem.md#event-memory-entries), each
`Aosar_DemMemoryType` row needs the generated `Displacement` enum
(`NONE` 0, `FULL` 1 or `PRIO_OCC` 2) and a `uint8` capacity from 1 to 255.
Update older handwritten subsets and rebuild all consumers. Keep the
generated trigger and priorities from 1 (highest) to 255. Native checks
and initialization reject unknown strategies, zero capacity or priority
and, for DMC v2–v5, too many distinct mapped codes per memory.
For example, four references to three primary codes need three slots.
An unmapped code and an equal value in a user memory consume none of
those slots. Generic checks enum encoding and field types on target.
Target-specific table values still need initialization on that target.

For [native status](dem.md#aging-and-ordinary-indicators), list
`Aosar_DemAgingDtcs` by increasing DTC index. Each row needs an event
owner, a cycle index and a threshold of 1–255. Both compilers check
the three aging switches. List up to 255 sparse indicator IDs in
ascending order, then sort `Aosar_DemIndicatorBindings` by event and
indicator **indices**. Use one row per pair, a supported active mode,
a failure limit of 1–255 and a healing limit of 0–255.

For [diagnostic snapshots](dem.md#diagnostic-snapshots), project one
`DemFreezeFrameClassRef` per participating DTC. Use TEST_FAILED for
entry storage. Select numbering in `Aosar_DemMemories[].Numeration`
per origin. Omit the element table, its dimensions and readers if
no DTC has a snapshot.

**Calculated (0).** Set `DemMaxNumberFreezeFrameRecords` to 1–255.
When any calculated DTC needs more than one record, define
`AOSAR_DEM_FREEZE_MULTIPLE` as `STD_ON` in `Aosar_DemDtc_Cfg.h` and
declare `extern const uint8 Aosar_DemFreezeLimits[AOSAR_DEM_DTC_COUNT];`.
In the paired source give each participating calculated DTC its limit.
Use zero for configured numbering and for DTCs without snapshots.
Otherwise omit both the macro and array.

**Configured (1).** Follow `DemFreezeFrameRecNumClassRef` and order
`DemFreezeFrameRecordClassRef` by INDEX within each DTC. When present,
define `AOSAR_DEM_FREEZE_RECORD_COUNT` as the total number of rows and
declare `extern const Aosar_DemFreezeRecordType Aosar_DemFreezeRecords[AOSAR_DEM_FREEZE_RECORD_COUNT];`
in the DTC header. Define the array in the paired source. Sort by
`uint16 DtcIndex`, preserving reference order within each group.

| Field | Values |
| --- | --- |
| `uint8 RecordNumber` | 0x01–0xFE, unique within the memory. Zero is reserved for WWH-OBD. |
| `uint8 Trigger` | Select one value. Use 1 for TEST_FAILED, 2 for TEST_FAILED_THIS_OPERATION_CYCLE, 4 for PENDING, 8 for CONFIRMED, 16 for FDC_THRESHOLD or 32 for EVERY_TEST_FAILED. |
| `boolean Update` | FALSE for DEM_UPDATE_RECORD_NO or TRUE for DEM_UPDATE_RECORD_YES. |

For FDC_THRESHOLD, all members of the DTC must use the same operation
cycle. Each needs a nonzero counter or timer threshold or an internal
monitor notification through its configured reporting API. The record can request storage before
testFailed. No threshold is needed for EVERY_TEST_FAILED alone.

For RAM prestorage, add all three definitions to `Aosar_DemDtc_Cfg.h`
and the event list to the matching C file. Omit them all when disabled.
This example enables three events sharing two slots. The widest single
sample occupies six bytes.

```c
#define AOSAR_DEM_PRESTORE_EVENT_COUNT 3u
#define AOSAR_DEM_PRESTORE_SLOTS 2u
#define AOSAR_DEM_PRESTORE_WIDTH 6u

extern const uint16 Aosar_DemPrestoreEvents[AOSAR_DEM_PRESTORE_EVENT_COUNT];
/* In the generated source */
const uint16 Aosar_DemPrestoreEvents[AOSAR_DEM_PRESTORE_EVENT_COUNT] = {
    1u, 2u, 11u
};
```

List the EventIds with `DemFFPrestorageSupported` enabled in strictly
increasing order. Each needs a DTC with snapshot elements. Set the slot
count to `DemMaxNumberPrestoredFF` (1–255 when enabled). Width is the
maximum sum of element sizes for one enabled event, independent of
record count. Sample data require slots × width bytes plus bookkeeping.
If `DemFFPrestorageInNvm` is absent or false for every event, omit all
four inputs below. RAM prestorage leaves the version, size and layout ID
unchanged. Otherwise use ordered storage and project just the enabled
events in strictly increasing EventId order. This example persists events
1 and 11 with frame widths 6 and 1. Event 2 remains volatile.

```c
/* Aosar_DemDtc_Cfg.h */
#define AOSAR_DEM_PRESTORE_NVM_COUNT 2u
extern const uint16 Aosar_DemPrestoreNvMEvents[AOSAR_DEM_PRESTORE_NVM_COUNT];
/* Aosar_DemDtc_Cfg.c */
const uint16 Aosar_DemPrestoreNvMEvents[AOSAR_DEM_PRESTORE_NVM_COUNT] = {
    1u, 11u
};
/* Aosar_DemNvM_Cfg.h */
#define AOSAR_DEM_NVM_PRESTORE_BASE 17u
#define AOSAR_DEM_NVM_PRESTORE_BYTES 9u
```

Apply the ordered rules below to the base version (9–18). Without persistent
external records, set `AOSAR_DEM_NVM_STATE_VERSION` to 19 for an odd base or 20 for an even
base. Keep the original frame section. Add one validity byte and one
frame per listed event to `AOSAR_DEM_NVM_RECORD`. Increase the block
only if needed. A 129-byte v17 record becomes 138 bytes in a 160-byte
block. Bind the base, persistent event list, pool capacity, DTC mappings,
DIDs, element order, widths and readers to a new layout ID, including
when captured records stay in RAM. The host checks the tables and ID
agreement. The generator must change the ID when those semantics change.

Use the row count as that DTC's capacity. Omit the record macro and
array if no DTC uses configured records. Classic validates the projected
tables. The generator checks the original parameter dependencies
(SWS_Dem_CONSTR_06127 and 06129).

In [R26-11 Dem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=533),
`DemFreezeFrameClass` belongs to `DemConfigSet`. Both `DemDidClass`
and `DemDataElementClass` belong to `DemGeneral`. Calculated numbering
implies the TEST_FAILED capture trigger (SWS_Dem_CONSTR_06166).
Requiring the same trigger for entry storage is a host restriction.
For an external C reader, derive byte width from the external type
and array length. `DemDataElementDataSize` belongs to the internal class.

- In `Aosar_DemDtc_Cfg.h` define `AOSAR_DEM_FREEZE_ELEMENT_COUNT` and
  `AOSAR_DEM_FREEZE_BYTES`, each 1–65535. Define the constant array
  `Aosar_DemFreezeElements` in the paired source. Each
  `Aosar_DemFreezeElementType` holds `uint16 DtcIndex`, `uint16 DataId`,
  `uint16 Offset` and `uint8 Size`. Pack bytes from offset zero across
  the first record of each DTC, with 1–255 bytes per element and at
  most 255 rows per DTC. Keep one set of rows and readers. Advance
  the next DTC's start by record width times capacity. Reserve the
  entire pool in `AOSAR_DEM_FREEZE_BYTES`. For widths 1 and 6 with
  limits 2 and 3, the first offsets are 0 and 2 and the pool is 20 bytes.
- Sort by mapped DTC index. Within a DTC follow the INDEX order of
  `DemDidClassRef`, then `DemDidDataElementClassRef`. Keep each DID's
  rows together. Reusing a DID in another memory does not share data.
- In [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h)
  declare the normal C functions and define `AOSAR_DEM_FREEZE_READERS`
  as a brace initializer with one ordinary reader per ordinary row, in table order.
  The checker needs no application symbols. Dem checks the count at
  compile time. Each synchronous `Std_ReturnType App_DemReadX(uint8 *Buffer)`
  must write exactly its configured width on success, never exceed it,
  retain no pointer and avoid mutating Dem. Budget a 255-byte temporary
  buffer on the caller's stack. RTE and proxy readers are unsupported.

**Frame elements with monitor data.** Set `DemDataElementProvideMonitorData`
to true only for configured frames whose records all use FDC threshold,
TFTOC or pending. Apply the following rules in addition to the shared
monitor source configuration below.

- In `Aosar_DemDtc_Cfg.h` define `AOSAR_DEM_FREEZE_MONITOR_COUNT` as the
  number of such element rows and declare `const uint16 Aosar_DemFreezeMonitorIndices[]`
  with that length. List zero-based rows of `Aosar_DemFreezeElements`
  in strictly increasing order. Count repeated references separately.
- In `Dem_Externals.h` define `AOSAR_DEM_FREEZE_MONITOR_READERS` as a
  brace initializer in index list order. Follow SWS_Dem_00564 and use
  `Std_ReturnType Fn(uint8 *Buffer, Dem_MonitorDataType monitorData0)`.
  Omit those rows from `AOSAR_DEM_FREEZE_READERS`. For indices 0, 2, 4
  in a five-row table the ordinary list contains rows 1 and 3.
- Omit empty lists and omit the count and index table without monitor
  readers. Keep DID order, offsets and byte widths unchanged. Bind changes
  in capture semantics to the layout ID for persistent frames or candidates.

For [internal extended data](dem.md#internal-extended-data), optionally
define `AOSAR_DEM_EXTENDED_ELEMENT_COUNT` (1 to 65535) and a constant
`Aosar_DemExtendedElements` array of that length in the existing
`Aosar_DemDtc_Cfg.h` and `.c` pair. Omit both when empty. Each
`Aosar_DemExtendedElementType` row holds a mapped zero-based
`uint16 DtcIndex`, `uint8 RecordNumber` and `uint8 Element`.
Sort by DTC index then record number. Adjacent equal keys form one
record of 1 to 255 elements in `DemDataElementClassRef` INDEX order.
Within one memory, reuse a number only with the same element sequence.
Primary memory accepts 0x01 to 0xEF. User memory also accepts 0xF0 to
0xFE for [DTC reads](dem.md#extended-data-by-dtc). The event API stops
at 0xEF in both origins. Never configure the 0xFF wildcard.

| Element | Internal value | Value at read time |
| --- | --- | --- |
| 0 | `DEM_CURRENT_FDC` | Highest available signed FDC. −128 to −1 map to 0x80 to 0xFF, 0 to 127 map to 0x00 to 0x7F |
| 1 | `DEM_AGINGCTR_UPCNT` | Completed cycles, default 0 |
| 2 | `DEM_AGINGCTR_DOWNCNT` | Remaining cycles, default 255 |
| 3 | `DEM_OVFLIND` | Destination overflow, 0 or 1 |
| 4 | `DEM_DTC_PRIORITY` | Configured priority, 1 to 255 |
| 5 | `DEM_OCCCTR` | Occurrence count of the resident entry, 1 to 255 |
| 244 | `DEM_MONITOR_DATA_0` | First live monitor word, four bytes |
| 245 | `DEM_MONITOR_DATA_1` | Second live monitor word, four bytes |
| 246 | `DEM_EVENT_ASSOCIATED_IDENTIFICATION` | Static event identifier, two bytes |
| 247 | `DEM_AGINGCTR_UPCNT_FIRST_ACTIVE` | Aging count up, reporting zero as one after a completed test with no failure this cycle |
| 248 | `DEM_SIGNIFICANCE` | DTC classification, 0 for OCCURRENCE and 1 for FAULT |
| 249 | `DEM_CYCLES_TESTED_SINCE_LAST_FAILED` | Tested cycles since the latest qualified failure |
| 250 | `DEM_CYCLES_TESTED_SINCE_FIRST_FAILED` | Tested cycles since admission |
| 251 | `DEM_CYCLES_SINCE_LAST_FAILED` | Cycles since the latest qualified failure |
| 252 | `DEM_CYCLES_SINCE_FIRST_FAILED` | Cycles since entry creation |
| 253 | `DEM_FAILED_CYCLES` | Cycles with a failed member |
| 254 | `DEM_MAX_FDC_DURING_CURRENT_CYCLE` | With peak tracking, 0 to 127 since cycle restart |
| 255 | `DEM_MAX_FDC_SINCE_LAST_CLEAR` | With peak tracking, 0 to 127 since clear |

Define `AOSAR_DEM_CURRENT_FDC` as `STD_ON` in the DTC header exactly
when an extended record uses element 0. Otherwise omit the macro to
keep zero invalid. The live value adds no bytes to the DMC block.

For [FDC peaks](dem.md#fdc-peaks), define `AOSAR_DEM_FDC_MAXIMA` as
`STD_ON` and use at least one peak selector. Both peaks share this switch,
independent of `AOSAR_DEM_CURRENT_FDC`. This adds two RAM bytes per event
and reserves 254 and 255. The default remains RAM only.

For [operation cycle counters](dem.md#operation-cycle-counters), define
`AOSAR_DEM_CYCLE_COUNTERS` as `STD_ON` and map at least one selector
from 249 to 253. Selectors 249 and 250 also require
`AOSAR_DEM_TESTED_CYCLES` set to `STD_ON`. Omit it when neither is
mapped. All members of each affected DTC must reference the same
operation cycle. Each allocated slot needs three RAM bytes plus two
for tested counts when enabled. Neither switch adds NvM bytes.

For [reports with monitor data](dem.md#reports-with-monitor-data), use
244, 245 or a reader taking monitor data in an extended record or frame.
Set `DemEventReportingType` to
`STANDARD_REPORTING_WITH_MONITOR_DATA` on each supplying event
(`AOSAR_DEM_WITH_MONITOR_DATA` in `Aosar_DemEvents`). Each DTC with
any of these uses needs at least one such member.

- In `Aosar_DemCycle_Cfg.h`, define `AOSAR_DEM_MONITOR_DATA_COUNT` as
  the number of distinct DTCs across both tables. Declare the matching
  `const uint16 Aosar_DemMonitorDataIndices[]`. In the cycle source,
  list one zero-based row of `Aosar_DemEventDtcs` per subscribing DTC
  in strictly increasing **DTC index** order. Pick a member with monitor
  data for each row. The index proves a source exists. All members
  contribute to the same pair in report order.
- Define `AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN` in the same header.
  Use `STD_ON` for little endian or `STD_OFF` for big endian according
  to `DemDataElementDefaultEndianness`. Match the order for 246 if used.
  OPAQUE is unsupported. If supplied, `DemDataElementDataSize` must be 4.
- Reserve eight volatile bytes per listed DTC. Enabling monitor data
  limits external readers to 6–243. Omit both macros and the table
  when neither internal elements nor readers need monitor data.
  The host then omits the reporting API.

Use these settings only for element 246. Internal elements other than
244, 245 and 246 contribute one byte each.

- Before generation, check each DTC referencing this element. Every mapped
  event must define `DemEventAssociatedIdentification` (0 to 65535).
  Require identical values across combined members. Reject missing or
  conflicting values. The compiled table retains only the shared result.
- In the DTC header, define `AOSAR_DEM_ASSOCIATED_ID_COUNT` as the number
  of referencing DTCs (at least one). Declare a constant array
  `Aosar_DemAssociatedIds` of that length. Define it in the DTC source in
  strictly increasing `DtcIndex` order. Use one row per DTC even with
  repeated references. Each `Aosar_DemAssociatedIdType` holds
  `uint16 DtcIndex` followed by `uint16 Value`. The checker rejects
  missing, duplicate, extra or out-of-order keys.
- Set `AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN` from
  `DemDataElementDefaultEndianness`. Use `STD_ON` for little endian and
  `STD_OFF` for big endian. OPAQUE is unsupported. If present,
  `DemDataElementDataSize` must be 2. The element takes one selector
  and no sample space. Without monitor words, this limits external
  readers to 6–245. Omit both macros and the table without 246.

For element 248, define `AOSAR_DEM_SIGNIFICANCE` as `STD_ON` in
`Aosar_DemDtc_Cfg.h`. Every DTC referencing this element needs an explicit
`DemDTCAttributes/DemDTCSignificance`. The attribute field `Significance`
uses `Aosar_DemSignificanceType` with `AOSAR_DEM_SIGNIFICANCE_UNSPECIFIED` (0),
`AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT` (1) and
`AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE` (2). Only attributes that do
not supply this element may leave the classification unspecified.
Otherwise omit the switch. Existing tables may still omit the field.

Define `AOSAR_DEM_AGING_FIRST_ACTIVE` as `STD_ON` in the DTC header
exactly when using 247. This element needs no extra aging settings or
storage. Without 244–246, the reader limit is 6–246 with 247 enabled or
6–247 with 248 alone. Both elements can coexist with peaks and cycle counters.
With none of these features, external readers can use 6–255.
With peaks alone, use 6–253. Cycle counters limit readers to 6–250,
or 6–248 with tested counts, regardless of peaks. Never enable a switch
on a table using readers beyond the corresponding limit.

For an internal-only record, omit trigger and update settings. It uses
no sample storage. For [external or mixed records](dem.md#external-extended-data)
add these three macros together to the DTC header and define the constant
arrays in the DTC source. Omit all three for the existing internal profile.

| Macro | Projection |
| --- | --- |
| `AOSAR_DEM_EXTERNAL_READER_COUNT` | 1–250, up to 248 with peaks alone, 245 with cycle counters, 243 with tested counts, 242 with significance, 241 with element 247, 240 with 246 or 238 with monitor words. Selectors index `const uint8 Aosar_DemExternalSizes[]` starting at 6, with 1–255 bytes per reader. |
| `AOSAR_DEM_EXTERNAL_RECORD_COUNT` | One `Aosar_DemExternalRecordType` in `Aosar_DemExternalRecords[]` per record containing at least one external element, in element table order. |
| `AOSAR_DEM_EXTERNAL_BYTES` | Exact sum of external widths across all references, 1–65535 RAM bytes. |

`uint16 First` is the zero-based element row where the record begins,
even if internal. `uint16 Offset` counts only preceding external bytes.
Use one `uint8 Trigger` per record, 1 for TF, 4 for pending, 8 for
confirmed, 16 for FDC threshold or 64 for passed. `boolean Update`
is TRUE to replace or FALSE to retain the first sample. These are local
codes. Match both fields for a shared number within an origin. Use
test-failed storage. For FDC, all members must share a cycle and have
a threshold or an internal monitor. A monitor-data event requires the
monitor-data reporting API in this profile.

Project `DemExternalCSDataElementClass` with `DemDataElementUsePort`
false. By default `DemDataElementProvideMonitorData` is false. Use `DATA_FNC_NORMAL`
for `DemDataElementFncSignature` and bind each `DemDataElementReadFnc`.
In `Dem_Externals.h` define `AOSAR_DEM_EXTERNAL_READERS` as a brace
initializer of synchronous `Std_ReturnType (*)(uint8 *)` callbacks in
size table order. Each writes exactly its declared width on success.
Do not retain the pointer. The [fixture](../tests/integration/dem/native/Aosar_DemDtc_Cfg.c)
uses selectors 6 and 7 for one and two bytes. A record with selectors
4, 7, 5, 6 reserves three bytes and returns five.

**Extended records with monitor data.** For FDC threshold and pending triggers
only, set `DemDataElementProvideMonitorData` to true for individual
elements. Put their readers last in the size table, still included in
`AOSAR_DEM_EXTERNAL_READER_COUNT`. Define their positive count as
`AOSAR_DEM_EXTERNAL_MONITOR_COUNT` in `Aosar_DemDtc_Cfg.h`. Supply
the trailing callbacks in `AOSAR_DEM_EXTERNAL_MONITOR_READERS` in
`Dem_Externals.h`. Omit the ordinary list if all readers take word 0.
Omit both new macros if none do.

Use the direct C signature in SWS_Dem_00564,
`Std_ReturnType Fn(uint8 *Buffer, Dem_MonitorDataType monitorData0)`.
This profile follows the buffer-first prototype despite the first-argument
wording in ECUC_Dem_00951. Do not cast between signatures. The word is
numeric and independent of the byte order of live elements. Allow eight
more RAM bytes per listed DTC and, with time classes, four per event
when either reader list uses monitor data. Both share these resources.
The DMC layout gains no bytes. Bind changed readers to the layout ID
when their samples are persistent.

**Optional persistence.** Leave both macros below undefined for RAM
external records. For persistent records use an ordered block and add
both macros to `Aosar_DemNvM_Cfg.h` after selecting the prefix, including
any persistent frames and event candidates.

| Macro | Value |
| --- | --- |
| `AOSAR_DEM_NVM_EXTERNAL_BASE` | Exact v9–v20 prefix version, before adding external records |
| `AOSAR_DEM_NVM_EXTERNAL_BYTES` | `AOSAR_DEM_EXTERNAL_RECORD_COUNT` + `AOSAR_DEM_DTC_COUNT` + `AOSAR_DEM_EXTERNAL_BYTES` |

Set the final `AOSAR_DEM_NVM_STATE_VERSION` to 21 for an odd prefix or
22 for an even prefix. For a v20 prefix keep `AOSAR_DEM_NVM_PRESTORE_BASE`
and its candidate size. Add the external size once to `AOSAR_DEM_NVM_RECORD`
and check the block capacity. Include a gate byte even for a DTC without
an FDC record, always zero in that case. Thirteen external records, five
DTCs and fifteen sample bytes add 33 bytes. Issue a new layout ID binding
the prefix and final versions, record owners, numbers, order, trigger and
update policies, element order, widths, offsets, reader identities and
FDC sources and cycles. The host checks ID agreement, not how an ECU
derives its ID. Changing layout requires explicit initialization or an
application migration.

To persist FDC peaks, enable peak tracking and define
`AOSAR_DEM_NVM_FDC_BASE` in `Aosar_DemNvM_Cfg.h` as the exact ordered
version (9–22) before adding peaks. Keep any earlier section macros.
Set `AOSAR_DEM_NVM_STATE_VERSION` to 23 for an odd base or 24 for an even
base. Add twice `AOSAR_DEM_NVM_EVENTS` to `AOSAR_DEM_NVM_RECORD` and
check block capacity. For example, a 125-byte v22 record with six
events becomes a 137-byte v24 record. Bind the new layout ID to the
base configuration, both versions, event order, FDC sources, cycles and
element mappings. Initialize explicitly or migrate outside Dem.
Omit the macro to retain the existing layout.

To persist operation cycle counts, enable the counters and define both
macros below in `Aosar_DemNvM_Cfg.h`. Omit both for RAM counts and
unchanged v9–v24 layouts.

- Set `AOSAR_DEM_NVM_CYCLE_BASE` to the ordered version before adding
  counts (9–24). Keep the earlier section macros. Set
  `AOSAR_DEM_NVM_STATE_VERSION` to 25 for an odd base or 26 for an even base.
- Set `AOSAR_DEM_NVM_CYCLE_STRIDE` to 3, or 5 with tested counts.
  Increase `AOSAR_DEM_NVM_RECORD` by this stride times
  `AOSAR_DEM_NVM_ENTRY_COUNT`, including unused slots. Check block
  capacity. A four-slot, 137-byte v24 record with all five counts
  becomes a 157-byte v26 record.

Update all layout IDs to bind the base layout, versions, stride, origin
order and capacities, event cycles and counter mappings. Initialize
explicitly or migrate outside Dem. See the [count section](dem.md#whole-block-boundary).

For selector 5, define `AOSAR_DEM_OCCURRENCE`
as `STD_ON` in `Aosar_DemDtc_Cfg.h`. Otherwise omit the macro.
Validation rejects counting if no mapped record uses selector 5.
When enabled, each memory supplies an `Aosar_DemOccurrenceType Occurrence` field.
Set `AOSAR_DEM_PROCESS_OCCCTR_CDTC` (0) or `AOSAR_DEM_PROCESS_OCCCTR_TF` (1)
per [counter policy](dem.md#occurrence-counters). This profile supports
non-OBD UDS. Use RAM, DMC v10, v12, v14, v16, v18, v20, v22, v24 or v26 for the counters.

For v10, v12, v14, v16, v18, v20, v22, v24 and v26, count mappings whose cycle row has `Adaptable` set and
whose memory uses CDTC processing. If positive, define
`AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT` in the DTC header to that count.
Count each qualifying member, even in a combined entry. Omit the macro
for zero, for RAM and for earlier versions. Dem validates the count
before PreInit accepts reports. This sizes startup RAM only.

To persist competing entries, select [ordered storage](dem.md#whole-block-boundary)
in `Aosar_DemNvM_Cfg.h`. Leave these inputs unchanged on v2–v5 ECUs.

- Set `AOSAR_DEM_NVM_STATE_VERSION` to 9 without occurrence counters
  or 10 with them. For persistent calculated records use 11 or 12 for
  single records and 13 or 14 for multiple records. If any persistent
  records use configured numbering, use 15 or 16, or 17 or 18 with FDC
  threshold records. Versions 9 and 10 keep
  all snapshots in RAM. Define
  `AOSAR_DEM_NVM_ENTRY_COUNT` as the sum of all capacities, including
  unused slots. Do not define the latter for other versions. The native
  state owner requires the DTC table. MIL and permanent codes remain external.
- For shutdown-only storage omit the first-write list. For immediate
  storage set `AOSAR_DEM_DTC_IMMEDIATE_COUNT` in the DTC header to the
  positive length of `const uint16 Aosar_DemImmediateDtcs[]`. Use strictly
  increasing zero-based DTC indices. Each needs a mapped event. All
  members using an FDC trigger need a threshold or an internal monitor.
  Export the exact array bound. Omit `AOSAR_DEM_NVM_IMMEDIATE_COUNT` in
  both cases. The ordered keys replace the separate v3–v5 flag bytes.
- `AOSAR_DEM_NVM_RECORD` includes the CRC and excludes padding. Add
  two bytes per memory and two (v9, v11, v13, v15, v17) or three (v10, v12, v14, v16, v18)
  per slot to the shutdown record with the same aging and lamp sections.
  Capacities 2 and 1 add 10 or 13 bytes respectively.
- Only for base versions v11–v18, define `AOSAR_DEM_NVM_FREEZE_BYTES` as
  `AOSAR_DEM_DTC_COUNT` plus `AOSAR_DEM_FREEZE_BYTES` and, for v15–v18,
  `AOSAR_DEM_FREEZE_RECORD_COUNT`. Use v17 or v18 exactly when the
  stored records include FDC_THRESHOLD. Add another `AOSAR_DEM_DTC_COUNT`
  bytes for cycle state in those two versions. Add the total number of
  bytes once after all origins. Four DTCs with seven bytes of data need
  eleven extra bytes. Include unmapped DTCs in the validity or count array.
  Keep the complete block within 65535 bytes.
- Export `extern const uint32 Aosar_DemDtcLayoutId;` from the DTC header
  and define the value in its source. Give each layout a fresh ID in
  the NvM, cycle, DTC and applicable aging tables. Bind that ID to
  the version, origin order and identity, capacities, displacement
  strategies, triggers, ordered DTCs, priorities and event mappings.
  Include each occurrence policy for v10, v12, v14, v16 and v18. Bind any nonempty
  first-write list. For v11–v18 include the DTC indices, ordered DIDs
  and elements, offsets, widths and reader identities. From v13 bind
  all calculated limits. For v15–v18 also bind the numbering mode,
  record order, numbers, triggers and update policies. For FDC records bind the
  threshold sources, values and operation cycles. A same-size reorder
  must change the ID.
  Define the DTC layout symbol only once.
  Classic compares the supplied IDs. The generator owns their derivation.
- Generic compares macro presence and value, record size and layout ID,
  and checks the types of the DTC layout symbol and first-write indices.
  Initialization rechecks capacity and list values.

For an intentional reset after changing the layout, use
[explicit block initialization](dem.md#explicit-block-initialization)
only when Classic owns the whole block. Classic derives `DEM_OWNS_BLOCK`
from the image format and native status support. Native and Generic
builds reject a predefinition, including `STD_OFF`. A counter client
must preserve the application's remaining state.

Match the layout ID, DMC version (2–5, 9–26), section counts and exact record
length. Only configured sections contribute bytes. A registry without
bindings adds no storage. Both builds check field widths, dimensions,
combination and optional FDC settings. Check target-only changes to
table initializers separately.

CMake treats the resolved ECU directory as a literal path for both
table selection and header tracking. Ninja detects backdated changes
to either file.

- Supply 1–65535 strictly increasing, nonzero `uint16` keys in
  `Aosar_DemEvents`. Gaps are allowed. The checker resolves every ID in
  the explicit Com list, including unbound entries. If the list is
  omitted it checks each nonzero Rx and Tx binding instead.
- With application-owned Dem, only the Com subset must use standard BSW reporting.
  Other consumers can use SWC events, monitor data or internal debouncing.
- The preprocessor and C must agree on `AOSAR_DEM_COUNTER_BASED_SUPPORT`
  and `AOSAR_DEM_TIME_BASED_SUPPORT`. A disabled algorithm requires zero
  classes. An enabled algorithm may also have zero classes. In either
  case omit the empty array.
- The selected algorithm must be enabled. Its zero-based `ClassIndex`
  must select a row in the corresponding counter or time table.
  Several events may refer to the same class.
- Referenced classes accept freeze or reset. For each nonempty class
  table, the native and target compilers check the types in the
  read-only adapter. Counter thresholds use `sint16` (failed 1–32767,
  passed −32768 to −1). Steps use `uint16` (increment 1–32767,
  decrement 1–32768). Both time thresholds use `uint32` and range from
  1000 to 3600000000 µs inclusive.

If an external adapter uses wider fields, check the input ranges before
generating the declared types. A positive `sint32` threshold of 32768
would pass a sign check but exceed the configured counter range.
These field checks apply only when the generated adapter is present.

The [Generic regression](../tests/integration/dem/limits.cmake)
checks 65535 generated symbols against a full event table. It removes
`Dem.h` for numeric IDs, rejects a changed final symbol on the target
and restores the API with an equivalent typed ID. Separate cases reject
an equal-valued count enumerator and a changed key twice in a row.
On recovery the object checks verify all six bindings and reject ID 51
outside the Com list.

These checks apply to the generated C values. The configurator owns
ARXML resolution and conversion. Production Dem integration must verify
debounce state, persistence and serialization of reports for a shared ID.

[timeout-event]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=172
[event-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=340
[event-api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=271
[event-symbols]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=67
[event-kind]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=434
[debounce]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=118

## CMake targets

Select one ECU per build tree. Compile modules against its headers and link
each executable with exactly one matching configuration.

| Target | Type | Responsibility |
| --- | --- | --- |
| `AOSAR::ConfigHeaders` | `INTERFACE` | Supply headers without module code |
| `aosar_host_config` | `OBJECT` | Compile handwritten or generated tables |
| `AOSAR::Host` | `INTERFACE` | Combine modules, bindings and explicit objects |

Communication libraries use `aosar_comm_headers` for peer declarations.
The final program links the implementations, so callback direction does
not determine static library dependencies. Keep `AOSAR::SchM` replaceable.
Invalid configuration tests link their own tables in isolation.
See [CMake 3.25][objects] for object propagation.

[files]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=16
[variants]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=85
[ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=52
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=34
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=72
[canif]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=31
[symbols]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=143
[errors]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=62
[objects]: https://cmake.org/cmake/help/v3.25/command/target_link_libraries.html#linking-object-libraries
[timeout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=171
[disabled]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=48
[min]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[first]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=170
[base]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=150
[tout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=121
[user]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=197
[cbk]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=18
[release]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=11
[sm-ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=81
