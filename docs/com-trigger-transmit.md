# Routed Com_TriggerTransmit

English | [简体中文](com-trigger-transmit.zh-CN.md) |
[Configuration](bsw-configuration.md#routed-pulls) |
[Callouts](com-callouts.md#triggertransmit)

The serial host supports same-partition, 1:1 NORMAL I-PDUs on Classical
CAN and CAN FD. The [routing tests](../tests/acceptance/test_com_pull.c) use
one mailbox and no CanIf software queue. TP, Large Data Path, multicast
and delayed driver pulls need separate contracts.

## Request, pull and confirmation

1. Com submits through `PduR_ComTransmit`, `LSduR_PduRTransmit` and
   [`CanIf_Transmit` (00318, 00882)][request]. On a pull route Com passes
   a valid descriptor with a null SDU pointer, logical length and selected
   metadata. A supplied SDU always requests a direct write. CanIf checks
   the ID, format, length and mode before calling `Can_Write`.
2. A busy HTH returns `CAN_BUSY` without pulling. A free, enabled HTH
   reserves the mailbox and [pulls synchronously (00503–00506)][write]
   inside `Can_Write`. The callback can precede CanIf's pending record.
3. Track accepted writes under the [CanIf mode rules](tx-contract.md).
   Online completion confirms once. In TX_OFFLINE an older completion
   releases the handle silently. [TX_OFFLINE_ACTIVE (00072)][passive]
   confirms inline without writing, pulling or replacing an older write.

| Callback in pull order | Handle used for the next call |
| --- | --- |
| [CanIf_TriggerTransmit][canif] | Translate swPduHandle to LSduR destination |
| [LSduR_CanIfTriggerTransmit][lsdur] | PduR destination, never BusNm |
| [PduR_LSduRTriggerTransmit][pdur] | Local Com Tx I-PDU |
| [Com_TriggerTransmit][com] | Copy into the driver's buffer |

All four use service ID `0x41` and return `Std_ReturnType`. Serialize the
same PDU, allow different IDs. Reuse the confirmation mappings. Forward
the same writable `PduInfoType` and result without buffering or retaining
pointers ([PduR 00430, 00661][pr], [LSduR 00022, 00023, draft][lr]).
Check initialization, handles, pull eligibility and pointers first. Keep
rejection with DET off. With DET on, report at the failing layer using
the calling module as the router instance.

The driver supplies full mailbox capacity in `SduLength`. On success it gets
the copied byte count. Check against capacity, PDU limit and resolved
format before narrowing or padding. Use 1–8 or 1–64 bytes on the host.
Only the driver [pads FD (00502)][padding]. On pull failure discard the
descriptor, release the reservation and return `E_NOT_OK`. Neither failure
nor a busy mailbox creates a confirmation. Both reject the submission.

## Com interaction

The following snapshot policy is specific to the synchronous host.

- Run the [ordinary Tx hook][hooks] at explicit entry and before dispatch.
  Discard entry edits. A dispatch veto stops before routing. For a nested
  pull of that same submission, copy the edited dispatch image and length
  from the current batch. Scope the association to that I-PDU and the
  duration of `PduR_ComTransmit`, including failure exits. The forward
  descriptor carries no payload bytes on this route.
- Freeze explicit triggers and any override before timeout notifications.
  After notifications, sample the latest payload, [length and committed ID
  (00832, 00887)][latest] together under SchM at each dispatch, before
  the Tx hook and routing. Apply this to first attempts and retries alike.
  The pull hook sees that ID even when a temporary ID overrides the request.
  CanIf applies the mask once on the forward path. Never reselect the bus
  ID during a pull or write caller metadata. Independent pulls use live
  committed data and ID, even with a temporary request queued.
- Run the [pull hook (00766, 00395)][pull] once outside SchM on a private
  copy. Ignore FALSE. A short buffer still runs it but preserves output,
  descriptor and bits. A stopped I-PDU skips it. Apply the configured
  [update-bit policy](tx-contract.md#transmit-update-bits) to live bits.
  Later bus failure cannot undo a successful pull.
- Pulls are independent of mode and MDT. Only the enclosing submission
  drives [MDT, Retry and deadlines](com-tx-timing.md). A retry retains
  any applicable override. A hook's new request waits for a later tick.
  Its data writes are visible to later snapshots in the current tick.
- Recheck confirmation credit after the pull hook. A mode change or event
  replacement can retire an event already being submitted. Its confirmation
  cannot advance a new sequence. A pure MIXED cycle stays eligible only
  within its original mode.
  Limit hooks to the [four permitted services](com-callouts.md#callback-contract).
  Exclude recursive call chains and re-entry into non-reentrant services.

## Acceptance contract

Keep `host` as the direct baseline. Mix routes on `host-three`. Observe
hook counts, IDs, lengths, mailbox contents, pending work and confirmations.

- PULL-01 also disables all pull switches on `host-three`. Keep direct
  Command and MDT tests. Only diagnostics for absent pull APIs may skip.
- PULL-06 also passes a null `sdu` to `Can_Write` on a direct-only HTH.
  With driver DET on, expect [CAN_E_PARAM_POINTER and E_NOT_OK][padding]
  if reporting returns.
- For PULL-07 use a Classical CAN variant with Command set to 8 bytes
  throughout the route. Keep NM direct. For PULL-07/09 inject 9/65 bytes
  at `CanIf_Transmit` with valid IDs. Expect `E_NOT_OK` and
  [CANIF_E_DATA_LENGTH_MISMATCH (00893)][limit] even with DET checks
  off. No driver call, pull or confirmation follows.
- For PULL-07/09 also return 9 Classical or 257 FD bytes from a stub
  after offering 5. Check [00218][write] before narrowing at both stages.
  Excess length reports `CAN_E_PARAM_DATA_LENGTH` with driver DET on.
  With DET off, expect rejection and a reusable mailbox. Zero bytes
  remain a host rejection without a length report.
- PULL-24 checks Rx-only `Can_Write` with driver DET on. Expect
  `CAN_E_UNINIT` before initialization and `CAN_E_PARAM_HANDLE` after it.
- Inject PULL-11 at `CanIf_TriggerTransmit` and PULL-13 at
  `PduR_ComTransmit` to reach these failures with valid hardware.
- For PULL-19 select a first FdStreamTx attempt without an override.
  Before dispatch, have another I-PDU's timeout notification call
  `Com_SendDynSignalWithMetaData` with 4 instead of 8 data bytes and
  a new ID. Expect 5 bytes including the prefix and the new ID this
  time, with no stale 9-byte image padded to 12. Separately enable the
  FdData pull hook in the MDT variant. In the hook commit the staged
  FdRecordTx group and ID with `Com_SendSignalGroup`. Only the next send
  sees that commit.

| Case | Expected observation |
| --- | --- |
| PULL-01 | Support off omits CanIf pull API. Direct Tx still passes. |
| PULL-02 | One HTH sends direct and pulled frames. Only the latter pulls. |
| PULL-03 | Reject disabled support, small HTH or metadata mismatch. |
| PULL-04 | Permuted handles return to the originating Com PDU. |
| PULL-05 | Reject cross-partition routes and broken reverse mappings. |
| PULL-06 | Reject uninitialized, bad ID or null buffer. Report with DET. |
| PULL-07 | Pull 8 Classical CAN bytes and confirm once. Reject 9. |
| PULL-08 | A 64-byte mailbox offers 64, gets 5 and keeps the FD flag. |
| PULL-09 | Copy 64 bytes intact. Reject 65 without writing. |
| PULL-10 | Shrink 64 to 1 byte. Check payload and DLC padding at each step. |
| PULL-11 | Capacity 63 for 64 runs one hook, no copy or bit clear. |
| PULL-12 | Busy mailbox keeps its frame. No pull or extra confirmation. |
| PULL-13 | Stopped I-PDU fails up the chain. Mailbox stays free. |
| PULL-14 | Tx veto prevents the driver call, pull and new Retry. |
| PULL-15 | Tx edits 11→22, pull edits 22→33 hex. Send 33, retain 11. |
| PULL-16 | Pull FALSE delivers edits. Slot zero delivers the Tx image. |
| PULL-17 | Clear only at configured acceptance, pull or success confirm. |
| PULL-18 | Pull sees committed A. Mask temporary B on bus, then revert. |
| PULL-19 | Use the pre-dispatch update now and the in-pull update next. |
| PULL-20 | Pull during MDT leaves pending work and next cycle unchanged. |
| PULL-21 | Replace event during pull. Old success leaves N+1 still due. |
| PULL-22 | Retry next tick with fresh data. Original expiry ends retries. |
| PULL-23 | Check step 3. Stop or bus-off fails each pending write once. |
| PULL-24 | Isolate NM, build Rx-only and link an external C99 caller. |

Check the first tick after each page restart for unintended submissions.
At every length, a preserving restart retains the dynamic tail and clears
the update bit. Check unused caller capacity and one guard byte on every
pull. An initializing restart restores the initial byte. On a
shared FD route, check committed values while one group remains active
and the shadow after the final stop and initialized restart.

[latest]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[limit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=84
[request]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=83
[write]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=87
[passive]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[canif]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=110
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=41
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=81
[com]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[pr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=40
[lr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=24
[padding]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=88
[hooks]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=130

<!-- SPDX-License-Identifier: Apache-2.0 -->
