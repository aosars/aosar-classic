# Com I-PDU callouts

English | [简体中文](com-callouts.zh-CN.md) |
[Configuration](bsw-configuration.md#i-pdu-callouts) | [Roadmap](roadmap.md)

The host implements Rx, Tx and pull hooks for NORMAL I-PDUs on
Classical CAN and CAN FD. [Buffered TP](com-tp.md) runs the Rx and Tx
hooks on complete SDUs, never on individual segment copies. The clause numbers
refer to [AUTOSAR CP R26-11 COM][rx]. The host policies below define how
these rules interact with the serial scheduler.

## Callback contract

Both synchronous callbacks return `boolean` and take the local Com
`PduIdType` handle first. The configured name selects the implementation.

| Path | Second parameter | Effect of FALSE |
| --- | --- | --- |
| [Rx 00700][rx], 0x2A | `const PduInfoType *` | End reception of this frame |
| [Tx 00346][tx], 0x29 | `PduInfoType *` | Veto entry or dispatch |
| [Pull 00766, 00395][pull] | Same as Tx | Ignore the result |

Run outside SchM exclusive areas. [00381][tx] permits only
`Com_SendSignal`, `Com_SendSignalGroup`, `Com_TriggerIPDUSend` and
`Com_TriggerIPDUSendWithMetaData` from a callout. Integrators must
exclude cyclic trigger chains and respect the caller's execution context.

Host policy limits all borrows to the call. Treat Rx bytes and all
metadata as read-only. Tx and pull may edit only the outgoing copy
within its actual length. Preserve pointers and length. Never write
edits back to signals, shadow buffers or the next retry.

## Reception

Follow [Figure 7.3][model]. Validate the service and required metadata,
ignore [stopped I-PDUs (00934)][stopped] and [reset (00715)][reset] active
[I-PDU monitoring (00290)][rxdt]. Call once in `Com_RxIndication` with
the [entire PduR frame (00816)][tx], including padding and any actual
mailbox ID. [IMMEDIATE and DEFERRED (00300, 00301)][rxmode] share this step.

A veto leaves the shared timer reset. Skip update bits, invalidation,
filters, signal deadlines, notifications and Dem PREPASSED. Preserve
published and pending values, IDs and queued acknowledgements.
On acceptance, [store or stage the ID (00888)][meta] even if no field
passes. Keep [group snapshots](com-metadata.md) intact until refreshed.
Deferred publication never calls the hook again.

## Transmission

For [both explicit services (00492)][explicit], call the configured Tx
hook synchronously after validation and before queuing, even under MDT.
Pass a private copy with the requested ID or the committed one for a
plain trigger. On veto the host returns `E_NOT_OK` and preserves earlier
work. Only accepted requests select an override. An entry veto does
not consume a scheduled opportunity. Fixed routes ignore supplied IDs.

At dispatch [merge eligible sources once per I-PDU per tick (00478)][once].
After MDT, invoke the same hook on the [packed bytes (00221)][order]
directly before each PduR attempt, including [retries (00719)][pull].
With queued dispatch these are separate calls. Only dispatch edits reach
PduR. Never accumulate edits or count hook calls as transmissions.

- Freeze explicit overrides before timeout notifications. Merge events
  from those notifications into due retries. First attempts and [retries
  (00773)][retry] sample the latest bytes, length and [persistent ID
  (00887)][meta] together before their own hook. Temporary IDs still win.
- New requests raised by a dispatch hook wait for a later tick. Committed
  writes reach later snapshots in this tick. Recheck sources after
  mode changes or sequence replacement. Drop revoked sources and retain
  independent explicit requests and retries. Never credit an old event
  to its replacement. A pure MIXED cycle that survives the hook can count
  toward a new event. A cycle merged with the old event cannot.
- A dispatch veto consumes only this opportunity and its temporary ID.
  Keep later requests, the persistent ID, update bits and older in-flight
  state. No PduR call, DET error, new MDT, Retry or confirmation.
- On approval establish submission state before routing so an inline
  confirmation counts once. Keep the [existing timing](com-tx-timing.md)
  and [update-bit rules (00062, 00577)][bits]. A synchronous PduR rejection
  starts eligible [MDT (00698, 00828)][mdt] with Retry off. With Retry on,
  [resubmit next tick (00773–00775)][retry] without extending the deadline.

The host counts a dispatch veto as an opportunity for [cycle phase
(00776)][cycle] and [repetition spacing (00305)][sequence]. Only eligible
successful confirmations count toward N+1. A veto on a retry ends that
retry. Periodic and repetition slots continue independently.

[Ordinary monitoring (00878)][dm] starts at submission to PduR, even on
immediate rejection. A veto alone cannot start it or cancel a running
timer. Preserve N-Times monitoring from the triggering service and
NONE-only monitoring from group start. On [expiry (00304)][timeout]
notify once and end the sequence, even after repeated vetoes.

## TriggerTransmit

For each valid call on a started I-PDU invoke only the configured pull
callout on a private image. [Insufficient capacity (00869)][copy] still
runs the hook but returns `E_NOT_OK` with descriptor, output and update
bits intact. A stopped I-PDU skips the hook. On success copy the edited
image, report its length and apply [00578][bits]. On metadata routes
the host hook sees the committed ID. Leave caller metadata, MDT, queued
sends and temporary IDs untouched. A [routed pull](com-trigger-transmit.md)
uses the dispatch hook's edited bytes and the sampled persistent ID.

## Acceptance contract

CAL-01–24 cover the host. For CAL-02, the [C99 application](../tests/consumer)
compiles [bindings](../tests/consumer/bindings.c) separately from the
implementations. Both read the same ECU declarations as Com and reject
an Rx hook that drops `const` from the descriptor. Public headers must
not import these declarations. The Rx hook writes a signal and the Tx
hook edits a packed FD page at dispatch. With either hook unbound in
its table, initialization leaves Com unavailable and a read preserves
the caller's byte. CAL-20–21 pull FdPageTx during MDT with 63 and 64
bytes of space. CAL-22 commits a staged group from the pull hook.

Compare both host profiles without hooks. Use distinct
Com and route handles, count calls and PduR submissions, and check
published data, notifications and timing. Use `host-three` for metadata.

- CAL-08 mixes signals with and without update bits. Veto frames before
  the shared deadline. For CAL-14 use the MDT profile. Switch FdPageTx
  between DIRECT and PERIODIC with idle MDT. Expect one dispatch hook
  per due send. Use Command for MIXED and NONE.
- Enable Retry in CAL-16, CAL-17 and CAL-23. Use Command in NONE with
  nonzero MDT and persistent A for CAL-17. Accept a plain trigger then
  temporary B during MDT. See A and B at entry, then dispatch B once. Apply
  edits once. Veto the second at entry in a separate run. Expect
  `E_NOT_OK` and dispatch A. Stopping the last group after accepting
  both leaves only the two entry calls.
- CAL-19 keeps an older hardware write pending during a veto.
  In CAL-23 reject a 64-byte FdPageTx with byte zero set to 0x11.
  On the retry tick let the earlier Command dispatch hook write 0x83
  to PENDING FdPageSeqTx via `Com_SendSignal`, then veto Command.
  With Retry off repeat the write on FdPageTx's first attempt.
  Separately trigger both I-PDUs once from the Command dispatch hook.
  This test alone nests the hook once per service to observe queuing.
  Entry hooks issue no requests. Exclude this fixture from production
  and check the ECU callback graph for indirect recursion (MISRA C:2025
  R17.2).

| Case | Expected result |
| --- | --- |
| CAL-01 | Absent hooks preserve existing Rx, Tx and pull behavior. |
| CAL-02 | Reject wrong types or direction. Bind both Tx fields together. |
| CAL-03 | Invalid services and stopped I-PDUs skip hooks. Check DET on/off. |
| CAL-04 | Rx sees local handle and full frame beyond the CanIf minimum. |
| CAL-05 | Immediate A passes, B vetoed. Read A and count one RxAck. |
| CAL-06 | Deferred A survives vetoed B. Publish A and its ID once. |
| CAL-07 | Veto skips update bits, RxInvalid and ONE_EVERY_N counting. |
| CAL-08 | Veto resets shared DM. An update-bit signal still times out. |
| CAL-09 | Only accepted frames change ID, even if all fields fail filters. |
| CAL-10 | Veto preserves group, shadow and array data with their IDs. |
| CAL-11 | Edit packed Tx bytes. The next unedited send uses original data. |
| CAL-12 | Veto leaves update bits set, no submission or new confirmation. |
| CAL-13 | MDT blocks dispatch hooks only. Veto adds no MDT, Retry on/off. |
| CAL-14 | MIXED merges cycle and event once. NONE allows explicit Tx. |
| CAL-15 | N=2, veto slot two. Three successes finish on slot four. |
| CAL-16 | Reject, update, retry with fresh bytes, veto. No further retry. |
| CAL-17 | After dispatch veto send A. PduR rejection retries with B. |
| CAL-18 | Repeated vetoes expire monitored N-Times once. No later repeat. |
| CAL-19 | Count inline and old acks once. Bus-off gives no credit or Retry. |
| CAL-20 | Pull FALSE still delivers edits during MDT. No ordinary Tx hook. |
| CAL-21 | Short output runs hook once, with no copy or update-bit clear. |
| CAL-22 | Exercise all four allowed services outside exclusive areas. |
| CAL-23 | First send or retry sends 0x83. New triggers dispatch later. |
| CAL-24 | Check Classic CAN, short FD, 9→12 and 64 bytes on both paths. |

For CAL-24 repeat [META-24](com-metadata.md#acceptance-contract).
Tx sees nine bytes, Rx sees twelve including padding. The one-byte prefix
leaves eleven dynamic bytes. Four ID bytes stay outside `SduLength`.

[TP reception (00720, 00839)][pull] calls the hook on successful
completion. A TP veto invokes configured invalid actions. [Large Data
Path (CONSTR_00941)][large] excludes both hooks. A 64-byte FD frame
can still use NORMAL.

<!-- SPDX-License-Identifier: Apache-2.0 -->

[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=128
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=129
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=130
[model]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=77
[rxmode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[reset]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=49
[rxdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=48
[meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[bits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=70
[order]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=25
[once]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=35
[explicit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=47
[sequence]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[cycle]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=39
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[timeout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[large]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=205
[stopped]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=110
