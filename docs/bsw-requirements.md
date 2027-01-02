# BSW requirements coverage

English | [简体中文](bsw-requirements.zh-CN.md) | [Roadmap](roadmap.md)

[Filterable matrix](bsw-requirements.csv) · AUTOSAR CP R26-11 ·
[Module development matrix](classic-modules.md) ·
[Network management](network-management.md)

Coverage is partial. The [receive](rx-contract.md) and
[transmit](tx-contract.md) contracts cover serial execution with the
`host` and `host-three` pre-compile tables. Both use one controller, receive
Classical CAN and send Classical CAN and CAN FD with standard IDs by
default. `host-three` also receives CAN FD and tests extended IDs in both
directions. A separate fixture covers two controllers with sparse IDs.
The CAN driver is simulated. No MCU, OS or concurrent execution is qualified.

## Reading the matrix

The 1995 distinct entries cover 328 service, callback and scheduler definitions
plus selected behavior, types, constraints, ECUC and general BSW requirements.
The interface count includes configurable variants and user-provided hooks.
The 234 bindings count each definition once, even with several instances.
Neither count measures conformance. Unlisted clauses remain unassessed.

| Module | Entries | Definitions | Bound | H | P | D | G | V | N |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Com | 368 | 58 | 46 | 336 | 12 | 0 | 19 | 0 | 1 |
| PduR | 85 | 16 | 11 | 50 | 2 | 0 | 30 | 0 | 3 |
| CanTp | 257 | 10 | 10 | 212 | 39 | 1 | 3 | 0 | 2 |
| LSduR | 93 | 8 | 5 | 34 | 23 | 0 | 33 | 0 | 3 |
| CanIf | 161 | 72 | 16 | 82 | 17 | 0 | 57 | 0 | 5 |
| Det | 36 | 6 | 6 | 17 | 7 | 0 | 7 | 3 | 2 |
| SchM | 39 | 18 | 2 | 10 | 3 | 0 | 23 | 3 | 0 |
| CanSM | 71 | 17 | 17 | 57 | 12 | 0 | 0 | 2 | 0 |
| Dem | 661 | 76 | 76 | 378 | 262 | 1 | 8 | 0 | 12 |
| NvM | 16 | 5 | 5 | 8 | 8 | 0 | 0 | 0 | 0 |
| ComM | 62 | 15 | 14 | 48 | 13 | 0 | 1 | 0 | 0 |
| Nm | 17 | 14 | 14 | 4 | 13 | 0 | 0 | 0 | 0 |
| CanNm | 30 | 13 | 12 | 25 | 4 | 0 | 1 | 0 | 0 |
| OsekNm | 3 | 0 | 0 | 3 | 0 | 0 | 0 | 0 | 0 |
| Shared | 96 | 0 | 0 | 58 | 29 | 0 | 7 | 2 | 0 |
| Total | 1995 | 328 | 234 | 1322 | 444 | 2 | 189 | 10 | 28 |

For MISRA C:2025 D3.1, follow a requirement to its group, implementation
and test paths. For the reverse check, filter by source path and verify
the selected behavior against the linked contract. Include helpers and
disabled paths when reviewing changes. A group match alone cannot establish
traceability for every branch. Three OsekNm entries are project requirements.

The CSV gives each requirement a status, a clause or project requirement
link and, where relevant, its interface, host symbol or ECUC name.
Each group links one example. Individual statuses may differ.
`GroupSources` and `GroupTests` are repository paths for the group. Tests can
show limitations or rejection. They do not prove every row in the group.
A blank field means no mapping is recorded.

| State | Interpretation |
| --- | --- |
| H | Host evidence for the stated behavior within the selected profile |
| P | Partial implementation or a fixed choice in place of configuration |
| D | Observed difference from the specified interface or behavior |
| G | Missing capability, possibly conditional on a future configuration |
| V | Evidence insufficient for the required context |
| N | Disabled by the profile or explicitly inapplicable, no credit |

For the ComM integration, Linux covered debug, Det, `host-three` and the
external C99 consumer. Windows covered the focused ComM and controller
tests and the external LIGHT application. Use the [configuration checks][cfg]
alongside those results. A successful build alone cannot establish that
the ECU tables represent all standard variants.

## Com

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| C01 | P | [SWS_Com_00432][C01] | Lifecycle |
| C02 | H | [SWS_Com_00194][C02] | Public status query |
| C03 | H | [SWS_Com_CONSTR_00102][C03] | Signal layout |
| C04 | P | [SWS_Com_00007][C04] | Signal types and conversion |
| C05 | H | [SWS_Com_00123][C05] | Immediate receive and read |
| C06 | H | [SWS_Com_00398][C06] | Deferred receive and Rx deadline |
| C07 | H | [SWS_Com_00197][C07] | DIRECT signal writes |
| C08 | H | [SWS_Com_00399][C08] | Tx scheduling and snapshots |
| C09 | P | [SWS_Com_00445][C09] | Deadline configuration |
| C10 | H | [SWS_Com_00333][C10] | Tx monitoring and late results |
| C11 | P | [SWS_Com_00708][C11] | Cancellation and Dem |
| C12 | P | [SWS_Com_00784][C12] | Modes, retries and explicit send |
| C13 | P | [SWS_Com_00627][C13] | Groups and dynamic signals |
| C14 | P | [SWS_Com_91005][C14] | Metadata and zero copy |
| C15 | P | [SWS_Com_00203][C15] | Filtering, validity, update bits |
| C16 | P | [SWS_Com_00001][C16] | Transport and pull interfaces |
| C17 | G | [SWS_Com_00400][C17] | Gateway and large data path |
| C18 | P | [SWS_Com_91016][C18] | Other notifications and callouts |
| C19 | H | [SWS_Com_91014][C19] | Service errors and diagnostics |
| C20 | H | [SWS_Com_91001][C20] | I-PDU groups |
| C21 | P | [ECUC_Com_00761][C21] | Buffered TP sessions |

DM-01 connects C10 (`SWS_Com_00333`) to the Rx timer in C06. GRP-06
checks buffered writes to stopped I-PDUs in C20 (`SWS_Com_00334`).

C01 starts ungrouped I-PDUs. [Com][com] fills each Tx I-PDU with its
configured byte before applying signal initial values and clearing update
bits (`SWS_Com_00015`, `SWS_Com_00217`, `SWS_Com_00117`).
[Ungrouped signals](../tests/unit/Com/test_com_layout.c),
[Classical CAN and FD pulls](../tests/acceptance/test_com_pull.c) and
[a 72-byte TP transfer](../tests/unit/Com/tptx/test_tp_tx.c) check the
result. They cover all FD lengths from 64 down to 1, restored dynamic
initial data, shared shadow groups and a 65-byte TP rewind. For
`ECUC_Com_00017`, the [table checks](../tests/unit/Com/test_frame_tx.c)
cover 0, 255, 256 and `UINT32_MAX`. The build and
[initialization tests](../tests/acceptance/test_invalid_config.c) reject
256, including initialization with development detection off. The
[external ECU](../tests/integration/ecu.cmake) rejects 256 twice, accepts
255 and rejects `UINT32_MAX`. Object readback checks the Tx count separately
from the receive length. `tx_invalid_source` gives two otherwise valid
NORMAL I-PDUs one PduR source. The [mixed ECU](../tests/integration/cantp/stack/ecu.c)
has two NORMAL and five TP sources for nine signals. The
[four invalid source cases](../tests/integration/cantp/CMakeLists.txt) call
[`Com_Init` directly](../tests/integration/cantp/stack/test_stack.c).
They swap unique NORMAL and TP IDs, duplicate a TP source or use 7
or 65535. ID 7 fits the signal array but exceeds the I-PDU range.
Each fault reports `COM_E_INIT_FAILED` with DET enabled. With DET off,
Com remains uninitialized and a read leaves the output unchanged.
`com_source_maps` calls the same source validator on local copies.
For each of the 21 placements of the two NORMAL rows, it accepts exactly
240 of 823543 assignments. The two source ranges are independent of Com
row order. In the original layout it also rejects 7 and 65535 at each
position and accepts each repair.
The [build checks](../tests/integration/tp_routes.cmake) independently
reject duplicate NORMAL and TP bindings.
`SWS_Com_00432` remains partial. Only pre-compile configuration via
`Com_Init(NULL_PTR)` is supported.

C02 exposes the lifecycle through `Com_GetStatus` and
`Com_StatusType`. Tests check the state before initialization, after
failure, after success and after deinitialization.

[External ECU tests](../tests/integration/ecu.cmake) check C03 signal
ownership, row counts and the shortest frame. They reject an empty Tx
I-PDU even when all signals are assigned.
[Unit tests](../tests/unit/Com/test_frame_tx.c) exercise this limit for
both NORMAL and TP. For C04 the external tests compile the
real Com library with 65536 Rx signals or 65532 Rx plus four Tx and
reject one more. These are capacity checks. Runtime tests use small
tables. The same builds switch from 64-byte FD to filtered two-byte
Classical CAN and back. [Object readback](../tests/integration/check_com.c)
checks length and bit position in both Generic and native checker objects.

[Layout tests][layout] cover single-bit booleans, signed and unsigned
8-, 16-, 32- and 64-bit integers, both byte orders and overlapping fields.
C05 updates only complete fields. Frames rejected by CanIf cannot exercise
that branch in Com.
C04 covers IEEE 754 conversion and opaque copies of floats and byte arrays.
The [external signal tables](../tests/integration/com_callbacks.cmake)
reject stale update positions in both directions and a disabled Tx
invalidation with a nonzero scalar. StatusOffset on Classical CAN accepts
a sign-extended −1 and rejects 127. On CAN FD the four-bit FdMode member
accepts a substitute of 15 and rejects 16, even with REPLACE on the group.
`ECUC_Com_00344` stays P pending the complete ComSignal container,
including ARXML references and post-build variants.
C15 limits both to the three value-independent filters. The external
route test checks that a NEVER filter retains the initial wheel byte
while the status byte on the other route changes.
C13 covers dynamic signals and both shadow and array access for normal
I-PDUs. The host checks atomic copies, reception filtering and
[transmit mode selection](../tests/acceptance/test_com_tx_modes.c).
TP group transfers and concurrent target access remain unverified.

C07 now covers all five [transfer properties](bsw-configuration.md#tx-transfer-properties)
on the configured Tx signals and groups (`ECUC_Com_00232`, H).
[NT-12–19 and RET-07–16](com-tx-timing.md#acceptance-contract) cover C12
change detection (`SWS_Com_00734`, H) and single sends (00767, 00768).
TP-26 checks that an equal write preserves the active TP event. C13 covers
group commits with all or selected members (00742, 00743, 00769, 00770
and `ECUC_Com_00560`). The [external ECU](../tests/integration/ecu.cmake)
rejects invalid policies and incomplete selections, checks zero capacity in
both member positions and warns only for reachable repetition sequences.
RET-12 and RET-13 check a veto and the one-tick first window (`SWS_Com_00878`).
RET-14–16 distinguish an idle deadline, a reset DIRECT window, an unchanged
MIXED deadline and recovery after bus-off. NT-15 checks 252 changes across
actual tail lengths 0–63–0. NT-16 and [TRG-03](com-explicit-send.md) exclude
the first and second group references in separate profiles.
`com_layout` and
`tx_invalid_transfer` distinguish empty samples from zero capacity and
check initialization with Det off and on (`SWS_Com_CONSTR_00762`).
These results exclude gateway destinations and generated ARXML bindings.

C07, C12 and C13 cover [MDT, N-Times and Retry](com-tx-timing.md#acceptance-contract)
for normal I-PDUs, including the exclusion of update bits with repetitions.
[Explicit sends](com-explicit-send.md#acceptance-contract) cover TRG-01 through
TRG-16. C12 and C14 pass a temporary CAN_ID_32 item through P04 and L11 to
I11. [META-01–29](com-metadata.md#acceptance-contract) cover configuration,
diagnostics, eight signal and group services and the explicit trigger.
Large Data Path remains open.

`ECUC_Com_10004` is H for the precompile switch. Omission selects off.
A disabled feature rejects nonzero slot counts. META-28 isolates the
target checks for both directions with the native checker still at zero.
With the API on, a fixed-ID signal rejects metadata access and preserves
the output buffers. META-25/26 check pending overrides, stopped requests
and independent Rx and Tx defaults on both buses.
With zero slots, Linux checks the six non-array services and the metadata
trigger in the archive as the switch changes. `host-three` exercises
both array services. NORMAL and buffered TP tests distinguish a one-shot
override, a persistent value and the default across group restarts
(`SWS_Com_00887`, `SWS_Com_00888`, `SWS_Com_00893`).
[TP checks](../tests/integration/cantp/cross.cmake) reject wrong item types,
reversed pairs and missing defaults in each Rx and Tx slot. A valid rebuild
separates the failures. META-29 checks that `Com_Init` and
the route checker reject Tx defaults above 255. On both buses, the Rx
slot keeps its full 16-bit local defaults until reception. The Tx slot
supplies the forward address and CanTp reverses the pair for FC.
Between the one-shot override and the next persistent send, the other
I-PDU uses its own default without a group restart (`SWS_Com_00887`).
DIAG-06 also checks that a borrowed sender keeps its four-byte default
when other handles retain payloads. Both directions reject metadata on
a retained route.
`ECUC_Com_10023` and `ECUC_Com_10024` remain P. The supported CAN and TP
tables contain typed bytes. Checking the full unsigned 64-bit input range
and resolving global PDU item references require ARXML evidence.

C18 [I-PDU callouts (CAL-01–24)](com-callouts.md#acceptance-contract)
cover Rx, Tx and direct pulls. CAL-22 exercises the four permitted
services (00381). CAL-24 checks the nine-byte Tx and twelve-byte Rx
images on one CAN FD loopback.
Cross-check Rx against C05–06 and C14–15, Tx against
C07–08, C10 and C12–15, and pulls against C16. TP-12 covers TP veto handling
(C16). The Large Data Path exclusion (C17) needs separate verification.
CAL-17 separates service calls (00492) from dispatch (00719). CAL-23
checks cross-PDU writes before first dispatch (host policy) and retry (00773).

[Transmission][comtx] takes at most one dispatch snapshot per I-PDU per tick.
`E_OK` from `Com_SendSignal` means the update was accepted. Switching to
`NONE` suspends monitoring when an active alternative exists.
Without repetitions, a late success can end a later timer on the same
I-PDU even when the later submission failed. [Timeout tests][timeout] cover
this ambiguity, rejection and callback ordering.

C10–11 cover Tx deadline events. The
[Retry cases](../tests/acceptance/test_com_retry.c) finish both Command
callbacks before the first `PREFAILED` and continue after a rejected
event (`SWS_Com_00304`). They also exercise an FD group without a user
timeout callback. [TP tests](../tests/unit/Com/tptx/test_tp_tx.c)
check event IDs 1 and 65535, inline and asynchronous success, intermediate
N-Times confirmations and expiry after two of three successes. Both late
results release the old image without another report. `SWS_Com_00909`
is H for each success while the timer runs. A synchronous Dem callback
rewrites STREAM or restarts the group. The next image keeps its update
bit and a restart clears MDT (`SWS_Com_00062`, `SWS_Com_00787`). The
[loopback](../tests/integration/cantp/stack/test_stack.c) separates Rx
and Tx events during assembly, cancellation and recovery, including Rx
monitoring off (`SWS_Com_00907`, `SWS_Com_00908`). It also checks inline
and asynchronous Tx reports without a user ACK table.

`ECUC_Com_10000` is H for default-on cancellation support and explicit
disable. [External TP builds](../tests/integration/tp_routes.cmake) reject
a request with the global switch off or the mapped CanTp capability off.
The [TP-30/31 loopback](com-tp.md#deadlines-and-shutdown) checks late
CTS and CF confirmation with cancellation off and on. Separate events
`0x430` and `0x431` distinguish segmented Classical CAN and FD transfers.
The single-frame route uses `0x604` without cancellation. Each expiry
reports once with no user timeout table. Late success never reports a
pass (`SWS_Com_00304`, `SWS_Com_00909`).
With both senders waiting for CTS, verify two distinct failures on
the same tick in either order. Reverse the start order and verify FD
success on its last valid tick after Classical CAN expires. Disable
Com cancellation on each route in turn, first with both CanTp peers
capable, then with the corresponding `Tc` off. The first case exposes
an unexpected cancellation request (`SWS_Com_00708`).
Repeat both cases with DET off and on for pure TP and two NORMAL routes
per direction.
`ECUC_Com_00709` stays P. CanIf has no NORMAL cancellation service
here and the profile has no Com Rx cancellation binding.
`ECUC_Com_10047` stays P. The [target checks](../tests/integration/dem/limits.cmake)
reject a count macro replaced by an enum and changed Dem keys, including
the last of 65535 symbols. Recovery verifies membership, exclusion of
ID 51 and all six bindings. Production Dem integration is still open.
The [host mapping](bsw-configuration.md#com-timeout-events)
checks resolved IDs and optional membership. DM-13 exercises the FD
group's first reference at 65535. After restart, the group and the battery
expire on the same tick. Rejection of event 1 leaves event 65535 intact.
DM-14 rejects event 65535 instead. It checks the three- and five-tick
periods through their next simultaneous expiry (`SWS_Com_00889`). At the
first FD timeout, the Dem stub refreshes the group shadow before returning
`E_NOT_OK`. All three members must already have their initial values
(`SWS_Com_00513`, `SWS_Com_00744`). The test then checks recovery and a
fresh start after `Com_DeInit` and `Com_Init`. DM-15 refreshes one timer at
a time so both expire at tick 7. After Dem switches which event it
rejects, the FD group expires at ticks 12 and 15 and battery at tick 16.
DM-16 disables VehicleRx monitoring one tick before both deadlines.
BatteryRx preserves the shared period while the FD update still reaches
the application without a Dem report. When monitoring resumes after the
last owner leaves, battery starts at ten ticks and FD waits for an update.
An update at tick 7 and a repeated enable at tick 9 leave both due at
tick 10 (`SWS_Com_00224`, `SWS_Com_00486`, `SWS_Com_00716`).
DM-17 switches monitoring with one to five battery ticks left. Starting
BatteryRx before disabling VehicleRx monitoring keeps the remaining
time. Reversing the order briefly removes the last owner and restarts
the ten-tick first interval (`SWS_Com_00772`). In all 20 cases, Dem
rejects either event 1 or 65535. Both timers keep their periods through
two simultaneous expiries 15 ticks apart.
The [ID sweep](../tests/unit/Com/test_events.c) checks all 65535 nonzero
IDs with monitoring on and off against a single entry (32768), all odd
IDs and the full range. Zero omits the binding in all three cases.
A separate full table with 65536 in its final row must fail validation
before any lookup.
The [initialization tests](../tests/integration/cantp/CMakeLists.txt)
reject gaps, wide aliases, duplicates, reversed order and unused entries
outside 1–65535 with DET off and on.
[External builds](../tests/integration/com_callbacks.cmake) import typed
symbols through `Dem.h`, accept shared references and reject missing symbols,
invalid tables and inconsistent Dem declarations. After removing ID 50,
two consecutive builds reject the stale byte binding. Rebinding the byte
to ID 1 makes the five-entry configuration valid. Increasing the count
to six also requires restoring the missing row. The Rx case repeats
the rejection with 32768 removed, binds the FD group to typed Tx ID 49
and restores 32768 followed by 65535.
Linux [reads back](../tests/integration/check_com.c) every ID and all six
Rx and Tx bindings in both native objects and the Generic object built
with the host ABI, including a backdated change of just the FD array
group event from 47 to 46 and back. With Rx and Tx reporting enabled,
the default ECU binds only 1, 65535 and 50. The Retry variant adds 47,
48 and 49. Returning to the default must clear those three bindings
without removing their IDs from the eligible set.
[B12][B12] covers reporting through a [test double](../tests/support/dem/Dem.h).
The [adapter tests](../tests/integration/com_dem.cmake) check the full
key order and resolve the Com subset against the generated table format.
They reject absent events, SWC ownership, monitor data, internal
debouncing, disabled algorithms, invalid class indices and invalid
thresholds. Unrelated events remain eligible for other modules.
The tests exercise literal ECU directory names and backdated edits.
Linux checks both directions of disagreement between C and the
preprocessor for each debounce switch, including empty class tables.
Battery Rx and Command Tx share ID 1 while ID 50 stays outside the Com
subset. Restoring the sixth binding requires standard reporting for 50.
The [Linux checks](../tests/integration/dem/limits.cmake) use 65535 events
and two class tables of the same size. Only the last class of each kind
is referenced. Both accept index 65534 and reject 65535. A duplicate
final ID also fails. The sparse table is then restored. With only the
target declarations changed, Generic rejects incorrect switches, excess
events and incorrect threshold types. Both the standalone and nested
native checkers must still succeed. Each repair must build.
Reject reversed signedness at equal width and invalid values in the
last referenced class for all six thresholds and steps. Without an
explicit event list, check shared references with either reporting
direction disabled. [Target checks](../config/check_com.cmake) also
reject mismatched time bases, metadata storage and Dem settings even
when each compiler sees a valid count in isolation.
An enum with value 6 or 0 in place of the event count macro must fail.
The [symbol test](../tests/integration/dem/limits.cmake) keeps Com's
numeric ID 65535 and changes only the last Dem key to 65534 on the
target. Generic must reject the mismatch and accept an equivalent typed
ID after repair. Both compilers must retain the original six bindings.
With both metadata counts at zero in the
[IF-only ECU](../tests/integration/ecu.cmake), Generic must reject a
target-only change to the support switch or the addition of either
omitted time base.

Local checks with the independent configurator cover Com deadlines,
metadata, Rx and Tx Dem, TP addressing and the earlier CanSM sample.
A combined ECU uses 1250 µs Rx and 2500 µs Tx periods, two metadata
slots per direction and five Dem events. Check the actual CAN ID on
immediate Classical CAN and deferred FD reception, the default Tx ID
on confirmation, and the reports from each direction.
Halving both time bases doubled the tick counts for five deadlines.
The Rx first and recurring limits of 3600 seconds and a shared Rx and
Tx event were read back from standalone native, nested native and
Generic objects with the host ABI. CI uses independent fixtures.
The production ECU still needs verification of its ARXML references,
time conversion, metadata mapping and Dem behavior.

C09 covers the shortest positive regular interval per Tx I-PDU
(`SWS_Com_00445`, H). The build and `Com_Init` share the calculation.
TX-08 selects the minimum of 13, 3 and 15 ticks for Command and checks
a group without a callback for FdData. The
[TP test](../tests/unit/Com/tptx/test_tp_tx.c) confirms the first request
after five of six ticks. The next request expires at four ticks, the period
of the pending tail. The trigger has a nine-tick period. This also exercises
transfer property independence in `SWS_Com_00481`.
Invalid first intervals fail with DET on and off. The external ECU test
rejects a missing group row and a period on a non-leading member, then
accepts the same reference order with only the group period.
The host requires a common positive first interval for monitored Tx.
`tx_invalid_period` rejects a longer, out-of-range period at `Com_Init`
with DET off and on. The [native and Generic builds](../tests/integration/com_callbacks.cmake)
exercise 16 Rx/Tx time-base combinations. They swap 7/13, 1/2,
999983/1000001 and 200000000/200000001 µs. The last pair permits 18
and 17 ticks respectively. Also check 1/1, 1001/1999 and 1000/2000 µs.
For each direction and interval, the builds accept the largest whole
tick count within 3600 seconds and reject one more tick. The tests then
restore the table.
The 1000/2000 pair also rejects products that would wrap in 32 bits.
Five cases omit one time base or both. Only a direction with
no declared time base accepts `UINT32_MAX` ticks for enabled monitoring.
With a zero recurring interval, both directions ignore that first value.
An [independent check](../tests/unit/Com/tptx/test_tp_deadline.c) divides
the 3600-second budget by each declared period. It compares 612 first
and recurring tick pairs across 17 settings, including a missing period
and a single tick longer than the budget.
The [TP receiver](../tests/unit/Com/test_com_tp.c) takes its three-tick
first interval from LEVEL and four-tick period from STREAM. STATE's
independent two- and three-tick intervals must never shorten either
shared interval (`SWS_Com_00291`, `SWS_Com_00292`). The group also has
its own timer. Repeated enable preserves the count. Re-enabling after
four disabled ticks restarts each first interval. The host cannot
recover original seconds or validate ARXML conversion and variant
selection from ticks alone. `ECUC_Com_00183` and `ECUC_Com_00263` stay P.

[GRP-01 through GRP-19](com-groups.md#acceptance-contract) cover shared groups
and stopped I-PDUs.
[DM-01 through DM-17](../tests/acceptance/test_com_rx_timeout.c)
cover reception deadlines, Rx update bits and a Dem test double. The same
suite verifies immediate and deferred reception notifications.
`Com_InvalidateSignal` and [invalid reception](rx-contract.md) cover
standalone and grouped signals. A member [filter](rx-contract.md#signal-filtering)
miss rejects the whole group.
[Tx update bits](tx-contract.md#transmit-update-bits) cover three clearing
events. `Com_TriggerTransmit` is tested directly at the Com boundary.
[Routed pulls (PULL-01–24)](com-trigger-transmit.md#acceptance-contract)
cover P09, L07, I12 and B17 on mixed single-partition routes.
[Dispatch and pull tests](../tests/acceptance/test_com_pull.c) exercise
C08, C10, C12–16 and C18 together.

[META-11](../tests/acceptance/test_com_trigger.c) checks direct dispatch
after a timeout notification updates dynamic length (C13 `SWS_Com_00832`)
and persistent ID (C14 `SWS_Com_00887`), with and without a temporary ID.
PULL-19 checks routed sampling and a group commit inside the pull hook.

The [TP contract](com-tp.md#acceptance-contract) checks B18 types,
singlecast bindings and storage. Separate ECUs exercise PduR
[reception](../tests/unit/Com/test_com_tp.c) and
[transmission](../tests/unit/Com/tptx/test_tp_tx.c) with DET
on and off. [GRP-12](../tests/acceptance/test_com_groups.c) checks the
three- and seven-tick periods across ownership changes. The
[TP layout test](../tests/unit/Com/tptx/test_tp_deadline.c) checks the minimum across
the sign bit and at `UINT32_MAX`. An external ECU with the old I-PDU
period field fails the build until the period moves to the signal table.

[Last-stop callbacks](com-groups.md#unconfirmed-tx-triggers) cover
user-triggered NORMAL signals, shadow and array group commits, and
buffered TP signals (`SWS_Com_00479`, H). GRP-09–11, GRP-13–18 and TP-32
check configured handles, failure recovery and a different group starting
during notification. [NT-08–09](com-tx-timing.md#acceptance-contract)
separate completion of the sequence from the last frame's origin.
NT-12 and NT-16 check change-based triggers on both buses. MCU interrupt
ordering remains open.

C18 covers [Tx success notifications](com-tx-timing.md#tx-success-notifications)
(`SWS_Com_91016`, H). GRP-16–18 distinguish a busy write, an inline FD
success and recovery from bus-off. GRP-19 drains an old result before
reusing the handle for independent pulls. NT-01, NT-04 and NT-08–14 check
periodic, explicit and N+1 results through 256 confirmations. RET-06,
RET-10–11, CAL-14 and PULL-21 distinguish pure cycles from retired events during
retries, dispatch hooks and routed pulls. TP-21, TP-26–29 and TP-32
cover complete buffered transfers, callback writes, failure and draining.
Together with immediate and deferred Rx checks in DM-01–12 and TP-14,
this supports `SWS_Com_00883` (H) for the configured host signals and
groups. Tx uses immediate processing.
The [C99 caller](../tests/consumer/receiver.c) checks the callback table
and user handles. [External configurations](../tests/integration/ecu.cmake)
reject inconsistent counts, out-of-range indices and misplaced group
bindings. Shrinking the Tx timeout table from 65536 to 65535 slots
rejects index 65535 on two consecutive builds. Linux reads back indices
65535, 65534 and 1 with handle `0x412` from the standalone native, nested
native and Generic objects. [TP-30](com-tp.md#acceptance-contract) also
dispatches the last slot with handle 42.

C18 `ECUC_Com_10001` and C09 `ECUC_Com_10032` are H for the pre-compile
[header selections](bsw-configuration.md#i-pdu-callouts). Native and
Generic builds cover omission, a single file, a collection header,
missing files and changes to nested declarations. Callout names of 1
and 32 bytes pass. An empty name and 33 bytes fail. A 33-byte user
header works. Include each of the four test headers first and twice
in a separate translation unit.
The checker links the direct TX_ERR reference and rejects a missing
definition or an incompatible declaration.

The [consumer](../tests/consumer/CMakeLists.txt) uses the same ECU headers
as Com. Change the descriptor qualifiers on each hook, the Rx ACK
return type or the Tx ACK parameter. Check rejection separately in the
implementation and the binding table. The final link must also reject
each missing function or omitted tables. Seven `three_routes_*` variants
enable each binding alone without either header selector.
[Nulling the final slot](../tests/consumer/reject.c) in each of two hook
and five notification tables leaves Com uninitialized and preserves
the caller's byte with DET off. Configure the consumer with
`-DAOSAR_COM_DEV_ERROR_DETECT=ON` to require the `Com_Init` error
`50 0 1 4` and exit code 70 in all seven cases.
With valid tables, check the zero handle
on Classical CAN reception and invalidation, FD group reception, FD tail
timeouts, resubmission and three FD acknowledgements. Resolving callback
names from ECUC (`ECUC_Com_10036`, G) and checking original file names
before aggregation belong to the configurator.

The [Rx binding regression](../tests/integration/com_callbacks.cmake)
checks all three tables at the same index limit. It rejects an unused
index or handle independently for each service. Together with Tx ACK,
timeout and last-stop checks, this covers the six ordinary notification
kinds. C09 `ECUC_Com_10034` stays P pending the eight Large Data Path
callbacks. C13 `ECUC_Com_00345` and `ECUC_Com_00520` stay P. The host
checks nonempty, disjoint ranges within one I-PDU, shadow and array
access, and ownership by the first reference. TP-14 verifies that an
invalid value in either member invokes the group callback once.
[External ECU tests](../tests/integration/ecu.cmake) compile Com with
65535 groups in each direction separately. They use 65535, 65534 or zero
shadow groups and array access for the rest, including an Rx metadata
snapshot when a shadow exists. Both Rx layouts with array groups enable
65535 bytes of storage so the compiler also checks offset initialization.
They reject 65535 Tx groups plus one Rx group. These tests check build
capacity only. ARXML references and post-build variants remain open.

The [C99 header check](../tests/public_macros.c) verifies all four service
result codes (`SWS_Com_00865`, H). The serial host reserves `COM_BUSY`
without exercising concurrent access.

C19 covers all four development error codes (`SWS_Com_91014`, H).
The [stop tests](../tests/check_stop.cmake) verify module 50, instance 0
and at least one rejection for each of the 35 supported reporting service IDs.
[DIAG-01–03](host-runtime.md#com-diagnostics) check invalid configuration
selection, safe status and main functions, nine paired DET cases and
pending confirmations on Classical CAN and CAN FD. Native and cross
builds reject invalid DET options and inconsistent ECU overrides.
DIAG-05 checks the retry state on `Com_CopyTxData` (`SWS_Com_00693`,
`SWS_COMTYPE_00027`). DET reports `COM_E_PARAM` for an undefined state.
With DET off the copy fails without modifying the unconfirmed window.

The C99 check also verifies both runtime error values. DIAG-04 and TP-21
cover `COM_E_SKIPPED_TRANSMISSION` (`SWS_Com_00863`), report order and
recovery. [DIAG-06/07](host-runtime.md#com-diagnostics) cover
`COM_E_IPDU_LOST` with DET off and on. This gives `SWS_Com_91015` H
for both runtime errors. The [serial IF test](../tests/unit/Com/retained/test_copy.c)
checks alignment, image lifetime and stop before confirmation
(`SWS_Com_00951`–`SWS_Com_00953`). It checks the threshold, completion,
release and failure paths with a copy adapter
([`SWS_Com_00954`–`SWS_Com_00956`][async-copy]). Shared monitoring
restarts at indication even on a veto (`SWS_Com_00715`).
DIAG-07 separates the shared substitute, update-bit timer and
unmonitored field during a delayed copy (`SWS_Com_00875`, `SWS_Com_00396`).
Two monitored fields without update bits share a two-tick first
interval and a four-tick period. At expiry, preserve the zero-first
field's eligibility for delivery if it was still waiting for reception.
If it already expired, a monitoring restart cannot restore the old data
(`SWS_Com_00290`, `SWS_Com_00291`, `SWS_Com_00716`).
Check substitution before notification, PREFAILED after notification
and PREPASSED only for the current monitoring interval (`SWS_Com_00744`,
`SWS_Com_00907`, `SWS_Com_00908`).
A final stop and restart in the hook revoke the old indication even
when the hook returns true (`SWS_Com_00684`).
The hook receives the entire frame. Only the configured prefix is copied.
An oversized dynamic tail cannot replace the previous value
(`SWS_Com_00816`, `SWS_Com_00574`). Check the ACK on a later signal
within the indication and the deferred ACK on the next tick
(`SWS_Com_00300`, `SWS_Com_00301`). With Retry off and on, check
independent pull results, confirmation clearing and both orderings of
inline confirmation and last stop (`SWS_Com_00883`, `SWS_Com_00577`,
`SWS_Com_00787`). The adapter provides no hardware DMA evidence.

C21 gives `SWS_Com_CONSTR_00960` H. The same Rx and Tx layouts with a
valid TP byte budget pass without retention and fail with it.
The [compile checks](../tests/unit/Com/retained/check_config.cmake)
exercise both directions, the DMA threshold and the PduR release binding.
They reject oversubscribed I-PDUs. Ten [initialization cases](../tests/unit/Com/retained/CMakeLists.txt)
check slot counts, order and alignment with DET off and on.
`com_retained_mixed` checks the PduR peer counts against Com at compile
time. Three retained IF inputs and two retained IF outputs plus one TP
route per direction fill all slots. Repeat delayed copying, monitoring
restart and zero first deadlines. Five rejection cases isolate the TP Rx slot, TP Tx source,
retention on either TP route and reversed IF Tx slots.
Post-build selection and ARXML references remain open
(`SWS_Com_00432`, `ECUC_Com_00761`). The
[build checks](../tests/integration/ecu.cmake) separately reject either
retained count and the release binding on the stock CAN paths.
The test peer supplies the lower release service. Production PduR
forwarding (`SWS_PduR_91002`) and the upper large data path
(`SWS_Com_91033`) remain G.

[async-copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=65

- TP-01–04 map to B18, B19, C13, C21 and P08. TP-03 checks fixed layouts
  (CONSTR_00754).
- TP-05–16 map to C05–06, C13–16, C18 and C21. TP-10 checks 00574,
  00575 and 00794. TP-14 checks 00301, 00882 and 00883.
- TP-17–32 and DIAG-04/05 map to B18, C07–16, C18–21 and P08–09.
  TP-30/31 verify C11 (00708) and P09 (00710, 00722, 00700) with a stub.
  Inject refusal for TP-30 and verify a single notification and a readable
  snapshot.
  Without monitoring, the host rejects timeout cancellation even with a
  positive first interval (`ECUC_Com_00709`, P). TP-31 covers active
  cancellation (T01, 00274, 00243, 00255, 00256).

## PduR

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| P01 | H | [SWS_PduR_00334][P01] | Precompile startup and gates |
| P02 | H | [SWS_PduR_00362][P02] | Direct IF reception |
| P03 | H | [SWS_PduR_00406][P03] | Singlecast and confirmation |
| P04 | P | [SWS_PduR_00766][P04] | Route tables and ID domains |
| P05 | P | [SWS_PduR_00824][P05] | Det reporting |
| P06 | G | [SWS_PduR_00615][P06] | Routing path groups |
| P07 | G | [SWS_PduR_00164][P07] | Fan-in, fan-out and gateway |
| P08 | P | [SWS_PduR_00507][P08] | Transport protocol sessions |
| P09 | P | [SWS_PduR_00369][P09] | Pull, cancel and buffer release |
| P10 | G | [SWS_PduR_00341][P10] | Configuration identity and partitions |
| P11 | N | [SWS_PduR_00287][P11] | Zero-cost routing |
| P12 | H | [SWS_PduR_00762][P12] | Header version identifiers |

The [optional NORMAL profiles](bsw-configuration.md#optional-normal-routes)
exercise P02, P03, P04 and P08. [Loopback](../tests/integration/routes/test_routes.c)
uses different N-SDU and callback IDs on both buses. It checks the Com
destination and the single final notification (`SWS_PduR_00766`,
`SWS_PduR_00673`, `SWS_PduR_00301`). [Build checks](../tests/integration/tp_routes.cmake)
reject swapped Rx destinations. Each profile also rejects incorrect LSduR
and PduR confirmations separately. Linux compares six configuration
objects after each map repair and after correcting target-only count
mismatches. `ECUC_Com_00761` and `SWS_CanTp_00147` remain partial.
These C tables do not verify ARXML selection or tool-side validation.

With no NORMAL input, [stop tests](../tests/check_stop.cmake) check the
caller instance and distinguish an offline router from an invalid handle
(`SWS_PduR_00330`, `SWS_PduR_00221`, `SWS_PduR_00824`). See the
[R17.11 record](../bsw/README.md#com-comm-cantp-pdur-dem-nvm-and-det-termination-deviation-misra-c2025-r1711).
With DET off the direct call leaves TP data unchanged. The two bus
profiles use application ACK handles distinct from signal and I-PDU IDs.
The final confirmation must notify before Rx loopback, exactly once
(`SWS_Com_00883`, `SWS_Com_91016`).

[PduR][pdur] validates static paths before enabling routing. Direct
reception preserves length and data. [Transmit tests][pt] distinguish the
immediate lower-layer result from the later confirmation and map the return
handle independently. P05 uses the caller's module ID as the Det instance
on routed calls. Initialization uses a host-specific zero.

P12 headers publish software and specification versions through
`Aosar_Version.h`. The pre-compile tables
cannot switch configurations. Routing groups, queued gateways and
multicast aggregation remain open. Zero-cost mode is off.

Verify disable and re-enable with traffic in flight before adding fan-out.
TP singlecast forwards all five callbacks without buffering. P08 retains
a gap for multicast retry (00871).

## CanTp

The [R26-11 specification][T01] defines 191 CanTp SWS and 66 ECUC IDs
in the main text, including ten interfaces in §8.3. Count each definition
once. Exclude Annex A's inapplicable mapping and Annex B's change history.
This inventory does not assess all of ISO 15765-2 or general BSW rules.

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| T01 | H/P/G | [SWS_CanTp_00208][T01] | Interfaces and lifecycle |
| T02 | H/P | [SWS_CanTp_00079][T02] | Reception and flow control |
| T03 | H | [SWS_CanTp_00086][T03] | Transmission and channels |
| T04 | H/P | [SWS_CanTp_00351][T04] | Frame layout and addressing |
| T05 | H/P | [SWS_CanTp_00164][T05] | Protocol timing |
| T06 | H/P/D/N | [SWS_CanTp_00352][T06] | Diagnostics |
| T07 | H | [SWS_CanTp_00372][T07] | IdsM security events |
| T08 | P/G/N | [SWS_CanTp_00147][T08] | Configuration model and tooling |

[Lifecycle tests](../tests/unit/CanTp/test_lifecycle.c) inject deadlines.
[Frame tests](../tests/integration/cantp/test_frames.c) exercise both
routers, segmented transfers, BS changes, WAIT, cancellation and deadlines.
TP-36 checks that residual STmin and BUSY share N_Cs before N_As starts.
It also checks OVFLW isolation, N_Br and N_Ar on both buses (00122).
CTS and WAIT can use an expired BUSY reservation on the last N_Br tick
(00224, 00341). Physical routes without reverse FC offer valid FFs
(00079) without starting N_Br (00166, P). An OVFLW timeout reports N_Ar
without an upper indication because the FF was refused and no buffer
was granted (00311, P). A new FF at that address still completes after
the late confirmation on both buses. Mark 00318 partial
because [missing FC routes and saturation](cantp.md#reception) prevent
some replies.
[Pending tests](../tests/integration/cantp/test_pending.c) check quotas
on a shared handle under inline and delayed confirmations, nested offers
and lower rejection (00342). Inline OVFLW confirmation can also precede
another channel's CTS or first copy (00248).
[One-way tests](../tests/unit/CanTp/test_endpoints.c) check SF overflow,
FD transfers through 4096 bytes, inline confirmations and STmin.
With either DET setting they reject a disabled direction, invalid timing
and a missing reverse FC for physical multi-frame Rx (ECUC 00259).
The original route survives rejected reinitialization with DET off.
The [cross build](../tests/integration/cantp/cross.cmake)
checks a five-route, two-controller ECU on Linux x86-64 (00147). It rejects
zero N_Cs, disabled FD support on FD routes and a nine-byte FD capacity.
It accepts the corrected table and retains five reverse FC routes with
Rx-only Com. Target-specific variants still need validation.
[Compile checks](../tests/integration/cantp/CMakeLists.txt) reject negative
PduR and LSduR TP counts in `#if` and conflicting direction selections
in C, including reverse FC. Without tables they check both parameter APIs
and zero LSduR TP frame counts at both stages.
[Router probes](../tests/support/cantp_service.h) check linkage, calls
while off and invalid handles (00031, 00293). Check idle cancellation
with either DET setting (00254, 00260).
[TP-39](cantp.md#tp-39-offline-updates-and-nested-reception) verifies
post-build parameter updates while off (00169) and nested Rx indications
on different handles (00214).
The [controlled peer](../tests/integration/cantp/test_pending.c)
checks different-ID Transmit and CancelTransmit in PTX-20 (00212, 00246)
and nested TxConfirmation in PTX-17 (00215). H covers synchronous calls
on the serial host. Variant loading and interrupt concurrency remain open.
TP-36 checks [BS and STmin changes](cantp.md#receive-parameters) (00091)
and lookup across address changes (00338). The read-only build checks
nonzero defaults with the change API disabled.

[Com loopback](../tests/integration/cantp/stack/test_stack.c) and the
controlled peers cover [TP-33–36](cantp.md#acceptance-contract) on the
host. The [ECU tables](../tests/integration/cantp/stack/ecu.c) also run
through the native configuration checker. TP-33 covers T02–03,
TP-34/35 cover T04 and TP-36 joins T01–06, B19, P08–09 and L02–04.
In TP-36, `test_frames.c` verifies local WAIT confirmation and abort
(00223, 00341, 00364, 00373, ECUC_CanTp_00245/00251). The Com loopback
injects peer WAIT to check N_Bs. TP-36 also checks
shared routes (00248, 00094) and same-channel and cross-channel Rx timeout hooks
(00311, 00313, 00362, 00366, 00124). It checks successful cancellation during
active Tx (00243, 00255, 00256) and preserved timeout reports when cancellation
is rejected at expiry (00229, 00361, 00363, 00365). Com loopback checks C21
sessions, C15 update bits (00062, 00577) and I18 inline SF confirmation (00072).

[ADR-01–06](cantp-addressing.md#acceptance-contract) have static checks
for capabilities, address containers, limits and PF in
[test_config](../tests/unit/CanTp/test_config.c). ADR-16 checks shared keys
and [CanIf selection](../tests/integration/cantp/test_frames.c).
It covers both row orders for overlapping prefixes and distinct Extended
FC targets on Classical CAN and CAN FD (00094, 00328). ADR-21 checks
capacity and FDF during channel derivation, native validation and
[initialization](../tests/unit/CanTp/test_lifecycle.c) (00147, ECUC 00305).
[ADR-25](cantp-addressing.md#acceptance-contract) checks the default-on
FD switch, rejects unsupported table settings and exercises a header-only
change in the cross build (ECUC 00305). Keep 00147 partial until the
configuration tool checks the full ECUC model.
Together, ADR-01–20 and ADR-22 cover all five Rx/Tx addressing formats,
physical and functional communication (ECUC 00281/00262, 00250/00270),
and the required N_TA, N_SA and N_AE containers and octet limits
(00139/00255, 00253/00254, 00284/00285). Derivation and initialization
check ID width, static pairs and CAN_ID_32 capability. The native checker
also enforces the host PF rules.
The [TP-35 loopback](cantp.md#tp-35-padding) checks frame fill, short
padding switches and FD rounding (00059, ECUC 00298/00249/00269).
These checks cover handwritten tables, including changes while stopped.
Variant loading and generation, ECUC defaults and PduLength import
(00354) remain outside this profile.
ADR-07–09 cover specific dynamic IDs (ECUC 00302). The
[Com loopback](../tests/integration/cantp/stack/test_stack.c) checks both
formats on both buses, including wrong peers and reverse FC.
`cantp_specific_layout` checks Mixed 29 on Classical CAN and Normal Fixed
on CAN FD alongside generic routes. The
[controlled peer](../tests/integration/cantp/test_pending.c)
checks queued Tx and reverse OVFLW for this pair. The original pairing
also checks deadlines and a shared Normal Fixed handle.

[ADR-10–15](../tests/integration/cantp/test_generic.c) exercise all four
generic formats on both buses at the PduR and LSduR boundaries (ECUC 00303,
SWS 00330–00337, 00124). Check platform items, reverse FC, unchanged N_Cr and
N_Bs on mismatch and restart by frame metadata presence.
ADR-16–20 check shared peer selection, ordered metadata (B19), queued
address replacement after cancellation or N_Bs expiry, SF limits and
short FD receptions. Both Com loopbacks count the final Tx and Rx calls
for each 29-bit format on Classical CAN and CAN FD.

[ADR-23](cantp-addressing.md#acceptance-contract) checks the three handle
ranges independently. For 00035 each Tx row selects one data frame for
SF, FF and CF. Each Rx row selects at most one reverse FC frame. The
frame tests follow both through permuted LSduR slots. ADR-28 verifies
the full 16-bit N-SDU ID range at its upper boundary and rejects
unbound PduR targets. Both buses exercise ID 65535 against a five-route
Com configuration.

ADR-29 rejects duplicate N-SDU IDs, PduR callbacks and LSduR endpoints
within each direction during channel derivation, native validation and
initialization. The [lifecycle test](../tests/unit/CanTp/test_lifecycle.c)
checks the old configuration and Tx deadline after Rx aliases. The
[queued peer](../tests/integration/cantp/test_pending.c) checks Tx aliases
during active Rx and Tx on both buses. The host still lacks symbolic
ID generation, Pdu reference resolution and full ECUC checks. Keep ECUC
00301, 00268, 00241, 00261 and SWS 00147 partial.

[TP-38](cantp.md#tp-38-block-size-and-consecutive-waits) covers BS
(ECUC 00276) and WFTmax (00251) on both buses. The one-way peer counts
CFs to the 255-frame boundary. The frame peer checks the 65535-WAIT
limit and CTS reset. STmin (00252) remains partial because the tables
accept wire codes and do not convert ECUC seconds.

[TP-37](cantp.md#tp-37-channel-ownership-and-unexpected-frames) checks
unexpected frames and shared Rx ownership (00057, 00288). Together with
generic addressing and PTX-19 it checks duplicate IDs with the queue
off and on (00206, 00287). Invalid replacement of a live configuration
preserves the active Tx deadline through the DET hook.
[TP-40](cantp.md#tp-40-sequence-wrap-and-recovery) checks OFF and ON
across invalid initialization, sequence errors and N_Cr expiry (00008)
and verifies all 16 runtime error values (00352). The four-bit SN only
supports a local classification of loss and reordering (00367–00368, P).

[ADR-24](cantp-addressing.md#acceptance-contract) checks incoming FC
selection across Extended and Mixed 11. Cross builds reject ambiguous
Standard data and FC handles. ADR-26 adds outgoing FC prefix checks in
the native validator and Rx-only cross build. The [loopback peer](../tests/integration/cantp/test_pending.c)
distinguishes shared replies on both buses (00094). ADR-27 checks
Standard, Extended and Mixed 11 sharing one input at different PCI
offsets in both row orders. Together with shared Tx confirmations this
covers unambiguous N-PDU reuse on the host (00328). The native checker
rejects overlapping address and PCI ranges, including in the cross build.
ADR-29 also checks spare frame endpoints. [ADR-30](cantp-addressing.md#acceptance-contract)
exercises data and FC through local ID 65535 and checks both PduR callback
directions at 65535 with controlled peers. It compiles CanIf, LSduR and
the ECU checker at the shared handle limit.

[ADR-31](cantp-addressing.md#acceptance-contract) checks the four data
and FC bindings (ECUC 00256, 00259, 00271, 00274) with different frame,
router and confirmation handles on both buses. The native checker rejects
misrouted inputs, outputs and confirmations, including an FC-only return
path. This covers handwritten tables. Generating symbolic IDs (00258,
00273, 00286, 00287), resolving N-PDU and N-SDU references (00257, 00260,
00272, 00275 and 00241, 00261) and complete tool checks (SWS 00147)
remain open.

[ADR-32](cantp-addressing.md#acceptance-contract) separates Rx and Tx
frame numbering for those four bindings. It checks FD capacity (00354),
reverse FC selection and confirmation bounds (00215), including the
OVFLW path (00318). On both buses a failed CTS before or after N_Ar
expiry leaves the sender's original N_Bs deadline intact (00311, 00315,
00316, 00362, 00363). The tests use handwritten frame lengths and
microseconds. EcuC length derivation, conversion from seconds (ECUC
00277, 00264) and the existing exceptions for refused FFs remain open.

[ADR-33](cantp-addressing.md#acceptance-contract) checks separate Rx and
Tx capacities and rejects a stale CanIf output (00147, 00354 and ECUC
00256, 00257, 00274, 00275). All widths exercise RX_DL and delivery
(00350, 00116). At TX_DL 8 the final CF stays at five bytes on either
bus. Larger FD widths exercise rounding from nine to twelve bytes
and exclusion of the three pad bytes (00351, 00116). With BS 2,
zero-length polls, WAIT and CTS follow the available payload space
(00082, 00222, 00224, 00278, 00325, 00341). Both WAITs and both CTS
frames retain BS, STmin and the reversed address (00067, 00332).
Each N_Br expiry with insufficient space reports a runtime error (00364).

[ADR-34](cantp-addressing.md#acceptance-contract) also checks Rx 12
with Tx 64 against CanIf (00147, 00354 and the same four ECUC bindings).
Separate N_Br and N_Ar windows exercise polling and WAIT confirmation
(00166, 00222, 00341, ECUC 00245, 00277). Withhold the second WAIT
confirmation until Rx fails (00311, 00362). A late confirmation leaves
N_Bs running from the first WAIT indication until Tx fails (00315,
00316, 00363, ECUC 00264). These tests use encoded STmin (ECUC 00252)
and microsecond timers. The no-FC and refused-FF exceptions, ECUC
generation and conversion from seconds, and full ISO coverage (00033)
remain open.

[ADR-35](cantp-addressing.md#acceptance-contract) separates the local
WAIT confirmation from its delivery by one N_Br poll (00222, 00341,
ECUC 00245). After the next WAIT times out, a late success or failure
leaves the single Rx failure intact (00311, 00362, ECUC 00277).
N_Bs starts on delivery. Neither the failure callback nor the diagnostic
may precede expiry at six or ten ticks (00315, 00316, 00363, ECUC 00264).
The cross build checks Tx 48 against CanIf with Rx 16 (00147, 00354).

[ADR-36](cantp-addressing.md#acceptance-contract) checks a full N_Bs
after one or two WAIT indications without CTS, including fractional
periods (00315, 00316, 00363, ECUC 00264). Polling and WAIT continue
until the next WAIT goes unconfirmed (00222, 00341, 00364). Both late
results preserve the single N_Ar failure (00311, 00362, ECUC 00277).
The cross build checks Rx 48 with Tx 16 and the one-microsecond
boundary of the peer budget (00147, 00354, ECUC 00245, 00264).
This still uses handwritten frame lengths and timers in microseconds.

[ADR-37](cantp-addressing.md#acceptance-contract) checks that a late
WAIT confirmation after both timeouts leaves each direction with one
failure notification and its original diagnostics (00311, 00315, 00316,
00362, 00363). The cross build checks the peer budget on each Rx route
with and without jitter (ECUC 00245, 00277, 00264) and swaps the 12-
and 32-byte FD capacities (00147, 00354). The six partial requirements
remain open for the unbuffered OVFLW case, ECUC time conversion and
configuration tool checks, including frame length derivation from EcuC.

[ADR-38](cantp-addressing.md#acceptance-contract) extends the delay
by 14 ticks after N_Bs expiry and checks for extra buffer requests
and copies as well as repeated callbacks and diagnostics (00311, 00315,
00316, 00362, 00363, ECUC 00264). The cross build exercises unequal
local timers, strict equality at the peer limit (ECUC 00245, 00277)
and both directions of the 20/24-byte FD pairing (00147, 00354).
The six partial requirements retain the limits described in ADR-37.

[ADR-39](cantp-addressing.md#acceptance-contract) checks every tick
of the delayed WAIT and immediate reuse after either confirmation
result (00311, 00315, 00316, 00362, 00363, ECUC 00264). A second FF
before the late confirmation checks that both results release the FC
handle for the waiting CTS (00215). This is a serial test on one channel.
Configuration tests cover both timer splits on each of five Rx routes
and 1296 peer timeout boundaries (ECUC 00245, 00277). They reject CanIf
output matching neither FD capacity (00147, 00354). These tests extend
host evidence for the same six partial requirements. The ECU tables
remain handwritten.

[ADR-40](cantp-addressing.md#acceptance-contract) checks that STmin
uses part of N_Cs and a BUSY retry can still submit the last CF
(00089, 00167, 00184, ECUC 00252, 00265). N_Cs and N_As each cause
one Tx failure notification (00280, 00310). CF1 restarts N_Cr and
its expiry fails Rx independently (00312, 00313). Check all three
timeout diagnostics (00361, 00365, 00366, ECUC 00263, 00279) and
deny reuse until the late confirmation arrives (00075). Five Tx routes
and 1296 Tx boundary checks extend configuration evidence (00147).
All five partial requirements remain open for ECUC conversion and
configuration tool checks. Host ticks do not measure target timing.

[ADR-41](cantp-addressing.md#acceptance-contract) checks STmin changes,
active reception locks, readback and reuse across addresses (00091,
00303, 00304, 00323, 00338). Two CTS frames retain the configured
parameters (00067). The 100 µs task checks CF timing and completion
(00164, 00300, 00090). The 0x7F and 0x80 comparison, the last N_Cs
tick and the local N_Cr limit, including products wider than 32 bits,
add evidence for 00033, 00147 and ECUC 00240, 00252, 00265, 00279.
These six remain partial pending broader ISO coverage, ECUC time
conversion and configuration tool validation.

[ADR-42](cantp-addressing.md#acceptance-contract) delays the second
CTS while keeping both outgoing grants consistent (00067). It checks
the remaining STmin, Tx retries without Rx polls or payload progress,
and successful completion (00164, 00300, 00167, 00184, 00090), then
independent N_Cs and N_Cr failures and diagnostics (00280, 00312,
00313, 00365, 00366). The reserved-code
fallback and separate local and peer budgets extend host evidence for
00033, 00147 and ECUC 00240, 00252, 00263, 00265, 00279. These seven
remain partial. The tests use handwritten microsecond values and
serial ticks without ECUC import or target timing measurements.

[ADR-43](cantp-addressing.md#acceptance-contract) separates CTS
confirmation and delivery (00067, 00164, 00300, 00312). It checks the
last retry and successful resumption (00089, 00090, 00167, 00184),
N_Cs and N_Cr expiry (00280, 00313, 00365, 00366) and the fresh N_As
deadline, held handle and late confirmations (00075, 00310, 00361).
Losing the second CTS exercises N_Ar and N_Bs after CF1 (00311,
00315, 00316, 00362, 00363, ECUC 00277, 00264). The remaining gap
and per-route cross builds extend the seven partial entries in ADR-42.
Those seven, 00311 and ECUC 00277 and 00264 remain partial. The
no-buffer OVFLW exception still applies. Full ISO coverage, ECUC
conversion and target timing remain open.

[ADR-44](cantp-addressing.md#acceptance-contract) checks the last
valid CTS and ignores one delivered after N_Bs expiry while Rx is
still active (00057, 00067, 00312, 00313, 00315, 00316, 00363, 00366).
It repeats the CF retry, expiry, late result and recovery checks with
one tick left on N_Bs at delivery (00075, 00089, 00090, 00164, 00167,
00184, 00280, 00300, 00310, 00361, 00365). A separate unconfirmed CTS
checks N_Ar failure and a late result after both failures (00311, 00362).
These cases and the per-route cross builds extend the ten partial
entries from ADR-43 without changing their status.

[ADR-45](cantp-addressing.md#acceptance-contract) checks an inline CTS
between the two failure notifications on the expiry tick (00057, 00312,
00313, 00315, 00316, 00363, 00366). Backdated inputs exercise channel
derivation (00289), the read switch and FD support (ECUC 00300, 00305).
The native library exports the read service only when enabled.
Building CanTp before validation still rejects both invalid inputs.
Building PduR after validation checks routing with Tx IDs 4 and 65535.
These cases and the serial timing checks extend 00033, 00147 and ECUC
00240, 00264, 00265, 00268, 00279. All seven stay partial pending
broader ISO coverage, configuration tooling and target timing evidence.

[ADR-46](cantp-addressing.md#acceptance-contract) separates Rx and Tx
IDs on one channel. Both cancellation orders exercise independent
termination and failure notifications (00255, 00256, 00263). The Rx
parameter lock ends with reception (00303, 00304). The cross build
checks each ID against its own limit and recovers from a one-sided
error. These handwritten tables extend 00147 and ECUC 00301, 00268.
All three stay partial pending automatic ID assignment, reference
resolution and consistency checks in the configuration tool.

[ADR-47](cantp-addressing.md#acceptance-contract) checks both cancellation
orders with six Rx/Tx ID pairs (00255, 00256, 00263). It tests BS writes,
reads and locking across cancellation and restart (00302, 00323, 00303,
00304). The next reception advertises BS 3 and renews the grant after
exactly three CFs (00278, ECUC 00276). Repeated rejection and readback
of both linked tables after recovery extend 00147 and ECUC 00301, 00268
for eight capacity pairs. The three tooling gaps above remain open.

[ADR-48](cantp-addressing.md#acceptance-contract) checks constant BS
and STmin across two full blocks and suppresses a grant on a final
block boundary (00067, 00278, ECUC 00276). It distinguishes cancellation
before and during the last CF wait (00263, 00262) and checks BS changes,
locking and readback (00302–00304, 00323). A second Mixed 29 address
exercises metadata, reverse FC and parameter reuse (00331, 00332, 00338).
Repairing just the ID with the smaller count still in force extends
00147 and ECUC 00301, 00268. Handwritten tables leave these three partial.

[ADR-49](cantp-addressing.md#acceptance-contract) checks cancellation
on either side of the final CTS confirmation (00261–00263, 00312),
including BS readback after a late confirmation (00302–00304, 00323).
On a second generic address, the updated BS 2 appears in both grants
and causes renewal after CF2 (00338). A distinct payload marker
detects a copy from the PCI. CF6/CF7 and one-byte tails check delivery
(00067, 00224, 00269, 00278, 00332, ECUC 00276).
Five more capacity pairs exercise 00147 and ECUC 00301, 00268.
The host checks bounds and uniqueness. Configuration tool checks,
automatic ID assignment and symbolic name generation remain open.

[ADR-50](cantp-addressing.md#acceptance-contract) checks one-byte
endings on CF6 and CF7, reverse grants and BS reuse after cancellation
(00067, 00224, 00261–00263, 00269, 00278, 00302–00304, 00323, 00332,
ECUC 00276). The third CTS separates N_Ar from N_Cr (00311–00313,
00362, 00366). The runtime error classification for RX_COM retains
the 00229 deviation. The OVFLW case without an upper buffer keeps
00311 partial. ECUC 00277 and 00279 still need seconds conversion.
Occupied IDs and repairs across bitmap groups extend 00147 and ECUC
00301 and 00268. The configuration tool and generated symbols remain
open for these three items.

[ADR-51](cantp-addressing.md#acceptance-contract) checks cancellation
and final CF delivery one tick before the relevant deadline (00261–00263,
00269, 00312). It checks the BS lock and reuse on a second address
(00302–00304, 00323, 00338), including reverse grants and the block
boundary (00067, 00224, 00278, 00332, ECUC 00276). Both CF7 lengths
exercise timeout recovery (00311–00313, 00362, 00366, ECUC 00277,
00279) with the same 00229 deviation. Sparse occupied IDs and full
table readback extend 00147 and ECUC 00301 and 00268. The six partial
items retain the limits described in ADR-50.

[ADR-52](cantp-addressing.md#acceptance-contract) extends ADR-51 with
staggered CFs (00262, 00269, 00312) and successful or failed CTS
confirmations after cancellation or timeout (00084, 00215, 00261,
00263, 00311–00313, 00362, 00366, ECUC 00277 and 00279). Check the
BS lock, reuse and reverse grants (00067, 00224, 00278, 00302–00304,
00323, 00332, 00338, ECUC 00276). Keep the 00229 deviation. The last
bitmap group and callback readback extend 00147 and ECUC 00301 and
00268. The six partial items still need evidence for OVFLW without
an upper buffer, seconds conversion or configuration tool output.

[ADR-53](cantp-addressing.md#acceptance-contract) checks CF5 renewal,
final CF6 delivery or expiry and the order of diagnostics (00262, 00269,
00312–00313, 00366, ECUC 00279). Cancellation and N_Ar expiry precede
late CTS results (00084, 00215, 00261, 00263, 00311, 00362, ECUC 00277).
Immediate reuse checks BS, addressing and the next block (00067, 00224,
00278, 00302–00304, 00323, 00332, 00338, ECUC 00276). Keep the 00229
deviation. Unsorted high IDs extend 00147 and ECUC 00301 and 00268.
The six partial items retain the limits described in ADR-52.

[ADR-54](cantp-addressing.md#acceptance-contract) extends the ADR-53
traces to missing non-final CF6, all live CF5 spacings and both CTS
results after 2, 7 and 255 ticks. The additional host evidence for
00311 and ECUC 00277/00279 covers CTS and integer timer settings.
OVFLW without an upper buffer and conversion from ECUC seconds remain
open. Descending IDs across word and group boundaries strengthen
00147 and ECUC 00301/00268. Tool-generated IDs and configuration
validation remain partial. The 00229 deviation still applies.

[ADR-55](cantp-addressing.md#acceptance-contract) checks independent
CF gaps and cancellation with two CFs left (00261–00263, 00312–00313,
00366, ECUC 00279). After late CTS confirmation, both addresses
exercise the ADR-54 BS and delivery checks, including reuse after
N_Ar expiry (00215, 00311, 00338, 00362, ECUC 00277). Distinct markers
check that each CF supplies fresh data on reuse (00269). Two more
descending ID pairs extend 00147 and ECUC 00301/00268. The six
partial items and the 00229 deviation retain their ADR-54 limits.

[ADR-56](cantp-addressing.md#acceptance-contract) checks CF7 expiry
(00262, 00312–00313, 00366, ECUC 00279), cancellation on both reused
addresses (00261–00263, 00338) and fixed BS (ECUC 00276, 00299, 00300).
OVFLW failure before and after N_Ar expiry extends 00311, 00318,
00362, 00370 and ECUC 00277. Retain the 00229 deviation. The no-buffer
notification policy, missing FC routes and queue saturation still
limit coverage. The additional ID orders extend 00147 and
ECUC 00301/00268. Conversion from ECUC seconds and tool-generated
configuration remain outside the seven partial items' host evidence.

[ADR-57](cantp-addressing.md#acceptance-contract) extends CF7 expiry
to same-tick reuse on either address (00312–00313, 00366, ECUC 00279)
and repeats cancellation with fixed BS 1 (00261–00263, 00338).
The OVFLW cases distinguish the old N_Ar from the replacement FF's
N_Br even when both expire together (00166, 00311, 00318, 00362,
00364, 00370, ECUC 00245/00277). The loopback checks deadlines.
It cannot establish whether the timer starts before the upper call.
The ID orders extend 00147 and ECUC 00301/00268. Nine items remain
partial due to missing FC routes, the no-buffer notification policy,
queue capacity, ECUC seconds conversion or configuration tooling.
The 00229 diagnostic deviation remains.

[ADR-58](cantp-addressing.md#acceptance-contract) extends CTS callbacks
and first reuse on the CF7 expiry tick (00215, 00261–00263, 00312–00313,
00338, 00366, ECUC 00279). The [loopback](../tests/integration/cantp/stack/test_stack.c)
checks N_Br polls during OVFLW contention (00222) and separates the two
deadlines (00166, 00311, 00318, 00362, 00364, 00370, ECUC 00245/00277).
The two new ID pairs extend 00147 and ECUC 00301/00268. The nine
partial items and the 00229 deviation retain ADR-57's limits. The poll
recorder observes Com calls without inspecting private timers.
For a replacement FF at tick 2 it also checks that the tick before
CTS confirmation and the tick after it add no polls (00222, 00312).

[ADR-59](cantp-addressing.md#acceptance-contract) checks N_Br and N_Cr
at [upper callback entry](../tests/integration/cantp/test_frames.c)
(00166, 00312, ECUC 00279). The [OVFLW loopback](cantp.md) separates
the two deadlines, per-tick polls and diagnostic order (00222, 00311,
00318, 00362, 00364, 00370, ECUC 00245/00277). The descending ID checks
extend 00147 and ECUC 00301/00268. Keep 00166 partial because physical
routes without reverse FC still offer an FF without starting N_Br.
The other eight partial items and the 00229 deviation retain ADR-58's
limits.

[ADR-60](cantp-addressing.md#acceptance-contract) distinguishes a
second full block from the end of a message at CF4 (00166, 00312,
ECUC 00279). The [eight budgets](cantp.md) exercise OVFLW expiry,
polling and recovery (00222, 00311, 00318, 00362, 00364, 00370,
ECUC 00245/00277). Two more descending ID pairs exercise 00147 and
ECUC 00301/00268. These tests leave ECUC generation,
time conversion, finite reply capacity and routes without reverse FC
open. An OVFLW timeout without an upper buffer still has no upper
notification. Keep the nine partial ratings and the 00229 deviation.
The [failure probe](../tests/integration/cantp/stack/check_sweep.cmake)
checks host fixture cleanup and output isolation only.

[ADR-61](cantp-addressing.md#acceptance-contract) extends the
[callback checks](../tests/integration/cantp/test_frames.c) through
CF15 (00166, 00312, ECUC 00279). The [loopback](cantp.md) covers
all 16 pairs of one to four ticks for polling, OVFLW confirmation,
diagnostics and recovery (00222, 00311, 00318, 00362, 00364, 00370,
ECUC 00245/00277). The [ascending IDs](bsw-configuration.md) extend
00147 and ECUC 00301/00268. The nine partial ratings and the 00229
deviation retain the limits above.

[ADR-62](cantp-addressing.md#acceptance-contract) checks the timer
at every [copy](../tests/integration/cantp/test_frames.c) through
CF16 (00166, 00312, ECUC 00279). The [two OVFLW endpoint grids](cantp.md)
extend 00222, 00311, 00318, 00362, 00364, 00370 and ECUC 00245/00277.
The [descending ID pairs](bsw-configuration.md) extend 00147 and
ECUC 00301/00268. The nine partial ratings and the 00229 deviation
keep the limits above.

[ADR-63](cantp-addressing.md#acceptance-contract) exchanges the
two local N_Br values in the [callback tests](../tests/integration/cantp/test_frames.c)
(00166, 00312, ECUC 00279). [Mixed timer endpoints](cantp.md)
extend 00222, 00311, 00318, 00362, 00364, 00370 and ECUC 00245/00277.
[Ascending sparse IDs](bsw-configuration.md) extend 00147 and ECUC
00301/00268. The nine partial ratings and the 00229 deviation
retain the same limits.

[ADR-64](cantp-addressing.md#acceptance-contract) covers both FD
waits at every length in both N_Br orders (00166, 00312, ECUC
00279). [Inner timer values](cantp.md) exercise polling, timeout
order and recovery (00222, 00311, 00318, 00362, 00364, 00370,
ECUC 00245/00277). [Two more bitmap boundaries](bsw-configuration.md)
extend 00147 and ECUC 00301/00268. The nine partial ratings and
the 00229 deviation remain unchanged.

[ADR-65](cantp-addressing.md#acceptance-contract) checks N_Cr
before CF arrival and the timer at each upper callback under
alternating FD waits (00166, 00312, ECUC 00279). [Matching inner
endpoints](cantp.md) extend polling, timeout and recovery checks
(00222, 00311, 00318, 00362, 00364, 00370, ECUC 00245/00277).
[Reversed ID pairs](bsw-configuration.md) extend 00147 and ECUC
00301/00268. The nine partial ratings and 00229 deviation remain.

[ADR-66](cantp-addressing.md#acceptance-contract) checks the full
N_Cr before an immediate FD CF and the timer at callback entry
(00166, 00312, ECUC 00279). [Midpoint offsets](cantp.md) extend
OVFLW polling, timeout diagnostics and recovery (00222, 00311,
00318, 00362, 00364, 00370, ECUC 00245/00277). [Two more sparse
ID pairs](bsw-configuration.md) exercise rejection and repair
(00147, ECUC 00301/00268). The nine partial ratings and the
00229 deviation remain.

[ADR-67](cantp-addressing.md#acceptance-contract) checks the remaining
N_Cr and timer state at callback entry for independent Classical CAN
and FD waits (00166, 00312, ECUC 00279). [Equal offsets](cantp.md)
exercise OVFLW polling, diagnostics and recovery (00222, 00311,
00318, 00362, 00364, 00370, ECUC 00245/00277). [Ascending sparse
IDs](bsw-configuration.md) cover rejection, repair and PduR Rx
destination readback (00147, ECUC 00301/00268). Reverse FC availability,
upper buffer ownership, reply resources and ECUC tooling still limit
the evidence. Nine rows stay partial and the 00229 deviation remains.

[ADR-68](cantp-addressing.md#acceptance-contract) checks independent
[receive deadlines](cantp.md) before delivery, on reload and on expiry
(00166, 00312, 00313, 00366, ECUC 00245/00279). Check the PduR failure
before Det and preserve the received prefix through a late CF.
[Sparse ID repair and PduR readback](bsw-configuration.md) distinguish
reused target objects from new mapping errors and cover configuration checks,
N-SDU IDs and the host bindings for PDU references (00147, ECUC
00301/00268 and 00241/00261). The tests exercise the Rx destination,
singlecast Tx confirmation and Rx metadata requirement (PduR 00673,
00301 and 00828). A flag alone cannot establish ECUC metadata type
compatibility. Eight CanTp rows remain partial. Automatic IDs,
reference resolution, seconds conversion and routes without reverse
FC are still outside this evidence. The 00229 deviation remains.

[ADR-69](cantp-addressing.md#acceptance-contract) extends those
same rows. Check both N_Br starts and both N_Cr deadlines while
[Classic and FD receptions overlap](cantp.md). A late CF must leave
the other channel's deadline intact. The
[two build groups](bsw-configuration.md) retain sparse ID recovery
and reverse both ADR-68 pairs. Test ten swaps in each PduR table
and each of five Rx flags in isolation.
These are serial host checks on handwritten tables. The eight P
ratings and the 00229 deviation are unchanged.

[ADR-70](cantp-addressing.md#acceptance-contract) adds
[separate Com buffers](cantp.md) for Classic and FD. Check N_Br at
the Classic block boundary, N_Cr within the FD block and each final
result, including success after the other route times out. Rotating
the [PduR maps](bsw-configuration.md) keeps all five IDs unique but
changes the endpoints. This extends the same host evidence. ECUC
references, automatic ID assignment and conversion from seconds
still require configuration tool support. Ratings stay unchanged.

[ADR-71](cantp-addressing.md#acceptance-contract) checks
[late CF1 and CF2](cantp.md) on overlapping Classic and FD routes
(00057, 00166, 00312, 00313, 00366 and ECUC 00245/00279). It also
checks FF offers and release before the failure indication on
physical SF-only routes (00079, 00081, 00084, 00318 and ECUC 00259).
Without reverse FC, N_Br stays inactive even with nonzero settings
and the host cannot send OVFLW. Check [IdsM events](cantp-security-events.md)
at N_Cr expiry (00375) and silence on local FF rejection and SF
recovery (00377, 00383). Keep 00166 and 00318 partial and retain
the 00229 deviation.

[ADR-72](cantp-addressing.md#acceptance-contract) adds
[same-tick reuse and repeated CF2](cantp.md) on Classic and Mixed 29
(00057, 00079, 00084, 00330, 00331 and ECUC 00256). Check timer starts,
failure indications and subsequent reports (00166, 00312, 00313,
00366, 00375 and the existing 00229 deviation). CFs after release must
not cause sequence reports (00367, 00368, 00376). These negative cases
cannot distinguish a dropped CF from a delayed one in a live session.

Check both rows against STmin and peer timing limits (00147 and ECUC
00245/00252/00277/00279). Read back BS and STmin on both N-SDUs after
each rejection (00323). Check handle release on SF failure and require
the next SF to wait for its own confirmation (00076, 00090, 00215, 00355
and ECUC 00286). Keep all ten partial ratings.
The no-FC exception remains, and the host checks neither ECUC import
nor generation of symbolic handles.

[ADR-73](cantp-addressing.md#acceptance-contract) extends the ADR-72
checks to late CFs on either side of SF reuse, staggered CF1s and
both orders of the live N_Cr budgets. Rejecting a table must preserve
both BS and STmin values and the original deadlines. The Tx checks
cover FF, CF1 and CF2 failures before N_As expires (00076, 00215,
00355 and ECUC 00263/00286), then one successful SF (00090).
The eleven partial ratings include the host check of a 2 ms N_As.
ECUC timing conversion and target scheduling remain unverified.

[ADR-74](cantp-addressing.md#acceptance-contract) counts actual frame
injections before and after SF reuse to distinguish the three replay
orders for ignored CFs (00057). It extends the ADR-73 checks to every
live CF1 gap and each joint CF2 wait tick before the first timeout.
These are [host timing checks](cantp.md) for the same
eleven partial requirements. The added Tx evidence traces the bytes
supplied for each segment (00086, 00298), one failure confirmation to
the upper layer (00205) and a fresh SF with a null CopyTxData retry
pointer (00272). The 00229 deviation remains in force.

[ADR-75](cantp-addressing.md#acceptance-contract) checks independent
channels (00122) through CF1 gaps of up to four ticks and joint N_Cr
expiry (00312, 00313, 00366, 00375). At the Classic block boundary,
check N_Br inside the copy callback (00166). At [317 live points](cantp.md),
reject invalid timing without changing either deadline, BS or STmin
(00323, 00147, ECUC 00245/00252/00277/00279). Late CF2s must
produce no extra notification or sequence error (00057, 00084,
00367/00368, 00376). Swapping N_As checks each confirmation handle
through failure and a fresh SF (00355, 00205, 00090, ECUC 00263/00286).
The ten affected P ratings remain partial. Host tests cannot establish
ECUC conversion or target scheduling. The no-FC exception to 00166,
ambiguous sequence errors and the 00229 deviation remain open.

[ADR-76](cantp-addressing.md#acceptance-contract) adds 34 last-tick
completions. A late CF2 must leave the other route's N_Cr and data
intact. Repeating both final frames must not add indications or
diagnostics (00057, 00084, 00122, 00312, 00313, 00366–00368, 00375,
00376). At 149 joint expiry points, [Tx row checks](cantp.md) cover
zero budgets and separate rounding of N_Cs and N_As (00147, ECUC
00265/00263). The original Rx parameters and deadlines must survive
each rejection. The 78 delay pairs check each handle through failure
and fresh SF success (00205, 00355, 00090, ECUC 00286). These checks
add host evidence for the ten ADR-75 partial requirements and ECUC
00265. All eleven stay partial and the 00229 deviation remains open.

[ADR-77](cantp-addressing.md#acceptance-contract) adds 454 last-tick
finishes, including 66 with reversed expiry order. Check the original
N_Cr, late CF2 isolation and diagnostics (00122, 00312, 00313, 00366,
00367/00368, 00375/00376). Change BS and STmin before both FFs, verify
the grants and read the live values after rejection (00302, 00303,
00323, 00067, 00278). At 317 points [check both Tx rows](cantp.md)
with jitter on each timer (00147, ECUC 00263/00265). In 60 cases
the next SF times out (00205, 00310, 00361). Reject a new request
on that handle until late confirmation, then reuse it immediately
(00075, 00090, ECUC 00286). The same eleven P ratings remain open
for the no-FC exception, ambiguous CF errors, ECUC conversion and
tool generation. Retain the 00229 deviation.

[Optional permutations](bsw-configuration.md) extend the ADR-70
binding checks for 00147, ECUC 00301/00268 and 00241/00261, and
PduR 00673, 00301 and 00828. They reorder Com IDs with the Rx
metadata flags fixed. The default group flips each flag. Metadata
type compatibility still needs configuration tooling. The ten
affected CanTp P ratings stay partial.

[TP-41](cantp.md#tp-41-public-configuration-and-channel-timing) checks
the public configuration type (00340), private channel and implementation
types (00285, 00296) and table-driven channel timing (00286). The public
caller can pass the configuration without seeing its fields. Tests use
microseconds for N_Bs. ECUC seconds conversion remains open (ECUC 00264).

[TP-42](cantp.md#tp-42-task-period-and-deadline-rounding) covers the
serial task with a simulated timer and checks all six deadlines and STmin
on both buses (00164, 00300). A declared task period constrains table
selection in the native checker, cross build and initialization. Keep
ECUC 00240 and the timing parameters partial until seconds conversion
is supported. Target scheduling and jitter remain unmeasured.

[TP-43](cantp.md#tp-43-extended-first-frame-lengths) checks 32-bit
FF_DL, BS zero at N_Br expiry and the lifetime of an unconfirmed OVFLW
on both buses. ISO coverage and ECUC frame length derivation remain
partial (00033, 00354). The no-FC, reply capacity and upper buffer
exceptions still apply (00166, 00318, 00311). Checking full Rx and Tx
lengths in C covers part of 00147 and ECUC 00241 and 00261. Resolving
Pdu references and converting ECUC time values (00245, 00277) remain open.

[TP-44](cantp.md#tp-44-timing-budgets-and-sequence-errors) checks wide
timing calculations, STmin and rejection before replacing active tables
(00147, ECUC 00240, 00245, 00252, 00263–00265, 00277, 00279). Rejected
tables preserve N_Ar and N_Cr on an accepted reception (00311, 00313).
The exception for OVFLW without an upper grant remains. The host
checks C tables and wire codes. ECUC input conversion remains open.
Testing every wrong SN on both sides of wrap checks the diagnostic
boundary without identifying the physical cause (00367–00368, P).

[PTX-01–20](cantp-pending-tx.md#acceptance-contract) cover T01 and T03
with both values of ECUC_CanTp_00330. With queueing off, `test_retry`
checks busy-channel rejection (00123, 00389). With it on, controlled
peers and Com loopback check admission, address retention, dispatch
and cancellation (00384–00388, 00254–00256).
PTX-16 checks a shared handle in both channel orders, including CTS,
the final N_Br poll after WAIT and N_Cs expiry (T02, T05, T06).
PTX-19 and the PduR cancellation test cover both static CanTpTc settings
per Tx N-SDU (00242, ECUC 00282). Evidence covers handwritten pre-compile
tables. ECUC generation remains outside this profile.

### Limits of the evidence

- Serial tests cannot verify interrupt callbacks (00235–00236).
- For timeout aborts, [diagnostics](cantp.md#timing-and-diagnostics)
  follow runtime table 00352. D records the difference from the development
  error wording of 00229.
- Frame tests pass a null `PduInfoPtr` to `CanTp_Transmit` (00321) and
  `CanTp_RxIndication` (00322). With DET on, they check the service ID
  and pointer error.
  With DET off, they verify rejection and reuse of the same route.
- [SEV-01–04](cantp-security-events.md#acceptance-contract) check all ten
  bindings and the six IdsM arguments. SEV-05–09 verify the local WAIT
  limit, N_Ar and N_Cr expiry and wrong sequence numbers on both buses.
  SEV-10–12 check peer overflow, reserved flow statuses and N_Bs expiry
  after FF and at block boundaries. SEV-13–17 check same-address arrivals,
  SF and last CF padding, and functional FF rejection. Shared Rx tests
  verify Det before optional IdsM reporting (00345, 00093, 00381, 00383)
  without changing CTS or N_Cr. Both buses exercise unexpected short
  SFs and wrong-SN short final CFs (00376, 00380–00382), including
  one failure indication per aborted reception. SEV-18–20 check FC
  event selection, simultaneous channel timeouts and promotion and
  cancellation in the [queue tests](../tests/integration/cantp/test_pending.c).
  Section 7.4.3 lists no production errors (00291, N).
- [Configuration tests](../tests/unit/CanTp/test_config.c) check Rx frame
  sharing across channels (00248) and the single-frame limit for functional
  addressing (00092). The [native tool](../config/derive_cantp.c) derives
  the channel count from both directions (00289). The Com loopback checks
  the compiled value on both buses. The
  [cross build](../tests/integration/cantp/cross.cmake) checks the target
  object after a route changes in a header or a separate ECU source file.
  It rejects gaps, excess channels and literal counts. Network import
  (00146) and Rx/Tx symbol generation (ECUC 00301/00268) remain open.
  The loadable configuration limit (ECUC 00304, N) does not apply here.

## LSduR

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| L01 | H | [CP_SWS_LSduR_91006][L01] | Single state machine and startup |
| L02 | H | [CP_SWS_LSduR_91011][L02] | Receive without length checks |
| L03 | H | [CP_SWS_LSduR_91009][L03] | Direct transmit and result |
| L04 | P | [CP_SWS_LSduR_00006][L04] | Path mapping and generation |
| L05 | P | [CP_SWS_LSduR_00004][L05] | Caller ID and errors |
| L06 | G | [CP_SWS_LSduR_00010][L06] | Fan-in and multicast |
| L07 | P | [CP_SWS_LSduR_91020][L07] | Cancel, pull and release |
| L08 | G | [CP_SWS_LSduR_91008][L08] | Configuration ID and partitions |
| L09 | N | [CP_SWS_LSduR_00024][L09] | Zero-cost routing |
| L10 | H | [CP_SWS_LSduR_00003][L10] | Header version identifiers |
| L11 | P | [CP_SWS_LSduR_00009][L11] | Metadata and CDD validation |
| L12 | P | [CP_SWS_LSduR_00001][L12] | Module contracts |

For L02–L04, `external_tp_routes` exercises the first TP slot with no
NORMAL prefix, then varies the prefix in each direction. It checks data,
reverse FC and confirmation handles (`CP_SWS_LSduR_91011`,
`CP_SWS_LSduR_00006`, `CP_SWS_LSduR_00016`, draft). Native and Linux
Generic builds reject inconsistent counts, misrouted FC and a pull
configuration with no LSduR callback (`SWS_CANIF_00885`).

L08 tests use a null configuration pointer. The opaque type alone
does not establish post-build support.

The R26-11 [LSduR specification][lspec] marks key routing requirements
as draft. [LSduR][lsdur] separates CanIf, PduR and CanTp entry points. It maps
handles in both directions and forwards the payload without inspecting its
length. [Integration tests][lp] exercise the receive chain. Transmit failure
and success follow the configured return path without a second pending queue.

L10 shares the P12 version definitions. An opaque configuration pointer does
not provide post-build updates. The tables assume one destination and
fixed peers. The host checks Rx and Tx metadata compatibility end to end.
CDD naming remains open.
Zero-cost mode is off. Transport sessions belong to the PduR assessment.

For multiple destinations, check mixed acceptance, completion ownership
and exactly one upstream result. For pull transmission, enforce the
intra-partition restriction before enabling a route.

## CanIf

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| I01 | H | [SWS_CANIF_00001][I01] | Initialization and channel gate |
| I02 | P | [SWS_CANIF_00008][I02] | PDU modes and controller state |
| I03 | H | [SWS_CANIF_00006][I03] | Standard ID and HRH filtering |
| I04 | H | [SWS_CANIF_00026][I04] | Minimum and actual Rx length |
| I05 | H | [ECUC_CanIf_00598][I05] | Masks, ranges and extended IDs |
| I06 | H | [SWS_CANIF_00005][I06] | Direct writes and Tx length |
| I07 | H | [SWS_CANIF_00007][I07] | Confirmation and stop handling |
| I08 | H | [SWS_CANIF_00003][I08] | Mode requests, getters and bus-off |
| I09 | P | [SWS_CANIF_91006][I09] | Static configuration and errors |
| I10 | N | [SWS_CANIF_00063][I10] | Buffering and truncation |
| I11 | P | [SWS_CANIF_00194][I11] | Readback, polling and dynamic ID |
| I12 | P | [SWS_CANIF_00883][I12] | Pull, zero copy and CAN XL |
| I13 | G | [SWS_CANIF_00287][I13] | Transceiver, wakeup and PN |
| I14 | G | [SWS_CANIF_91001][I14] | Error state and counters |
| I15 | G | [SWS_CANIF_91005][I15] | Bus mirroring and timestamps |
| I16 | G | [SWS_CanIf_91019][I16] | CANsec control and notifications |
| I17 | H | [SWS_CANIF_00711][I17] | Mode notification forwarding |
| I18 | H | [SWS_CANIF_00072][I18] | Simulated transmission |
| I19 | H | [SWS_CANIF_00867][I19] | Baud rate selection |

I08 checks invalid controller IDs in `CanIf_GetPduMode` with the Det
`pdu-ctrl-id` case. I19 gives `SWS_CANIF_00869` H. With physical IDs
0 and 9, the [network tests](../tests/integration/networks/test_networks.c)
pass ID 1 to `CanIf_SetBaudrate`. Check Det module 60, instance 0,
service 39 and error 15 with detection enabled and `E_NOT_OK` otherwise.
I03 also distinguishes an unknown controller from a valid HRH on the
wrong controller.

I09 covers the projected controller IDs and driver, HRH and HTH
references (`ECUC_CanIf_00647`, `ECUC_CanIf_00636`,
`ECUC_CanIf_00631`, `ECUC_CanIf_00625`). These and
M01 `ECUC_CanSM_00141` stay P. The checker validates one driver's ID
space and network membership. Sparse IDs are a [host extension](bsw-configuration.md#canif-controller-ownership).
Standard driver numbering and ARXML reference resolution remain open.

[CanIf][canif] filters 11-bit and 29-bit IDs per HRH. [Unit tests][iu] cover
misses and length checks. [Integration tests](../tests/integration/test_config_rx.c)
cover overlapping exact, masked and range filters, short FD frames and 64-byte
payloads. I05 covers software selection on the host. Hardware filters remain open.
[I11 reception](../tests/acceptance/test_com_rx_timeout.c) checks the actual
ID and format bits through L11 and P04 to C14.

[Transmission][caniftx] checks frame and configured lengths, then calls
`Can_Write` without buffering or truncation. One request per handle may
be pending. A busy mailbox produces no new confirmation.
The 1-byte minimum is a host restriction.
Passive mode confirms inline without a driver call.

The [host][host] requests and queries controller modes through CanIf.
I08 and I17 forward [`CanIf_ControllerBusOff`][bus] and
[`CanIf_ControllerModeIndication`][mode] to CanSM separately.
I07 fails each pending write of the stopped controller once and preserves
other controllers’ results. I11 supports confirmation polling
and full or masked Tx IDs from metadata for standard and extended frames.
For I11 and M04, the [external ECU test](../tests/integration/ecu.cmake)
rejects polling without CanIf support on the second network. Native
and Generic checks reject invalid owners, partition errors and HTHs.
The target also rejects a changed default controller, network handle or
polling switch. Restore each and rebuild. The [TP check](../tests/integration/cantp/cross.cmake)
moves both 0x323 frames to the second controller, then independently
rejects a misplaced FC output and a misplaced data output. Both builds
also accept a Tx-only controller paired with an Rx-only controller,
or two Rx-only controllers.
The host verifies [automatic recovery](cansm.md).

## Det

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| D01 | H | [SWS_Det_00008][D01] | Initialization and start |
| D02 | H | [SWS_Det_00024][D02] | Pre-init reports |
| D03 | H | [SWS_Det_00009][D03] | Development stop |
| D04 | H | [SWS_Det_01001][D04] | Runtime return and arguments |
| D05 | P | [SWS_Det_00181][D05] | Hook order and dispatch |
| D06 | V | [SWS_Det_00039][D06] | Recursive and concurrent reports |
| D07 | G | [SWS_Det_00202][D07] | Service ports and RTE binding |
| D08 | N | [SWS_Det_00015][D08] | Optional processing after hooks |
| D09 | G | [ECUC_Det_00007][D09] | ECUC module instances |
| D10 | P | [SWS_Det_00037][D10] | Types and configuration |

[Det][det] supplies four services. [Host hooks][hooks] bind both callback
types. Initialization installs lists and start has no deferred work.
Before initialization, development errors still stop execution and runtime
reports return without dispatch. [Stop tests][stop] cover both directions
of nested reporting. A development error in a runtime hook still stops
execution. A runtime error in a development hook returns `E_OK`.
The host exit mechanism is platform specific. Extra processing is disabled.

For MISRA C:2025 R17.2, both host hook lists end at `record`, which
never calls Det. [Recorder tests][du] check order and overflow and bind
each direction of nested reporting separately. The thread-local guard
blocks a second dispatch but cannot prevent a hook from calling its own
report service. Check every final binding for direct and indirect cycles.
Concurrent reporting and ISR preemption remain unverified.
Change lists only while reporting is idle.
ECUC instance selection and RTE ports remain
open even though all six definitions have host bindings.

## SchM

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| S01 | H | [SWS_Rte_07502][S01] | Com header name and ownership |
| S02 | H | [SWS_Rte_07506][S02] | Generated header contract |
| S03 | P | [SWS_Rte_07250][S03] | Configured exclusive areas |
| S04 | H | [SWS_Rte_07252][S04] | Nesting and pairing |
| S05 | V | [SWS_Rte_07578][S05] | OS startup, task and ISR contexts |
| S06 | G | [SWS_Rte_91170][S06] | Scheduler lifecycle |
| S07 | G | [SWS_Rte_08733][S07] | Client/server and data exchange |
| S08 | G | [SWS_Rte_07255][S08] | Modes and acknowledgements |
| S09 | G | [SWS_Rte_07263][S09] | Events and activation |
| S10 | G | [SWS_Rte_07093][S10] | Calibration and instance data |

Use the [RTE BSW Scheduler requirements][rte]. [SchM_Com.h][schm]
declares two exclusive areas, `Com_MainFunctionRx_Host` and
`Com_MainFunctionTx_Host`. It includes
`SchM_Com_Type.h` and guards `extern "C"` for C++ callers. The header
is handwritten. The C++ link check runs separately from the C workflows.

[Pairing tests][su] detect same-area reentry, unmatched exits and incorrect
release order. For MISRA C:2025 D4.13, Com releases the matching area
on early returns and before calling PduR, Dem or notification callbacks.
[Short-buffer tests](../tests/acceptance/test_com_groups.c) check entry
and release on both Rx and Tx before retrying.
The [serial binding][serial] performs no locking. Pairing
does not demonstrate exclusion. Before concurrent use, specify each
area's callers and OS mechanism, then test preemption from tasks and ISRs
and calls during startup. Scheduler lifecycle and event activation still
need an OS and RTE integration path.

## Dem & NvM

[Host evidence](dem.md) covers precompiled events with shared classes
and separate state. E01 covers early status rejection and Det probes for
both reports and resets. `test_shared_event` checks Com deadlines and
CanSM bus-off on one event and on two events sharing a class. E02 and
E03 check steps, jumps, timer reversal, repeated reports, freeze and reset.
With both class counts zero, the monitor-only case reads −128 from
one bound event and preserves the output for an unbound one.

In E07, `test_event_reset` and `test_reset_before_expiry` check
[event reset](dem.md#resetting-event-status), rejection after testing,
timer cancellation, later reports and shutdown ordering (SWS_Dem_00331,
00187 and 00638, H). `test_reset_edges` and `test_reset_capture` check
combined TF transitions, occurrences and resident capture (E17, 01070).
`test_prestore_pool` checks candidate retention. `test_reset_history`
restarts with waiting aging entries and active lamps and rejects
CRC-valid histories inconsistent with a pass. `test_reset_limit` checks
that repeating or lowering the confirmation threshold cannot start aging
after reset, including across restart (00489). Service 00185 stays P
for a serial host substitute without RTE integration.

In E03, `test_monitor_reset` checks [monitor reset](dem.md#resetting-an-untested-monitor),
timer cancellation, counter isolation and rejection after a completed
test (SWS_Dem_01390 and 01401, H). `test_monitor_history` covers pending
reports, cycle restarts, a combined code and reinitialization.
`test_prestore_pool` verifies that both candidate slots stay occupied.
Draft API 91196 stays P for serial calls after Init.

E03's `test_debouncing` checks the [debounce state](dem.md#reading-debounce-state)
bits and the qualified monitor result after reset (SWS_Dem_01000, H).
`test_timers` spans all 256 FDC values. `test_counters` and `test_retry`
check restored counters. `test_monitor_fdc` verifies rejection without
calling the monitor. `test_invalid` and the DET checks cover output
preservation and the service ID. Requirements 00730 and 00844 stay P
for serial calls and limited DTR profiles. E24 and E36 check DTR
eligibility with enable and storage conditions.

E03's `test_monitor_fdc` checks event reads (00204) and an unbound
monitor (00671). A signed C reader returns every value from −128 to 127.
The callback declaration (00263), monitor retrieval (00264 in E22),
optional monitor container (ECUC_Dem_00712) and callback container
(ECUC_Dem_00630) stay P. The serial binding covers C functions
(ECUC_Dem_00631, H). It does not exercise reentrancy, R-Ports or an
RTE call path (00203, P). `dem_status.cmake` rejects invalid indices,
wrong table lengths, null readers and a different Generic count.
On MSVC, [relink.ps1](../tests/integration/dem/relink.ps1) holds old checker
images across three configuration errors and three successful rebuilds.
It closes a separate reader only after the first rename fails and checks
that the retry succeeds. It holds the previous test executable open while relinking
`dem_binding` without the incremental manifest pass.

E04 checks two failed writes, retry and readback in `test_retry`. It
restores mapped counters only. E05 rejects missing counter slots and
accepts a state-only block without a slots array. Generic rejects a
target-only change to CanSM reporting or diagnostic switches and checks
recovery. V01 now covers both temporary buffers and permanent RAM.
`test_temporary` verifies pending results, refusal while busy, failed
writes, retry and the next permanent transfer on the same block.

E06–E09 use the [status application](../tests/integration/dem/native/test_status.c).
`test_status`, `test_threshold_order` and `test_progress` check deferred
restart, qualification, threshold updates, 255 trips, monitor versus UDS
timing and recovery. E01 now covers both startup paths in SWS_Dem_01326
through `test_progress` and `test_retry`. `test_selection` separates
client selection errors from missing event status. It checks the mask
and memory for a repeated value. `test_first`, `test_preliminary` and
`test_rollback` isolate first writes from shutdown, with and without
counter slots. `test_repair` rejects a contradictory last row even with
a valid CRC. `test_indicator` checks external WIR in RAM, restores a
legacy `0xAF` as `0x2F` and rejects `0xFF`. The counter-only fixture
preserves the external owner's `0xAF` byte through a failed write and retry.
[Configuration tests](../tests/integration/dem_status.cmake) distinguish
999 from 1000 µs, check shared class triggers and verify recovery after
a target-only trigger type change. E09 tracks ECUC_Dem_00914 and
ECUC_Dem_00915 plus SWS_Dem_CONSTR_06151 and SWS_Dem_CONSTR_06155 as P.
E16 and E17 also exercise classes used only for record triggers.

E10 and E11 use the [policy fixture](../tests/integration/dem_policy.cmake).
`test_aging` and `test_qualified` check shared entries, independent aging
cycles and a qualified child, terminal counts, rearming and pending
history. `test_strict_cycle` isolates bit 1 after recovery in the same
cycle (SWS_Dem_01214). `test_combined_order` swaps both members and
separates the reports by zero or one tick (SWS_Dem_00489).
`test_fdc_aging` and `test_falling_counter` check 255 cycles, bit 5,
upward crossings, a decreasing counter and a timer above threshold.
SWS_Dem_00786 moves to H. `test_fdc` checks actual allocation on
counter and time crossings without aging or first writes. SWS_Dem_00442
moves to H. `test_aging` verifies release of a combined entry, reset of
both members and rearming the first write. `test_batching` compares
every byte and checks restart in 20736 v4 and 65536 v5 cases.

`test_lamps` and `test_long_healing` cover service encodings, simultaneous
owners, WIR arbitration, the last binding and 255 failed and clean cycles.
`test_immediate_healing` checks activation, release and recurrence within
one update or across updates (SWS_Dem_01233). `test_partial_lamp` rejects
inconsistent v5 counts even with a valid CRC. `test_rejected_queries`
checks unchanged outputs and recovery with development reporting off.
Generic rejects target-only changes to policy flags and field types.

`test_sequences` checks 157464 scheduled and restart observations in
59049 sequences. `test_pending_read` checks eight temporary read and
shutdown retry combinations for V01 and E09. E09 also checks timer
class ownership across 255, 256 and 65534.

E12 uses the [memory fixture](../tests/integration/dem_memory.cmake).
`test_one_slot`, `test_lower_priority` and `test_confirmation` cover
equal-priority protection, rejection, confirmation and requalification.
`test_rank` reverses report order to separate FULL's passive preference
from PRIO_OCC chronology. `test_priority` puts priority before activity.
`test_recency` and `test_interleaved` check overlapping failures,
cross-member recovery and the last combined TF rise on both bus profiles
(SWS_Dem_00787). `test_displaced_request` discards a displaced code's
stale request. `test_members` checks both bit 5 policies and a pending
transition alone (SWS_Dem_00784). `test_pending` retries after recovery
before confirmation (SWS_Dem_00922). `test_lamp_cycles` verifies one
failed lamp cycle across displacement (SWS_Dem_00501).
`test_aging_release` retains overflow when
aging frees the slot. `test_full_range` uses 256 distinct primary codes
against 255 slots. `test_memory` checks origin isolation, pointers,
invalid clients, clear and restart. Generic rejects target-only capacity
or strategy type changes and enum renumbering, then accepts restoration.

For [DTC occurrence order](dem.md#dtc-occurrence-order), E12 uses
`test_occurrence_time` for the four requests, same codes across memories,
requalification under lock and threshold-driven confirmation.
`test_attribute_errors` sweeps all 256 request values and checks empty
results and output preservation (SWS_Dem_00935, 00221). `test_fdc`
and `test_full_range` cover early admission and 255 slots.
`test_first_rollback`, `test_early_first` and `test_order_and_retry`
check first-write isolation, retry and restart. `test_restored_order` checks
the fallback when confirmation and failure orders differ. 00218 and 00219 stay P
for serial client 0 and the limits of reconstructing independent
first-failure and confirmation order from existing blocks.

The [ordered entry regression](../tests/integration/dem_entries.cmake)
extends E01, E04, E09, E10, E11, E12 and V01. `test_order_and_retry`
checks that shutdown finalizes a pending arrival, retries the frozen image and
preserves sticky overflow after the last single clear. `test_overlap`
and `test_combined_rise` distinguish continuous failure from a new
combined rise across restart (SWS_Dem_00405 and SWS_Dem_00787).
`test_early_repeat`, `test_stopped_repeat` and `test_early_rise` compare
a repeated failure with a real recovery before Init (SWS_Dem_01326).
`test_early_handover` and `test_early_overlap` reverse the order of two
members. `test_early_order` and `test_many_rises` preserve the first
request or the last new failure. `test_early_fdc` checks counter, timer
and explicit FDC reports on both sides of Init (SWS_Dem_00167).
The host reserves one update per event. It does not calculate capacity
from report eligibility or allow an explicit queue size. E04 records
SWS_Dem_00207, 01079, CONSTR_06130 and ECUC_Dem_00625, 00894 as gaps
for `DemBswErrorBufferSize` and the SW-C parameter `DemReportBehavior`.
`test_resident_history` rejects a resident whose sole failed member
has only displacement history. `test_group_readmission` allows a different
member to restore occupancy (SWS_Dem_01395 and SWS_Dem_00409).
`test_release` checks aging with a second origin. `test_preliminary`
restores an FDC-only entry. `test_repair` checks the entire block
after a malformed list with a valid CRC. `test_displaced_lamp` rejects
a partial lamp count when bit 5 contradicts the displacement policy
(SWS_Dem_01186). The counter-only fixture
checks byte preservation when the application owns the list.

E09 and E12 share the v9 entry tests. `test_ordered_first` and
`test_first_competition` cover admission, rearming, rejection and
displacement under three policies. `test_deferred_victim` restores a
combined code after a deferred eviction. `test_first_vacancy` checks a
released slot in a full image. `test_first_fdc` checks admission before
failure. `test_first_rollback` checks same-tick ordering across origins,
rollback and a byte-identical shutdown retry. The two builds reject
invalid immediate lists. Generic also rejects target-only changes to
the index type or count, then accepts the repaired input.

For E09, E11 and E12, `test_first_chain` checks SWS_Dem_01237,
SWS_Dem_01238 and SWS_Dem_00443 across two successive evictions.
The intermediate key waits for shutdown or fails its first write.
Restarting from the final admission preserves the displaced group's
saved TF, lamp count and overflow. `test_first_chain_clear` checks
that an intervening clear resets that history without adding overflow.

E12 H covers serialized admission and v9 recovery with default pending
and confirmed resets. The generator does not expose those two switches.
Reallocation with resets disabled, diagnostic record capture and
multi-client service contracts remain open. ECUC_Dem_00127 stays P
until the configurator emits the combined policy and binds its layout ID.

E13 covers SWS_Dem_01420 through SWS_Dem_01425 for one fully owned
block. `test_initialization`, `test_busy_startup` and
`test_initialization_failure` check the request window, busy buffer,
pending and final results, failed writes and shutdown storage.
`test_poll_failure` queries a failed NvM write before the first Dem tick.
`test_initialize_status` and `test_initialize_entries` check initial
values, early reports and entries after restart.
`test_first_after_initialization` alternates failure between initialization
and the first DTC write to check result and deferred field isolation.
`test_shutdown_after_initialization` queues both reports without running
either main function. Shutdown completes initialization and the first
DTC write before a failed final save. The retry uses the frozen bytes.
Volatile and shared counter profiles reject the request. In shared v3
and v9, a failed read leaves the application image intact.
`dem.cmake` checks rejection of an externally defined `DEM_OWNS_BLOCK`
in v3 and a target-only definition in v9, then verifies recovery.
`test_poll_initialization` compares the failed initialization write to
a full clean record. `test_early_first` keeps that failure visible
through a successful first write. `test_shared_failure` changes just
one restored v3 or v9–v26 counter and checks every byte including the CRC.
Zero-slot v9 clients also link without a backend (E13 and V01).
A separate C99 check covered eight [v9 development samples](dem.md#evidence-and-limits)
with the original generated Dem tables and shutdown images.
SWS_Dem_91199 and SWS_Dem_91200 stay P pending multi-block coordination and RTE.
For the pending result in SWS_Dem_01424 the API uses `DEM_PENDING`
as specified in SWS_Dem_91200.

E14 maps [internal extended data](dem.md#internal-extended-data) to
SWS_Dem_01190. `test_extended` checks raw bytes, combined members,
overflow, eviction, clear polling and short buffers. `test_release`
reads both aging directions after restart. `test_origins` and
`test_lower_priority` exercise RAM and the 255-byte limit.
`test_rejected_queries` and the DET stops cover invalid calls.
The [configuration tests](../tests/integration/dem_entries.cmake)
reject conflicting layouts within one memory and target type drift.
SWS_Dem_91201 (E08) also supplies the short-buffer result.

`test_associated_id` checks both byte orders, zero and 65535, equal codes
in different origins, combined members and 255 repeated identifiers.
`test_mixed_id` checks sample offsets, locked reads and short-buffer retry
on DMC v21 and v22. The checker matches one ID row to each referencing
DTC. SWS_Dem_CONSTR_06168 and ECUC_Dem_00969 stay P because generation
must verify the original events and agreement between combined members.
SWS_Dem_01216 and ECUC_Dem_00858 stay P for big- and little-endian
unsigned two-byte internal values only.

For SWS_Dem_01219, `test_first_active` checks omitted thresholds,
repeated elements, masked bits, incomplete members, a pass after failure,
pending reports, equal codes across origins, restart and counts above one.
`test_live_and_saved` checks live reads alongside locked external samples
on DMC v21 and v22. Configuration tests check the switch, reader limits
and Generic agreement.

`test_significance` checks the static classification of combined members
and equal codes in different origins (SWS_Dem_00592). `test_live_and_saved`
covers mixed records after restart, locking, size queries and short-buffer
retry on DMC v21 and v22. Configuration tests reject missing or invalid
classifications for referenced attributes, an unused switch, overlapping
readers and target type drift. ECUC_Dem_00779 has pre-compile host evidence.

For SWS_Dem_01045 and SWS_Dem_01084, `test_current_fdc` checks all 256
encodings, signed maxima, duplicate elements and retry after a reader
failure. `test_live_and_saved` reads live FDC next to restored external
bytes under a record lock on DMC v21 and v22.

E14 also covers [FDC peaks](dem.md#fdc-peaks). `test_fdc_maxima` checks
the cycle value (00788), qualified restart (00790), selective clear
(00794) and both one-byte mappings (00818, 00819). Updates (00791,
00795) stay P because monitor observations are limited to successful
reads. `test_saved_and_peaks` covers v21/v22 shutdown retry and seeding
from restored debounce progress. With the optional v23/v24 tail, the
since-clear value (00792) has host coverage across restarts.
`test_monitor_peak_restart` checks a monitor-only change under a lock,
a failed reader, selective clear and unchanged shutdown. `test_peak_history`
checks individual member values across displacement. `test_early_peaks`
combines transient startup progress with the saved history.

For E04 and E09, `test_first_peaks` checks isolation across two origins and
rollback after a rejected first write (01237, 01238, 00341).
`test_invalid_peaks` corrupts the final pair with a valid CRC and
checks whole-block recovery (00339, 00578). Explicit shutdown retry
retains the 00579 deviation. The counter-only fixture checks that
a write preserves all 14 peak bytes in both versions.

E14 covers [operation cycle counters](dem.md#operation-cycle-counters)
with optional storage. `test_cycle_counts` covers a combined member reaching the failed
threshold, untested and dependent cycles, separate origins and locked
retries (00772, 00773, 00777, 00781). `test_cycle_order` checks fresh
admission, reordering, displacement and restore. `test_cycle_limits`
saturates all three bytes (01358–01360). `test_mixed_cycles` covers
early FDC admission, locked aging and recovery from existing layouts.
Event and DTC reads cover 00984, 00775, 00779 and 00820–00822.
`test_tested_cycles` masks TFTOC and TNCTOC and distinguishes idle,
partly passed, fully passed and failed groups on event and locked DTC
reads (01402, 01403). `test_tested_limits` saturates both counters
at 255 (01404, 01405). Absence, displacement, aging and restore cover
the residency restriction (01406, 01407).

E04, E09 and E14 share v25 and v26 recovery evidence. `test_saved_cycles`
checks saved counts during first-write compaction, shutdown retry, clear
and readmission, and cycle end across restart (00341, 01237, 01238).
`test_invalid_cycles` reseals eight invalid rows and checks whole-block
reset and repair (00339 and 00578 remain P). `test_mixed_cycles` combines
external records and peaks with three- or five-byte count rows.
For SWS_Dem_00339 and SWS_Dem_00578, `test_invalid_saved_cycles` recomputes
the CRC after each change to a resident count or an unused slot. The four
version and width combinations cover 66 cases. Two more isolate the tested
cycle bound after an idle cycle. The deferred v26 profile repeats the 12
three-byte cases. Recovery clears the entries, external records, peaks and
counts. Restoring the original block recovers the mixed record.
`test_shared_failure` preserves these rows in debounce-only builds.

E14 keeps the event API and general element configuration at P.
The profile supports eighteen internal values and external readers.
Event reads use 0x01 to 0xEF. Reentrancy and full ECUC
references remain open. SWS_Dem_00471 now has
host evidence in E15. See E32 for callback access (SWS_Dem_00995).
For SWS_Dem_00997, a nested read of the record being sampled returns
`E_NOT_OK` without modifying the outputs.

E17 covers [RAM and NvM external records](dem.md#external-extended-data).
The [host tests](../tests/integration/dem/native/test_external.c)
pair first-only and updating policies for all five triggers. Combined
members, repeated edges, mixed live and stored bytes (E14), short
buffers and failed readers (E16, SWS_Dem_00463) exercise the read path.
For SWS_Dem_01070 and SWS_Dem_00810, `test_pass_order` checks that
a pass cannot reserve a slot ahead of a competing failure.
`test_rejected_pass_then_rise` excludes a pass before re-entry.
`test_threshold_retry` checks that a rejected crossing leaves FDC armed.
For SWS_Dem_00167 (E04), `test_early_pass` restores a resident before
processing its deferred pass. Aging, clear, displacement, failed writes
and restart exercise entry lifetime. `test_preliminary_restore` checks an FDC admission
by a RAM external record while the saved snapshot gate inhibits capture.
With persistent external data, the external gate also survives clear
and restart until the next cycle.

Seven persistence profiles run both `test_saved_user_gate` (SWS_Dem_01069)
and `test_saved_threshold_updates` (SWS_Dem_00811, SWS_Dem_00815 and
SWS_Dem_00816). They check suppression across clear and restart, rearming
and both update policies. Four first-write profiles also run
`test_two_failures_in_one_batch` (SWS_Dem_00812 and E09). Only shutdown
saves the later sample and pass. These 18 cases retain the serial limits.

E18 covers [extended data by selected DTC](dem.md#extended-data-by-dtc).
E22's `test_dtc_attributes` also covers SWS_Dem_01253 and SWS_Dem_01262.
For a code shared by two origins, both attribute reads use the selected
origin. An unknown origin returns `DEM_WRONG_DTCORIGIN` without changing
either output (01262, H). Selection-dependent services cover serial client 0 only (01253, P).
`test_record_selection` checks origin, group, pending clear, reselection,
missing selection and deferred number errors. [DET checks](../tests/check_stop.cmake)
verify the three service IDs. `test_record_ranges` checks primary 0xFE,
a 256-byte framed record and user 0xFE both alone and under 0xFF.
SWS_Dem_CONSTR_06174 (E14) moves to H with user 0xFE accepted and 0xFF
rejected. `test_selected_records` and `test_saved_edges` compare combined
members, live values, gaps, short retries and restored samples. The three
interfaces and SWS_Dem_01253 stay P. Only client 0 runs synchronously.
Suppression services depend on the configured switch.

E19 covers [DTC record locking](dem.md#dtc-record-locking).
`test_record_lock` and the [DET checks](../tests/check_stop.cmake) verify
repeat requests, reselection, a conflicting lock by the same client and
release (00648, 00271). `test_locked_records`, `test_lock_before_admission`,
`test_locked_frames` and `test_locked_candidate` exercise short retries,
combined events, empty records and consumption of prestored samples.
`test_locked_victim`, `test_locked_aging` and `test_locked_retirement_restart`
cover displacement, re-entry after aging and shutdown retry. 00270 moves to
H with `test_interleaved_records` reading both kinds under one lock.
00233 and 00234 stay P pending multi-client and asynchronous scheduling evidence.

E20 covers [freeze frames by selected DTC](dem.md#freeze-frames-by-dtc).
`test_snapshot_selection` and [DET checks](../tests/check_stop.cmake)
cover group rejection, missing selection and deferred number errors.
`test_snapshot_read` verifies complete DID records, empty reads and short
retries. `test_configured` checks sparse order and `test_last_number`
checks record 255. The three interfaces stay P for synchronous client 0.
01270 stays P because it names DET_E_WRONG_CONDITION. The host reports
DEM_E_WRONG_CONDITION (0x40) per 01271. 00576 is N. The non-OBD profile rejects
record 0x00. `test_snapshot_numbers` checks single numbers 0x00–0xFE
against configuration and event reads. `test_locked_snapshot_retry`
repeats short reads while combined reports and another origin change.

E21 covers the [primary freeze frame filter](dem.md#primary-freeze-frame-filter).
`test_frame_filter` and [DET checks](../tests/check_stop.cmake) cover
missing setup, invalid clients and an empty table (01313). `test_configured`
and `test_multiple` check sparse order, reset and count without advancement
(00650, 01312, 00225). `test_primary_limit` lists 255 records followed by
another DTC and excludes a user copy (00595). `test_interleaved_records`
checks independent cursors. `test_locked_retirement_restart` excludes aged
samples even during locked re-entry. The three interfaces stay P for
client 0 and UDS only.

`test_filter_lifecycle` and `test_filter_sequence` compare primary enumeration
with complete DTC reads in 37 profiles, including one and two RAM slots.
Each replays the same 512 steps across combined events, displacement,
clear, locking and restart.

E22 covers the [UDS DTC status filter](dem.md#uds-dtc-status-filter).
`test_filter_matrix` checks every status and severity mask in both memories
against individual DTC reads. The host accepts the four UDS severity values
and rejects a combined value (ECUC_Dem_00645). Missing selections or
filters cause DEM_E_WRONG_CONDITION with DET enabled (SWS_Dem_00518,
P for the checked services).
`test_dtc_masks` sweeps 256 user masks, checks combination before masking
(01049, E08's 00441 and 00657), same codes across origins, reset and
independent counts (00649, 01058, 00061, 00216). `test_dtc_filter_errors`
and [DET checks](../tests/check_stop.cmake) cover absent and rejected
filters, format, origin and severity (01300, 01266, 01066, 01067, 00937).
`test_filter_order` checks newest first, repeated failure, rejection and
displacement (00410, 00411, E12's 00412 and 00787). The three interfaces,
00057, 01363 and 01263 stay P for serial client 0, UDS, one memory set
and synchronous completion. Readiness group filtering remains open.

E36 covers [event storage conditions](dem.md#event-storage-conditions).
`test_storage_status`, `test_storage_confirmation` and `test_storage_limit`
separate test results from pending and confirmed transitions (01309).
`test_storage_combined`, `test_storage_timer` and `test_storage_threshold`
exercise group membership, expiry and FDC admission (00459, ECUC_Dem_00731
and 00769). `test_storage_capture` checks calculated snapshots.
`test_storage_monitor` covers reinitialization (E25). The serial service
and trigger coverage stay P (00556, 00455). Tables flatten up to 32
conditions per event (ECUC_Dem_00728, 00730, 00773 and 00768, P).
Replacement events are disabled (01086, 01089, CONSTR_06167 and
ECUC_Dem_00893, N).

`test_storage_sequences` covers all 256 patterns of eight cycles with
one failure each. `test_storage_masks` covers eight combinations across
two origins. For configured RAM snapshots (E16), `test_storage_members`,
`test_storage_repeated` and `test_storage_confirmation_only` separate
a blocked TFTOC edge from pending, confirmed and every-failure triggers
(01351, 00801, 00802, 01308). `test_storage_thresholds` checks timer
and monitor FDC gates (00799, 01068). `test_storage_candidates` checks
which member supplies a prestored sample (00464). `test_storage_words`
checks the arguments of mixed and monitor-only readers (E33, 01330).
External extended records remain outside E36.

E35 covers [runtime switching in RAM](dem.md#changing-availability-in-ram).
`test_availability_queue` and `test_availability_startup` cover deferred
commit, cancellation, variant exclusions, UDS bytes, reinitialization
and shutdown (01302, 01345, 01110, 01111, 01230). The combined, fault
and progress cases check the last member, explicit suppression, shared
entries, new faults, WIR, vetoes, counters and timers (00915, 01109).
`test_availability_candidates` checks per-event prestorage and data
notifications. `test_monitor.c` switches a member without a DTC table.

With ordered NvM, `test_availability_retry` and
`test_availability_combination` cover restored protection, adapted
thresholds, frozen retries and 0x50 at reboot. The two aging cases check
both keeping and resetting the final count.
`test_availability_retired_pending` restores an aged pending sibling
after a newer failure below the admission threshold disappears.
`test_availability_restore`
isolates a saved candidate from another code's first write.
`test_availability_history` checks shared samples and saved peaks.
The switch, interface and reinitialization stay P. Callbacks are serial,
the switch is volatile and ordered blocks require all switchable events
to start available. There is no component or post-build support.

E34 covers [static event availability](dem.md#event-availability).
`test_availability` checks the native query with and without exclusions,
the active phase, invalid IDs, unchanged outputs and no extra writes.
`check_stop.cmake` checks DET service 0xBE (E01, 00124 and 00368).
`test_excluded_events` checks unavailable reports and monitor, debounce,
UDS, DTC and record services. `test_monitor_words` separates availability
from enable conditions and DTC setting. `test_variant_visibility` checks
origin-local suppression, explicit flag changes and filtering (E22).
The checker rejects overlapping or unordered keys and active links to
hidden variant codes. E34 stays P for a fixed projection. E35 adds
optional runtime state. The generator must validate original references.

E33 shares qualification between standard reports and
[reports with monitor data](dem.md#reports-with-monitor-data).
`test_monitor_words` and `test_timer_words` cover API mismatches, enable
conditions, DTC setting, preliminary reports, timer expiry, combined
events, equal codes across origins and 255 repeated references.
`test_early_words` and `test_mixed_words` check early reporting, FDC
thresholds, live updates under lock, short-buffer retry and external
samples after restart. The type and both internal values have host
evidence (91036, 01334, 01314). Keep 91037, 01333, 01331 and E05's
ECUC_Dem_00970 at P for serial profiles using monitor words. The latest
accepted member report supplies the pair. Standard reports supply zeros.
SWS_Dem_01330 is P. In `test_external.c`, `test_trigger_words` separates
FDC and pending arguments from the latest live pair. `test_standard_trigger`
checks zero, failed-reader fill and clear. `test_timer_trigger` checks
sibling reports and shutdown retry. `test_monitor_trigger` and
`test_early_trigger` cover repeated and early reports.

In [the frame suite](../tests/integration/dem/native/test_freeze.c),
`test_frame_trigger_words` distinguishes FDC (00799), TFTOC (01351)
and pending (00801) from the latest live word. `test_frame_standard_member`
checks zero, locking and both update policies. `test_frame_monitor_prestore`
checks zero even with a nonzero live word, partial failure fill (00463)
and candidate reuse. `test_frame_monitor_origins` checks timer and monitor
sources (01068), failed shutdown and restart. The direct C argument
is limited to these three frame triggers and two extended record triggers.

In E32, `test_data_changes` reads back freeze frames, external extended
records and coexisting FDC samples inside [event data callbacks](dem.md#event-data-change-notifications).
It checks combined member order, equal codes across origins, prestorage,
locking, rejection, displacement, aging, failed reader fill, shutdown retry
and restart. ECUC_Dem_00608 has direct C binding evidence. Sparse bindings
verify general calls only for bound members. Both listeners read the samples
and a general callback error cannot skip the event listener. The host groups
samples by entry update. Reentrancy remains unverified (SWS_Dem_00475,
00562, 00619 and ECUC_Dem_00606, P). E26's ECUC_Dem_00880 gates the adapter.
Generation of the required RTE port `GeneralCBDataEvt` remains open
(SWS_Dem_01041, G). E14's
SWS_Dem_00995 is partial because a mixed record requiring a live FDC
can still fail without a valid source.

In E31, `test_unmapped_clear` checks [clearing events without a DTC](dem.md#clearing-events-without-a-dtc)
for scope, locks, two consecutive gaps, WIR and notifications (SWS_Dem_01249).
`test_memory` checks an absent reference and `test_clear_notifications`
checks monitor initialization. `test_clear_allowed` covers RAM, DMC v9,
unanimous veto and mixed group results. `dem_status.cmake` checks the
primary memory switch and host/target agreement (ECUC_Dem_00941).
H covers the host configuration. ARXML reference resolution remains unverified.

In E30, `test_clear_allowed` checks [event clear permission](dem.md#event-clear-permission)
in RAM and DMC v9 with and without immediate first writes. It checks all selected
members before deletion, matching codes in two origins, combined vetoes, group
results, callback failure, overflow retention, shutdown retry and restoration
(SWS_Dem_00515, 01206, 01202, 00667, 01295, 00668, 00516 and ECUC_Dem_00609).
`test_protected_frame` checks a single sparse binding, a published frame
and a separate prestored sample across a DMC v19 restart.
This adds `DEM_CLEAR_FAILED` evidence for E08 (91201 and 00665) and a mixed
group for E12 (00399). Only serial C bindings and the default behavior have
evidence. Reentrancy and RTE remain open (00563, ECUC_Dem_00607, 00788, P).
Partial reset of cycle and readiness bits is missing (00669 and 01332, G).

In E29, `test_clear_notifications` checks
[DTC clear notifications](dem.md#dtc-clear-notifications) before clearing
and after monitor initialization, order within a phase, combined members,
equal codes in two origins, all-DTC requests, rejection, polling and shutdown
write retries (SWS_Dem_01240, 01241, 00570, ECUC_Dem_00926, 00927).
Only serial direct C callbacks and volatile completion have host evidence.
RTE, concurrency and both nonvolatile response modes remain open
(91002, ECUC_Dem_00925, 00766, P).

In E28, `test_primary_changes` checks two
[primary DTC listeners](dem.md#primary-dtc-status-change-notifications),
both combination settings, same-batch transitions, matching codes across
origins, suppression and the boundary with Dcm masking (SWS_Dem_00284,
01050 and ECUC_Dem_00627). The E27 cases also cover WIR, clear, aging,
eviction and write retry. Only serial C bindings are verified. Reentrancy
and RTE ports remain open (00260 and ECUC_Dem_00626, P). OBD and J1939
notifications are disabled (00986 and 00987, N).

In E27, `test_uds_changes` and `test_uds_order` check
[event UDS status change notifications](dem.md#event-uds-status-change-notifications)
at commit, callback readback, combined members, repeated bindings,
early reports, clear and shutdown retry (SWS_Dem_00016 and 01426,
ECUC_Dem_00996 and 00629). `test_uds_lamps` checks WIR and aging,
`test_uds_displacement` covers eviction and `test_monitor.c` covers RAM
without an event memory. Only serial C calls are verified. Reentrancy
and RTE ports remain open (00259, 91006 and ECUC_Dem_00628, P).

In E26, `test_monitor_changes` checks synchronous readback, multiple
[monitor status change notifications](dem.md#monitor-status-change-notifications)
for one event and independent combined members (SWS_Dem_01281 and 01282).
`test_changed_timers` checks silent early reports (01289).
`test_changed_cycles` distinguishes changes from reinitialization.
`test_monitor.c` covers general notification in RAM.
`dem_status.cmake` checks C bindings for BSW, the general interface
dependency, null pointers and index bounds (CONSTR_06116, 06120,
ECUC_Dem_00937 and 00938). Only serial calls are covered for 91009 and
91010. ECUC_Dem_00880 and 00936 stay P for incomplete general interfaces
and RTE ports. The RTE callback in 01283 is disabled.

In E25, `test_init_edges` and `test_init_priority` check
[monitor reinitialization](dem.md#monitor-reinitialization) on group
and DTC re-enabling, cycle restart and clear. They check combined members,
clear completion and ignored callback results (SWS_Dem_00003, 00573,
00679 through 00682 and 00942). `test_monitor.c` checks RAM-only binding.
The C function name is covered (ECUC_Dem_00601). Reentrancy and RTE ports
remain unverified. Notification always precedes clear success
(SWS_Dem_00256, ECUC_Dem_00632 and 00765, P). E36 adds storage re-enabling after a
qualified report (01113, H). Priority 4 loses to restart. The suite
does not exercise every collision of reasons (01046, P).

In E24, `test_enable_groups` checks initial [event enable conditions](dem.md#event-enable-conditions),
independent combination members, resumption when all conditions hold,
interaction with DTC setting and restart (SWS_Dem_00447, 00449, 00450,
ECUC_Dem_00656 and 00746). `test_condition_progress` covers reset and
freeze for counters and timers (SWS_Dem_00654 and 00655).
`test_condition_dtr` checks both endpoints. `test_monitor.c` covers
operation without DTC mapping or NvM. Service 00201 covers only serial
immediate completion. See E25 for the callback. Pre-compile
tables flatten groups into one 32-bit mask per event, so ECUC_Dem_00653,
00654, 00745 and 00655 stay P.

In E23, `test_dtc_setting` checks [control of DTC setting](dem.md#controlling-dtc-setting)
for client 0, combined events, exemptions, reset, clear and resumed
reporting (SWS_Dem_01290, 00626, 00080 and ECUC_Dem_00993).
`test_setting_progress` swaps RESET and FREEZE for counters and
timers (00677, 00678, ECUC_Dem_00786 and E03's 00656).
`test_setting_capture` checks that rejected reports cause no capture,
admission or write. Services 00242 and 00243 cover serial immediate
completion only. Requirement 00079 also stays P because earlier accepted
requests and operation cycles can still change UDS status. The same
`test_dtc_setting` case checks WIR rejection while disabled (00836, H).

In E08, `test_selection_result` checks [selection results](dem.md#dtc-selection-results)
for unmapped codes, invalid formats and origins (SWS_Dem_01256–01258).
It checks locks, filter position, a pending clear and an uncollected
completion. The two APIs use serial client 0 and immediate selection.
Without a selection, 01261 and 01299 differ from the API tables
(91023 and 91020 stay P). `test_clear_all_only` checks single-code
reads, rejection even without a query and per-origin group clearing
(01296 and 00670). `dem_status.cmake` checks both profiles, a rejected
switch and target-only changes. ECUC_Dem_00790 stays P for single
codes and the all-DTC group.

In E08, `test_translation` checks the five [DTC translation identifiers](dem.md#dtc-translation-format),
the configured ISO 14229-1 result (SWS_Dem_00936 and 00231, H) and
filter position. `test_origins` covers RAM alone. Service 00230 stays P
for serial client 0. `dem_status.cmake` rejects 0, 2, 3, 4 and 257
(which would truncate to 1). ECUC_Dem_00720 stays P for one supported
configuration.

For [primary record support](dem.md#filter-by-supported-extended-record),
`test_supported_records` checks number limits, missing tables, failed
replacement and reset. `test_record_filter` checks 0x01–0xFD with external
records, including a combined code before capture and after clear.
`test_locked_records` compares live status during a short-buffer retry.
SWS_Dem_01362 and 01378 have host evidence. The API (91192) stays P for
UDS and client 0. OBD separation (01377) is outside the profile (N).

`test_sparse_record_filter` uses 65,535 DTC rows on both buses. It reads
user record 0xFD by DTC, finds no primary match for that number and still
lists a displaced primary code for record 3. A local probe with six
unchanged configurator ECUs from the #231 package compared each filtered
status with a single-DTC read. All 26 restart images matched the originals.

`test_suppression` checks [explicit DTC suppression](dem.md#dtc-suppression),
same codes across origins, combined events, single and group clearing
and restart (SWS_Dem_01100, 01102, 01307 and 01315, H).
`dem_status.cmake` checks the switch, a missing DTC table and target-only
definitions or omissions (ECUC_Dem_00793, H). Services 91025 and 01047
stay P for serial client 0. `test_monitor_fdc` checks that the filter
skips callbacks for hidden codes. `test_sparse_record_filter` checks
65,535 DTCs and an extended record retry. `test_hidden_frames` checks
capture while hidden and reading after release. `test_occurrence_time`
and `test_full_range` cover visible order and displacement. Only the
implemented UDS services are covered (01101, P). E34 and E35 cover suppression
for unavailable members (00915, P). OBD stays outside the profile (00653, N).

`test_fdc_limits` sweeps 0 through 127. `test_fdc_filter` interleaves
three readers (00228, H), checks both debounce algorithms and excludes a
combined code when one member reaches 127. The synchronous interface
(00227) stays P. With E14, `test_fdc_maxima` checks the independent
member maxima for live FDC, cycle and since-clear values (00672, H).
An absent or failed reader contributes zero in
the filter (00513, H). A direct event read propagates callback errors
without publishing the invalid byte (00439, H). `next_fdc` checks 00518
with DET when the filter omits FDC.

`test_fdc_pairs` compares all 65,536 signed pairs on each bus format.
`test_fdc_origins` drives the same user code from 0 through 127 in a
five-row table and in the last of 65,535 rows. `test_fdc_order` rotates
the three readers after restart, refusal and displacement for pending,
confirmed and combined masks. A failed pointer check preserves the cursor.
The six #224 configurator cases exercise both buses with the original
tables. They do not generate the new C callbacks.

`test_dtc_attributes` checks configured values, absent fields, the
same code across memories, an unmapped code and a pending clear
(01291–01294, ECUC_Dem_00643). It interleaves both forms of GetNext
(00287). `test_attribute_errors` checks output and cursor preservation.
The sparse table has 65,535 rows and five event links. It exercises all
256 status masks without crossing them with the severity masks.
The last row is mapped on both bus formats. Six smaller variants per
bus cover independent omissions, both fields absent, explicit zero
severity, changed functional units and a maintenance bit confined to
an unmapped code.
00232, 00594 and 00281 stay P for synchronous client 0 reads, with
01261 and 01299 governing missing selections. WWH-OBD class reporting
is disabled (01140, N).

In E22, `test_dtc_attributes` and `test_filter_matrix` check the
[severity availability mask](dem.md#dtc-severity-and-functional-unit).
The host counts DTCs mapped to events in either memory as supported
(SWS_Dem_01182, H). An unmapped code reads back as 0x20 while the mask
remains 0xC0. Locks, fault reports and clearing preserve the result.
`test_attribute_errors` and DET probes cover invalid phase, client and
pointer. 01168 and 01181 stay P for serial client 0 without independent
verification of the full ISO 14229-1 behavior. WWH-OBD service 0x19/0x42
is outside the profile (01177, N).

For SWS_Dem_00468 and SWS_Dem_00817, `test_saved_edges` restores external
bytes without reading the sensors and evaluates internal elements live.
`test_first_isolation` checks the saved block before and after a second
origin writes (E09, SWS_Dem_01237 and SWS_Dem_01238).
`test_saved_replacement` verifies that a failed first write does not leak
the replacement into a different origin's write. A successful re-entry
removes the previously saved samples.
`test_saved_retry` covers failed writes, a zero sample, failed reader
padding and eviction. The explicit shutdown retry remains a deviation
from SWS_Dem_00579. For SWS_Dem_00339 and SWS_Dem_00578 (E04),
`test_invalid_saved_data` recomputes the CRC after changing validity,
gate, ownership or unused bytes and verifies reset of the whole state.
ECUC_Dem_00696 and ECUC_Dem_00697 (E04) trace the optional single block
and its resolved ID to `NvM_Block`. [Block tests](../tests/integration/dem.cmake)
reject ID 1 and preserve the opaque v21/v22 tail during counter updates.
Both rows stay P. The host consumes the resolved ID and does not resolve
symbolic references or support a multi-block layout.

The [configuration suite](../tests/integration/dem_external.cmake)
rejects wrong offsets, widths, triggers, class ownership (E09),
conflicting policies and target drift. P covers task-time sampling,
bounded TF and passed edges, RAM-only gate lifetime, test-failed destinations,
C readers only and the limited ECUC projection. ECUC_Dem_00668,
00990, 00951 and 00647 trace the normal C signature in `Dem_Externals.h`
to the reader calls in `test_external.c`. E33 checks mixed and monitor-only
reader lists. Port and proxy variants remain outside the profile.

E15 covers [occurrence counters](dem.md#occurrence-counters).
The [host suite](../tests/integration/dem/native/test_occurrence.c)
checks combined TF edges before and after confirmation, saturation,
FDC admission, clear, replacement, aging, rollback and frozen retries.
For SWS_Dem_00580, `test_early_confirmation`, `test_early_limits` and
`test_early_wrap` check single and repeated changes before Init,
including more than 500 provisional rises.
For SWS_Dem_00536 and E08's ECUC_Dem_00740, the
[configuration cases](../tests/integration/dem_occurrence.cmake)
build both combination modes and reject shared mappings when disabled.
`test_combined_edges` checks a shared counter. `test_separate_entries`
checks independent counts, clear, failed shutdown and restart across
two memories with Classical CAN and CAN FD.
For ECUC_Dem_00984, `test_user_confirmation` varies the user policy
with the primary policy fixed at TF. It checks an unconfirmed rise,
restart, confirmation in the next cycle and a user-only clear.
The [generated v10 cases](dem.md#occurrence-counters) distinguish the
four baseline cases from the user CDTC comparisons. ECUC_Dem_00984
remains P because OBD, mixed and J1939 constraints are outside this profile.
The counter-only suite preserves the owner's v10 keys and counts
across debounce writes.

E16 covers [diagnostic snapshots](dem.md#diagnostic-snapshots).
For SWS_Dem_00039, `test_first_record` and `test_restore` check the
event-specific DID bytes and shared access by combined members.
SWS_Dem_00796 remains P. Entries can retain snapshots and external
records together. Internal values are live. Only RAM samples expire on restart.
The [host suite](../tests/integration/dem/native/test_freeze.c)
checks admission, one or more DIDs in reference order and raw reads
through combined members. Together with E14, `test_first_record` covers
SWS_Dem_01062 for primary and user memories with the same DTC value.
`test_reader_failure` and `test_shutdown_capture` check padding,
continued collection and the reporting service. The reader also tries
a nested read before publication (SWS_Dem_00996). For SWS_Dem_00800,
`test_early_report` checks a failure reported before Init across DMC
v2–v5, v9 and v11–v14. A restored failure suppresses a repeated report.
A pass followed by a new failure can add a record while preserving the
first sample. The [configurator cases](dem.md#diagnostic-snapshots)
also exercise v10.
Displacement, clear, aging and shutdown retries test record lifetime.
The [configuration cases](../tests/integration/dem_freeze.cmake) reject
split DIDs, invalid offsets, unsupported triggers and target drift.

For SWS_Dem_CONSTR_06127, the checker accepts record limits only with
calculated numbering. This remains P because Classic sees the projected
tables, not the original ECUC parameter presence. For SWS_Dem_00337,
00581 and 00585, `test_multiple` checks consecutive numbering from 1,
the newest selector and replacement of only the last record at capacity.
`test_last_number` fills all 255 slots, checks a replacement, then reads
records 1, 254 and the newest through the user memory.

For SWS_Dem_00582, 00801, 00802, 01351 and 00803, `test_configured`
reads sparse numbers across combined members, distinguishes pending,
confirmed and cycle transitions, and checks that a first sample survives
a second failure. For SWS_Dem_00479, 0xFF fails in configured mode
and selects the newest calculated record in the other memory.
`test_configured_early` checks startup and aging. `test_configured_release`
checks displacement, rejection and admission after clear.
For SWS_Dem_00798, `test_cycle_retry` admits a previously rejected
DTC on a cycle failure alone. The testFailed record stays absent.
SWS_Dem_00797, 00798, 00800 and 00804 remain P. The host samples at
batch boundaries and uses testFailed for entry storage. SWS_Dem_CONSTR_06129 and the ECUC rows cover
projected references and INDEX order. The checker rejects duplicate
numbers in one memory and invalid trigger masks.

E16 also covers optional [RAM prestorage](dem.md#diagnostic-snapshots).
`test_prestore_pool` checks replacement at capacity, exhaustion, clear and
shutdown. `test_prestore_members` assigns TF, confirmation and repeated
failures to different members of one DTC. `test_prestore_threshold` checks
a failed first write, shutdown retry and an internal monitor. The tests
for rejection, pass and capture before the task cover SWS_Dem_00969,
00465 and 00464 in the serial profile. These remain P for batching and
the two RTE operations remain P for host bindings. ECUC rows describe
the projected tables.

For SWS_Dem_01320–01322 (H), `test_saved_candidates` and
`test_candidate_members` check per-event selection, overwrite, an
all-zero sample, silent restore and consumption. `test_candidate_retry`
checks first-write isolation, clear and shutdown retry. `test_early_candidate`
reconciles passes before Init. `test_candidate_confirmation` checks that
lowering the threshold before a pass retains the sample only for the
earlier confirmation. `test_candidate_late_limit` checks the reverse
order. After a repeated failure and a pass, a later threshold change
must capture fresh data. `test_candidate_late_rise` checks the same
boundary for TF when the stored failure belonged to either member
(SWS_Dem_00465, SWS_Dem_00787 and SWS_Dem_00167).
`test_prestore_rejected` verifies that a rejected
entry cannot recover its consumed candidate at the next boot.
The [counter client](../tests/integration/dem.cmake)
preserves occupied rows. For SWS_Dem_01323 (P), `test_bad_candidates`
rejects a foreign layout, invalid rows and excess occupancy even with a
valid CRC. Detecting changed reader semantics requires a new layout ID
from the generator. ECUC_Dem_00948 (P) covers the projected event subset
and rejection of inconsistent tables, pending direct generation.

For SWS_Dem_00167, `test_early_triggers` checks qualified timer results,
repeated failures across startup and suppression of early FDC notifications.
`test_prestore_early_limit` lowers and raises the threshold before Init.
`test_prestore_early_failure` restores the previous cycle before assigning
confirmation. `test_prestore_early_rise` discards a provisional edge so
the other member supplies the TF sample. These cases connect E04 with
SWS_Dem_00464 and 00969 in E16. E04 stays partial for SWS_Dem_00167
because reports are batched per event.

For E12 and E16, `test_trigger_policies` pairs first-only and updating
records on each of TF, TFTOC, PDTC and CDTC. It checks confirmation by
a second member, pending after a passing cycle, reboot and clear.
SWS_Dem_00163 stays P. E17 adds combined external records within the
serial task and its bounded edge counts.

For SWS_Dem_00799 and 01068, `test_counter_threshold` checks capture
before failure and the combined cycle limit across shutdown.
`test_threshold_retry` covers rejected admission, failed first write and
invalid cycle bytes. `test_timer_and_monitor` checks time debouncing
and direct monitor notifications. For SWS_Dem_CONSTR_06151 and 06155
the checker now accepts a class used only for FDC snapshots. It rejects
missing sources, mixed cycles on the same FDC code and composite triggers.
For SWS_Dem_01308, `test_every_failed` covers repeated FAILED in a
single batch, qualification from PREFAILED and shutdown retry. The
three trigger rows remain P for the serial profile. Inputs are sampled
at task time, the count is bounded and RAM-only gates end at PreInit.

For v15 and v16, `test_sparse_image` checks the first write, deferred
updates, shutdown retry, restart and eviction. `test_bad_records`
checks a failed first write and rejects inconsistent counts, flags
and payloads even with a valid CRC.
E33 checks the optional argument of SWS_Dem_00564 and ECUC_Dem_00951 for
configured frames and external extended records. API, callback and ECUC definitions
remain P. E32 checks reads after capture separately from nested reads
during capture.

E04, E09 and E16 share the v11–v14 cases. For SWS_Dem_01237 and
01238, `test_restore` checks the immediate combined sample, deferred
user sample, eviction and restart. For SWS_Dem_00339 and 00578,
`test_invalid_image` changes flags, ownership, data, layout or version
and recomputes the CRC. A malformed section resets the whole owned block.
SWS_Dem_00340 is P. Successful initialization makes restored data readable
immediately. A corrupt application-owned block still requires repair.
SWS_Dem_00579 is D. The host acts on failed NvM writes. It rolls back
the staged first write and allows a failed shutdown to be retried.
`test_retry` checks that neither failure resamples the frame.

H covers a serial host with client 0 and DMC v2–v5 or v9–v26 for stored state.
SWS_Dem_00339, SWS_Dem_00578 and SWS_Dem_00102 retain P. Only the
native owner repairs all state in its single block. Counter-only mode
requires the application to recover shared data. Service definitions
and ECUC entries remain P. SWS_Dem_00395 and SWS_Dem_01361 remain P pending OBD MIL
and the SHORT and ON_DEMAND modes. RTE, concurrency, migration and
MemIf remain open.

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| E01 | P | [SWS_Dem_00183][E01] | Lifecycle and standard reports |
| E02 | H | [SWS_Dem_00418][E02] | Counter steps and jumps |
| E03 | H | [SWS_Dem_00429][E03] | Timers, monitor results and FDC |
| E04 | P | [SWS_Dem_00675][E04] | Block storage and restart |
| E05 | P | [ECUC_Dem_00659][E05] | Event and class tables |
| E06 | H | [SWS_Dem_01318][E06] | Operation cycles and confirmation |
| E07 | H | [SWS_Dem_01285][E07] | Asynchronous UDS status |
| E08 | H | [SWS_Dem_00441][E08] | DTC selection, combination and clear |
| E09 | H | [SWS_Dem_01237][E09] | First occurrence and shutdown under contention |
| E10 | H | [SWS_Dem_00493][E10] | DTC aging and reoccurrence |
| E11 | H | [SWS_Dem_00566][E11] | Ordinary indicators and WIR |
| E12 | H | [SWS_Dem_00397][E12] | Event memory, overflow and displacement |
| E13 | H | [SWS_Dem_01420][E13] | Explicit initialization of Dem storage |
| E14 | P | [SWS_Dem_01190][E14] | Extended data by event |
| E15 | H | [SWS_Dem_00011][E15] | Occurrence counter per resident entry |
| E16 | P | [SWS_Dem_01191][E16] | UDS freeze frames |
| E17 | P | [SWS_Dem_00809][E17] | External extended records in RAM and NvM |
| E18 | P | [SWS_Dem_91017][E18] | Selected DTC queries and extended data |
| E19 | H | [SWS_Dem_00270][E19] | DTC record locking |
| E20 | H | [SWS_Dem_00071][E20] | Freeze frames by selected DTC |
| E21 | H | [SWS_Dem_00595][E21] | Primary freeze frame filter |
| E22 | H | [SWS_Dem_00061][E22] | UDS DTC status filter |
| E23 | H | [SWS_Dem_00626][E23] | Control of DTC setting |
| E24 | H | [SWS_Dem_00449][E24] | Event enable conditions |
| E25 | H | [SWS_Dem_00003][E25] | Monitor reinitialization |
| E26 | H | [SWS_Dem_01282][E26] | Monitor status changes |
| E27 | H | [SWS_Dem_00016][E27] | Event UDS status changes |
| E28 | H | [SWS_Dem_00284][E28] | Primary DTC status changes |
| E29 | H | [SWS_Dem_01240][E29] | DTC clear notifications |
| E30 | H | [SWS_Dem_00515][E30] | Event clear permission |
| E31 | H | [SWS_Dem_01249][E31] | Clearing events without a DTC |
| E32 | P | [SWS_Dem_00475][E32] | Event data change notifications |
| E33 | P | [SWS_Dem_91037][E33] | Reports with monitor data |
| E34 | P | [SWS_Dem_91040][E34] | Static event availability |
| E35 | P | [SWS_Dem_01080][E35] | Runtime event availability |
| E36 | P | [SWS_Dem_00556][E36] | Event storage conditions |
| V01 | H | [SWS_NvM_00195][V01] | Single-block queue and result |

[E01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=271
[E02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=108
[E03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=114
[E04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=112
[E05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=433
[E06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=72
[E07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=84
[E08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=124
[E09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=231
[E10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=155
[E11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=159
[E12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=101
[E13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=232
[E15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=51
[E17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=139
[E18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=289
[E19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=227
[E20]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=224
[E21]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=222
[E22]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=221
[E23]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=228
[E24]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=127
[E25]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=45
[E26]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=83
[E27]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=90
[E28]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=91
[E29]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=98
[E30]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=100
[E31]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=101
[E32]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=151
[E33]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=272
[E34]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=261
[E35]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=270
[E36]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=272
[E16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=262
[E14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=263
[V01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NVRAMManager.pdf#page=86

## ComM

[Direct users and channels](comm.md) cover two independent networks and
logical channels on a shared bus. U01 checks all six published module
versions and rejects a header mismatch on native and Generic builds
(`SWS_ComM_00418`). U02 takes the minimum over each user's actual links.
U03 rejects a LIGHT start on a shared Silent bus, then withdraws the vote
and permission. The sibling keeps Silent and no minimum timer runs.

U04 checks passive startup followed by the active request when both arrive
together (`SWS_ComM_00902`, `SWS_ComM_00903`, `SWS_ComM_00869`).
Returning from Silent to Ready Sleep requires another successful release
(`SWS_ComM_00296`, `SWS_ComM_00133`). The peer tests reject Nm and
CanSM commands separately and together. Both must succeed before restart.

For [SWS_ComM_00877][U04-restart], `test_last_wake_tick` checks that a
direct vote still reaches CanNm on the last Prepare Bus Sleep tick with
communication limitation disabled. In `test_sleep` the Full observer
withdraws the vote before Nm accepts it. Silent and the receive path
return (`SWS_ComM_00826`, `SWS_ComM_00295`). Peer tests cover withdrawal
before confirmation and after Nm refusal. After Bus Sleep, Nm waits for
a fresh Full indication (`SWS_ComM_00637`, `SWS_ComM_00869`).
`test_restart_with_light_active` checks the sibling holding the bus at Full.

`test_deferred_stop` delays the controller 9 stop indication in both
partitions. Nm stays asleep with Tx disabled and restarts after the bus
comes online. Native and Generic builds reject all six version mismatches,
a handle of 263 that would narrow to 7 and repeated Nm ownership swaps.
The corrected tables rebuild in place.

U05 checks the actual channel fields before narrowing, membership slices,
enum counts, the owning network of each Nm pair and LIGHT ticks for an
arithmetic period. The host schedules by physical handle.
Generated per-channel entry points, PNC, inhibition and RTE integration
remain open.

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| U01 | H | [SWS_ComM_00242][U01] | Lifecycle, versions and errors |
| U02 | H | [SWS_ComM_00176][U02] | Direct requests and actual modes |
| U03 | H | [SWS_ComM_00896][U03] | Permissions and LIGHT timing |
| U04 | H | [SWS_ComM_00288][U04] | FULL startup and sleep |
| U05 | P | [SWS_ComM_00429][U05] | Scheduling and ECU tables |

## CanSM, Nm, CanNm, OsekNm

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| M01 | P | [SWS_CanSM_00023][M01] | Startup and shutdown · SM-01 |
| M02 | P | [SWS_CanSM_00062][M02] | Modes · SM-02–04, 18 |
| M03 | H | [SWS_CanSM_00396][M03] | Indications and retries · SM-05–06 |
| M04 | H | [SWS_CanSM_00064][M04] | Bus-off recovery · SM-07–13 |
| M05 | V | [SWS_CanSM_00609][M05] | Wakeup validation · SM-14 |
| M06 | P | [SWS_CanSM_00399][M06] | PN and Tx timeout · SM-15 |
| M07 | H | [SWS_CanSM_00644][M07] | Passive ECU · SM-16 |
| M08 | H | [SWS_CanSM_00561][M08] | Baud rate · SM-17 |
| N01 | P | [SWS_Nm_00030][N01] | Channel selection and requests |
| N02 | P | [SWS_Nm_00037][N02] | Node and PDU services |
| N03 | P | [SWS_Nm_00154][N03] | Mode and timeout callbacks |
| K01 | P | [SWS_CanNm_00208][K01] | Startup and network states |
| K02 | H | [SWS_CanNm_00219][K02] | Node detection and data |
| K03 | P | [SWS_CanNm_00231][K03] | Reception and confirmation |
| O01 | H | [AOSAR_OsekNm_01][O01] | Direct two-node ring |

See [CanSM](cansm.md) and [network management](network-management.md).
M02 checks BswM Silent, all affected Tx gates and ComM Silent in order
(`SWS_CanSM_00434`, `SWS_CanSM_00541`, `SWS_CanSM_00538`). An immediate
write inside BswM must fail on the draining network. A separate network
still accepts and confirms its frame.
M04 covers `SWS_CanSM_00497` and `SWS_CanSM_00500` on the serial host.
With polling, a queued baud change waits for every member's successful
transmission. Native and Generic builds reject a member without a Tx PDU,
including one with an unused HTH. Switching to the timer restores the build.
A bus-off affects only the owning network. In the grouped case CanSM
also stops the peer (`SWS_CanSM_00653`). Independent networks keep
their pending results. Check the three- and four-tick recovery boundaries
and a fault on the second controller while waiting for confirmations.
In SM-08 the count saturates at the threshold. A further fault must keep L2.
M05 needs timeout evidence for both wakeup waits. M08 checks the latest
NoCom request after the final start indication during a baud rate change.
M06 uses a test double for the CanNm PN callback. K03 leaves the real
service open. N01 selects CanNm on Body and OsekNm on Legacy in `host-three`.

K02 checks a peer repeat request in Normal Operation and Ready Sleep
separately. O01 checks rejoining on a peer Alive before any local restart.

## Shared BSW requirements

| Group | State | Example clause | Scope |
| --- | --- | --- | --- |
| B01 | H | [SWS_BSW_00234][B01] | C99 interface binding |
| B02 | V | [SWS_BSW_00115][B02] | MISRA C compliance |
| B03 | P | [SWS_BSW_00050][B03] | Initialization and teardown |
| B04 | P | [SWS_BSW_00255][B04] | Detection and reporting |
| B05 | H | [SWS_BSW_00133][B05] | Scheduled function discipline |
| B06 | P | [SWS_BSW_00024][B06] | Headers and standard types |
| B07 | H | [SWS_BSW_00006][B07] | Memory mapping headers |
| B08 | P | [SWS_BSW_00123][B08] | Compile-time switches |
| B09 | G | [SWS_BSW_00116][B09] | Configuration variants and tools |
| B10 | P | [SWS_BSW_00038][B10] | Exclusive area descriptions |
| B11 | P | [SWS_BSW_00059][B11] | Published versions |
| B12 | P | [SWS_BSW_00066][B12] | Dem reporting |
| B13 | H | [SWS_Platform_00027][B13] | Platform types |
| B14 | H | [SWS_Std_00005][B14] | Standard types |
| B15 | P | [SWS_Can_00039][B15] | CAN types and modes |
| B16 | H/P/G | [SWS_COMTYPE_00011][B16] | ECU communication types |
| B17 | H | [SWS_Can_00504][B17] | CAN driver pulls |
| B18 | H | [SWS_COMTYPE_00012][B18] | TP buffer types |
| B19 | P | [ECUC_EcuC_00076][B19] | TP metadata layout |

For B16 and B18, [configuration checks](../config/check_metadata.c)
verify qualified types, PDU and retry layouts, and TP encodings.
[External ECU tests](../tests/integration/ecu.cmake) reject a const PDU
ID, missing TP types, boolean or qualified TP aliases, conflicting codes
and extra structure members in native and Generic builds with host tests
off. `SWS_Comtype_00004` stays partial because the
checks cover selected declarations only. ECU-specific generation
(`SWS_Comtype_00015`) remains open.

TP-02 and ADR-17 check Com item types and order against the CanTp tuple
and keep CAN_ID_32 on the frame path. B19 is partial. The host derives
each item width from its type and supports only the listed layouts.

Shared checks include [BSW General][general]. B01 has compile and
link evidence from the [external consumer][ex] for the exercised interfaces.
Compiler warnings and [clang-tidy](../.clang-tidy) cover only part of
MISRA C:2025.
B02 links [host buffer checks](../bsw/README.md) to their callers.
Rule coverage, review and recorded deviations remain necessary. B06 still
needs a review of boolean operations. B10 has comments and pairing tests
but no formal BSW module description for the areas.

[Serial startup][host] sequences initialization and shutdown. Router tables
remain online for the process lifetime. Replacing Det hooks in a fixture
does not establish that repeated initialization is valid for an ECU.
Check initialization ownership, failed startup and teardown with pending
work before replacing the host controller.

B07 covers module mapping headers and host marker checks. See the
[BSW design](../bsw/README.md) for scope and include deviations.
Verify target sections and startup separately.

B08 compares values such as `COM_TX_IPDU_COUNT` explicitly. Host builds
cover zero and positive counts. Tool-driven variants remain open.

B09 separates replaceable pre-compile tables from tool configuration and
link-time or post-build variants. The existing checks consume handwritten
tables. They do not validate object-only reconfiguration.

## Recommended order

1. Close D06 and S05 before multitasking or hardware acceptance. Revisit
   relevant N entries for each new variant, record applicable conditions,
   board and test results, and extend the matrix to unassessed clauses.

[lspec]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf
[rte]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=825
[general]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf
[mode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[bus]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[cfg]: ../config/check_config.c
[com]: ../bsw/communication/Com/src/Com.c
[layout]: ../tests/unit/Com/test_com_layout.c
[comtx]: ../bsw/communication/Com/src/Com_Tx.c
[timeout]: ../tests/acceptance/test_com_timeout.c
[pdur]: ../bsw/communication/PduR/src/PduR.c
[pt]: ../tests/integration/test_pdur_can_tx.c
[lsdur]: ../bsw/communication/LSduR/src/LSduR.c
[lp]: ../tests/integration/test_lsdur_pdur_com.c
[canif]: ../bsw/communication/CanIf/src/CanIf.c
[iu]: ../tests/unit/CanIf/test_canif.c
[caniftx]: ../bsw/communication/CanIf/src/CanIf_Tx.c
[host]: ../tests/support/host_comm.c
[det]: ../bsw/system/Det/src/Det.c
[hooks]: ../tests/support/host_det.c
[stop]: ../tests/check_stop.cmake
[du]: ../tests/unit/Det/test_det.c
[schm]: ../bsw/system/SchM/include/SchM_Com.h
[su]: ../tests/unit/SchM/test_schm.c
[serial]: ../adapters/host/host_schm.c
[ex]: ../tests/consumer/receiver.c
[C01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=87
[C02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=91
[C03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202
[C04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=24
[C05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=110
[C06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[C07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=91
[C08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[C09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[C10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=48
[C11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[C12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=106
[C13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=92
[C14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=97
[C15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=103
[C16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=108
[C17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=117
[C18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=120
[C19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
[C20]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=88
[C21]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=161
[T01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=50
[T02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=27
[T03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[T04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42
[T05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=57
[T06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=45
[T07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=47
[T08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=73
[B19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=194
[B18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=17
[P01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=74
[P02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=79
[P03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=77
[P04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=30
[P05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=28
[P06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=75
[P07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=34
[P08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=83
[P09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=81
[P10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=74
[P11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=57
[P12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=25
[L01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=36
[L02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=40
[L03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=37
[L04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=20
[L05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=18
[L06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=21
[L07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=38
[L08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=37
[L09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=25
[L10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=15
[L11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=20
[L12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=14
[I01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=78
[I02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=89
[I03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=112
[I04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=61
[I05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=197
[I06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=82
[I07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=111
[I08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=79
[I09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=74
[I10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=41
[I11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=86
[I12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=110
[I13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=92
[I14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=81
[I15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=105
[I16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=124
[I17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[I18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[I19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=102
[D01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=18
[D02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=14
[D03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=19
[D04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=20
[D05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=21
[D06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=15
[D07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=23
[D08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=15
[D09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=31
[D10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=11
[S01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=827
[S02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=829
[S03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=845
[S04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=846
[S05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=846
[S06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=877
[S07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=848
[S08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=856
[S09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=864
[S10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=867
[B01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[B02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[B03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=78
[B04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=59
[B05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=41
[B06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=26
[B07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=21
[B08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=38
[B09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=36
[U01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf#page=117
[U02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf#page=121
[U03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf#page=67
[U04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf#page=70
[U04-restart]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf#page=74
[U05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf#page=143
[M01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=62
[M02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=63
[M03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=70
[M04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=69
[M05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=65
[M06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=71
[M07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=68
[M08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=67
[N01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=62
[N02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=71
[N03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=77
[K01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=52
[K02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=59
[K03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=69
[O01]: network-management.md#oseknm
[B11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=92
[B12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=64
[B13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PlatformTypes.pdf#page=18
[B14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_StandardTypes.pdf#page=14
[B15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=56
[B16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=16
[B17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=87
[B10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=42
