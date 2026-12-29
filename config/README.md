# Classic ECU configuration

English | [简体中文](README.zh-CN.md) |
[BSW configuration and CMake](../docs/bsw-configuration.md) |
[Roadmap](../docs/roadmap.md)

Classic accepts a complete ECU directory through `AOSAR_CONFIG_DIR`.
The [default tables](host/src/) are handwritten. The
[YAML draft](examples/host-rx.yaml) is historical.
[AOSAR Configurator][configurator] is a separate Rust tool under development
to validate ECU configurations in ARXML and generate C tables.

For [native ComM](../docs/comm.md) set `AOSAR_ENABLE_COMM=ON` with
`include/ComM_Cfg.h` and `src/ComM_Cfg.c`. The default ECU includes
two LIGHT users. With the option off the application owns the CanSM
mode indication and may use its own communication manager.

[Native Dem and NvM](../docs/dem.md) use `AOSAR_ENABLE_DEM=ON`
with generated event and debounce tables. For stored counters supply
an exact-length read and an atomic whole-block write. A shared block
with zero slots needs neither callback for Dem. By default the
application owns Dem.

Run `cmake --workflow --preset host-three`
to check a [second handwritten ECU](host-three/). One HRH serves seven standard
and three extended routes to Com, plus two Classical CAN
[NM channels](../docs/network-management.md). LSduR input handles differ from
CanIf filter indices.

[CanIf filters](host-three/src/CanIf_Cfg.c) default to exact IDs. For a mask,
`MaskOrUpper` selects bits of the encoded ID. Omitting bit 30 accepts both
formats and limits the configured layout to eight bytes. For a range,
`CanId` encodes the lower bound and `MaskOrUpper` holds the raw upper ID.
The extended filters overlap to exercise [priority](../docs/rx-contract.md#canif-reception).

- The mask accepts odd IDs from `0x1FFFFF01` to `0x1FFFFFFF`.
- The FD interval covers `0x1FFFFFF9` through `0x1FFFFFFF`.
- The exact FD ID `0x1FFFFFFB` takes precedence over both.

The [route test](../tests/integration/test_config_rx.c) injects each base ID or
lower bound. If another rule wins there, choose a test ID unique to the route.
With `COM_RX_FILTER` enabled, the test uses the ECU's filters to predict
which signals accept the first all-ones sample. A rejected group retains
its scalar values. Only accepted arrays are checked for injected bytes.

The default ECU is ungrouped. In [host-three](host-three/src/Com_Cfg.c),
`VehicleRx` controls `BatteryIPdu`, `FdTailIPdu`, `FdStreamIPdu` and `FdPageIPdu`.
`VehicleTx` controls `Command`, `FdData`, `FdStreamTx` and `FdPageTx`.
`BatteryRx` also owns `BatteryIPdu` and `DiagnosticTx` shares `FdData`.
[Start the required groups](../docs/com-groups.md#group-control)
after `Com_Init`.

The default ECU uses `COM_IMMEDIATE` throughout. On `host-three`, members
of `VehicleRx` use `COM_DEFERRED`. Call `Com_MainFunctionRx_Host`
every 10 ms to publish their data and advance reception deadlines.

On `host-three`, all ones indicate invalid data for `CommandValue` and
`FdByte` on transmit. On reception, `BatteryByte` and `FdTailValue` replace
all ones with their initial values. Enabling `AOSAR_HOST_RX_INV` adds
invalid notifications for all ones on `StatusByte` and `FdSample`.

## Handwritten transmit configuration

On `host-three` the driver pulls FdStream and FdPage synchronously by
default. Other routes send directly. [Provision](host-three/src/TxProvision.h)
selects both directions of each router's pull permissions.

The [transmit contract](../docs/tx-contract.md) uses separate request and
confirmation mappings. The build follows both paths back to the originating
Com I-PDU. A receive-only ECU sets all transmit and BusNm route counts to
zero and omits the transmit tables. The public headers then omit transmit
requests, confirmations and the Com transmit schedule. Receive group array
access still follows `COM_ENABLE_SIGNAL_GROUP_ARRAY_API`.

| ECU | I-PDU | CAN ID | HTH | Trigger |
| --- | --- | --- | --- | --- |
| `host` | Command | `0x321` | 2 | `CommandByte` |
| `host` | Limit | `0x322` | 2 | `LimitValue` |
| `host-three` | Command | `0x421` | 1 | `CommandByte` |
| `host-three` | FdData | `0x422` (FD) | 1 | `FdByte` |
| `host-three` | FdStreamTx | `0x423` (FD) | 1 | `FdStreamTx` |
| `host-three` | FdPageTx | `0x424` (FD) | 1 | `FdPageTx` |

On `host-three`, the table lists default IDs. A single send can replace
the full `Command` ID or the low byte of `FdStreamTx` via
[CAN_ID_32](../docs/com-explicit-send.md).

On `0x423`, bit 7 of the one-byte prefix is the update bit.
`FdStreamTx` and `FdStream` start at byte 1 and hold up to 63 bytes.
The received length includes CAN FD padding.

In `host-three`, `FdByte` occupies byte 63. Bit 503 (mask `0x80` in byte 62)
is its [update bit](../docs/tx-contract.md#transmit-update-bits). Successful
confirmation clears it. The default ECU has no Tx update bits.

On `0x424`, `FdPageTx` and `FdPage` span bytes 2–63. Byte 0 carries the
sequence and bit 15 marks an update. The big-endian `uint16` starts at byte 2,
the tag at byte 40 and the flags at byte 63. Copy all 62 bytes, gaps included.

`FdRecordTx` also triggers `FdData`. Its peer `FdRecord` is in `FdTailIPdu`.
Bit 0 marks the group. Its members are a 12-bit count at bit 4, a byte
array at byte 2 and a four-bit mode at bit 392. Both integers are
little-endian. The standalone Tx fields below wait for an I-PDU trigger.

| Direction | Signal | Type | Start bit | Width | Byte order |
| --- | --- | --- | ---: | ---: | --- |
| Rx | `StatusTag` | `uint8[1]` | 8 | 8 | Opaque |
| Rx | `StatusOffset` | `sint8` | 16 | 7 | Little |
| Rx | `StatusReady` | `boolean` | 23 | 1 | Little |
| Rx | `FdDistance` | `float64` | 27 | 64 | Big |
| Rx | `FdRaw` | `float32` | 96 | 32 | Opaque |
| Rx | `FdTime` | `uint64` | 131 | 64 | Little |
| Rx | `FdBalance` | `sint64` | 211 | 64 | Big |
| Rx | `FdSpeed` | `float32` | 283 | 32 | Little |
| Rx | `FdTicks` | `uint32` | 323 | 32 | Little |
| Rx | `FdPosition` | `sint32` | 363 | 32 | Big |
| Rx | `FdBlock` | `uint8[7]` | 400 | 56 | Opaque |
| Rx | `FdDelta` | `sint16` | 459 | 10 | Big |
| Rx | `FdReady` | `boolean` | 465 | 1 | Big |
| Tx | `FdDistanceTx` | `float64` | 27 | 64 | Big |
| Tx | `FdRawTx` | `float32` | 96 | 32 | Opaque |
| Tx | `FdTimeTx` | `uint64` | 131 | 64 | Little |
| Tx | `FdBalanceTx` | `sint64` | 211 | 64 | Big |
| Tx | `FdSpeedTx` | `float32` | 283 | 32 | Little |
| Tx | `FdTicksTx` | `uint32` | 323 | 32 | Little |
| Tx | `FdPositionTx` | `sint32` | 363 | 32 | Big |
| Tx | `FdBlockTx` | `uint8[7]` | 400 | 56 | Opaque |
| Tx | `FdDeltaTx` | `sint16` | 459 | 10 | Big |
| Tx | `FdReadyTx` | `boolean` | 465 | 1 | Big |
| Tx | `FdTrim` | `sint8` | 496 | 7 | Little |

`CommandState` and `CommandValue` only update data. Transmit signal handles
follow receive handles. Subtract `COM_RX_SIGNAL_COUNT` to index the transmit
table. Each direction numbers its I-PDUs separately.
Both base ECUs [monitor transmission][dm] for 5 ticks of
`Com_MainFunctionTx_Host` on the first submission and 3 thereafter.
`CommandState` supplies 3 ticks and `CommandByte` supplies 7 in `host`
or 13 in `host-three`. `CommandValue` opts out in `host` and supplies 15
in `host-three`. Command references thus supply 13, 3 and 15 in that
order on the alternate ECU. `LimitValue` supplies 3 in `host`. For FD, the
`FdRecordTx` group supplies 3 through `FdCountTx` and `FdByte` supplies
19. The checker and Com use the shortest enabled period on each I-PDU.
Callbacks are off by default.
Set `AOSAR_HOST_TX_NOTIFICATIONS` to `STD_ON` for Classic and the application
to enable the bindings used by [TX-08](../tests/acceptance/test_com_timeout.c)
and the [C99 example](../tests/consumer/receiver.c).
On `host-three`, set `AOSAR_HOST_TX_ACK` to `STD_ON` separately to enable
[success callbacks](../docs/bsw-configuration.md#tx-success-callbacks).
Provide the Command function at index 0 and the CAN FD function at index 1.
The C99 example enables both timeout and success notifications.

[dm]: ../docs/bsw-configuration.md#transmit-deadline-configuration

## Default ECU and external configuration

For pure TP or one-way NORMAL traffic, follow the
[route counts and table rules](../docs/bsw-configuration.md#optional-normal-routes).

The host runs a checker linked with the selected ECU sources in both
native and cross builds. Only `config/host` and `config/host-three` are
trusted by default. Review an external ECU and its dependencies first.
Set `AOSAR_TRUSTED_CONFIG_DIR` to the reviewed directory's resolved
absolute path. If it differs from the selected directory, CMake stops
before building the tables. See the
[build checks](../docs/bsw-configuration.md#ecu-validation-in-the-build).

Supply `include/ComStack_Types.h` and matching `include/<Module>_Cfg.h` and
`src/<Module>_Cfg.c` for CanIf, LSduR, PduR, Com and CanSM. For the reference
receive-only variant, omit CanTp and Nm files. Set the Tx PDU count in
CanIf, the Tx route counts in both routers and both Com Tx counts to zero.
Keep Tx callbacks off. HRH1 is valid but has no route.

The [external ECU test](../tests/integration/ecu.cmake) assembles this
variant in the build directory. For the reference handles and frames below
with both signals initially zero, enable the acceptance suite explicitly.

```sh
cmake -S . -B .build/rx -G Ninja -DAOSAR_CONFIG_DIR=/path/to/ecu \
  -DAOSAR_TRUSTED_CONFIG_DIR=/path/to/ecu \
  -DBUILD_TESTING=ON -DAOSAR_TEST_REFERENCE_RX=ON
cmake --build .build/rx
ctest --test-dir .build/rx --no-tests=error --output-on-failure \
  -R '^RX-|^configured_routes$'
```

Expect nine RX cases per DET mode (including `RX-07-prepare`), one
combined error test and `configured_routes`. The malformed table fixture
stays with the bundled host. For other layouts leave this option off
and run `configured_routes` and ECU-specific tests.

### Read-only receive tables

[Module configuration headers](../bsw/README.md) declare arrays and `uint32`
counts with `extern const`. Routing is one-to-one up to the Com I-PDU.
Check destination handles before indexing. Both default routing arrays
contain `[1, 0]`. Perform both lookups independently.

| Owner | Index | Row |
| --- | --- | --- |
| CanIf | CanIf receive handle | `CanIf_RxPduConfigType` |
| LSduR | LSduR input handle | One `PduIdType` naming the PduR input |
| PduR | PduR input handle | One `PduIdType` naming the Com I-PDU |
| Com | Com I-PDU handle | `Com_RxIPduConfigType` |
| Com | Reference index | `Com_SignalIdType` |
| Com | Signal handle | `Com_SignalConfigType` |

The reference profiles use one `CANIF_CONTROLLER_ID`. With
[multiple controllers](../docs/bsw-configuration.md#canif-controller-ownership),
each globally numbered HRH selects its owner. A single-destination
path stores the source as the array index and the destination as the value.
The ECU checker verifies full coverage across layers. Each module validates
its own references.

### Handle allocation and checks

Assign zero-based handles independently for each operation. Keep explicit
IDs and follow each callback's destination, including `LSduRId`. The two
LSduR inputs happen to match their filter indices. Use symbols in callers.
Reordering unordered input must preserve assigned IDs.

| CAN0 / HRH0 | `0x123` | `0x456` |
| --- | --- | --- |
| CanIf → LSduR input | `VehicleStatus` 0 | `WheelData` 1 |
| LSduR output → PduR input | `StatusRoute` 1 | `MotionRoute` 0 |
| PduR output → Com input | `StatusIPdu` 0 | `WheelIPdu` 1 |
| Signal | `StatusByte` 0, offset 0 | `WheelByte` 1, offset 1 |

Start each check from the original example. The C regression exercises
the first three failure classes. ARXML resolution and version checks
remain with the configurator.

- **CFG-01** — Give WheelData the same HRH, frame format and ID as
  VehicleStatus. Reject the duplicate key. With distinct format bits
  Classical CAN and CAN FD can share the numeric ID `0x123`.
- **CFG-02** — Reject a missing destination or two routes to WheelIPdu.
  Check an out-of-range PduR destination and repeated Com signal ownership.
- **CFG-03** — Move the eight-bit WheelByte to bit 9. It no longer fits
  the two-byte minimum. After two failed builds, move it to bit 504 in a
  64-byte FD frame and verify the recovered layout.
- **CFG-04** — Reject an unsupported ARXML schema version without changing
  the inputs or publishing output. Report the source and version.

## Multi-signal reception

[Com layouts](../bsw/communication/Com/config/Com_Config.h) describe
signals and I-PDUs. The owning table determines direction. `Length` bounds
the I-PDU layout independently of CanIf's `MinLength`. The host limits
receive I-PDUs to eight bytes for Classical CAN and 64 for CAN FD.
Keep scheduling and confirmation data specific to transmission.

[ECUC_Com_00518][refs] allows an I-PDU to reference zero or more signals.
Each receive I-PDU needs at least one standalone or grouped signal.
`FirstRef` and `SignalCount` select a range in
`Com_RxSignalRefs`. Each handle appears once and indexes its definition
and value independently of list order. The
[host-three ECU](host-three/src/Com_Cfg.c) has ten Rx I-PDUs and 33 signals.
Two FD routes reuse Classical CAN IDs with `AOSAR_CAN_FD_FLAG` set.
ID `0x123` requires at least four bytes and maps byte 3 to `FdStatusByte`.
ID `0x456` requires 64 bytes. Bytes 62–63 hold little-endian `FdTailValue`.
Byte 59 carries the unmonitored `FdCounter`. Byte 60 carries `FdSample`
with update bit 495 in byte 61. See [Rx deadlines](../docs/com-groups.md).

- Configure [start bit, width, byte order, type and initial value][fields].
  Use `boolean` for one bit. Integer types are `uint8`, `sint8`, `uint16`,
  `sint16`, `uint32`, `sint32`, `uint64` or `sint64`.
  `float32` and `float64` occupy exactly 32 and 64 bits respectively.
  The scalar width must be nonzero and the initial value must fit.
  Reject overlaps and widths exceeding the type
  ([SWS_Com_CONSTR_00102 and SWS_Com_CONSTR_00785][packing]).
- For `UINT8_N`, set `Array.Length` in bytes and leave `BitSize` at zero.
  Use `COM_OPAQUE` and a byte-aligned start bit.
- Use [sawtooth numbering][bits]. Little endian starts at the least significant
  bit, big endian at the most significant. Check every occupied bit against
  the I-PDU length. CFG-03 checks fixed fields and the dynamic start
  offset against `minLength`.
- Use `SduLength` to update only complete signals ([SWS_Com_00574][partial]).
  Others retain their last or initial value. [Com_ReceiveSignal][read] copies
  the configured type into a matching, aligned caller buffer.

[refs]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=162
[fields]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=178
[packing]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202
[bits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_SystemTemplate.pdf#page=418
[partial]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[read]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=93

[configurator]: https://github.com/aosars/aosar-configurator

## Planned generation

AOSAR Configurator will resolve the selected ECU's ARXML.
The first planned outputs are `ComStack_Types.h`, `Com_Cfg.h` and
`Com_Cfg.c`. The integrator supplies matching tables for the other
modules. Keep a single owner for each file. Classic builds the assembled
directory without a generator dependency.

- Validate before writing. Report the rule, object path, location and cause.
  Identify both sources of a conflict.
- Generate `ComStack_Types.h` and module configuration per ECU. Preserve
  [type layouts](../docs/foundation-types.md). Write C99 headers to
  `generated/include/` and C11 tables to `generated/src/` in the build tree.
  Pin tool and schema versions. Exclude timestamps and absolute paths.
- Use one [build rule](https://cmake.org/cmake/help/v3.25/command/add_custom_command.html)
  to track inputs, the host generator and outputs. Regenerate missing or
  stale files before compilation. If input selects modules, track that
  selection at CMake configure time. On failure the CLI exits nonzero and
  blocks reuse of old files. After correction, rerun
  [RX-09](../docs/rx-contract.md#rx-09-configuration-validation).
