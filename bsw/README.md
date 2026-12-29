# Portable BSW and module design template

English | [简体中文](README.zh-CN.md) | [Architecture](../docs/architecture.md) |
[Host receive contract](../docs/rx-contract.md)

Add the Classic root with `add_subdirectory()` and link the required targets.
`AOSAR::Types` exports the [foundation types](../docs/foundation-types.md).
`AOSAR::Det` implements [Det services](system/Det/include/Det.h).
`AOSAR::SchM` exports the [SchM interface](system/SchM/include/SchM_Com.h).
For the serial host, `AOSAR::Host` supplies `RxSignal` and `TxIPdu` bindings and
[read-only tables](../config/README.md#read-only-receive-tables).

| CMake target | Public interface | Read-only configuration |
| --- | --- | --- |
| `AOSAR::CanIf` | [`CanIf.h`][canif] | [Rx][canif-cfg] / [Tx][canif-tx] |
| `AOSAR::LSduR` | [`LSduR.h`][lsdur] | [Rx][lsdur-cfg] / [Tx][lsdur-tx] |
| `AOSAR::PduR` | [`PduR.h`][pdur] | [Rx][pdur-cfg] / [Tx][pdur-tx] |
| `AOSAR::Com` | [`Com.h`][com] | [Rx][com-cfg] / [Tx][com-tx] |
| `AOSAR::CanTp` | [`CanTp.h`][cantp] | [CanTp_Cfg.h][tp-cfg] |
| [`AOSAR::Dem`](../docs/dem.md) | [`Dem.h`](system/Dem/include/Dem.h) | `Dem_Cfg.h` |
| [`AOSAR::NvM`](../docs/dem.md) | [`NvM.h`](memory/NvM/include/NvM.h) | `Aosar_DemNvM_Cfg.h` |
| [`AOSAR::ComM`](../docs/comm.md) | [`ComM.h`][comm] | [ComM_Cfg.h][comm-cfg] |
| `AOSAR::CanSM` | [`CanSM.h`][cansm] | [CanSM_Cfg.h][sm-cfg] |
| `AOSAR::Nm` | [`Nm.h`][nm] | [Nm_Cfg.c][nm-cfg] |
| `AOSAR::CanNm` | [`CanNm.h`][cannm] | [Nm_Cfg.c][nm-cfg] |
| `AOSAR::OsekNm` | [`OsekNm.h`][oseknm] | [Nm_Cfg.c][nm-cfg] |

Routers declare transmit requests in
[`PduR_Com.h`](communication/PduR/include/PduR_Com.h) and
[`LSduR_PduR.h`](communication/LSduR/include/LSduR_PduR.h), and receive
and confirmation callbacks in
[`LSduR_CanIf.h`](communication/LSduR/include/LSduR_CanIf.h) and
[`PduR_LSduR.h`](communication/PduR/include/PduR_LSduR.h).
[Direct Com transmission](../docs/tx-contract.md) reaches the host driver
through PduR, LSduR and CanIf.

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

### MISRA C:2025 deviation review

Use the records below for the named sites only. Under
[MISRA Compliance:2020][process], apply the project's effective category.
Mandatory violations must be corrected. Required violations need formal
approval to remain. For Advisory items, record the decision and evidence.
Follow stricter project rules for upgrades or formal approval.

| Original category | Scope | Open decision |
| --- | --- | --- |
| Required | D4.7 | Review three Dem call sites and one TP cancellation |
| Required | R21.8 | Decide if the host stop belongs to the claimed scope |
| Advisory | R8.9, R20.1 | Check section placement and startup on target |
| Advisory | R2.3, R2.5, D4.8, D4.9 | Check exported names, users and macros |
| Advisory | R11.4, R11.5, R17.11, D4.5 | Check the host alignment probe, byte access, termination and names |
| Advisory | D1.2, R20.5 | Check compiler extensions and host section markers |
| Advisory | R20.10 | Verify CanTp short names with the ECU headers |

Keep the [source comment][general-misra] at each exception. Link the
guideline and affected sites to the build, risk, mitigation, rejected
alternatives and verification in the module record. For a formal deviation,
link the decision ID, scope, approver, date and outcome. Reopen the decision
when its assumptions change.

Neither Required item has an approval recorded here. The Dem note explains
the behavior but cannot authorize a deviation. If the host is excluded,
record that boundary and review the target stop independently. If included,
resolve R21.8 or obtain approval. R8.7 and the [R15.5 policy][exits] are
outside these 14 pending reviews.

[process]: https://misra.org.uk/app/uploads/2021/06/MISRA-Compliance-2020.pdf#page=20
[general-misra]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[exits]: ../docs/c-coding-standard.md#state-and-errors

### CanTp event binding (MISRA C:2025 R20.10)

Limit `##` to `CANTP_BIND_EVENT` in [CanTp.c](communication/CanTp/src/CanTp.c).
Direct numeric arguments allowed unrelated enums and catalog IDs to select
the wrong event. Joining identifier tokens fixes both prefixes without
a generator. The local declarator rejects arithmetic on either name.
For valid short names the result is independent of join order.
Run [SEV-02–04](../docs/cantp-security-events.md#acceptance-contract)
again when changing the preprocessor, ECU names or IdsM headers.

### Memory mapping deviations (MISRA C:2025 R8.9, R20.1)

The R8.9 deviation covers fourteen private objects used by a single function
in at least one configuration.
[SWS_MemMap_00018][scope] requires configurable placement. Block-scope
`static` preserves lifetime, but [SWS_MemMap_00023][scope] prohibits mapping
headers inside functions. Keep internal linkage at file scope and restrict
direct references to each object's owner.

- `VAR_CLEARED` — `CanSM_Init` assigns slices of `CanSM_Controllers` to
  networks for later events. Com's serial ticks reuse `Com_RxAckCounts`,
  `Com_RxInvalidCounts`, `Com_RxExpiredIds`, `Com_TxBatch` and `Com_TxExpired`.
  Only entries written for the current tick are consumed.
- `VAR_CLEARED` — Without routed pulls only `Com_SubmitTxIPdu` names
  `Com_TxFrames`. The retained IF peer may read a handle's image across
  ticks until confirmation or final stop. A stack copy would expire early.
- `VAR_CLEARED` — `Com_InitTx` binds `Com_TpLive`, `Com_TpFrozen` and
  optional `Com_TxShadowBytes`. The first two double as layout masks only
  before initial packing. All slices outlive the initializing call.
- `VAR_CLEARED` — `Com_PublishRxIPdu` uses `Com_RxNotices` for TP or metadata
  routes with callbacks or Dem reporting. Each indication clears its own
  lead entries before filtering and dispatches them after leaving `RxSignal`.
  Reentry requires a different I-PDU with disjoint entries.
- `CONST` — `Nm_Bus` returns pointers to the enabled `Nm_CanApi` and
  `Nm_OsekApi` tables. `Det_Init` copies `Det_EmptyConfig` to clear the hooks.

The R20.1 deviation covers only repeated `<Module>_MemMap.h` includes at
section boundaries ([SWS_MemMap_00003][mapping]). Moving them to the top
would end the selection before the mapped definitions. Guard optional data
outside each pair. Mapping headers must not introduce symbols or executable
code. Keep ordinary includes at the top.

Recheck on changes to ownership, scheduling or mapping. The
[host template][host-map] checks marker order and keeps default sections.
Verify target placement, initialization and clearing with the linker map
and startup tests.

### Host and build deviations

These MISRA C:2025 decisions apply only to the named bindings and build
steps. Recheck each when its toolchain or mechanism changes. Assess MCU
bindings separately.

- **D1.2 · [Clang table counts](../config/config_table.h)** —
  `__attribute__((used))` retains private arrays referenced only by
  `sizeof` while keeping `-Wunneeded-internal-declaration` enabled.
  The count objects are never linked. Keep inferred bounds so missing
  rows fail compilation.
- **D1.2 · [Det thread storage](../adapters/host/Det_Platform.h)** —
  Use `_Thread_local` except on native MSVC before [VS 2022 17.8][tls],
  where `__declspec(thread)` supplies one guard per thread. A shared flag
  could suppress another thread's report. This does not isolate ISRs.
- **R20.5 · [Host MemMap][host-map]** — Each inclusion clears its keyword
  with `#undef`. A matching stop also clears the module and global section
  markers. Keeping them would reject the next valid section. This
  exception is separate from R20.1 and covers no application macros.
- **R21.8 · [Det stop](../adapters/host/host_det_stop.c)** —
  `SWS_Det_00026` requires termination. Only the host uses `_Exit(70)`.
  Returning would resume the caller and `exit` could run application
  handlers. Flush test reports before stopping. The [stop check][stop-test]
  requires status 70 and the expected output.

[tls]: https://devblogs.microsoft.com/cppblog/c11-threads-in-visual-studio-2022-version-17-8-preview-2/
[stop-test]: ../tests/check_stop.cmake

### Interface visibility and macros (MISRA C:2025)

Apply these decisions per ECU and recheck them when public headers,
consumers, signal groups, filters or error policies change.

- **R2.3, R2.5** — Retain the six minimum-width integers, `VoidPtr`,
  `ConstVoidPtr`, OS-shared `StatusType`, published module versions
  (SWS_BSW_00059, SWS_BSW_00256), `NM_MODULE_ID` and
  `COMM_FULL_COMMUNICATION_WITH_WAKEUP_REQUEST`. Removing names unused by
  the host could break external builds. Host type and constant checks do
  not establish use in a delivered ECU. Review unused names against its
  interface list, excluding private definitions from this exception.
- **R2.5** — Keep `COM_E_SKIPPED_TRANSMISSION` and `COM_E_IPDU_LOST`
  available to diagnostic clients in [Com.h](communication/Com/include/Com.h)
  across ECU variants (`SWS_Com_91015`). A build without TP sends may
  never report the first code. Only the standalone IF peer exercises
  the second. Both CAN hosts reject retention.
  [C99 checks](../tests/public_macros.c) verify their values. Reassess
  actual use for each delivery.
- **R2.3** — Both host `ComStack_Types.h` files publish `BufReq_ReturnType`,
  `TpDataStateType` and `RetryInfoType` together for [B18](../docs/bsw-requirements.md#shared-bsw-requirements).
  Keep the C99 interface stable instead of hiding the types behind a host
  switch. This exposes names before TP is active. The type checks in
  `config/check_metadata.c` verify encodings and layout only. Recheck actual
  users per ECU. The TP transmit fixture uses all three types.
- **R8.7, D4.8** — Keep scalar packing internal and expose filter state only
  to its evaluator and owners. Some units see `Can_HwType`, `Can_PduType`,
  `Det_ConfigType` or `Nm_ConfigType` only in prototypes. Accept that shared
  header dependency. Opaque types would prevent existing callers from
  constructing descriptors and configuration tables. Check the final link
  and header dependencies for each variant.
- **D4.9** — `COM_ARRAY_VALUE` needs the array extent before pointer decay
  and must work in static initializers. CanSM uses
  `CANSM_TIMING_MINIMA_MET` in a static assertion that requires an integer
  constant expression. The build checks use `AOSAR_TYPE_IS` with
  `AOSAR_TYPE_MATCH` for C11 type selection and `AOSAR_CHECK_TABLE`
  for the declared array extent. These checks must work in static
  assertions before linking.
  In CanIf, CanSM, Com, LSduR and PduR, the value-returning macros
  exit the caller. Only the DET-on
  `*_STOP_OR_RETURN_VOID` report could be a function in isolation. Retain
  the same call form because DET off must return from the caller and omit
  diagnostic arguments, including IDs that may be undefined. Require
  side-effect-free arguments and verify both paths.

### Buffer bounds and lifetime

MISRA C:2025 R21.17, R18.1, R18.6, D4.11 and D4.14 apply along the call
path. On `host-three`, [host_can_decode](../tests/support/host_can.c) checks
the decoded DLC against input capacity. Com copies accepted writes and
deferred samples before return. The Tx route consumes the descriptor
synchronously. [Can_Write](../adapters/host/host_can_tx.c) copies the
payload into the mailbox before returning, even with later confirmation.
Callers must keep objects live and `memcpy` ranges disjoint. Verify actual
capacity and lifetime again for each target binding.

- **Retained IF.** The [serial peer](../tests/unit/Com/retained/test_copy.c)
  owns static source bytes until release. Com stores only the received
  length and phase with the destination. The descriptor may expire before
  completion. The R11.4 decision for this probe permits conversion to
  `uintptr_t` to observe actual alignment. It never converts back.
  Recheck alignment with the target linker, sections and DMA hardware.
- **Array values.** `Com_ReserveArray` bounds fields by the remaining I-PDU
  space. `Com_ArrayValueFits` checks configured lengths against the field.
  [Configured values](../config/host-three/src/Com_Cfg.c) use static arrays
  sized by `COM_ARRAY_VALUE`. `Com_CopyArray` skips empty spans and
  zero-fills omitted data. `Com_ArraysEqual` compares equal nonzero lengths
  only. Tx snapshots copy the current image length into a 64-byte slot.
  [Group tests](../tests/acceptance/test_com_groups.c) check that a short
  `Com_TriggerTransmit` leaves the descriptor and all bytes intact. Fixed
  FD pulls must report 64 bytes before the caller reuses that capacity.
- **Deferred Rx.** Validation and initialization both use
  `Com_RxStorageBytes`. One immediate byte and two copies of 1, 7, 62 and
  63 bytes consume the 267-byte budget. `Com_RxFieldFits` checks the prefix
  before subtraction. `Com_PublishDeferredRx` moves only the actual nonzero
  length from the next slot. [Rx tests](../tests/acceptance/test_com_rx_timeout.c)
  reject 56 bytes and accept 57 for the seven-byte block at offset 50.
- **Group arrays.** `Com_ValidateArrayLayout` bounds bytes 2–63 of `FdPage`.
  `Com_LoadRxGroup` uses a local image. `Com_DecodeMembers` checks every
  field before `Com_StoreRxMembers` stages the span. `Com_PublishDeferredRx`
  copies 62 bytes between separate slots. `Com_CommitTxGroup` and
  `Com_ReceiveSignalGroupArray` require 62 readable and writable caller
  bytes respectively. Tests check a 63-byte input PDU, reuse of the
  full 64-byte input and both output guards.
- **NM.** [Network tests](../tests/integration/test_nm.c) pass 7 and 9 bytes
  directly to each Rx callback. Only 8 bytes qualify. CanNm owns a copy
  and `Nm_GetPduData` writes eight bytes between guards. OsekNm clears
  its six ring bytes on wakeup and copies bytes 2–7 in both directions.
  The scheduled frame must retain the valid payload after rejection.

### NvM temporary buffers (MISRA C:2025 R11.5, R18.6)

[`NvM_ReadBlock` and `NvM_WriteBlock`](memory/NvM/src/NvM.c) convert
standard data pointers to byte pointers for one queued transfer. The
caller supplies a static `uint8` array of at least the configured length.
Writes retain const qualification. The job releases the pointer on either
result before accepting another transfer. The API cannot determine array
length or lifetime. Inspect each binding and keep the buffer exclusive
until completion. A null pointer uses the permanent mirror.

### Com signal objects (MISRA C:2025 R11.5, R18.1)

Com retains two R11.5 deviations for the generic AUTOSAR signal APIs. Only
`Com_UpdateSignal` and `Com_ReadSignal` convert the caller's pointer to a
`uint8` byte view. Casting to each scalar pointer type would add R11.5
deviations. Typed API parameters would break the AUTOSAR signatures.

The caller supplies a live, aligned object of the configured type.
Each scalar transfer uses the local object's size, even for a narrower
wire field. Floats travel as integer bits. Recheck the character alias and
native byte order when changing the platform or adding a signal type.

### Com receive buffers

[`Com_ReadSignal`](communication/Com/src/Com_Rx.c) checks the handle, type
and pointers. Fixed sizes come from validated layouts. For dynamic reads,
Com compares capacity with the published or snapshot length in the Rx
exclusive area. It skips `memcpy` for short or empty reads. Callers must
keep copied ranges disjoint and check capacity before reusing a returned
length. Com cannot infer allocation sizes.

All four `host-three` callers use a local `uint32` separate from the byte array.
`FdStream` reserves one prefix byte. The received tail includes CAN FD padding.

- [Group tests](../tests/acceptance/test_com_groups.c) send 0–63 bytes,
  check short reads and retry with the verified wire tail length. Guards
  surround the 63-byte output area.
- [Timeout tests](../tests/acceptance/test_com_rx_timeout.c) check a four-byte
  buffer on replacement, stopped reads and invalid calls with DET off.
- [Route tests](../tests/integration/test_config_rx.c) supply 64 bytes and
  check the length against the DLC and field offset. The
  [external consumer](../tests/consumer/receiver.c) checks that a one-byte
  buffer stays intact, then reads two bytes into a seven-byte buffer.

### Com, ComM, CanTp, PduR, Dem, NvM and Det termination deviation (MISRA C:2025 R17.11)

[Dem_Error](system/Dem/src/Dem.c) and [NvM_Error](memory/NvM/src/NvM.c)
also terminate via Det only with their respective checks enabled. The same
signatures return to callers that reject the request with checks off.
[Block tests](../tests/integration/dem/native/test_dem.c) verify rejection
and pending state. [Stop tests](../tests/check_stop.cmake) match report
fields and exit status. Reassess if the stop policy changes.

With DET enabled, [ComM_Error](communication/ComM/src/ComM.c) always
terminates through Det. Keep its signature across profiles. With DET off,
the same helper returns and callers must still reject invalid input.
[Stop tests](../tests/check_stop.cmake) check the service and error IDs.
[Runtime tests](../tests/integration/comm/test_comm.c) check rejection
and state preservation. Reassess if the Det stop policy changes.

With DET enabled and no applicable group, Com group services and their
helpers always stop. They report `COM_E_UNINIT` before initialization
or after deinitialization, otherwise `COM_E_PARAM`. No failure code reaches
the caller. With DET off, these calls leave state unchanged and the
signal group services return `COM_SERVICE_NOT_AVAILABLE`.

When a CanTp N-SDU direction is absent, its router services and
`CanTp_RejectUnrouted` in [CanTp.c](communication/CanTp/src/CanTp.c) always
stop with DET on. This includes both frame callbacks only in builds without
transport tables. [Stop tests](../tests/check_stop.cmake) verify the
diagnostic before termination. With DET off, rejection returns without
changing state. Recheck when route availability changes.

With no NORMAL Rx route, [PduR_LSduRRxIndication](communication/PduR/src/PduR.c)
has no valid handle. With DET on it always stops, reporting
`PDUR_E_UNINIT` before startup and `PDUR_E_PDU_ID_INVALID` once online.
With DET off it returns without reading the descriptor or dispatching to
Com. Keep the public C99 entry point for the same callers across profiles.
[Route tests](../tests/integration/routes/test_routes.c) check that a direct
call preserves a TP signal. [Stop tests](../tests/check_stop.cmake) verify
the diagnostic order. Recheck if the callback becomes optional.

`Det_ReportError` must stop execution despite its `Std_ReturnType` signature
(`SWS_Det_00009`, `SWS_Det_00026`). R17.10 excludes `_Noreturn` on this
function and on non-void Com and CanTp services and helpers. Keep the same
`void` declarations across builds. Those calls can return when the group
or route exists or DET is off. Public headers must also remain usable
in strict C99, which lacks `_Noreturn`. Only the host stop primitive `Aosar_DetStop`
uses `_Noreturn`. Recheck when group availability, DET policy or the
platform stop binding changes.

### Com and ComM naming deviations (MISRA C:2025 D4.5)

[`Com.h`][com] retains the AUTOSAR CP R26-11 status `COM_INIT`
(`SWS_Com_00819`) and service `Com_Init` (`SWS_Com_00432`). The names differ
only in case. [`ComM.h`][comm] also keeps
`COMM_INIT` (`SWS_ComM_00668`) and `ComM_Init` (`SWS_ComM_00146`).
Renaming the status or service would break callers. Keep the standard
spelling and distinguish status checks from calls in the lifecycle tests.
Review both pairs when the baseline or either public interface changes.

### TP cancellation deviation (MISRA C:2025 D4.7)

Only `Com_MainFunctionTx_Host` discards the result of
`PduR_ComCancelTransmit`, as required by the note after SWS_Com_00708.
A refusal can leave the route busy. Retrying could cancel a later transfer.
Notify on expiry and retain the snapshot until final confirmation.
[TP-30/31](../docs/com-tp.md#acceptance-contract) check both results and
inline failure. Recheck with the real CanTp binding or a new baseline.

### Dem reporting deviation (MISRA C:2025 D4.7)

Following the [note after SWS_BSW_00066][dem] in AUTOSAR CP R26-11, BSW
ignores the return value of `Dem_SetEventStatus`. This deviation covers only
CanSM bus-off reports (`PREFAILED`, `PASSED`) and Com Rx and Tx deadlines
(`PREPASSED`, `PREFAILED`). Dem may miss a rejected sample. A retry could
feed a stale sample into debouncing. Both Com directions use
[`Com_ReportTimeoutEvent`](communication/Com/src/Com_Internal.h)
after initialization validates each binding. Com continues with the next
binding even if Dem rejects the previous report.

The host tests `can_mode_retries`, `com_rx_timeout`, `com_tp_tx` and
`com_retry_cyclic_ON` inject `E_NOT_OK` and check report counts, bus-off
recovery, deadlines, subsequent reports and callback order.
Review this deviation when the AUTOSAR baseline or Dem binding changes.

[scope]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryMapping.pdf#page=38
[mapping]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryMapping.pdf#page=37
[host-map]: ../adapters/host/MemMap.h.in
[dem]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=65
[canif]: communication/CanIf/include/CanIf.h
[canif-cfg]: communication/CanIf/config/CanIf_RxConfig.h
[lsdur]: communication/LSduR/include/LSduR.h
[lsdur-cfg]: communication/LSduR/config/LSduR_RxConfig.h
[pdur]: communication/PduR/include/PduR.h
[pdur-cfg]: communication/PduR/config/PduR_RxConfig.h
[com]: communication/Com/include/Com.h
[com-cfg]: communication/Com/config/Com_RxConfig.h
[canif-tx]: communication/CanIf/config/CanIf_TxConfig.h
[lsdur-tx]: communication/LSduR/config/LSduR_TxConfig.h
[pdur-tx]: communication/PduR/config/PduR_TxConfig.h
[com-tx]: communication/Com/config/Com_TxConfig.h
[cantp]: communication/CanTp/include/CanTp.h
[tp-cfg]: ../config/host/include/CanTp_Cfg.h
[comm]: communication/ComM/include/ComM.h
[comm-cfg]: ../config/host/include/ComM_Cfg.h
[cansm]: communication/CanSM/include/CanSM.h
[nm]: communication/Nm/include/Nm.h
[cannm]: communication/CanNm/include/CanNm.h
[oseknm]: communication/OsekNm/include/OsekNm.h
[sm-cfg]: ../config/host/include/CanSM_Cfg.h
[nm-cfg]: ../config/host-three/src/Nm_Cfg.c
