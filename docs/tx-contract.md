# Host CAN transmit contract

English | [简体中文](tx-contract.zh-CN.md) |
[Architecture](architecture.md) | [Roadmap](roadmap.md)

The serial host uses one controller, one HTH, one mailbox and static 1:1
[routes](../config/README.md). The AUTOSAR CP R26-11 subset uses 11-bit IDs
with 1–8 bytes for Classical CAN or 1–64 for CAN FD. The configured CAN ID
selects the format even for short payloads. The driver [pads FD frames][fd]
with zeros to the next legal wire length when needed.

[PduR](../bsw/communication/PduR/src/PduR_Tx.c) and
[LSduR](../bsw/communication/LSduR/src/LSduR_Tx.c) forward the original
descriptor to [CanIf](../bsw/communication/CanIf/src/CanIf_Tx.c) for length
checks. The [host driver](../adapters/host/include/Aosar_HostCan.h) returns
the frame and triggers confirmation on `Aosar_HostCanComplete`.
The [integration test](../tests/integration/test_pdur_can_tx.c) supplies
`Com_TxConfirmation` to observe success and failure.

## From signal update to confirmation

1. [`Com_SendSignal`][send] returns `E_OK` when Com accepts the update.
   Com packs the field into the I-PDU, preserving adjacent bits. With
   [`DIRECT`][mode], a `PENDING` signal updates data only. A `TRIGGERED` signal
   also requests transmission, even when its value is unchanged.
2. The host advances [`Com_MainFunctionTx_Host`][schedule] explicitly. At the next
   tick, submit the latest image once per requested I-PDU. Use zero minimum
   delay, zero repetitions and [no automatic retry][retry]. Take a stable
   snapshot under SchM and leave the exclusive area before calling PduR.
3. [`PduR_ComTransmit`][pdur] → [`LSduR_PduRTransmit`][lsdur] →
   `CanIf_Transmit`. Each router converts the handle, borrows the payload
   for the call and returns the downstream result. The LSduR rules are draft.
4. CanIf selects the HTH and CAN ID. On acceptance, [`Can_Write`][write]
   copies the frame and saves `swPduHandle` before returning `E_OK`.
   This result confirms acceptance only.
   Com can reuse its snapshot when the call returns. The mailbox remains
   occupied until completion or controller stop.
5. On success the driver calls [`CanIf_TxConfirmation`][confirm] with only
   `swPduHandle`. CanIf consumes the outstanding request and sends `E_OK`
   through `LSduR_CanIfTxConfirmation` → `PduR_LSduRTxConfirmation` →
   `Com_TxConfirmation`. Each hop maps the confirmation handle separately
   and preserves the result.

## Rejection, timeout and recovery

- Only `CAN_CS_STARTED` with `CANIF_ONLINE` permits transmission. With
  [software buffering disabled][busy], `CAN_BUSY` and `E_NOT_OK` from the
  driver both yield `E_NOT_OK` from CanIf. Rejection creates no confirmation
  and leaves any earlier request intact. Each handle permits one outstanding
  write. Only `CANIF_OFFLINE` raises `CANIF_E_STOPPED` on a send attempt.
- Reject [excess length][len] before narrowing the byte count. Report
  `CANIF_E_DATA_LENGTH_MISMATCH` for empty or oversized frames and
  `CANIF_E_TXPDU_LENGTH_EXCEEDED` above the configured PDU length with
  truncation disabled. Runtime reports remain enabled with DET checks off.
- [Deadline monitoring][dm] starts on submission to PduR, even on immediate
  rejection. Use `ComFirstTimeout` first and `ComTimeout` thereafter.
  Use the shortest applicable timeout per I-PDU. A new request cannot
  restart a running timer. Only a successful confirmation clears it during
  operation. Expiry notifies once and leaves the driver request intact.
  Keep [`ComIPduCancellationSupport`][cancel] disabled.
- Before a planned switch to [`CANIF_TX_OFFLINE`][offline], drain pending
  transmissions. This mode blocks new sends and ordinary confirmations
  while allowing reception. A mode change alone cannot recall a frame.
  A driver completion while offline releases the handle silently.
- On [controller stop][stop] or [bus-off][busoff], the driver aborts pending
  frames. On entry to `CAN_CS_STOPPED`, CanIf closes each outstanding
  request once with `E_NOT_OK` through the confirmation path. Recovery
  restores `CANIF_TX_OFFLINE`. Enable transmission explicitly.
- A late success can complete a still outstanding request. Ignore duplicates
  for a valid handle with no outstanding request. A handle alone cannot
  distinguish successive uses. Drain stale driver events before reuse or
  teardown.

## Acceptance criteria

- **TX-01** — Before initialization, a scheduler tick has no effect and
  sending cannot reach the driver. After initialization, the first trigger
  preserves configured initial values in untouched fields.
- **TX-02** — Pack little-endian fields of 4, 12 and 8 bits at positions
  0, 4 and 16. Values `0x5`, `0x3CA`, `0x7E` yield `A5 3C 7E`.
  A 16-bit big-endian field starting at bit 7 packs `0x1234` as `12 34`.
- **TX-03** — Updating a `PENDING` signal alone sends nothing. Multiple
  triggers before one tick submit one frame with the latest values.
- **TX-04** — Use different handles across layers. Check HTH, CAN ID,
  length and bytes at the driver. Excess length never reaches the mailbox.
- **TX-05** — Change a signal after acceptance. The mailbox retains the
  original bytes. Completing the frame confirms the correct Com I-PDU once.
- **TX-06** — Exercise a busy mailbox and a rejected write separately.
  Neither queues a retry nor produces a confirmation for the rejected call.
- **TX-07** — Reject writes while stopped, asleep or offline. In transmit
  offline mode, reception still works.
- **TX-08** — Check immediate rejection, negative confirmation and missing
  confirmation. Each monitored case times out once without success.
  A late completion releases the mailbox without a second timeout.
- **TX-09** — Stop the controller or inject bus-off during a send. Verify
  one failure and a free mailbox. Inject a duplicate before reuse and drain
  old events. After recovery, only the new completion may confirm the next
  frame on that handle.
- **TX-10** — Switch ECU tables without editing BSW or CMake. Pass
  [RX-01 through RX-08](rx-contract.md) alongside transmission. With
  `BUILD_TESTING=OFF`, an external C99 caller links `AOSAR::Host` and
  submits a frame without test fixtures.

[send]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=91
[schedule]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[mode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=35
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=40
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=24
[write]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=86
[fd]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=88
[len]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=84
[busy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=41
[confirm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=111
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[cancel]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=159
[offline]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=57
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[busoff]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=35
