# AOSAR Classic architecture

English | [简体中文](architecture.zh-CN.md) | [Overview](../README.md) |
[Configuration design](../config/README.md) | [Classic roadmap](roadmap.md)

AOSAR Classic targets the full
[AUTOSAR Classic Platform](https://www.autosar.org/standards/classic-platform/)
with R26-11 as the baseline. Application software components use the RTE to
communicate and access BSW. The platform scope includes services, AUTOSAR OS,
ECU abstraction, MCAL and complex drivers.

The current host tests call BSW directly. The integration project selects
the ECU configuration, drivers and execution environment. The same portable
modules run on the host and on an MCU once target bindings are available.
The project claims no AUTOSAR conformance or functional safety certification.

## Communication paths and module boundaries

The **simulated CAN driver → CanIf → LSduR → PduR → Com** path is synchronous.
Each I-PDU publishes its signals on arrival or at the next receive tick.

| Boundary | Responsibility |
| --- | --- |
| Driver binding | Supply controller, hardware object, format and byte count |
| CanIf | Check mode and length, filter by controller, HRH and CAN ID |
| LSduR | Map its receive input to a PduR input |
| PduR | Map the route input to a Com I-PDU |
| Com | Extract complete signals and provide snapshots |

Each layer assigns its own handles. Keeping LSduR explicit makes the link
mapping independently observable. Before applying the draft zero-cost option in
[LSduR §7.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=25),
verify that all routes use pre-compile configuration and that
mappings, callbacks
and errors remain equivalent.

The [receive contract](rx-contract.md) covers filtering, data lifetime and
rejection.

### Com group control

Com tracks [I-PDU group activity](com-groups.md). The host issues group
requests until BswM takes over. Com tracks Rx deadlines independently
of controller state.
CanSM controls the network through CanIf. A controller mode change alone
does not start or stop a Com group.

### CAN transmission

Com owns the I-PDU data, scheduling and deadlines. PduR and LSduR map handles
in both directions without buffering. CanIf selects the controller, HTH and
CAN ID and tracks outstanding confirmations. The driver owns the accepted
frame until completion or controller stop. The
[transmit contract](tx-contract.md)
defines when each layer can reuse its data and handles.

The [Com scheduler](com-tx-timing.md) preserves minimum delay across
mode changes. N-Times counts successful confirmations, including inline
ones. Optional Retry resubmits synchronous rejections on the next tick
without shifting repetitions or extending the deadline.
[Explicit sends](com-explicit-send.md) share this scheduler and
track each source through confirmation. PduR and LSduR forward the same
descriptor. CanIf resolves the CAN ID before checking the frame length.

Com commits [persistent Tx metadata](com-metadata.md) with the payload
per I-PDU. CanIf masks the Tx ID. On dynamic Rx routes it supplies
the actual mailbox ID. Com publishes it with the immediate or deferred
data and snapshots it with shadow groups.
Both routers forward the descriptor without retaining pointers.

The [Rx callout](com-callouts.md) runs outside Com exclusive areas
after shared deadline reset and before publishing or staging data and ID.
Tx hooks run outside SchM before explicit queuing and again on each
eligible packed image before PduR dispatch. Only dispatch edits reach PduR.
A direct pull uses a separate hook on a private snapshot. It leaves
the scheduler and temporary ID selection untouched.

A [routed pull](com-trigger-transmit.md) lets a free mailbox
fetch the dispatch image synchronously through CanIf, LSduR and PduR.
CanIf keeps the ID selected on submission. The pull itself produces no
confirmation. Existing CanIf mode rules still govern confirmation.

For [buffered TP](com-tp.md), Com isolates each receive session from
published and deferred values. Tx freezes one image per active SDU.
PduR maps five TP callbacks between Com and [CanTp](cantp.md) without
storing another SDU. LSduR routes data and flow control frames between
CanTp and CanIf. CanTp handles SF, FF, CF and FC in both directions.
During normal operation, PduR reports one terminal result
per accepted SDU to Com. [CanTp addressing](cantp-addressing.md)
uses configured octets for specific dynamic IDs and N-SDU items for
generic connections. Com checks the configured item sequence against
the N-SDU layout. CAN_ID_32 stays on the CanTp–LSduR–CanIf path.
The optional [CanTp queue](cantp-pending-tx.md) keeps length and address
per pending Tx N-SDU. Com owns the frozen payload even while queued.
CanTp can report [security events](cantp-security-events.md) directly
to IdsM. A host recorder checks the interface independently of Det.

### Network management

[Network management](network-management.md) uses dedicated LSduR routes.
Nm selects CanNm or direct OSEK NM per channel. [CanSM](cansm.md) switches
communication modes, retries requests and recovers from bus-off. Optional
[ComM](comm.md) coordinates direct users, Nm requests and CanSM modes. CanSM controls each CAN network
through CanIf, reports modes to ComM and BswM, and reports configured
bus-off events to Dem.
EcuM initiates wake validation and SchM schedules the state machine.

## C language and interface compatibility

[BSW General §7.1.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35)
covers external interfaces (`SWS_BSW_00234`) and MISRA C:2025 (`SWS_BSW_00115`).
Classic uses C11 internally and strict C99 for module and
application interfaces,
including generated code. Record MISRA scope, tool settings and deviations per
module.

Modules share one set of [foundation types](foundation-types.md). Platform
bindings isolate compiler extensions, section attributes and vendor headers.
Hosts use default sections. On targets, verify code, constants, initialized
data and zeroed storage with MemMap, the linker map and startup tests.
See the [C coding standard](c-coding-standard.md).

## Configuration and build

Modules own configuration types and mutable state. The ECU project supplies
read-only instances and platform bindings. See [BSW configuration and CMake
integration](bsw-configuration.md) for target ownership and
[receive configuration](../config/README.md) for the example.

### CMake target ownership

- The [root](../CMakeLists.txt) includes BSW. Only standalone native builds
  include [tests](../tests/CMakeLists.txt), fixtures and instrumentation.
  Libraries build with `BUILD_TESTING` off.
- [BSW](../bsw/CMakeLists.txt) selects modules explicitly. Each module lists
  sources, public headers and direct dependencies. Export public header
  dependencies. Keep warnings, private headers and C11 requirements local.
- Combine [module libraries](../bsw/README.md) at integration.
  Link `AOSAR::Host` for the complete host stack.
  `AOSAR::Types` propagates the C99 minimum. Private static library
  dependencies can still reach the final link.

## Execution and platform boundaries

- **BSW and SchM** — Modules declare callback contexts, reentrancy and shared
  data. SchM binds named exclusive areas to platform mechanisms.
  [Host execution](host-runtime.md) covers scheduling,
  diagnostics and lifecycle.
- **OS and scheduling** — The OS supplies tasks, interrupts, events, time and
  synchronization. Integration defines main function order, periods, priorities,
  jitter and budgets. Disable event sources and drain calls before teardown.
- **MCU** — Check MCAL or SDK hardware objects, DLC, callbacks, buffer lifetime
  and confirmation semantics against the
  [CAN Driver](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf).
  Identify unsupported behavior. ISRs must never block. Bound processing time
  or copy into a bounded queue with ordering, overflow and latency rules.
- **Board and ECU** — The board project owns clocks, pins, interrupt wiring,
  transceivers, startup and linking. The ECU project owns the communication
  matrix, routes and task configuration. Revalidate
  [adapters](../adapters/README.md)
  and resource budgets when changing MCU.

## Test levels

[Unit tests](../tests/unit/) observe callback boundaries.
[Integration tests](../tests/integration/) link real downstream modules.
[Host acceptance](../tests/acceptance/) traces frames from the simulated driver
to signal reads. Host results cover the tested configuration. Bus behavior,
concurrency and timing require [target validation](roadmap.md).
