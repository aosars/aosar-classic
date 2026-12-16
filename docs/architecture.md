# AOSAR Classic architecture

[简体中文](architecture.zh-CN.md) | [Overview](../README.md) |
[Configuration design](../config/README.md) | [Classic roadmap](roadmap.md)

Portable BSW modules communicate through public interfaces and read-only
configuration. The integration project selects the ECU, drivers and execution
environment so the same modules can run on a host or MCU. Classic uses
[AUTOSAR CP R26-11](https://www.autosar.org/standards/classic-platform/) as a
reference. The project claims neither AUTOSAR conformance nor functional safety
certification.

## Communication paths and module boundaries

The synchronous host path runs from the **simulated CAN driver → CanIf → LSduR
→ PduR → Com → signal consumer**.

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
verify that all routes use pre-compile configuration and that mappings, callbacks
and errors remain equivalent.

The [receive contract](rx-contract.md) covers filtering, data lifetime and
rejection.

### Planned CAN transmission

Com owns the I-PDU image and scheduling. Signal updates, request acceptance
and confirmation are separate events. For direct transmission,
[PduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=38)
and [LSduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=22)
translate handles without buffering. Map confirmation handles separately.

- CanIf selects the controller, HTH and CAN ID. Start without a software
  transmit buffer. If [Can_Write](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=86)
  reports `CAN_BUSY`, CanIf returns `E_NOT_OK`. On acceptance the driver
  copies the payload and retains `swPduHandle`.
- CanIf tracks outstanding confirmations per controller. On entry to
  [STOPPED](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51),
  report each outstanding transmission as failed. Drain old driver events
  before reusing a handle or tearing down. A Com timeout alone cannot
  establish cancellation.

## C language and interface compatibility

[BSW General §7.1.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35)
covers external interfaces (`SWS_BSW_00234`) and MISRA C:2025 (`SWS_BSW_00115`).
Classic uses C11 internally and strict C99 for module and application interfaces,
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
  [Host execution](host-runtime.md) covers scheduling, diagnostics and lifecycle.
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
  matrix, routes and task configuration. Revalidate [adapters](../adapters/README.md)
  and resource budgets when changing MCU.

## Test levels

[Unit tests](../tests/unit/) observe callback boundaries.
[Integration tests](../tests/integration/) link real downstream modules.
[Host acceptance](../tests/acceptance/) traces frames from the simulated driver
to signal reads. Host results cover the tested configuration. Bus behavior,
concurrency and timing require [target validation](roadmap.md).
