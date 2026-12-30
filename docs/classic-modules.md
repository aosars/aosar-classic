# Classic module development matrix

English | [简体中文](classic-modules.zh-CN.md) |
[Roadmap](roadmap.md) | [Requirements](bsw-requirements.md)

<!-- Copyright 2026 AOSAR -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

The goal is full AUTOSAR Classic Platform support. The
[bilingual CSV](classic-modules.csv) covers the R26-11 inventory, including
modules outside the current CAN ECUs. Filter by `Priority`, `Status` and
`Layer` to plan work. Use the [requirements matrix](bsw-requirements.csv)
for individual clauses, deviations and tests.

## What is implemented

Of **101 modules**, twelve have portable code and SchM has a host binding.
The remaining **88** comprise one simulation, three interface substitutes
and 84 modules without an implementation here. All thirteen started modules
still need work. No row claims full conformance.

| Status | Modules | Evidence in this repository |
| --- | ---: | --- |
| Partial | 12 | CanIf, LSduR, PduR, Com, CanTp, CanSM, [ComM](comm.md), Nm, CanNm, Det, [Dem and NvM](dem.md) |
| Binding | 1 | SchM exclusive areas on the host |
| Sim | 1 | Can mailbox and confirmation simulation |
| Stub | 3 | BswM callbacks, IdsM test API, Rte types only |
| Open | 84 | No implementation identified |

The ten libraries are open. The four special files have partial headers
or a binding. Direct [OsekNm](network-management.md) has a partial
implementation as a project extension. It accounts for the fourteenth
module in the clause matrix. Its shared BSW rows describe cross-cutting
requirements. Neither adds an official module.

## Inventory and sources

Count API prefixes in [BSW General, chapter 11][bsw], using decimal IDs.

| Kind | Source | Rows | Counting rule |
| --- | --- | ---: | --- |
| Module | SWS_BSW_91001 | 101 | Include Os, Rte, SchM and one Cdd family |
| Library | SWS_BSW_91000 | 10 | Count common functions separately |
| File | SWS_BSW_91002 | 4 | Platform, Std, Comtype and MemMap |
| Extension | Project | 1 | OsekNm has no assigned CP ID in this list |

Cdd covers 255 and 2048–4095. Driver instances do not add families.
SchM and Rte share the [RTE specification][rte]. LinTp belongs to LinIf.
The [release overview][release] identifies DMA as draft and removes
HWTestManager and the former AUTOSAR FlexRay TP. FrTp remains the ISO
transport. Treat CAN XL separately from Classical CAN and CAN FD.

Cross-check the [CP release catalogue][cp] by document as well. The
official rows reference 113 distinct SWS documents and the [CDD guide][cdd].
[BSW General][bsw] and [Transformer General][xf] apply across rows,
bringing the SWS total to 115. The [layered architecture][layers] guides
integration. Check the [known limitations][limits] and each linked
specification's dependencies, interfaces and ECUC conditions before
implementing a particular variant.

## How to read a row

- `Layer` groups services (`Svc`), hardware abstraction (`Hw`) and drivers
  (`Drv`) by domain. `Device` denotes onboard device abstraction.
  `Complex`, `OS` and `RTE` identify their respective layers.
- `Scope` selects a use case. `Uses` (→) lists key dependencies for that
  target integration, including callbacks and configuration inputs.
  `Optional` (+) covers other features and alternatives. Selecting one
  can make its dependencies mandatory. For example, MemIf can use Ea
  instead of Fee. A dash means no entry. Common types, initialization,
  diagnostics and scheduling still apply where specified.
- These are project integration choices. Bidirectional callbacks can
  create cycles. For example, PduR and LSduR exchange data and
  confirmations. Do not infer startup order or universal mandatory
  dependencies from these edges. For the current CanTp ECU tables,
  [Det remains linked][tp-build] for runtime reports even when development
  checks are off. IdsM depends on the selected event bindings.
- `Evidence` links to a representative repository file. `Reference` links
  to the specification or project contract. `Host`, `MCU` and `Tool` are
  verification tasks. A task in a row does not imply a passing test.

For example, exercise CanTp timeout ordering with
[host frames](../tests/integration/cantp/test_frames.c). Keep interrupt
callbacks 00235 and 00236 open until target tests exercise them.
Network import 00146 needs the configurator. Deriving channel count 00289
from handwritten tables covers a different step.

## Dependency checks

Check the following distinctions against the specifications linked in
the CSV. The host build can cover only part of a target dependency.

- **Configuration.** Apply the [ECU checks](../config/check_metadata.c) to
  `PduIdType` (`uint16`) and `PduLengthType` (`uint32`) when generating ECU
  headers (`SWS_COMTYPE_00005`, `SWS_COMTYPE_00008`). ComXf needs the Com
  layout for configuration and Rte for execution (ComXf §5).
  The [external ECU regression](../tests/integration/ecu.cmake) checks
  directory approval and validates handwritten Com tables through the
  Classic build. Com also checks the Tx fill byte for each I-PDU and
  [initializes the payload](tx-contract.md) on startup and initialized
  restart. The build and Com derive the minimum Tx timeout from signal and
  group ticks (`SWS_Com_00445`). Host tests cover [last-stop error
  callbacks](com-groups.md#unconfirmed-tx-triggers) for NORMAL and TP and
  check the C99 result codes (`SWS_Com_00479`, `SWS_Com_00865`).
  They include mixed confirmation order and restart of another group
  during a callback. [Tx success callbacks](com-tx-timing.md#tx-success-notifications)
  cover periodic and repeated transmissions, explicit requests and buffered
  TP completion (`SWS_Com_00883`, `SWS_Com_91016`). Tests distinguish late
  cycles from retries of retired events. The build checks [callback
  slots and group members](../tests/integration/com_callbacks.cmake).
  Only the first reference owns the group binding. External ECUs can
  select [callout and user headers](bsw-configuration.md#i-pdu-callouts).
  The [C99 application](../tests/consumer/CMakeLists.txt) rejects
  mismatched ECU prototypes in both the binding table and the function
  definitions. It checks missing functions and tables at link time.
  Seven separately linked variants check null slots at initialization.
  With no optional headers, link and run each of the seven bindings alone.
  TP-14 checks invalid data from either member and TP-30 exercises
  timeout slot 65535. Both directions compile
  separately with 65535 groups using shadow, array or mixed access.
  Com checks unused signal fields, signed substitutes and both deadline
  intervals against each declared [time base](bsw-configuration.md#com-groups-and-reception-deadlines).
  TP-16 checks independent Rx timers and shared minima from different
  signals. `Com_Init` checks NORMAL and TP Tx sources in one linear pass.
  Direct tests cover duplicates, swaps across ranges and out-of-range
  IDs with DET off and on. For each of 21 placements of the two NORMAL
  rows among five TP rows the validator accepts 240 of 823543 maps.
  TP-30/31 check late CTS
  and CF confirmation, simultaneous and staggered deadlines and recovery
  with cancellation enabled on both buses, neither or just one.
  [META-29](com-metadata.md#acceptance-contract) checks Tx address limits
  at initialization and independent local Rx defaults. The build rejects
  missing and reordered items in each slot twice and checks that all
  three configuration objects recover. Large Data Path callbacks,
  ARXML references, conversion from seconds and post-build variants remain
  open.
  [Tx transfer properties](bsw-configuration.md#tx-transfer-properties)
  cover all five policies on the host. Check member selection in reference
  order and compare actual lengths before FD padding. Generate the same
  settings from ARXML in the configurator.
  [Com diagnostics](host-runtime.md#com-diagnostics) cover 35 development
  service IDs, invalid confirmations and retry states, and simultaneous TP
  skips. An [independent IF peer](bsw-configuration.md#retained-if-buffers)
  checks retained Tx images, independent pull results, group restarts,
  Rx ACK timing, serialized release and loss reports with DET and Retry
  independently off and on. A delayed copy preserves each shared timeout
  result across monitoring restart. Check zero and positive first
  intervals together, independent update bits and unmonitored fields.
  Check both slot tables at initialization and reject combined TP and
  retained counts above capacity at compile time. At exact capacity
  exercise delayed copies with one TP I-PDU in each direction and reject
  swapped IF slots, incorrect TP bindings and retention on TP.
  Native and cross builds check DET and reject
  retention on Classical CAN and CAN FD. Verify stack bounds, interrupt ordering,
  DMA faults and cache maintenance on the MCU.
  A [single CanIf](bsw-configuration.md#canif-controller-ownership)
  maps sparse host IDs, HRHs and HTHs to separate state slots. Check
  the network partition, NM pairs and reverse FC with the ECU checker.
  Verify independent and grouped bus-off recovery, polling eligibility
  and mailbox drain through BswM callbacks.
  Direct table generation and real controller timing remain open.
  [Optional NORMAL routes](bsw-configuration.md#optional-normal-routes)
  cover pure TP and independent Rx and Tx prefixes. Both compilers check
  CanIf and Com totals. Verify rejection of disabled inputs, Com delivery,
  reverse FC and confirmations across CanIf, LSduR, CanTp and PduR.
  Rotate the three TP slot maps independently. After a rejected change
  to confirmation maps or target counts, restore the configuration and
  compare native and Generic objects.
  [Com metadata](com-metadata.md#acceptance-contract) defaults to off.
  Test zero slots, typed defaults and one-shot overrides across NORMAL
  and buffered TP group restarts. Check
  [TP timeout cancellation](com-tp.md#deadlines-and-shutdown) against
  both switches and the mapped CanTp route. Check
  [timeout event IDs](bsw-configuration.md#com-timeout-events) before
  narrowing. Sweep every 16-bit ID with one, 32768 and 65535 entries.
  Verify the Dem prototype and status codes at compile time. Import
  typed IDs from `Dem.h`. Check the optional
  [generated event table](bsw-configuration.md#generated-dem-event-tables)
  for ordered keys, BSW ownership, standard reporting and supported
  counter or time classes for Com. Verify both debounce switches in the
  preprocessor and in C. Check the widths and signedness of thresholds
  and steps. Exercise the final counter and time class in full tables,
  shared Rx and Tx events and recovery after target-only errors.
  Compare Com time bases, metadata capacities and Dem settings across
  compilers, including event count macro presence and the values of
  generated Dem symbols through the last of 65535 keys. Verify all six
  bindings after recovery. Local ECU samples cover rescaled deadlines,
  metadata and TP addressing, and shared event references.
  After removing and restoring an Rx
  or Tx event, read back all entries and six bindings. Check Retry on
  and off. Reject an invalid last entry in a full table. Check FD group
  replacement before Dem reports. Use the Dem stub to check Tx reports
  and [repeated Classical CAN and FD expiry](com-groups.md#acceptance-contract)
  through separate refreshes, 20 monitoring handoffs, rejection,
  group restart and reinitialization.
  Check that a synchronous Dem callback can rewrite a signal or restart
  its group. Comtype and Com remain partial. For the production ECU,
  verify time conversion, metadata defaults and references to metadata
  items and Dem events in ARXML. Check how the installed Dem reports
  and debounces events. Verify the ABI on the MCU.
- **Runtime reporting.** LSduR, PduR and Spi require `Det_ReportRuntimeError`
  (`CP_SWS_LSduR_91015`, `SWS_PduR_91001`, `SWS_Spi_00389`). Verify this
  separately from [host development checks](../bsw/CMakeLists.txt).
- **Bus interfaces.** FrNm reads the cycle from FrIf (`SWS_FrNm_00375`).
  CanXL calls CanIf (`CP_SWS_CanXL_10022`). LinSM, FrSM, EthSM and J1939Nm
  notify BswM (`SWS_LinSM_00229`, `SWS_FrSM_00096`, `SWS_EthSM_91002`
  and `SWS_J1939Nm_00040`).
- **Selected features.** WdgM deadline supervision uses the OS counter
  assigned to each supervised entity (`ECUC_WdgM_00361`, `SWS_WdgM_00373`).
  The draft Mka requirements use NvM for dynamic PAE settings. Verify
  their effect on the next power cycle (`CP_SWS_Mka_91006`,
  `CP_SWS_Mka_00027`).

## Development order

P0 establishes the inventory. P1–P9 order project work. Dependencies may
start earlier, and a board milestone can run alongside host development.
Every group stays in scope even when an ECU omits it.

| Priority | Modules | First integration result |
| --- | ---: | --- |
| P1 | 2 | Check types, external Com tables, signal layouts, groups, callbacks, Tx initialization, transfer properties, deadline intervals and events, TP cancellation, diagnostics, retained IF buffers, metadata and optional NORMAL routes alongside TP. Integrate ARXML output and CanTp references |
| P2 | 2 | Route and cancel IF and TP traffic through PduR and LSduR |
| P3 | 3 | Exercise CanIf, Det and SchM failure paths |
| P4 | 5 | Connect Dcm, event memory and inhibition. P1 covers Dem cycles, UDS state, DTC lookup, status, severity and FDC filters, synchronous monitor FDC reads, optionally persistent FDC peaks, RAM operation cycle counters, severity and functional unit reads, allocation, overflow, displacement with ordered recovery, clear, aging, DTC record locking, primary freeze frame enumeration, event and DTC reads of live internal and optionally persistent external extended data, per-event RAM or NvM prestorage, event and DTC reads of optionally persistent freeze frames with calculated or configured numbers, ordinary indicators and explicit block initialization |
| P5 | 6 | Coordinate startup, communication and network sleep. P1 already exercises direct ComM users with CanSM and Nm |
| P6 | 14 | Bind OS, RTE, drivers, storage and the CRC library. P1 checks queued permanent and temporary RAM, initialization writes, DMC v2–v5 recovery and v9–v24 first writes and shutdown with competing entries on one NvM block |
| P7 | 30 | Add I/O, supervision, protection, timing and nine more libraries |
| P8 | 19 | Add CAN XL, LIN, FlexRay, J1939 and bus time synchronization |
| P9 | 20 | Test Ethernet, IP services, DDS, charging and remote data capture |

## Platform work across modules

Track these products alongside the module rows. Several depend on the
same model and contribute no additional module IDs.

- **ECU and system descriptions.** Import and export ARXML with the
  ECU Configuration, System and ECU Resource templates. Reorder host
  input, reject broken references and verify resource assignments on target.
- **Components, RTE and OS.** Process the Software Component, BSW Module
  Description and Timing Extensions templates. Check runnable and port
  connections on the host. Measure task and ISR deadlines on the MCU.
- **Application interfaces.** Import the standard interface model and
  its examples. Validate data types and port compatibility on the host,
  then exchange signals between generated components on the target.
- **Diagnostics.** Resolve the Diagnostic Extract into service and event
  tables. Use fixtures on the host and check timing and storage on hardware.
- **Distribution and integration.** Version shared models, board bindings
  and generated files. Rebuild generated ECUs and compare CLI and GUI
  results on the host. Verify startup, ABI and partitions on target.

Use the R26-11 [ECU configuration specification][ecuc], the other six CP
templates in the [catalogue][cp] and applicable Foundation definitions.
Review BSW-wide requirements and the [MISRA baseline](misra-baseline.md)
for each increment. The inventory alone establishes neither clause
coverage nor a safety assessment.

## Per-module checks

Edit [classic-modules.csv](classic-modules.csv) once for both languages.
When a module starts, link its evidence and add the selected clauses to
the requirements matrix. The offline [documentation checks][build] compare
the module status and priority totals in both languages with the CSV.
They check inventory counts, local evidence, dependency names and the
format and number of specification references. Check external links,
document identity and dependency conditions against the release separately.
The site groups rows by priority below. Reconcile all three chapter 11
lists and the release catalogue before updating the expected counts.

[bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=95
[rte]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf
[release]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=17
[cp]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=21
[limits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=30
[cdd]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_EXP_CDDDesignAndIntegrationGuideline.pdf
[xf]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_TransformerGeneral.pdf
[layers]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_EXP_LayeredSoftwareArchitecture.pdf
[ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf
[tp-build]: ../bsw/communication/CanTp/CMakeLists.txt
[build]: ../CONTRIBUTING.md#documentation-site
