# Com persistent Tx and Rx metadata

English | [简体中文](com-metadata.zh-CN.md) |
[Configuration](bsw-configuration.md#metadata) | [Roadmap](roadmap.md)

For normal I-PDUs, [TRG-16](com-explicit-send.md#acceptance-contract)
covers temporary Tx IDs. META-01 through META-29 cover configuration,
diagnostics, persistent sends and [reception](../tests/acceptance/test_com_rx_timeout.c),
including group snapshots and CAN FD loopback. For [buffered TP](com-tp.md),
Com stores the N-SDU address tuple. CanTp builds the frame ID and the
reverse flow control (FC) address from that tuple.

## Interfaces

[AUTOSAR CP R26-11 COM §8.3.3.9–16][api] defines eight reentrant services
in `Com.h` returning `uint8`. Rx is synchronous and Tx asynchronous.
Append `uint8 *MetaDataPtr` on Rx and `const uint8 *MetaDataPtr` on Tx to
the corresponding signal or group API. Keep existing C99 signatures.

| Service | ID | SWS_Com |
| --- | --- | --- |
| Com_ReceiveSignalWithMetaData | 0x49 | 91005 |
| Com_ReceiveDynSignalWithMetaData | 0x4A | 91006 |
| Com_ReceiveSignalGroupWithMetaData | 0x4B | 91007 |
| Com_ReceiveSignalGroupArrayWithMetaData | 0x4C | 91008 |
| Com_SendSignalWithMetaData | 0x4D | 91009 |
| Com_SendDynSignalWithMetaData | 0x4E | 91010 |
| Com_SendSignalGroupWithMetaData | 0x4F | 91011 |
| Com_SendSignalGroupArrayWithMetaData | 0x50 | 91012 |

Borrow caller storage until return. Require a non-null metadata pointer
and the configured number of readable or writable bytes. Keep outputs
disjoint. Check handles, access mode and pointers before changing state.
Report the calling service ID with DET enabled. Keep rejection with DET off.
A successful call returns `E_OK`. A send accepts the update before bus delivery.

On a fixed route without a metadata slot, the host rejects these eight
services without changing state or outputs, including `Length`. With DET
on, report `COM_E_PARAM` and halt. With DET off, return
`COM_SERVICE_NOT_AVAILABLE`. `Com_TriggerIPDUSendWithMetaData`
still ignores non-null metadata on a fixed route.

Dynamic Tx uses `uint32 Length`. Excess length returns `E_NOT_OK` without
updating either value. Dynamic Rx uses `uint32 *Length`. On insufficient
capacity return `E_NOT_OK` and write only the required length, even when
stopped. Reserve `COM_BUSY` for locked TP buffers. [Large Data Path][large]
is outside this profile.

## Transmission

[§7.8, SWS_Com_00887][meta] assigns the latest user metadata to the
I-PDU. Initialize it from defaults. A valid signal or group commit updates
payload and persistent metadata together under `TxIPdu`. Plain individual
writes and invalidations preserve metadata. Metadata alone never triggers
a send or changes TMS. Persistence lasts in RAM.

- A plain trigger uses the persistent ID sampled at dispatch. Only
  `Com_TriggerIPDUSendWithMetaData` overrides it for one send and its retries.
  During MDT the last accepted trigger selects plain or temporary use.
- Under the [host timing contract](com-tx-timing.md), freeze the explicit
  request and any override before timeout notifications. After notifications
  each first attempt or [retry][retry] samples payload, length and persistent
  ID together under `TxIPdu` at dispatch. Overrides win.
  A callback's new explicit trigger belongs to a later tick.
- A merged send uses the override once. Independent N-Times repetitions
  use current metadata. Mode changes preserve explicit work. Acceptance,
  final rejection, cancellation or expiry retires the affected override.
  Confirmation and bus-off leave the persistent value intact. A retry
  never extends the deadline or creates repetition credit.

## Reception

[CanIf][canrx] supplies the actual encoded mailbox ID after filtering and
length checks. LSduR and PduR borrow the descriptor synchronously.
Com copies metadata before returning. Reject a missing required item before
changing data, notifications or timers.

An [Rx callout](com-callouts.md) veto preserves both pending and published
IDs. For admitted frames, [SWS_Com_00888][meta] stores metadata per I-PDU.
The host publishes
it with [IMMEDIATE or DEFERRED data](rx-contract.md) under `RxSignal`,
before notifications. DEFERRED keeps the latest accepted ID separately
until the next Rx tick, even if no signal passes filtering.

A read captures the signal and published ID together. A cleared update bit,
a short field or a filter miss may retain an older value alongside the
latest CAN ID for that I-PDU. Invalid-value handling follows the same rule.
A timeout can replace data but leaves the last ID intact.

## Groups and lifecycle

These host choices extend the [shadow buffer][shadow] and [array][array]
rules to metadata.

- Stage member writes in the shadow. A plain group send commits any staged
  metadata with the data, then clears the selection. The last member metadata
  wins unless the group call supplies its own metadata.
  [Group invalidation][invalidate] follows the same plain commit rule.
  With no invalid value configured, it leaves the staged ID untouched.
- Both group receive calls refresh the shadow and its ID atomically.
  Member reads use that snapshot until the next refresh. Array groups
  transfer bytes including gaps and separate metadata in one operation.
  They have no shadow or individual member access.
- [SWS_Com_00893][init] restores Rx defaults at initialization and on
  activation with `Initialize=TRUE`. The host also resets Tx metadata and
  shadows then. A preserving restart keeps committed and shadow values.
  Starting another owner leaves an active I-PDU unchanged.
- The [last stop](com-groups.md) cancels requests and unpublished Rx data.
  Ignore incoming frames. Stopped reads return retained or initial values.
  Valid writes update buffers without queuing work. Both return
  `COM_SERVICE_NOT_AVAILABLE`. Explicit triggers return `E_NOT_OK`.

## Acceptance contract

[Explicit sends](../tests/acceptance/test_com_trigger.c) exercise shared
IDs, repetitions and callback snapshots. The [MDT tests](../tests/acceptance/test_com_mdt.c)
cover delayed selection, recovery and both group representations.

Use persistent IDs A and C, temporary B and a distinct default. Observe
PduR attempts, driver frames, reports and callback reads with Retry on
and off. For META-24 send nine bytes including a one-byte prefix. After
FD padding the receiver sees eleven dynamic bytes. Four metadata bytes
stay outside `SduLength`.

| Case | Expected result |
| --- | --- |
| META-01 | Off removes APIs and storage. Fixed IDs still work. |
| META-02 | Allow Rx, Tx or both. No slots for an unused direction. |
| META-03 | Reject bad slots, defaults, types, order and switches. |
| META-04 | Reject uninitialized, bad handle, null or missing slot on Tx/Rx. |
| META-05 | First write replaces the default. Reuse input at once. |
| META-06 | Plain single writes and individual invalidation keep the ID. |
| META-07 | Two signals share one ID. Last valid write wins. |
| META-08 | Override A with B once. Next plain trigger sends A. |
| META-09 | During MDT replace B or cancel it with a plain trigger. |
| META-10 | Merge B with MIXED once. Next repeat uses A. |
| META-11 | First send and retry use updated C unless B overrides it. |
| META-12 | NONE, timeout, inline confirmation and bus-off retain A. |
| META-13 | Cyclic Tx sees no staged group data or ID. |
| META-14 | Group send and invalidation commit C and clear staging. |
| META-15 | A later frame leaves the Rx shadow and ID intact. |
| META-16 | Keep array gaps. Reject shadow and member access. |
| META-17 | All Rx APIs read defaults before the first frame. |
| META-18 | First IMMEDIATE ACK reads later field and ID. Reuse input. |
| META-19 | Defer two frames. Publish the last ID before callbacks. |
| META-20 | New ID survives short, stale, invalid or filtered fields. |
| META-21 | Timeout and shared stop keep ID. Only init resets it. |
| META-22 | Mask and range deliver actual 11-bit and 29-bit IDs. |
| META-23 | Keep format bits for Classical, short and 64-byte FD. |
| META-24 | FD 9→12. Short buffer changes only Length. Check guards. |
| META-25 | Stop cancels a queued override. Restart keeps the FD ID and byte or restores the Classical CAN defaults. |
| META-26 | Check the TP override, persistent address and defaults across restarts on both buses. |
| META-27 | Reject incorrect TP item types, order, missing defaults and unencodable Tx addresses. |
| META-28 | Check the switch default, zero slots and API selection through incremental builds. |
| META-29 | Distinguish both TP slots on each bus. Keep the full Rx default and reject a Tx address above 255 at initialization. |

- META-04 checks the service ID with DET on and unchanged outputs with DET off.
- META-11 updates persistent A to C in another I-PDU's timeout notification.
  Check 9→5 bytes on first dispatch and 64→5 on retry. The hook and PduR
  see the new payload and selected ID. The short frame retains its FD flag.
  B overrides only its request and retries. The next plain request uses C.
  With Retry off a rejected request stays rejected.
- META-14 also checks that an explicit group ID overrides and clears staged C.
  With no invalid value configured, reject group invalidation and keep staged C.
- [META-25](../tests/acceptance/test_com_trigger.c) checks Command with both
  Retry settings. After a preserving restart the next plain trigger uses
  `0x40000252` and byte `0xA3`. Stop with another override queued and reject
  a trigger while stopped. An initializing restart leaves the first tick
  idle. The next plain trigger restores `0x421` and `0x7E`.
- [META-26](../tests/integration/cantp/stack/test_stack.c) checks Normal
  Fixed (four bytes) and Mixed 29 (five). Reuse the temporary buffer
  before dispatch. Check the FF, reversed FC, last CF, confirmation and
  reception. Stopped reads retain the last address. After a preserving
  restart, Rx retains that address while Tx uses its persistent tuple.
  Also send without a restart after the override. Restart each direction
  alone with initialization. Check that the other direction retains its value.
- [META-27](../tests/integration/cantp/cross.cmake) exercises the native
  table checker in the Linux Generic build.
  [META-28](../tests/integration/tp_routes.cmake) keeps the nested native
  checker at zero slots while only the Generic target sees a nonzero
  Rx or Tx count. Test a literal and expressions that are nonzero only
  in preprocessing or only in C. Each case must fail twice. Restore
  the header with its old timestamp and compare all six objects.
  With the API on and zero slots,
  [fixed-ID tests](../tests/integration/routes/test_routes.c) reject
  signal metadata access without changing the caller's data or address.
  A null metadata pointer sends nothing. A non-null override leaves the
  fixed ID intact. Check all four NORMAL direction combinations with DET off.
  With array APIs off, Linux checks the six signal and group services
  and the explicit metadata trigger in the native archive. The plain
  trigger must remain available.
- [META-29](../tests/integration/cantp/stack/test_stack.c) uses separate
  Normal Fixed and Mixed 29 defaults. Before reception, read the local
  16-bit pair `0x0111/0x0222` or `0x11/0x22` and extension `0x43`.
  After a Tx reset the first plain send uses `255/0` or `1/2` and extension
  `3`. Check the reversed FC and the other Rx slot after the round trip.
  Store a persistent address on one route and override it once. Without
  restarting either group, trigger the other route with its own default,
  then the first with its persistent address. Check each reverse FC and
  both received addresses. Swap the routes across Classical CAN and CAN FD.
  The [direct initialization cases](../tests/integration/cantp/CMakeLists.txt)
  set the high byte of one Tx address at a time. DET reports
  `COM_E_INIT_FAILED`. With DET off, Com stays uninitialized and a read
  preserves its output. The
  [Generic build](../tests/integration/cantp/cross.cmake) changes one Rx or
  Tx slot at a time. Remove its default, swap the pair, substitute
  `CAN_ID_32` for the Normal Fixed pair or drop the Mixed 29 extension.
  Reject each backdated edit twice. On each repair compare the native
  checker, channel tool and Generic configuration objects against their
  own original hashes. The [width check](../tests/unit/Com/tptx/test_tp_tx.c)
  tries every 16-bit value in each of the two positions at lengths 0–5.
  With metadata present, accept shapes 1, 2, 4 and 5. Only transmitted
  16-bit address items have an eight-bit value limit.

[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[invalidate]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=104
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=97
[large]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=62
[meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[init]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=68
[shadow]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=54
[array]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=56
[canrx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=47
