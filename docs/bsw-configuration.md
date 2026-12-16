# BSW configuration and CMake integration

English | [简体中文](bsw-configuration.zh-CN.md) | [Architecture](architecture.md) |
[Receive configuration](../config/README.md) | [Roadmap](roadmap.md)

Set `AOSAR_CONFIG_DIR` to an ECU directory with the same layout as
[the host configuration](../config/host/). Link `AOSAR::Host` for serial host
use, including with `BUILD_TESTING` off. When cross-compiling Det, supply
`Det_Platform.h` through `AOSAR_DET_PLATFORM_DIR`. Bind SchM in the target
integration project. For transmission, provide the MCAL `Can.h` to CanIf
and link the driver that implements `Can_Write`.

## Ownership

| Owner | Responsibility |
| --- | --- |
| BSW | Public API, configuration types, table declarations, private state |
| ECU | `ComStack_Types.h`, switches, capacities, symbols, read-only tables |
| Platform | Det termination and recursion guards, SchM exclusive areas |
| Tests | Simulated devices, tracing, fault injection, invalid configurations |

The host uses handwritten pre-compile configuration in `config/host/`.
Use `<Module>_Cfg.h` for parameters and symbols and `<Module>_Cfg.c` for tables.
Keep table layouts with their modules. Expose them only to configuration and
integration code. Check counts against the actual arrays at
compile time. Count Com I-PDUs and signals independently.

The four communication modules retain `Init(NULL_PTR)`. The router types
[`LSduR_PBConfigType`][lsdur] and [`PduR_PBConfigType`][pdur] remain opaque.
Consider Link-Time (`*_Lcfg.c`) when a prebuilt module must accept new data
without recompilation. Post-Build sets may be selectable or independently
loadable. Initialization takes a pointer to the data in `*_PBcfg.c`.
Assess changes to values and instance counts separately. See R26-11
[BSW General §5.1][files], [§10][variants] and [ECUC §2.3.4.3.2][ecuc].

## Module boundaries and validation

- Dispatch with the [callee's handle][canif]. Each CanIf filter selects
  an explicit LSduR input, independent of its table index. LSduR and
  PduR resolve routes through destination symbols without reading downstream
  private tables. Callers use [configuration symbols][symbols] such as
  `ComConf_ComSignal_StatusByte`.
- Host builds [check the selected tables](../config/check_config.c) for duplicate
  keys, invalid routes and signal layouts. Verify device resources at startup
  and local configuration at module initialization. Check state, handles and
  actual lengths at runtime.
- CMake applies `AOSAR_<MODULE>_DEV_ERROR_DETECT` to modules and callers
  explicitly. Detection defaults to off. [Runtime errors][errors] still apply.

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
