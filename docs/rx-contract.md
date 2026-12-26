# Host receive contract and acceptance cases

English | [简体中文](rx-contract.zh-CN.md) | [Architecture](architecture.md) |
[Configuration and handles](../config/README.md) |
[Module design template](../bsw/README.md)

One host controller receives 11-bit and 29-bit data frames synchronously.
The [default routes](../config/README.md#handle-allocation-and-checks) use
Classical CAN. [host-three](../config/host-three/) also receives CAN FD
and extended IDs.
`host_rx_inject` returning `TRUE` confirms delivery to CanIf. Read the signal
separately to verify an update.

## Public interfaces

| Header | Service | ID | R26-11 |
| --- | --- | --- | --- |
| `CanIf.h` | `CanIf_RxIndication` | `0x14` | [SWS_CANIF_00006] |
| `LSduR_CanIf.h` | `LSduR_CanIfRxIndication` | `0x42` | [CP_SWS_LSduR_91011] |
| `PduR_LSduR.h` | `PduR_LSduRRxIndication` | `0x42` | [SWS_PduR_00362] |
| `Com.h` | `Com_RxIndication` | `0x42` | [SWS_Com_00123] |
| `Com.h` | `Com_ReceiveSignal` | `0x0B` | [SWS_Com_00198] |

All five calls are synchronous. CanIf reception and signal reads are reentrant.
The other callbacks permit reentry only for different PDU IDs.
LSduR requirements
are draft. Serial host cases cannot establish reentrancy.

## CanIf reception

The [simulated driver](../tests/support/host_can.c) checks the controller,
frame type, raw ID and buffer capacity. DLC 0–8 gives the byte count.
DLC 9–15 gives eight bytes for [Classical CAN][classic-dlc] or 12, 16, 20,
24, 32, 48 and 64 bytes respectively for [CAN FD][fd-dlc]. Reject DLC above
15 or a buffer shorter than the decoded length. CanIf checks the HRH.

[CanIf.c](../bsw/communication/CanIf/src/CanIf.c) accepts
[`CanIf_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=78)
with one pre-compile configuration. It checks the filter count, HRHs,
encoded IDs, unique keys, LSduR input assignments and minimum lengths
of 1–8 bytes for Classical CAN or 1–64 for FD. Invalid configuration leaves
CanIf uninitialized. Call
[`CanIf_DeInit()`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=79)
only after all callbacks finish.

After initialization the channel is `CANIF_OFFLINE`. Report the actual state
with
[`CanIf_ControllerModeIndication`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=120).
Only `CAN_CS_STARTED` permits
[`CanIf_SetPduMode`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=89).
Select `CANIF_TX_OFFLINE` for reception or `CANIF_ONLINE` for both directions.
`CANIF_TX_OFFLINE_ACTIVE` permits reception and simulates transmission.
Stopped and sleeping controllers block delivery. Sleep resets the
PDU mode to offline.

On the selected HRH, compare the [encoded ID][format] (bit 31 extended,
bit 30 FD). [Masks][mask] apply to both IDs. A closed interval keeps the
lower bound's frame format. An [exact match][priority] wins, then the set
with the fewest valid encoded IDs. The host breaks ties by lower CanIf handle.
Ignore misses on valid HRHs. Check length only on the winning route.
Below `MinLength` or above the format limit, reject the frame and report
`CANIF_E_INVALID_DATA_LENGTH` once, even with development detection off.
Forward the actual length on success ([SWS_CANIF_00829][length],
`SWS_CANIF_00902`).

## Routing

Call
[`LSduR_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=36)
once after `PduR_Init` and before `Com_Init`.
[LSduR.c](../bsw/communication/LSduR/src/LSduR.c) checks that the pre-compile
table refers to distinct, valid PduR inputs. An invalid
table or non-null configuration pointer leaves LSduR in `LSDUR_UNINIT` and
reports `LSDUR_E_INIT_FAILED` if detection is enabled. Once in `LSDUR_ONLINE`, a
second initialization reports `LSDUR_E_UNINIT` if enabled and otherwise
preserves the routes.

Call
[`PduR_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=74)
once before initializing Com. [PduR.c](../bsw/communication/PduR/src/PduR.c)
enters `PDUR_ONLINE` only when the pre-compile table has `PDUR_RX_ROUTE_COUNT`
entries with distinct, valid Com I-PDU handles. A non-null configuration pointer
or invalid map leaves the router in `PDUR_UNINIT`. With development detection
enabled these failures report `PDUR_E_INIT_FAILED`. Repeated initialization
reports `PDUR_E_UNINIT` when enabled and otherwise leaves the active routes
intact.

Both routers translate the handle and forward the original
[borrowed descriptor](foundation-types.md) without checking its length or
retaining pointers
([CP_SWS_LSduR_00012](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=21),
[SWS_PduR_00744](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=34)).

## Com reception

Call
[`Com_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=87)
before reception and
[`Com_DeInit()`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=88)
after all calls finish. Both are non-reentrant.
[Com.c](../bsw/communication/Com/src/Com.c) uses one pre-compile configuration.
Check the I-PDU and signal counts separately. Each signal handle must appear
exactly once. Initialization loads each `InitialValue` by signal handle.
An invalid selection or mapping leaves Com uninitialized and reports
`COM_E_INIT_FAILED` (`0x04`) when detection is enabled.

Both default I-PDUs are ungrouped and start at initialization
([SWS_Com_00840](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41)).
After shared deadline reset, an optional [Rx callout](com-callouts.md)
may veto the entire frame, including its ID. For admitted frames,
check `SduLength` and the [update bit](com-groups.md#reception-deadlines)
on arrival. Skip incomplete fields and fields with a cleared update bit.
Each I-PDU selects [when to publish][processing].

- `COM_IMMEDIATE` updates signals and issues configured `COM_RX_ACK` callbacks
  inside `Com_RxIndication`.
- `COM_DEFERRED` stages each accepted signal value before returning.
  Reads keep seeing the previous value until `Com_MainFunctionRx_Host`.
  The host publishes the latest accepted value per signal, then issues
  [one callback per accepted reception][ack] with that value visible.
  A later partial frame cannot erase a pending field it omits.
  Stopping the final group or reinitializing discards pending work.

Handle [invalid values][invalid] before filtering. `REPLACE` sends the
initial value through the filter. `NOTIFY` skips filtering, refreshes the
deadline and reports only `COM_RX_INV`. It preserves the last valid or
initial value and any pending sample.

[sign]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=25
[invalid]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=39
[processing]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[ack]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53

[Sign extension][sign] follows byte-order conversion and precedes invalid
value handling and filtering. A 10-bit field containing `0x3FD` yields
`-3`. A valid read returns `E_OK` and copies one object of the configured
type. Only the selected bit determines a `boolean`. For `float32` and
`float64`, the host matches invalid values by their exact IEEE 754 bits,
so signed zeros and distinct NaN payloads remain distinguishable.
For `UINT8_N`, match all bytes and copy only complete arrays. Deferred
reception owns a separate copy until publication. A zero-length signal
qualifies when its start offset is at or before the received end.

For `UINT8_DYN`, subtract the start byte offset from `SduLength`.
Ignore the tail if the prefix is incomplete or the result exceeds capacity.
An empty tail is valid. Compare length and bytes for invalidation.
`Com_ReceiveDynSignal` borrows a non-null byte buffer and a separate
`uint32` length object. Supply the available capacity on each call, even
when it is zero. If the value does not fit, only the length is updated.
`E_NOT_OK` takes precedence over stopped status. Check the returned length
against the actual buffer size before retrying.

With detection off, an invalid or uninitialized direct read returns
`COM_SERVICE_NOT_AVAILABLE` without writing output.
Closing host ingress leaves signals readable. Under the
[group contract](com-groups.md#group-control), a stopped I-PDU
returns `COM_SERVICE_NOT_AVAILABLE` with the last or initial value
([Table 7.3](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=44)).

### Signal groups

Discard the entire group if a member is incomplete or fails its filter.
One invalid member selects `NOTIFY` or `REPLACE` for the group. Deferred
publication, timeout actions and notifications operate on the whole group.

`Com_ReceiveSignalGroup` snapshots all published members under `RxSignal`,
even when stopped. Member reads use that snapshot until another capture
or initialized restart. Readers share the shadow and must coordinate
refreshes across a sequence of reads.

`Com_ReceiveSignalGroupArray` copies the last published wire bytes under
`RxSignal`. The caller supplies the full configured span, including gaps.
Stopped reads still copy those bytes and return `COM_SERVICE_NOT_AVAILABLE`.
Initialization and replacement pack the configured values and zero gaps.

### Signal filtering

[Filter each updated field][filter] on arrival in both modes. A miss
suppresses the normal callback and preserves published and pending data.
The shared deadline reloads on I-PDU reception. A miss does not reload
the signal's independent deadline.

For `FLOAT32`, `FLOAT64`, `UINT8_N` and `UINT8_DYN`,
[SWS_Com_CONSTR_00380][filter-types]
allows only `ALWAYS`, `NEVER` and `ONE_EVERY_N`.
For `BOOLEAN`, [SWS_Com_CONSTR_00439][filter-types] permits six algorithms.
Configuration rejects `NEW_IS_WITHIN` and `NEW_IS_OUTSIDE` for this type,
even though both are valid for a one-bit integer.

- `ALWAYS` passes every sample. `NEVER` drops every sample.
- `MASKED_NEW_EQUALS_X` and `MASKED_NEW_DIFFERS_X` compare the masked
  value to `X`. `NEW_IS_WITHIN` includes both limits. `NEW_IS_OUTSIDE`
  excludes both. Use only the low `ComBitSize` bits of these parameters.
- `MASKED_NEW_DIFFERS_MASKED_OLD` compares against the last passing
  value, initially the configured initial value. The [first eligible
  sample after timeout][history] passes unconditionally.
- `ONE_EVERY_N` compares a zero-based counter with the offset before
  incrementing. Each I-PDU activation resets the counter. Only a start
  with `initialize = TRUE` also resets the comparison value. Adding a
  second active group changes neither.

[filter-types]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=204
[filter]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=26
[history]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=27

## Rejection and diagnostics

Check initialization first. Validate pointers and handles before dereferencing
or indexing. Development errors terminate with detection on. With detection
off, reject without dispatch. See the error definitions for [CanIf][canif-err],
[LSduR][lsdur-err], [PduR][pdur-err] and [Com][com-err].
[Host execution](host-runtime.md) covers states, Det arguments and exclusive
areas.

## Acceptance and traceability

CanIf references below follow
[R26-11 CanIf](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf),
pages 47–48, 61 and 112.

Unless specified, cases use `CAN0/HRH0` and start independently in running state
with both signals at `0x00`. Payloads are hexadecimal bytes in order. For
rejections that return, check for no downstream calls or changes to signals or
update counts. For a development stop, inspect only evidence available before
and at termination.

[Acceptance cases](../tests/acceptance/test_host_rx.c) use
[callback observers](../tests/acceptance/rx_trace.h) to check the descriptor,
handles and length. The two mappings produce equal first and last handles.
RX-01 and RX-02 must check the intermediate PduR input to catch two accidental
pass-throughs. Count `RxSignal` entries only during Com reception to exclude
reads.

### RX-01 Status signal

- **Action** — `0x123`, `5A 11 22 33`.
- **Expected** — Handles `0 → 1 → 0`, length 4, only `StatusByte` changes to
  `0x5A`.
- **Basis** — `SWS_CANIF_00026`, `SWS_CANIF_00056` and configured mapping.

### RX-02 Route isolation

- **Action** — Immediately after RX-01, `0x456`, `F0 3C`.
- **Expected** — Handles `1 → 0 → 1`, length 2. `WheelByte` becomes `0x3C` and
  `StatusByte` remains `0x5A`.

### RX-03 Input reuse

- **Action** — `0x123`, `A5 01 02 03 04 05 06 07`, then clear input after
  callback return.
- **Expected** — All hops pass 8 bytes. A later read still returns `0xA5`.
- **Basis** — `SWS_CANIF_00829` and borrowed lifetime.

### RX-04 Short frame

- **Action** — After RX-01 submit `00 11 22` for `0x123` with length checking
  enabled.
- **Expected** — One `CANIF_E_INVALID_DATA_LENGTH` runtime report returns
  `E_OK`. The frame is rejected and a subsequent read returns `0x5A`. Repeat
  with development detection off.
- **Basis** — `SWS_CANIF_00168`.

### RX-05 Filter and HRH checks

- **Action** — Change only the RX-01 ID to `0x321`, or only the HRH to `HRH1`
  or an invalid handle.
- **Expected** — The first two are silent misses. For the invalid HRH, isolate
  the `CANIF_E_PARAM_HOH` report and termination with detection on. With
  detection off, reject without dispatch.
- **Basis** — Exact filtering and `SWS_CANIF_00416`.

### RX-06 Stop and teardown

- **Action** — Stop after RX-01, inject another frame, read, tear down and try
  reading again. Rebuild in a fresh process if needed.
- **Expected** — Read `0x5A` with `E_OK` while stopped. After teardown the
  host rejects reads and preserves the sentinel. A fresh ready fixture returns
  `0x00` with `E_OK`.

### RX-07 Preparation failure and bus-off

- **Action** — Fail configuration checks and host resource preparation
  separately. In another run, inject bus-off after RX-01. Submit RX-03 before
  and after explicit recovery.
- **Expected** — Preparation failures identify the dependency and block reads
  and input. While stopped, `StatusByte` stays at `0x5A`. Controller recovery
  alone keeps input closed. After resume the next frame updates it once to
  `0xA5`.

### RX-08 Module input validation

- **Action** — Pass handle 2 to LSduR and PduR in separate processes.
  Independently pass one byte to Com I-PDU 1 at signal offset 1.
- **Expected** — With detection on, each router reports its invalid ID and
  terminates. With detection off, neither forwards. The Com case preserves
  `WheelByte` and its update count with zero exclusive area depth.

### RX-09 Configuration validation

The [C regression](../tests/integration/ecu.cmake) covers duplicate
filters, broken routes and invalid layouts from CFG-01 through CFG-03.
RX-09 remains open for the
[independent configurator](roadmap.md#configuration-automation).

- **Action** — Reorder ARXML files and unordered elements for the selected
  ECU. Apply CFG-01 through CFG-04 separately. Remove an output and retry
  an invalid build twice before correcting the input.
- **Expected** — Reordering preserves handles and generated bytes. Recreate
  missing output. Invalid input identifies the object and blocks reuse of
  stale files. After repair read back the new layout and run the matching
  receive tests.
- **Basis** — [Configuration rules](../config/README.md).

[SWS_CANIF_00006]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=112
[CP_SWS_LSduR_91011]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=40
[SWS_PduR_00362]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=79
[SWS_Com_00123]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=110
[SWS_Com_00198]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=93
[canif-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=74
[lsdur-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=33
[pdur-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=62
[com-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
[length]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=61

[classic-dlc]: https://www.vector.com/dam/jcr%3A562c2c58-d7b4-4cb1-b9c6-ee44598a4d56/CAN_CANFD_For_Beginners_A4.2026-09-09-06-07-24.pdf#page=41
[fd-dlc]: https://onlinedocs.microchip.com/oxy/GUID-999BFD8D-CFE5-4F54-AF70-76475125B7FB-en-US-2/GUID-B3CCEBA7-8270-4685-9C23-8B13FD477A55.html
[format]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=197
[mask]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=37
[priority]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=60
