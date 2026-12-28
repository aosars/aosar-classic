# Det, SchM and host execution

English | [简体中文](host-runtime.zh-CN.md) | [Architecture](architecture.md) |
[Receive contract](rx-contract.md) | [Roadmap](roadmap.md)

The [host controller](../tests/support/host_comm.c) runs in one task. Only
`host_rx_inject` may deliver frames to CanIf. Decoding alone cannot dispatch.
The external ECU route test starts peer controllers separately. They
share the fixture's ingress gate, including stop and resume.
Run Rx and Tx through `host_comm_tick`. A timeout callback may
call `Com_SendSignal`. The controller rejects nested ticks,
injection and lifecycle calls without changing state.

For scalars, `host_rx_read`
returns integer or IEEE 754 bits in a `uint64` and preserves the output
on rejection. Read arrays with `Com_ReceiveSignal` (fixed) or
`Com_ReceiveDynSignal` (dynamic).

Shadow members read the snapshot taken by `Com_ReceiveSignalGroup`.
Use `Com_ReceiveSignalGroupArray` for serialized groups. `host_rx_read`
rejects their members without changing the output.

## Host states

| State | Injection | Read |
| --- | --- | --- |
| Uninitialized | Reject | Reject and preserve output |
| Ready | Reject | Initial value |
| Running | Synchronous delivery to Com | Last published value |
| Stopped | Reject | Last published value |

1. **Prepare** — Close ingress, prepare the recorder and exclusive area, then
   call `Det_Init` and `Det_Start`. Before claiming the device, check the
   controller, HRHs and all configured Com callbacks. A mismatch or missing
   callback returns `HOST_COMM_BAD_CONFIG`. A device in use returns
   `HOST_COMM_DRIVER_BUSY`. In both cases detach hooks, preserve device state
   and observations, and allow retry.
2. **Initialize** — Initialize PduR → LSduR → CanSM → Com → Can → CanIf.
   Prepare [network management](network-management.md)
   before opening ingress if used. Standard init services return
   `void`. A development stop cannot return to a rollback path. From ready,
   open ingress only after controller start and a receive-capable PDU mode.
3. **Stop and resume** — A requested stop only closes ingress. Bus-off
   reaches `CanIf_ControllerBusOff` even when ingress is closed.
   `host_comm_recover_controller` restores `CAN_CS_STARTED` and selects
   `CANIF_TX_OFFLINE`. Only `host_rx_resume` reopens ingress. This mode
   permits reception, so ingress needs
   an independent gate ([CanIf §7.19.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=56),
   `SWS_CANIF_00864`, `SWS_CANIF_00866`, `SWS_CANIF_00489`).
4. **Tear down** — Close ingress, stop the controller and drain callbacks.
   Call `CanIf_DeInit`, `Can_DeInit` and `Com_DeInit` in order. Release the
   device and detach Det hooks
   ([SWS_BSW_00231][deinit]). PduR and LSduR have
   no deinit service. Reuse their immutable routes within a process and start
   a fresh process for a full reset.

## Det reporting contract

[Det §8.2–8.3](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=17)
defines four synchronous services in `Det.h`. `Det_ConfigType` is an
implementation-defined structure. Both report services take `ModuleId`
(`uint16`), then `InstanceId`, `ApiId` and `ErrorId` (`uint8` each).

| Service | ID | Requirement |
| --- | --- | --- |
| `Det_Init` | `0x00` | `SWS_Det_00008` |
| `Det_Start` | `0x02` | `SWS_Det_00010` |
| `Det_ReportError` | `0x01` | `SWS_Det_00009` |
| `Det_ReportRuntimeError` | `0x04` | `SWS_Det_01001` |

`Det_Init` and `Det_Start` are non-reentrant. Both report services are
reentrant. Development reports never return. A runtime result of `E_OK`
only confirms handling of the report.

**Before initialization.** A development report stops execution. A runtime
report immediately returns `E_OK`. Neither runs hooks, writes records or reports
another error
([Det §7.3][defaulterrortracer-p14],
`SWS_Det_00208`, `SWS_Det_00024`).

**After initialization.** Invoke every configured hook for the error class
immediately, in configuration order, with the original arguments. Optional
implementation-specific work follows all hooks. Prevent recursive Det calls from
error handling. Development reporting must then stop execution. Keep hooks short
and free of blocking I/O, including when called from an ISR
([Det §7.2–7.4][defaulterrortracer-p14],
`SWS_Det_00035`, `SWS_Det_00014`, `SWS_Det_00018`, `SWS_Det_00015`,
`SWS_Det_00039`, `SWS_Det_00026`).

**Detection switches.** Each reporting module owns its `DevErrorDetect` setting,
disabled by default. Enable it explicitly for development cases and check the
uninitialized state first where applicable. With detection disabled the host
still guards memory accesses and rejects invalid input. Runtime error reporting
remains active. Keep the CanIf length check enabled independently for RX-04
([BSW General §7.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=59),
`SWS_BSW_00255`, `SWS_BSW_00042`, `SWS_BSW_00045`, `SWS_BSW_00222`).

### Host implementation

[`AOSAR::Det`](../bsw/system/Det/src/Det.c) copies the
[configuration](../bsw/system/Det/include/Det.h) during `Det_Init`. Keep both
hook arrays immutable and alive while reporting. A null configuration selects
empty lists. Finish initialization before concurrent calls. Hooks must be
reentrant. The [host binding](../adapters/host/Det_Platform.h) tracks recursion
per thread. Nested runtime reports skip hook dispatch and return `E_OK`.
Development errors [stop the process](../adapters/host/host_det_stop.c)
with `_Exit(70)` even inside a hook. See the [host deviations for thread
storage and termination](../bsw/README.md#host-and-build-deviations)
(MISRA C:2025 D1.2 and R21.8). MCU termination and ISR handling remain open.

### Reporting and observation

The [host recorder](../tests/support/host_det.h) stores each class and four
arguments in arrival order. When full, keep existing records and flag overflow.
Check overflow and exclusive area state before reset. The
[stop check](../tests/check_stop.cmake) isolates each call and verifies the
report and exit code 70. Crashes and timeouts fail the check.

Use [module IDs][ids] below. [LSduR][ls] and [PduR][pr] routing services use
the caller's module ID as the instance. In this table the runtime errors are
61, 62, 70 and 90 for CanIf and `0x05` for Com. The rest are development
errors. Values without `0x` are decimal.

| Origin | ModuleId | InstanceId | ApiId | ErrorId |
| --- | --- | --- | --- | --- |
| CanIf / RX-04 | 60 | 0 | `0x14` | 61 |
| `CanIf_Transmit` | 60 | 0 | `0x49` | 20, 30, 50, 62, 70, 90 |
| `Can_Write` | 80 | 0 | `0x06` | 1, 2, 3, 5 |
| `CanIf_TriggerTransmit` | 60 | 0 | `0x41` | 20, 30, 50 |
| `CanIf_TxConfirmation` | 60 | 0 | `0x13` | 13, 30 |
| `CanIf_Init` | 60 | 0 | `0x01` | 80 |
| `CanIf_RxIndication` | 60 | 0 | `0x14` | 10, 12, 15, 20, 30 |
| `LSduR_Init` | 132 | 0 | `0x01` | `0x00`, `0x01` |
| `LSduR_PduRTransmit` | 132 | 51 | `0x49` | `0x01`, `0x02`, `0x03` |
| `LSduR_CanIfTriggerTransmit` | 132 | 60 | `0x41` | `0x01`, `0x02`, `0x03` |
| `LSduR_CanIfTxConfirmation` | 132 | 60 | `0x40` | `0x01`, `0x02` |
| `LSduR_CanIfRxIndication` | 132 | 60 | `0x42` | `0x01`, `0x02`, `0x03` |
| `PduR_Init` | 51 | 0 | `0xF0` | `0x00`, `0x01` |
| `PduR_ComTransmit` | 51 | 50 | `0x49` | `0x01`, `0x02`, `0x09` |
| `PduR_LSduRTriggerTransmit` | 51 | 132 | `0x41` | `0x01`, `0x02`, `0x09` |
| `PduR_LSduRTxConfirmation` | 51 | 132 | `0x40` | `0x01`, `0x02` |
| `PduR_LSduRRxIndication` | 51 | 132 | `0x42` | `0x01`, `0x02`, `0x09` |
| `Com_Init` | 50 | 0 | `0x01` | `0x04` |
| `Com_DeInit` | 50 | 0 | `0x02` | `0x02` |
| `Com_IpduGroupStart`, `Com_IpduGroupStop` | 50 | 0 | `0x03`, `0x04` | `0x01`, `0x02` |
| `Com_DisableReceptionDM` | 50 | 0 | `0x05` | `0x01`, `0x02` |
| `Com_EnableReceptionDM` | 50 | 0 | `0x06` | `0x01`, `0x02` |
| `Com_RxIndication` | 50 | 0 | `0x42` | `0x01`, `0x02`, `0x03` |
| `Com_SendSignal` | 50 | 0 | `0x0A` | `0x01`, `0x02`, `0x03` |
| `Com_InvalidateSignal` | 50 | 0 | `0x10` | `0x01`, `0x02` |
| `Com_TriggerTransmit` | 50 | 0 | `0x41` | `0x01`, `0x02`, `0x03` |
| `Com_TxConfirmation` | 50 | 0 | `0x40` | `0x01`, `0x02` |
| `Com_ReceiveSignal` | 50 | 0 | `0x0B` | `0x01`, `0x02`, `0x03` |
| `Com_SendSignalGroup`, `Com_ReceiveSignalGroup` | 50 | 0 | `0x0D`, `0x0E` | `0x01`, `0x02` |
| `Com_InvalidateSignalGroup` | 50 | 0 | `0x1B` | `0x01`, `0x02` |
| `Com_SendDynSignal`, `Com_ReceiveDynSignal` | 50 | 0 | `0x21`, `0x22` | `0x01`–`0x03` |
| `Com_SendSignalGroupArray`, `Com_ReceiveSignalGroupArray` | 50 | 0 | `0x23`, `0x24` | `0x01`–`0x03` |
| `Com_SwitchIpduTxMode` | 50 | 0 | `0x27` | `0x01`, `0x02` |
| `Com_TriggerIPDUSend` | 50 | 0 | `0x17` | `0x01`, `0x02` |
| `Com_TriggerIPDUSendWithMetaData` | 50 | 0 | `0x28` | `0x01`–`0x03` |
| [Rx and Tx metadata](com-metadata.md) | 50 | 0 | `0x49`–`0x50` | `0x01`–`0x03` |
| `Com_CopyTxData`, `Com_CopyRxData`, `Com_StartOfReception` | 50 | 0 | `0x43`, `0x44`, `0x46` | `0x01`–`0x03` |
| `Com_TpRxIndication`, `Com_TpTxConfirmation` | 50 | 0 | `0x45`, `0x48` | `0x01`, `0x02` |
| `Com_MainFunctionTx_Host` | 50 | 0 | `0x19` | `0x05` |

### Com diagnostics

- **DIAG-01** checks the [pre-compile lifecycle](../tests/unit/Com/test_com.c).
  An unsupported configuration pointer leaves Com uninitialized. With DET
  off a valid restart restores the initial values. Status and Rx/Tx main
  functions are safe before initialization and after deinitialization.
- **DIAG-02** runs the same nine invalid
  [service calls](../tests/acceptance/test_com_trigger.c) with DET on and off.
  Check the service ID, error and stop, or the rejection and unchanged output
  before entering SchM. Fixed and dynamic signal APIs are distinct. Even a
  zero-length dynamic write requires a data pointer.
- **DIAG-03** checks `Com_TxConfirmation` on Classical CAN and CAN FD.
  Each mailbox holds a pending frame. With DET off, all 254 result bytes
  other than `E_OK` and `E_NOT_OK` leave SchM and the callback count
  untouched. The real confirmation notifies once. With DET on, the host
  reports `COM_E_PARAM` for `0x02` on CAN and `0xFF` on FD before entering
  SchM.
- **DIAG-04** checks one runtime report per skipped TP I-PDU with either
  DET setting. The [TP tests](com-tp.md#acceptance-contract) verify both reports
  precede the timeout callback in the serial host task. This ordering is a
  host contract.
- **DIAG-05** injects an undefined `TpDataState` through PduR during an
  active [TP send](../tests/unit/Com/tptx/test_tp_tx.c). With either Retry
  setting, DET reports service `0x43` and error `0x01` on a zero-byte query.
  With DET off, a query and a one-byte copy both fail before SchM. The
  output, remaining count and unconfirmed bytes survive for a valid retry.
- **DIAG-06** uses a [serial IF peer](../tests/unit/Com/retained/test_copy.c)
  with DET and Retry independently off and on. Module 50, instance 0
  reports `COM_E_IPDU_LOST` (`0x06`) outside SchM. A final group stop before Tx confirmation
  reports once per accepted retained I-PDU (service `0x04`). If the
  group stops during submission, Com waits for the lower result before
  reporting. Rejection, a prior
  confirmation of either kind and a remaining group owner incur no loss.
  An inline success before stop earns its ACK. The returning call must
  preserve both the new update bit and the restart's reset MDT. A successful
  independent pull waits for its own confirmation. A stop and an inline
  result in either order keep competing pulls blocked until PduR returns.
  A late or repeated result cannot acknowledge the next queued image. Group tests on
  Classical CAN and CAN FD check that borrowed payloads never report loss.
- **DIAG-07** keeps the descriptor local to the indication and checks
  overlapping 8- and 64-byte [retained routes](bsw-configuration.md#retained-if-buffers).
  Reset the shared deadline and run the hook at indication. The hook sees
  all 65 received bytes even with a 64-byte layout. Accept complete fixed
  fields and skip an oversized dynamic tail. A veto
  returns the source without copying. Completion must not reset the
  deadline again. On the 64-byte route, complete on tick 3, 4 or 8 of
  a four-tick period. At expiry the callback reads the substitute
  `0xD5` before Dem receives PREFAILED for event 65535. Late completion
  preserves that byte and cannot report PREPASSED. The second byte
  starts a two-tick timer on acceptance with its update bit set. The
  last byte has no deadline. Byte 3 (event 1) shares the timer with
  byte 0 (event 65535) but has a zero first interval. Enable or restart
  monitoring during a copy. On ticks 2 and 6 only byte 0 expires.
  Deliver byte 3 without reporting PREPASSED for the old frame. If both
  expired before restart, keep both substitutes across the next expiry.
  Check one release per frame and both events on the next reception. A final
  stop discards the old result even across restart. If the hook stops
  and restarts the last owner before accepting a frame, return its source
  once without starting the copy or reporting a loss. The next frame
  on the same handle can complete normally. A failed start or
  completion returns the source once, preserves the data and reports
  `0x06` (service `0x42`). During release the peer can start another
  copy. Even inline completion or rejection must wait to return the
  second source until the first release returns. Check IMMEDIATE ACK
  inside the indication and DEFERRED ACK on the next Rx tick. A failed
  copy must not acknowledge or replace the staged value.

## SchM and shared data

`SchM_Com.h` declares two pairs of parameterless `void` services.
`SchM_Enter_Com_RxSignal` and `SchM_Exit_Com_RxSignal` protect receive signals.
`SchM_Enter_Com_TxIPdu` and `SchM_Exit_Com_TxIPdu` protect transmit images,
request flags and deadlines
([RTE §6.3.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=827),
`SWS_Rte_07502`, `SWS_Rte_07504`,
[§6.5](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=845),
`SWS_Rte_07250`, `SWS_Rte_07253`).

Protect only Com internal signal storage
([BSW General §7.1.12](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=42),
`SWS_BSW_00038`, `SWS_BSW_00134`). Read-only tables and borrowed payloads need
no shared stack lock.

- `Com_RxIndication` validates arguments outside the area. Fixed routes
  decode outside and enter `RxSignal` per field or group. Metadata routes
  decode and publish or stage one frame under a single lock to keep the ID
  with its data. After exit the first callback can read later fields.
  Targets must budget the lock duration for a full 64-byte frame.
  Shared deadlines reload on arrival. Independent timers reload when the
  signal is accepted, even if publication is deferred.
- `Com_ReceiveSignal` checks the output before entry. It snapshots scalars
  under protection and writes them after exit. Fixed and
  dynamic array reads copy
  bytes inside the area.
- `Com_SendSignal` packs the field and updates the request under protection.
  `Com_MainFunctionTx_Host` takes a snapshot and clears the request inside
  the area, then calls PduR after exit.

Keep Det, callbacks, routing and blocking operations outside the area. Tests
check for duplicate entry, unmatched exit and nonzero depth after every
completed operation. Different areas support nesting with
reverse-order release. The same area cannot be nested
([RTE §6.5.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=846),
`SWS_Rte_07252`, `SWS_Rte_CONSTR_09047`).

The [serial binding](../adapters/host/host_schm.c) takes no lock. The
[test binding](../tests/support/host_schm.c) counts entries and retains the
first pairing error until reset.

Target evidence must cover task and Category 1 and 2 ISR contexts, calls after
OS initialization but before SchM initialization, interrupt state restoration,
memory visibility and cross-core exclusion where applicable (`SWS_Rte_07578`,
`SWS_Rte_07579`). Host pairing checks do not establish mutual exclusion or
reentrancy. Review `SchM_Init`, `SchM_Start`, `SchM_StartTiming` and
`SchM_Deinit` in `Rte_Main.h` when integrating
[RTE §6.7](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=877)
and
[EcuM startup](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_ECUStateManager.pdf#page=37).

## Scheduling

Each injection reaches Com synchronously if the route accepts the frame.
[CanIf](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=137),
[LSduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=42)
and
[PduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=85)
require no scheduled functions. The host uses
[per-I-PDU COM processing](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45)
and one `ComMainFunctionRx` instance on `host-three`
([ECUC_Com_10011](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=149)).
The [Rx deadline monitor](com-groups.md#reception-deadlines) uses
`host_comm_tick` to run `Com_MainFunctionRx_Host` independently of Tx.
The Rx tick publishes deferred signals and notifies users before aging timers.

The host calls `Com_MainFunctionTx_Host` to advance one transmit tick.
Only scheduler tasks call scheduled functions. These
take no arguments, return `void`, never wait and return silently before module
initialization
([BSW General §7.1.11](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=41),
`SWS_BSW_00133`, `SWS_BSW_00037`,
[§8.4](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=81),
`SWS_BSW_00154`, `SWS_BSW_00156`).

### Transmit deadline scheduling

Each call to `Com_MainFunctionTx_Host` advances one tick. For
[monitored I-PDUs](tx-contract.md#transmit-deadline-monitoring),
keep the remaining count and first-start flag in Com, separate from the
payload snapshot. A zero count means idle.

TX-08 disables Retry. With [Retry enabled](com-tx-timing.md), timeout
notifications can also merge new events into due retries.

1. Under `TxIPdu`, advance timers, record expiries and select requests
   and their temporary overrides.
2. Notify outside the area. In TX-08 a write can update this tick's
   payload while its new request waits for the next tick.
3. For each surviving request, sample bytes, length and persistent ID
   under `TxIPdu`. Run the dispatch hook outside the area. Before routing,
   start an enabled, idle timer under protection. Call PduR outside the
   area. A successful confirmation clears the count under protection.

A five-tick timer started at T0 expires at T5. Success processed before the
T5 tick prevents expiry. Otherwise, notify first, then submit any request
already selected for that I-PDU at T5. Without success its new timer
expires at T8.

[ids]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=95
[ls]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=39
[pr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=79
[deinit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=78

[defaulterrortracer-p14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=14
