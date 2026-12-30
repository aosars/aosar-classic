# Classic roadmap and acceptance criteria

English | [简体中文](roadmap.zh-CN.md) |
[Project roadmap](https://github.com/aosars/aosar/blob/main/ROADMAP.md) |
[Architecture](architecture.md) | [ECU configuration](../config/README.md)

The goal is full AUTOSAR Classic Platform support. Each milestone validates
specific configurations. Version labels imply no release dates or compatibility
guarantees.

## Module coverage

The [P0 module matrix](classic-modules.md) covers all 101 R26-11 module
families, ten libraries and four special files. It tracks project extensions
separately. The [requirements matrix](bsw-requirements.md) records selected
clauses and test evidence. See [CanSM](cansm.md) and
[network management](network-management.md) for acceptance criteria.

The host exercises IF routes through Com, PduR, LSduR and CanIf.
[Buffered TP](com-tp.md) adds CanTp between PduR and LSduR.
SchM binds exclusive areas, Det dispatches error hooks and the host
simulates the CAN driver. MCU timing and concurrent execution still
need target evidence.

## Development priorities

P1 defines the Classic [ECU contract](bsw-configuration.md#com-table-contract).
The runtime and C configuration checks can advance independently of the
[ARXML generation work](#configuration-automation). Keep Classical CAN
and CAN FD covered. Verify CanTp network import separately from channel
derivation.

P2–P3 extend routing, cancellation, diagnostics and scheduling. P4–P6
connect diagnostic and mode services, storage, OS, RTE and hardware.
Start board bindings when hardware is available. P7 covers remaining
device services, libraries, supervision and protection. P8–P9 extend to
CAN XL, LIN, FlexRay, J1939, Ethernet and service-oriented communication.
Use the [matrix](classic-modules.csv) for each module's dependencies,
host checks, MCU tests and configuration tasks. Priorities can overlap.
Version milestones below validate specific integrations along that path.

### Next integrations with the configurator

The generated `classic-can-networks` and `can-grouped` tables now use
[native CanIf and CanSM](bsw-configuration.md#canif-controller-ownership)
directly with Tx HTHs 3, 2, 2, 3. [Native ComM](comm.md) exercised direct
requests and actual modes on isolated copies of both profiles,
`classic-comm`, `nm-channels` and `can-sparse`. On independent networks,
handles 3 and 7 recover separately. The shared layout aggregates demand
on physical handle 7. Host tests cover rejected shared starts, overlapping
wake requests, cancellation and restart on the last Prepare Bus Sleep tick.
After physical shutdown ComM waits for a fresh Full indication. The direct
user of `classic-comm-pnc` also passed in isolation. The full PNC profile
still uses its application adapter.

[Native Dem and NvM](dem.md) cover standard reports, counter and time
debouncing, cycles, UDS status, DTC selection, clear and aging.
[Memory entries](dem.md#event-memory-entries) now support origin-specific
capacity, sticky overflow and three displacement policies. Ordinary
indicators track activation and healing independently. Automatic WIR
survives restart through the lamp counters. External requests require
reassertion. A serial application can own DMC v2–v5 with optional
counter slots. DMC v9 restores competing entries, order and overflow.
A first write updates the admitted DTC and the necessary slot changes.
Shutdown commits the remaining live state. Counter-only mode preserves
opaque state through v24. NvM queues permanent or temporary RAM.
Dem can [initialize its own block](dem.md#explicit-block-initialization),
report the asynchronous result and retry frozen shutdown writes.
ComM tests delay the controller stop indication and check all six
public version fields.

1. DMC v10 adds [occurrence counters](dem.md#occurrence-counters) to
   ordered entries. Host checks cover directly generated v10 tables and
   layout IDs, including the eight former preview cases, and v9 compatibility.
   [Diagnostic snapshots](dem.md#diagnostic-snapshots) support 1–255
   calculated records per DTC or configured numbers 0x01–0xFE. Direct
   generation covers v11–v18, including FDC threshold and every-failure
   capture. Generated RAM and v19/v20 NvM prestorage tables passed
   restart checks. Generated RAM and v21/v22 external records passed
   on Classical CAN and CAN FD. Client 0 can filter UDS DTCs by status
   and severity, list primary freeze frames and lock and read freeze frames
   and extended data by DTC. Integrate multi-call Dcm reads next.
   Keep initialization separate from migration.
   Compare OBD MIL, permanent codes, OBD separation and migration
   with configurator images before taking over later block
   formats. Bind MemIf and test power interruption on the target.
2. Extend ComM to indirect PNC users, inhibition and per-channel tasks.
   Check standard driver IDs and timed recovery for receive-only members.
   Verify controller interrupts, concurrent requests and recovery on the MCU.

## v0.1 Host reception and replaceable configuration

The [default ECU](../config/host/) passed [RX-01 through RX-08](rx-contract.md)
on Windows and Linux. The [host-three ECU](../config/host-three/) uses one HRH
and LSduR input handles distinct from CanIf filter indices.
[Integration tests](../tests/integration/test_config_rx.c) check initial values,
minimum-length frames and signal isolation on each route.

Switch [ECU configurations](bsw-configuration.md) without changing module code
or build files. C99 callers can link the C11 host libraries with
`BUILD_TESTING` off.

## v0.2 Signals and transmission

- [Multi-signal reception](../config/README.md#multi-signal-reception) passes
  on `host-three`. The [integration test](../tests/integration/test_config_rx.c)
  decodes `A5 3C 7E` on `0x777` as `0x5`, `0x3CA` and `0x7E`. CanIf rejects
  `36` alone. A direct `Com_RxIndication` changes only the first field to
  `0x6` at the next Rx tick.
- On `host-three`, short and 64-byte FD frames share IDs with Classical CAN
  frames. Tests verify signal isolation and decode the last two bytes.
  Extended IDs exercise exact, masked and range filtering on the same HRH.
- [Layout tests](../tests/unit/Com/test_com_layout.c) read `12 34` as `0x3412`
  from bit 0 in little endian and `0x1234` from bit 7 in big endian.
  Reads use signal handles regardless of reference order. RX-01 through RX-08
  still pass.
- [TX-01 through TX-10](tx-contract.md#acceptance-criteria) pass on Windows
  and Linux across the two host configurations. They cover Classical CAN,
  64-byte CAN FD, asynchronous confirmation, [Com Tx deadlines][dm]
  and simulated stop and recovery after bus-off. IF cancellation through
  LSduR remains open. CanTp already handles transmit and receive cancellation.
- [SM-01 through SM-18](cansm.md#acceptance-contract) pass on the host,
  including bus-off recovery, wake validation, PN shutdown, Tx timeout
  recovery, ECU passive mode and baud changes.

## Next Com milestones

[GRP-01 to GRP-19 and DM-01 to DM-17](com-groups.md#acceptance-contract)
pass on `host-three`, including independent Rx timers and update bits.
[Mixed reception](rx-contract.md) covers immediate and deferred I-PDUs.
Signal invalidation and all eight [receive filters](rx-contract.md#signal-filtering)
support signed and unsigned 8-, 16-, 32- and 64-bit signals, including recovery
after timeout. Single-bit `BOOLEAN` signals support the six applicable
filters on Classical CAN and CAN FD. `FLOAT32` and `FLOAT64` preserve IEEE 754
bits. They share three filters with `UINT8_N` and `UINT8_DYN` arrays.
Dynamic signals use the actual I-PDU length, including FD padding on
direct reception. Signal groups support shadow buffers and atomic
access to serialized byte arrays.
[Tx update bits](tx-contract.md#transmit-update-bits) cover all three clearing
events at the Com boundary. Host tests observe Rx and Tx deadline reports
through a Dem stub. Native Dem also receives Com Tx and CanSM bus-off
reports for a shared event on Classical CAN and CAN FD.

[Transmit timing](com-tx-timing.md#acceptance-contract) covers MDT, N-Times
and Retry on Classical CAN and CAN FD. RET-01 through RET-13 and INT-01
through INT-05 complement the TX-01 through TX-10 baseline.

[Explicit sends](com-explicit-send.md#acceptance-contract) pass TRG-01 through
TRG-16, including CAN ID selection from metadata on `host-three`.

[Metadata](com-metadata.md#acceptance-contract) passes META-01–29,
including Rx shadow snapshots, deferred IDs and CAN FD loopback.
Group restarts check temporary, persistent and default values on
NORMAL and buffered TP routes.

[I-PDU callouts](com-callouts.md#acceptance-contract) cover Rx, Tx,
direct pulls and their interactions on the host (CAL-01–24).

[Routed pulls](com-trigger-transmit.md#acceptance-contract) cover mixed
Classical CAN and CAN FD paths through CanIf, LSduR, PduR and Com
(PULL-01–24).

[Buffered TP](com-tp.md#acceptance-contract) covers singlecast validation
and Com–PduR reception and transmission with test peers (TP-01–32).
[CanTp](cantp.md#acceptance-contract) routes Classical CAN and CAN FD
frames via LSduR and CanIf, including 29-bit IDs. Host tests cover single
and segmented transfers, flow control and STmin in both directions.
TP-33–36 pass with [Com loopback](../tests/integration/cantp/stack/test_stack.c)
and controlled peers. Large Data Path and TP gateways remain separate.

TP-37 uses controlled peers to check unexpected frames and shared Rx
channels. TP-38 checks full blocks and consecutive WAIT limits.
TP-39 checks offline parameter updates and nested reception.
TP-40 checks sequence wrap, diagnostic values and recovery without reinitialization.
TP-41 checks the public configuration boundary and per-channel N_Bs expiry.
TP-42 checks task period consistency and tick rounding for six timers and STmin.
TP-43 checks 32-bit FF_DL, route lengths and recovery after OVFLW timeout.
TP-44 checks timing limits, rejected tables and sequence errors across wrap.
PTX-01–20 cover the optional [CanTp queue](cantp-pending-tx.md)
on Classical CAN and CAN FD with controlled peers and Com loopback.

SEV-01–04 cover optional [CanTp event bindings](cantp-security-events.md)
and the host IdsM recorder. SEV-05–09 cover the WAIT limit, N_Ar, N_Cr
and wrong sequence numbers. SEV-10–12 cover peer overflow, invalid flow
status and N_Bs expiry. SEV-13–17 cover unexpected starts, Rx padding
and functional FF rejection. SEV-18–20 cover FC event selection, simultaneous
timeouts and cancellation after queue promotion. Full IdsM processing
remains separate.

[CanTp addressing](cantp-addressing.md#acceptance-contract) checks address
sources and PF statically (ADR-01–06). Specific dynamic IDs work in both
directions (ADR-07–09). Generic addressing and session matching pass on
both buses at the CanTp boundaries (ADR-10–15). Shared routing, item
order, queue isolation, frame limits and Com loopback pass on the host
(ADR-16–20). Derivation and initialization share checks for frame capacity,
bus type, ID width and static address pairs (ADR-21–22).
ADR-23 checks sparse N-SDU IDs, PduR callbacks and LSduR frame handles.
ADR-24 checks FC selection across Extended and Mixed 11 senders.
ADR-25 checks the pre-compile FD switch during configuration and initialization.
ADR-26 checks shared outgoing FC prefixes and loops replies back to both senders.
ADR-27 checks shared data and FC inputs with PCI at different offsets.
ADR-28 checks sparse N-SDU IDs up to 65535 through PduR and CanTp.
ADR-29 rejects duplicate route handles before replacing an active table.
ADR-30 checks 16-bit frame handles and the capacity shared by IF, NM and TP.
ADR-31 checks data and FC routing with independently numbered confirmations.
ADR-32 checks separate Rx and Tx frame tables and recovery after CTS failure.
ADR-33 checks block grants and WAIT across all supported frame capacities.
ADR-34 checks consecutive WAITs, late confirmation and unequal Rx/Tx lengths.
ADR-35 checks N_Bs renewal on WAIT delivery and two shorter FD capacities.
ADR-36 checks the full N_Bs after each WAIT, tick rounding and peer budgets.
ADR-37 checks late WAIT confirmations after both timeouts, per-route
jitter budgets and both directions of the 12/32-byte FD pairing.
ADR-38 delays confirmation another 14 ticks, checks for extra copies
and tests unequal route budgets and swapped 20/24-byte FD capacities.
ADR-39 checks every delayed tick, FC contention before confirmation,
immediate reuse afterwards, both timer splits on each Rx route and
a CanIf output length that matches neither FD capacity.
ADR-40 checks CF retries after STmin, independent N_Cs, N_As and N_Cr
deadlines, late confirmations and the peer budget on each Tx route.
ADR-41 checks every STmin byte, including local rejection of reserved
codes, the sender's 127 ms fallback and recovery on the next SDU.
ADR-42 checks how a delayed CTS reduces the remaining gap while
preserving the full N_Cs budget for a busy sender.
ADR-43 separates CTS confirmation from delivery, checks lost CTS and
CF2 on the last retry, and tests each Tx route's peer limit in cross builds.
ADR-44 checks delivery on either side of N_Bs expiry, delayed CTS
confirmation after both failures and per-route budgets at 100 µs.
ADR-45 checks CTS delivery during simultaneous N_Cr and N_Bs expiry
and tracks backdated ECU changes separately for configuration, CanTp
and PduR in Ninja builds.
ADR-46 checks cancellation and BS access with separate Rx and Tx IDs
on one channel and varies both ID limits in the same cross build.
ADR-47 exercises six ID pairs across cancellation and restart, then
checks linked tables after recovery for eight Rx/Tx capacity pairs.
ADR-48 covers two full blocks, cancellation while awaiting the final
CF and recovery by changing an ID within a reduced range.
ADR-49 checks the last CTS confirmation, full and one-byte final CFs
and rejection of occupied IDs after downsizing.
ADR-50 distinguishes third-CTS and final-CF timeouts and checks ID
repairs across the first and last bitmap group boundaries.
ADR-51 checks the last tick before expiry, BS reuse after timeout
and sparse ID collisions across multiple groups.
ADR-52 checks N_Cr renewal at CF5, CTS results after reception ends
and callback IDs after resizing the last bitmap group.
ADR-53 checks the renewed N_Cr deadline, immediate reuse after late
CTS results and duplicate rejection with unsorted high IDs.
ADR-54 adds non-final CF6 expiry, CTS delays up to 255 ticks and
duplicate checks across bitmap word and group boundaries.
ADR-55 checks 36 CF gap pairs, cancellation with two CFs left,
first reuse on either address and two more bitmap boundaries.
ADR-56 adds CF7 timeout and recovery, cancellation on both reused
addresses, fixed-BS loopbacks, OVFLW failures and two ID orders.
ADR-57 checks same-tick recovery on either address, cancellation with
fixed BS, independent N_Ar and N_Br deadlines while OVFLW is pending,
and two ascending ID pairs.
ADR-58 covers CTS delays of 0–255 ticks, cancellation on first reuse
after CF7 expiry, 124 OVFLW cases with per-tick poll checks and two
more ascending ID pairs.
ADR-59 checks N_Br at upper callback entry, all ordered byte-sized
OVFLW timing pairs under four budgets and two descending ID pairs.
ADR-60 checks repeated full blocks and final CFs, extends the OVFLW
sweep to eight budgets and tests two more sparse ID boundaries.
ADR-61 extends the callback checks to CF15, completes the 16 tick
pairs for OVFLW and checks both ID boundaries in ascending order.
ADR-62 checks all FD lengths from 10 to 160 bytes, both ends of
the timer intervals and two more descending ID pairs.
ADR-63 exchanges the local N_Br values, crosses lower and upper
timer endpoints and repeats both ID checks in ascending order.
ADR-64 covers both FD waits in both budget orders, tests one
microsecond inside each mixed endpoint and checks two more ID
boundaries. Linux release CI runs the shared cross build once.
ADR-65 checks N_Cr before each CF, alternates one and two ticks
on FD, pairs both low and both high inner timer values and
repeats the ADR-64 binding checks in descending order.
ADR-66 checks FD CFs that arrive without an intervening main
cycle, swaps the 500 and 501 µs offsets of the two receive timers
and tests descending IDs across another bitmap group and word.
ADR-67 varies both Classical CAN waits independently of FD,
samples FF arrival at equal midpoint offsets and checks all
four duplicate IDs per direction on copies of each linked table.
ADR-68 distinguishes 1 µs from 999 µs left before a CF, checks
expiry on the next tick and verifies the PduR return path and
Rx metadata flags after a one-sided ID range change.
ADR-69 covers overlapping Classic and FD receivers, N_Cr budgets
one microsecond apart and all pairwise PduR route swaps. Two Linux
build directories let CTest run the incremental checks in parallel.

ADR-70 checks interleaved reception through completion, including
one timeout and one success. Eight PduR rotations exercise wrong
destinations with unique IDs. The large timing grids stay unchanged.

ADR-71 follows both receivers through late final frames and a second
timeout. It checks the no-FC timer policy on both buses and keeps
full PduR permutations outside the default CI jobs.
ADR-72 covers immediate reuse, repeated final frames and rejection of
invalid budgets during overlapping receptions. Check Tx confirmations
in the same frame tests without extending the large CI sweeps.
ADR-73 adds staggered CF1s, both late-frame orders around SF reuse
and segmented confirmation failures. Reuse the original readback
checker after restoring each ID range. Keep both ECU object checks.
ADR-74 covers both CF2 orders at every live CF1 gap, rejection during
each joint wait tick and fresh SF data after a failed confirmation.
ADR-75 extends the deadline checks to CF1 gaps of three and four ticks,
joint N_Cr expiry after configuration rejection and independent N_As
budgets on the failed frame and the next SF.
ADR-76 keeps the surviving receiver active until its last live tick,
checks Tx budget rejection during two live receptions and varies the
two confirmation delays independently on both buses.
ADR-77 covers reversed expiry order, keeps the changed BS and STmin
through rejected Tx budgets with jitter, and checks immediate handle
reuse after an SF timeout and late confirmation.

## Configuration automation

Classic builds with handwritten C tables.
[AOSAR Configurator](https://github.com/aosars/aosar-configurator)
is a separate tool in development to validate ECU configurations in ARXML
and generate C tables, starting with Com.

1. **Classic P1, host evidence.** The
   [external ECU regression](../tests/integration/ecu.cmake)
   rejects unapproved directories and checks type qualifiers, PDU and
   retry layouts, and Com table bounds for approved ECUs.
   Compatible receive-only tables run RX-01 through RX-08. After rejection,
   the test verifies recovery with a 64-byte CAN FD frame. The Linux cross
   check uses the host ABI. The build and `Com_Init` reject Tx fill values
   above 255. [Classical CAN and FD tests](../tests/acceptance/test_com_pull.c)
   and [buffered TP tests](../tests/unit/Com/tptx/test_tp_tx.c) verify
   signal values, unused bits and update bits after initialization.
   The build and Com derive one regular timeout per I-PDU from signal and
   group ticks. [TX-08](../tests/acceptance/test_com_timeout.c) checks
   the shortest enabled period and the first window after restart.
   [GRP-09–18](com-groups.md#acceptance-contract) check independent
   deadlines, shared ownership, last-stop errors and recovery after bus-off.
   [Tx success callbacks](com-tx-timing.md#tx-success-notifications)
   cover signals and groups, including N+1 and inline TP completion
   (`SWS_Com_00883`, `SWS_Com_91016`). NT-11 and RET-06 check delayed cycles
   and retries after a mode switch. External ECU checks reject stale
   deadline fields, inconsistent callback counts, invalid indices and
   misplaced bindings.
   A C99 caller checks all four service results and CAN FD notifications.
   [NT-12–19 and RET-07–16](com-tx-timing.md#transfer-properties) cover
   all five transfer properties (`ECUC_Com_00232`), dynamic length,
   member selection, single sends queued from a hook, first deadlines and
   unchanged writes.
   GRP-19 checks independent pulls after restart.
   [DIAG-01–07](host-runtime.md#com-diagnostics) cover all four development
   errors (`SWS_Com_91014`), paired DET checks, pending confirmations and
   invalid TP retry states. DIAG-04 checks two skips before a timeout
   notification and recovery on the original schedule.
   DIAG-06/07 verify `COM_E_IPDU_LOST` on an independent IF peer. The
   [retained buffer profile](bsw-configuration.md#retained-if-buffers)
   covers Tx alignment, independent pulls, stop before and after inline
   confirmation, shared Rx deadlines, surplus data, ACK timing, failed
   copies and serialized release. Check mixed zero and positive first
   intervals on a shared timer, independent update bits and separate Dem
   reports across expiry and monitoring restart during a copy.
   Compile the retention combinations and reject invalid slots at
   initialization. Both runtime errors and TP exclusion
   have host evidence (`SWS_Com_91015`, `SWS_Com_CONSTR_00960`).
   Keep retention disabled on Classical CAN and CAN FD. Integrate a
   capable lower route before testing DMA, cache coherency and interrupts
   on target.
   [External TP routing](bsw-configuration.md#optional-normal-routes)
   covers pure TP, NORMAL Tx only, both directions and NORMAL Rx only.
   Native and Generic builds check the Com and CanIf totals independently
   and reject incorrect maps. Host tests check rejection with no NORMAL
   input, reverse FC, payloads and ACK timing on both buses.
   Separate TP input, output and confirmation maps exercise slot zero.
   Verify each confirmation map repair before changing the next map.
   The metadata switch defaults to off (`ECUC_Com_10004`, H). Native
   and Generic builds reject stale slot counts. Generic also rejects
   target-only changes. The host checks default-on cancellation support
   (`ECUC_Com_10000`, H) and [TP cancellation](com-tp.md#deadlines-and-shutdown)
   with overlapping Rx and Tx in a serial loopback. Tests cover both Rx
   monitoring settings and Dem reporting on each monitored Tx success
   (`SWS_Com_00909`, H), including synchronous callback writes and
   group restarts. The host checks [six ordinary notifications and
   group membership](bsw-requirements.md), including the last 16-bit slot,
   recovery after shrinking the table and group notification when a later
   member detects invalid data. Build checks cover 65535 groups with
   shadow, array or mixed access in either direction and reject a
   combined count of 65536.
   External ECUs can select
   [callout and user headers](bsw-configuration.md#i-pdu-callouts)
   (`ECUC_Com_10001`, `ECUC_Com_10032`, H). Check ECU prototypes against
   the binding table and the implementation separately. Exercise each of
   the seven bindings alone without either selector. Check TX_ERR linkage
   and missing application functions and tables. Test initialization with a null
   final slot in each of seven tables in turn.
   Large Data Path callbacks and post-build
   groups remain open (`ECUC_Com_10034`, `ECUC_Com_00345`, `ECUC_Com_00520`).
   Com checks signal bindings and both deadline intervals before taking
   minima. Declared Rx and Tx periods enable the 3600-second limit.
   TP-16 checks shared and independent timers. Full signal references,
   source seconds and variants remain open (`ECUC_Com_00344`,
   `ECUC_Com_00183`, `ECUC_Com_00263`), leaving 12 partial Com entries.
   The host checks Tx source ranges and uniqueness at initialization
   with DET off and on. Check all 823543 mappings for each of 21
   placements of two NORMAL rows among five TP rows. Sixteen time-base
   combinations and 612 tick pairs check the 3600-second boundary and
   omitted periods. TP-30/31 cover
   late CTS, CF confirmation, overlapping Tx deadlines and independent
   Dem reports with cancellation on neither, either or both routes.
   Check Com's choice with both CanTp peers capable of cancellation.
   Generate NORMAL and Com Rx cancellation settings once the lower
   layer supports them and Com has a use case (`ECUC_Com_00709`).
   [META-29](com-metadata.md#acceptance-contract) checks TP defaults at
   initialization and across Com, PduR and CanTp. Global item references
   and values before conversion still need ARXML evidence
   (`ECUC_Com_10023`, `ECUC_Com_10024`). The build and `Com_Init` check
   [Dem event bindings](bsw-configuration.md#com-timeout-events) against
   the owner's deadline and an optional list of eligible IDs. The
   [lookup tests](../tests/unit/Com/test_events.c) cover every 16-bit ID
   with singleton, sparse and full tables. Reject an invalid final ID in
   a full table. DM-13 through DM-17 check repeated battery and FD group
   expiry, independent refresh, monitoring ownership changes,
   replacement before Dem reporting,
   rejection and restart. External builds check the Dem API and read
   back six bindings after Rx and Tx table reductions and Retry changes.
   With the [generated tables](bsw-configuration.md#generated-dem-event-tables),
   verify the Com subset against BSW event kind, standard reporting
   and the referenced counter or time classes. Check switch consistency
   and track headers and tables in the same ECU directory. Verify threshold
   and step types, shared IDs and recovery after target-only errors.
   Exercise 65535 events and both class tables at capacity. Keep unrelated
   events.
   `ECUC_Com_10047` remains P pending complete ECU references and
   target evidence. The host checks generated event and class mappings.
   Check generated Rx and Tx clocks, metadata capacities and Dem settings
   against the native checker during target compilation. Verify event
   count macro presence and generated IDs even at equal capacity.
   Check the last of 65535 symbols and recovery with typed IDs. Local ECU
   samples cover exact rescaling, the 3600-second Rx boundary and a
   shared event. Extend the checks to production ECU variants.
2. **Independent configurator.** Select the ECU in R26-11 ARXML. Generate
   `ComStack_Types.h`, `Com_Cfg.h` and `Com_Cfg.c`. Reject IDs outside
   `uint16`, lengths outside `uint32` and `ComTxIPduUnusedAreasDefault`
   outside 0–255 before conversion. Check deadline values in seconds,
   verify the shared Tx first interval and convert exactly to whole ticks
   on the selected Rx or Tx time base. Resolve
   `COM_E_TIMEOUT` against the selected ECU before narrowing its ID.
   Select BSW events with `STANDARD_REPORTING` and Dem counter- or
   time-based debouncing. Emit the sorted subset of eligible IDs once
   per ECU, preserving references shared across signals and groups.
   Resolve callback types, names and group references. Check individual
   callout file names before collecting headers. Bind handles to signals
   or the first group reference and clear unused fields. Emit transfer
   properties and complete member selections in reference order. Preserve
   zero counts. Derive data, reverse FC and confirmation handles separately.
   Resolve metadata items against the global PDU and validate unsigned
   64-bit defaults before conversion (`ECUC_Com_10023` and
   `ECUC_Com_10024` remain P).
3. **Joint acceptance, pending.** Pass CFG-01 through CFG-04 and RX-01
   through RX-09, including deterministic output for unordered inputs
   and stale-output rejection. Verify clean and incremental Classic builds
   from ARXML output across all four NORMAL profiles with CanTp.

## Later milestones

- **v0.3 Target integration** — Select one AOSAR EVB board revision, OS,
  toolchain and driver set. Verify standalone startup without a Linux host or
  modem. Send and receive Classical CAN frames on two channels and CAN FD
  frames with 64-byte payloads. Check transmit confirmation, bus-off recovery,
  ABI, resource use, task and ISR contention, queue pressure and latency.
- **v0.4 Diagnostics** — Add Dcm and reuse CanTp for selected UDS services.
  Cover single and multiple frames, flow control, timeouts, sequence errors
  and negative responses.
- **v0.5 Storage** — Connect NvM, MemIf, Fee and target storage. Verify restart
  readback, interrupted writes, corruption recovery and wear assumptions.
- **v0.6 State management** — Transfer startup, mode changes, shutdown, reset
  and recovery to EcuM, BswM, ComM and CanSM. Verify each transition.
- **v0.7 Network management** — Extend host coverage of CanNm and direct
  OSEK NM to multi-node interoperability, coordination and partial networking.
- **v0.8 RTE** — Use an example application to verify port and task bindings,
  signal access, call order and error propagation.
- **v0.9 Tool integration** — Edit, validate, preview and generate in the Rust
  GUI. For one ECU, compare diagnostic rules, error locations and output bytes
  against the CLI.
- **v1.0 Release** — Independently reproduce builds and tests. Publish the
  support matrix, deviations, limits and migration guide. Complete licensing
  and compatibility reviews.

## Platform selection

AOSAR-EVB-01 Lite (HPM6P81) is under design. Pro (S32K344) is in planning.
Neither board has completed hardware validation. Select the first target
based on driver support, timing, resources and licensing. Reuse the portable
BSW and acceptance tests across boards. Keep startup code, linker scripts,
clock and interrupt setup, SchM bindings, drivers and ECU configuration in
each board's integration project.

An existing RTOS can support board bring-up.
Verify AUTOSAR OS services and timing separately. Review storage interfaces
against R26-11
[Fee](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_FlashEEPROMEmulation.pdf),
[MemAcc](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryAccess.pdf),
[Mem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryDriver.pdf).
Assess legacy Fls adaptation separately.

[dm]: tx-contract.md#transmit-deadline-monitoring
