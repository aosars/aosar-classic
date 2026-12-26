# Classic foundation types

English | [简体中文](foundation-types.zh-CN.md) | [Architecture](architecture.md) |
[Configuration design](../config/README.md) | [Roadmap](roadmap.md)

## Headers and dependencies

Each target uses [BSW headers](../bsw/include/) and one ECU's
[communication types](../config/host/include/ComStack_Types.h). Keep project
and vendor extensions out of platform, standard and communication stack types
(`SWS_Platform_00002`, `SWS_Std_00004`, `SWS_Comtype_00004`).

| Header | Direct dependency | Responsibility |
| --- | --- | --- |
| `Platform_Types.h` | C99 headers and platform mapping | Scalars and CPU |
| `Std_Types.h` | `Platform_Types.h` | Results, states, switches |
| `ComStack_Types.h` | `Std_Types.h` | PDU types and callback handles |
| `Can_GeneralTypes.h` | `Std_Types.h`, `ComStack_Types.h` | CAN I/O types |

Use integer and boolean types per [BSW General §7.1.18][bsw]
(`SWS_BSW_00120`, `SWS_BSW_00142`). Module headers using standard types include
`Std_Types.h` directly (`SWS_BSW_00024`). CAN hardware types stop at CanIf.
`Com.h` defines `Com_SignalIdType` as `uint16` with numbering independent of PDU
handles ([SWS_Com_00820][sig]).

## Platform types

v0.1 targets the type set in
[Platform Types §7–8](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PlatformTypes.pdf#page=14).
The platform layer maps exact-width integers from `<stdint.h>` to AUTOSAR names.
BSW interfaces use those names so their widths remain independent of native
types such as `long`.

- **`uint8`, `uint16`, `uint32`, `uint64` and their `sint` counterparts** —
  Guarantee 8, 16, 32 and 64 bits and the corresponding ranges. Fail the build
  if an exact mapping is unavailable. See `SWS_Platform_00013` through
  `00018`, `00066`, `00067`.
- **Signed and unsigned 8-, 16- and 32-bit `_least` types** — The platform may
  choose wider representations. Restrict these types to module internals. Use
  fixed widths for public parameters, shared tables and frame fields. See
  `SWS_Platform_00020` through `00025`.
- **`boolean`, `TRUE`, `FALSE`** — Use C99 `_Bool` and guard both macros
  against redefinition. Use logical expressions that work in preprocessor
  conditions. Avoid assuming a one-byte object or serializing its
  representation. See `SWS_Platform_00027`, `00034`, `00054` through `00056`.
- **`float32`, `float64`** — Check IEEE 754 binary32 and binary64
  representations. See
  `SWS_Platform_00041`, `00042`.
- **`VoidPtr`, `ConstVoidPtr`** — Represent writable output and read-only
  input buffers respectively. Retain the specific parameter types in each
  module specification. See `SWS_Platform_91001`, `91002`.

`CPU_TYPE` indicates the CPU register width (8, 16, 32 or 64 bits).
`CPU_BIT_ORDER` describes register bit order (`MSB_FIRST` or `LSB_FIRST`).
`CPU_BYTE_ORDER` describes memory byte order (`HIGH_BYTE_FIRST` or
`LOW_BYTE_FIRST`). Select each property for the target and check it against the
compiler settings (`SWS_Platform_00043` through `00046` and `00048` through
`00051`).

Windows x64 and Linux x86-64 use `CPU_TYPE_64`, `LSB_FIRST` (register bit 0 is
the least significant bit) and `LOW_BYTE_FIRST`. Including `Platform_Types.h` on
an unmapped architecture stops compilation. Communication configuration
specifies CAN signal encoding independently.

## Standard types and diagnostics

The initial scope covers the following parts of [Standard Types §8](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_StandardTypes.pdf#page=14).

- **Service results**　`Std_ReturnType` uses `uint8`. `E_OK` is `0x00` and
  `E_NOT_OK` is `0x01`. Follow the `STATUSTYPEDEFINED` convention to share
  `StatusType` and `E_OK` with the OS in either header inclusion order
  (`SWS_Std_00005`, `00006`).
- **Module results**　Use module-prefixed values in `0x02–0x3F` only when the API
  permits them and the common results are insufficient. Reserve the upper two
  bits for the RTE. Keep return values, Det development and runtime errors, Dem
  events and tool diagnostics separate (`SWS_Std_00011`).
- **Standard symbols**　`STD_HIGH` / `STD_LOW` express physical levels,
  `STD_ACTIVE` / `STD_IDLE` logical states and `STD_ON` / `STD_OFF`
  configuration switches. `NULL_PTR` denotes a null pointer to `void`
  (`SWS_Std_00007`, `00013`, `00010`, `00031`).

[R26-11 removed `SWS_Std_00015`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_StandardTypes.pdf#page=28).
`Std_Types.h` excludes `Std_VersionInfoType`. Modules maintain software and
specification versions under the
[BSW General published information requirements](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=93).
The configuration schema and generator have independent versions. Review
transformer and protocol header types with their consuming modules.

## Communication stack types and data lifetime

[R26-11 Communication Stack Types §8.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=15)
fixes the underlying types for PDU IDs, lengths and handles. They are
independent of frame length, route count and target CPU.

- `PduIdType` — `uint16`. Assign consecutive IDs starting at zero in each
  module's operation range. Pass the handle expected by the receiving module.
  See `SWS_COMTYPE_00005`, `SWS_Comtype_00006`, `SWS_Comtype_00007`.
- `NetworkHandleType` — `uint8` network handle (`SWS_COMTYPE_00038`).
- `CbkHandleIdType` — `uint16` user callback handle (`SWS_COMTYPE_91001`).
- `PduLengthType` — `uint32` in bytes. Keep raw DLC, configured minimum length
  and actual received byte count distinct. See `SWS_COMTYPE_00008`,
  `SWS_Comtype_00010`.
- `PduInfoType` — Retain `SduDataPtr` (`uint8*`), `MetaDataPtr` (`uint8*`) and
  `SduLength` (`PduLengthType`) in that order. The length counts payload bytes
  only. See `SWS_COMTYPE_00011`.
- `BufReq_ReturnType` reports TP buffer availability. `RetryInfoType` pairs
  `TpDataStateType` with a `PduLengthType` rewind distance in bytes for
  `TP_DATARETRY`. See [B18](bsw-requirements.md#shared-bsw-requirements).

Validate handle values and table counts separately. If all 16-bit IDs are
available, the last ID is 65535 but the table contains 65536 entries. That count
exceeds the range of `uint16`. Check module limits, reserved values, count types
and target capacity before narrowing. The shared layer leaves `0xFFFF` available
unless a specific contract reserves it.

[Compile-time checks](../config/check_metadata.c) verify the selected ECU
header in native and target builds even with `BUILD_TESTING=OFF`. They
preserve qualifiers on handles, lengths and pointer members. An IF-only
ECU must also provide the TP types and their standard encodings.
For buffer results, parameter selectors and data states, each compiler
checks the codes against independent constants and verifies that the
unqualified type preserves code 2. A boolean alias would turn 2 into 1.
The compiler still chooses enum storage.

For `PduInfoType` and `RetryInfoType`, each compiler compares member
types and offsets, structure size and alignment against the standard
field sequence. A field inserted into padding can redirect a positional
C99 initializer even when the size stays the same. These checks cannot
exclude every header extension or verify the calling convention across
objects on an MCU.

The [two-route example](../config/host/src/Com_Cfg.c) uses fixed CAN IDs and
sets `MetaDataPtr` to `NULL_PTR`. The driver binding lends the descriptor and
buffers for the callback. A `const` descriptor still permits writes through its
pointer members, so receivers must treat the bytes as read-only. Synchronous
forwarding must never retain borrowed pointers. Com copies the signal value
before returning. Deferred processing requires a copy of the necessary payload
and metadata before the borrow ends.

`SWS_Comtype_00015` in
[Communication Stack Types §7.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=14)
still requires ECU-specific header generation. A handwritten `ComStack_Types.h`
for host verification is a temporary deviation. The independent configurator
will supply the header alongside Com's tables for a selected ECU. Retain
handwritten host fixtures as independent regression inputs.

## CAN reception boundary

`SWS_Can_00436` in
[CAN Driver §5.5](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=23)
assigns shared CAN types to `Can_GeneralTypes.h`. Both directions use these
[hardware types](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=54).

- `Can_IdType`
  - **R26-11 constraint** — `uint32`. The two high bits `00`, `01`, `10`, `11`
    encode standard Classical CAN, standard FD, extended Classical CAN and
    extended FD respectively (`SWS_Can_00416`).
  - **Host choice** — Receive and transmit 11-bit and 29-bit IDs.
    Set `AOSAR_CAN_EXTENDED_FLAG` for 29-bit IDs. Keep bit 29 clear.
    `AOSAR_CAN_FD_FLAG` selects CAN FD independently of payload length.
- `Can_HwHandleType`
  - **R26-11 constraint** — `uint8` or `uint16`. Use the extended range for
    more than 255 hardware objects (`SWS_Can_00429`).
  - **Host choice** — Use `uint8` for host HRHs and the HTH. On target, check
    total hardware objects, highest handle and MCAL interface. Use the same
    mapping in every participating module.
- `Can_HwType`
  - **R26-11 constraint** — `CanId` uses `Can_IdType`, `Hoh` uses
    `Can_HwHandleType` and `ControllerId` uses `uint8` (`SWS_CAN_00496`).
  - **v0.1 choice** — The binding supplies all three fields. CanIf
    distinguishes a valid HRH with no match from an out-of-range handle.
- `Can_ControllerStateType`
  - **R26-11 constraint** — [`SWS_Can_91013`][controller-state] defines
    `CAN_CS_UNINIT`, `CAN_CS_STARTED`, `CAN_CS_STOPPED` and `CAN_CS_SLEEP`.
  - **v0.1 choice** — CanIf records the last controller indication. A PDU mode
    request requires `CAN_CS_STARTED`.

`SWS_CANIF_00006` in
[CanIf §8.3.33](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=112)
specifies synchronous `CanIf_RxIndication` with a `void` return and inputs of
type `const Can_HwType*` and `const PduInfoType*`. Serial host cases establish
functional behavior only. Reentrancy needs separate evidence. Defer the error
state type until error handling is integrated.

The [transmit descriptor](../bsw/include/Can_GeneralTypes.h) `Can_PduType`
uses `PduIdType` for `swPduHandle` (`SWS_Can_00415`). `CAN_BUSY` extends
`Std_ReturnType` with `0x02` (`SWS_Can_00039`). See the
[transmit contract](tx-contract.md) for data lifetime.

## Porting checks

Use C11 compile-time checks for eight-bit bytes, integer ranges, standard
symbols and type mappings. Verify both include orders with OS headers.
Validate floating-point representation, pointer width, member offsets,
alignment, calling convention, MCAL compatibility and callback reentrancy per
target. The size of `PduInfoType` can vary by ABI.

[sig]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=85
[bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=48
[controller-state]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=56
