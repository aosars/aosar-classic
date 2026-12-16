# Portable BSW and module design template

English | [简体中文](README.zh-CN.md) | [Architecture](../docs/architecture.md) |
[Host receive contract](../docs/rx-contract.md)

Add the Classic root with `add_subdirectory()` and link the required targets.
`AOSAR::Types` exports the [foundation types](../docs/foundation-types.md).
`AOSAR::Det` implements [Det services](system/Det/include/Det.h).
`AOSAR::SchM` exports the [SchM interface](system/SchM/include/SchM_Com.h).
For the serial host, `AOSAR::Host` supplies the `RxSignal` binding and
[read-only tables](../config/README.md#read-only-receive-tables).

| CMake target | Public interface | Read-only configuration |
| --- | --- | --- |
| `AOSAR::CanIf` | [`CanIf.h`][canif] | [`CanIf_RxConfig.h`][canif-cfg] |
| `AOSAR::LSduR` | [`LSduR.h`][lsdur] | [`LSduR_RxConfig.h`][lsdur-cfg] |
| `AOSAR::PduR` | [`PduR.h`][pdur] | [`PduR_RxConfig.h`][pdur-cfg] |
| `AOSAR::Com` | [`Com.h`][com] | [`Com_RxConfig.h`][com-cfg] |

LSduR and PduR also declare their receive callbacks in
[`LSduR_CanIf.h`](communication/LSduR/include/LSduR_CanIf.h) and
[`PduR_LSduR.h`](communication/PduR/include/PduR_LSduR.h), respectively.

## Directory layout and module ownership

Use `bsw/<domain>/<module>/` with lowercase domains and standard module spelling.
Declare dependencies through [build targets](../docs/architecture.md#cmake-target-ownership).

- `communication/` owns communication, routing, transport and network management.
  `system/` owns system services and scheduling contracts.
- Use `diagnostic/`, `memory/`, `crypto/`, `io/` and `complex/` for diagnostics,
  storage, cryptography, I/O and reusable CDDs. Create directories on demand.
  Product-specific drivers belong to the integration project.
- Keep `CMakeLists.txt` at the module root, public APIs in `include/`,
  table layouts in `config/` and private code in `src/`. Follow the [C naming rules](../docs/c-coding-standard.md).

## Design record per module

Describe responsibilities, adjacent modules, exclusions, configuration limits
and state transitions. Link public headers for API contracts. Explain lifetime,
caller contexts, synchronization and failure recovery across calls. Separate
host and target evidence.

Trace each applicable requirement to its baseline, conditions, implementation
and cases. For example, R26-11 `SWS_CANIF_00829` requires
[CanIf](communication/CanIf/src/CanIf.c) to forward the actual length after
validation. [RX-03](../docs/rx-contract.md#rx-03-input-reuse) checks eight bytes
at each hop. For deviations record the rationale, impact, alternatives,
decision and review trigger.

[canif]: communication/CanIf/include/CanIf.h
[canif-cfg]: communication/CanIf/config/CanIf_RxConfig.h
[lsdur]: communication/LSduR/include/LSduR.h
[lsdur-cfg]: communication/LSduR/config/LSduR_RxConfig.h
[pdur]: communication/PduR/include/PduR.h
[pdur-cfg]: communication/PduR/config/PduR_RxConfig.h
[com]: communication/Com/include/Com.h
[com-cfg]: communication/Com/config/Com_RxConfig.h
