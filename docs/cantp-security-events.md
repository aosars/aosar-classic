# CanTp security events

English | [简体中文](cantp-security-events.zh-CN.md) |
[CanTp](cantp.md) | [Configuration](bsw-configuration.md#cantp) |
[Coverage](bsw-requirements.md#cantp)

SEV-01–04 cover configuration and the host reporting interface for all
ten [R26-11 events][events]. SEV-05–09 verify WFT_OVRN, TIMEOUT_A,
TIMEOUT_CR and WRONG_SN through the Rx protocol. SEV-10–12 verify
NO_BUFFER, INVALID_FS and TIMEOUT_BS on the sending channel. SEV-13–17
verify UNEXP_PDU, PADDING and INVALID_TATYPE on reception. SEV-18–20
compare flow control, simultaneous timeouts and queue promotion with
reporting off and on across Classical CAN and CAN FD. They also check
cancellation of the promoted request from the IdsM callback.

Invalid flow status and copy failure can both produce `CANTP_E_COM`.
Only the former qualifies for INVALID_FS.

## Reporting

For each enabled [event reference](bsw-configuration.md#cantp), import
the local symbol from `IdsM.h` ([BSW 00251, 00258][general]). Initialize
IdsM before traffic. Call [`IdsM_ReportSecurityEvent` (91038)][idsm]
synchronously once per occurrence. Pass the local ID, `NULL_PTR`, size 0,
version 1, count 1 and `NULL_PTR` for the timestamp. Pass no CAN bytes,
addresses or borrowed pointers. IdsM owns buffering and filtering.

Determine the event before clearing the session. Commit the protocol
decision before calling IdsM. Preserve Det reports, PduR notification
order and [frame ownership](cantp-pending-tx.md#dispatch-and-cancellation).
For N_Ar and N_Cr, report the latched expiry from Main after any required
Rx failure indication. A late result cannot cause another timeout report.
On Tx abort, reserve the queue head, issue Det diagnostics, report the
configured IdsM event and confirm failure to PduR before dispatching.
Keep independent events on the same tick distinct.

## Interpretation

- **WAIT** (00373). The catalog says exceeded, the clause says reached.
  AOSAR counts consecutive successful WAIT confirmations against the
  [local Rx limit][limit]. CTS confirmation or a new reception resets
  the count. At the [abort point][wait] (00223), notify PduR, report
  to Det, then report WFT_OVRN once if bound. At zero this occurs when
  N_Br expires without space. Received WAIT only restarts N_Bs.
- **Unexpected PDU** (00380). During live segmented Rx, AOSAR counts
  a new SF or FF with matching N_AI, valid PCI and complete frame
  payload. Apply this test independently of
  [restart or ignore][arrival] (00124, 00337). A different address, a
  refused FF awaiting OVFLW or an already expired session does not qualify.
- **Rx padding** (00381, 00382). Use actual frame length even on a
  64-byte route. AOSAR reports PADDING before UNEXP_PDU for a short
  unexpected SF. After CTS confirmation, remaining length identifies
  the last CF slot independently of SN. If both checks fail, notify
  PduR once, report the SN error, padding and one E_COM to Det, then
  WRONG_SN and PADDING to IdsM in that order (00314, 00346, 00376).
- **Shared Rx channel** (00124, 00337). Diagnose the matched frame even
  when it cannot start a reception. A short SF with padding enabled
  (00345, 00381) or a valid functional FF (00093, 00383) reports
  `CANTP_E_PADDING` or `CANTP_E_INVALID_TATYPE` to Det once, then reports
  the corresponding event to IdsM if enabled and bound.
- **FC padding** (00349, 00369, 00377, 00378). For an expected, matching FC
  with all three PCI bytes, AOSAR evaluates FS independently of the
  [padding check][padding]. A short FC never raises the SF/CF PADDING event.

## Acceptance contract

Host tests use an IdsM recorder with the standard signature.
Run with DET checks both off and on. Exercise Classical CAN and CAN FD.
Unless stated otherwise, bind all ten events and expect one call
per qualifying occurrence and none for the controls. Event names omit
`SEV_CAN_ERROR_`, except INVALID_TATYPE which uses `SEV_CAN_`. Compare frames,
timers, diagnostics and upper results with reporting disabled under
identical inputs and a passive recorder on the enabled side.

- **SEV-01** Omit the switch, then set it off. Build and link without
  IdsM headers or objects. Exercise an SN error and retain Det reporting.
- **SEV-02** Reject invalid switch values, preprocessor/C disagreement,
  repeated bindings for one event and unresolved enabled references.
  Reject numeric keys, unrelated enums, catalog IDs, Det constants,
  arithmetic on either short name and out-of-range local IDs.
- **SEV-03** Enable with no references, then bind only WRONG_SN by symbol.
  Inject wrong SN and N_Cr in separate sessions. Expect silence first,
  then only WRONG_SN. Rebuild unchanged CanTp against host headers that
  publish the same symbol as 0 and then 256. Verify both IDs intact.
- **SEV-04** Bind all ten events to distinct IDs unrelated to the catalog.
  Verify all six arguments on every call. Repeat an event in a new session.
- **SEV-05** Set WFTmax 2 and BS 1. Confirm one WAIT, then CTS and one
  CF. Only the second consecutive WAIT confirmation in the new block
  ends Rx and reports WFT_OVRN. On FD check inline abort and restart.
  Failed confirmation or a late one after cancellation raises no WFT_OVRN.
- **SEV-06** At zero, exhaust N_Br without space. Expect no WAIT, one
  Rx failure and one WFT_OVRN. At 1 restore space in flight. Expect both
  on the first successful confirmation. Peer WAIT never raises WFT_OVRN.
- **SEV-07** Withhold CTS, WAIT and OVFLW confirmations separately.
  Each N_Ar expiry reports TIMEOUT_A. OVFLW owns no upper reception.
  Release each frame late without a second report.
- **SEV-08** Withhold a CF after CTS and again after a mid-block CF in
  separate runs. Expect TIMEOUT_CR at N_Cr expiry. Ignore late CF.
- **SEV-09** Skip, duplicate and reorder CFs, including at a block
  boundary. Each mismatch reports WRONG_SN. Accept 15 to 0 wrap.
- **SEV-10** Receive matching FC(OVFLW) while awaiting FC. Expect
  NO_BUFFER and Tx failure. Sending OVFLW locally gives no NO_BUFFER.
- **SEV-11** For complete matching FCs with FS 3 through 15, expect
  INVALID_FS and Tx failure. Exclude truncated FCs and copy failures.
- **SEV-12** Expire N_Bs after FF and at a block boundary. Expect
  TIMEOUT_BS only at the renewed deadline after WAIT. A late CTS or
  WAIT cannot erase the event.
- **SEV-13** During segmented Rx without frame metadata, replace the
  same connection with a valid SF, then an FF in a separate run.
  Expect UNEXP_PDU, one old failure and a fresh upper offer each time.
- **SEV-14** Repeat with matching frame metadata. Expect UNEXP_PDU
  without restart. Change the source address and expect no event.
  In both cases finish the original reception with the expected CF.
- **SEV-15** Enable Rx padding. A short SF reports PADDING and makes
  no upper offer. Check both buses, including an FD route allowing 64 bytes.
  With one N_Cr tick left, check both events for the same address,
  only PADDING for a truncated payload or another FD source, and
  expiry on the original tick.
- **SEV-16** A short last CF with Rx padding enabled reports PADDING
  and fails Rx. Leave three bytes after an 8-byte or 64-byte FF.
  Check Det and IdsM order for a skipped or stale SN. Before CTS
  confirmation or outside the final slot, expect only the SN cause.
  For both padding cases, accept legal unpadded lengths when disabled
  and correctly padded eight-byte frames when enabled.
- **SEV-17** A valid FF on a functional Rx handle reports INVALID_TATYPE
  without an upper offer or FC. Exclude valid functional SF and local
  functional multi-frame Tx rejection.
  For SEV-15 and SEV-17, inject Classical errors one tick before FD
  N_Cr expiry and verify the original deadline. Inject FD errors around
  Classical CTS confirmation and verify the original eight bytes.
- **SEV-18** Enable Tx padding. Await a Normal FC in each run. For
  lengths 1–7, expect CANTP_E_PADDING then CANTP_E_COM and one Tx failure.
  Only a complete PCI (3–7 bytes) qualifies for status reporting. For
  OVFLW insert CANTP_E_FC_OVERFLOW_RECEIVED between the two diagnostics
  and report only NO_BUFFER. FS 3–15 raises only INVALID_FS. CTS, WAIT
  and incomplete PCI raise no event. Expect no event for
  wrong-address FC or isolated N_As and N_Cs expiry. A legal FD length
  above eight bytes alone triggers no event.
  At N_Br expiry allow a first WAIT with WFTmax 2. Expect only Det
  diagnostics. Keep all applicable Det reports in the other cases.
- **SEV-19** Expire N_Ar or N_Cr alongside N_Bs. Inject a same-address
  SF from the Rx timeout hook. Check delivery, no UNEXP_PDU and each
  mapped timeout once. Check Det in channel order, Rx before Tx on a
  shared channel. The queue-enabled `sev_wide` maps only wrong sequence
  numbers, so both timeouts leave IdsM silent.
- **SEV-20** Enable queueing and cancellation on B. Queue B then C
  behind A on one channel. Expire A's N_Bs. With reporting off and
  with passive recording, fail A once and complete B then C successfully.
  Expect one TIMEOUT_BS only when enabled. In a separate enabled run,
  verify B owns the channel on entry to the TIMEOUT_BS recorder and
  cancel B there. Expect one failure each for A and B, no copy or frame
  for B and no extra event. Start C once after both notifications.
  Repeat with inline confirmation. Check PTX-17 ordering and exclude
  same-handle reentry.

[events]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=47
[general]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=70
[idsm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_IntrusionDetectionSystemManager.pdf#page=63
[wait]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=30
[limit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=91
[arrival]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[padding]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42

<!-- SPDX-License-Identifier: Apache-2.0 -->
