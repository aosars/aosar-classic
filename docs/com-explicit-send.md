# Com explicit I-PDU transmission

English | [简体中文](com-explicit-send.zh-CN.md) |
[Tx timing](com-tx-timing.md) |
[Configuration](bsw-configuration.md#explicit-send)

TRG-01 through TRG-16 pass for normal I-PDUs on Classical CAN and CAN FD.
Both hosts support plain triggers. `host-three` also supports one
`CAN_ID_32` metadata item on selected routes.

## API contract

The two services specified for `Com.h` are synchronous and non-reentrant.
They return `Std_ReturnType`. [AUTOSAR CP R26-11 COM sections 8.3.3.19–20][api]

| Service | ID | Inputs |
| --- | --- | --- |
| Com_TriggerIPDUSend | 0x17 | PduIdType PduId |
| Com_TriggerIPDUSendWithMetaData | 0x28 | PduId plus const uint8 *MetaData |

Use the local Com Tx handle. `E_OK` means the request was accepted, even
when minimum delay (MDT) postpones dispatch. Bus completion is separate.
Reject a stopped I-PDU or `ComIPduLargeData = true` with `E_NOT_OK` and
retain no trigger. [SWS_Com_00348, 00861, 00930, 00858, 00862][api]

Reject uninitialized access, an invalid handle or a required null pointer
before changing state. With development detection off, return `E_NOT_OK`.
With detection on, report `COM_E_UNINIT`, `COM_E_PARAM` or
`COM_E_PARAM_POINTER` respectively. The [host stops][host].
[SWS_Com_91014][det]

[host]: host-runtime.md#host-implementation

Send the committed image. Leave filters, shadow data and update bits
untouched on request. Clear bits only on the configured
[update-bit event](tx-contract.md#transmit-update-bits).
[Com_TriggerTransmit][pull] remains a lower-layer pull independent of MDT.

## Scheduling

[SWS_Com_00388][send] requires MDT and excludes mode-driven repetitions.
The host applies the [timing contract][timing] with these interpretations.

- Track explicit sends and their retries separately from signal events.
  At the next eligible Tx tick, snapshot committed bytes and actual length.
  Merge eligible sources into one submission per I-PDU per Tx tick.
  Preserve the cyclic phase and keep pending explicit work across mode
  changes. The last group stop cancels it, including retries.
- Treat `NONE` as suppressing autonomous sends. Accept external triggers on
  a started I-PDU. Apply MDT to explicit sends even with cyclic MDT off,
  including in `PERIODIC`. [SWS_Com_00135][none], [SWS_Com_00789][mdt]
- A standalone trigger neither replaces an N-Times sequence nor changes
  its repetition schedule or confirmation count. For a merged frame,
  credit an eligible sequence once. Record the sources before calling
  PduR so inline confirmation cannot consume an older frame's credit.
  [SWS_Com_00279, 00305][sequence], [00494][retry]
- With Retry enabled, synchronous rejection leaves MDT idle. Retry next
  tick with the latest committed bytes and length. Preserve the original
  deadline and MDT eligibility. With Retry off, rejection starts MDT.
  Acceptance starts MDT. Only a success with MDT eligibility reloads a
  running timer. Failed confirmations never request Retry.
  [SWS_Com_00773–00775][retry]
- Start ordinary monitoring at first submission, even on rejection.
  A standalone trigger preserves a running deadline. Its success cannot
  end sequence monitoring. A new `DIRECT` N-Times event resets the deadline
  even if an explicit request started the timer.
  In `NONE` with an active alternative, disable monitoring. For `NONE` alone,
  start on group activation and reload on success.
  [SWS_Com_00878, 00696, 00697, 00835][dm], [00308, 00739][direct]
- On timeout, end repetitions, release MDT and notify once. With Retry on,
  discard all old pending work before handling new requests. With Retry
  off, submit independent MDT-delayed work in that tick.

## Metadata and extensions

Com copies CAN_ID_32 or the current [TP address](bsw-configuration.md#buffered-tp)
before returning. The last accepted trigger selects
whether to override the ID for this send and its retries. Freeze any
override before timeout notifications. Acceptance, final rejection,
cancellation or expiry ends the override. Plain triggers and ordinary
sends sample the [committed ID](com-metadata.md#transmission) with the
payload after timeout notifications on every attempt. Use the default until
the first commit.
A fixed route ignores non-null metadata.
[SWS_Com_00887][meta]

With a [Tx callout](com-callouts.md#transmission), either service
returns `E_NOT_OK` on an entry veto and preserves previous requests.
A dispatch veto skips routing and Retry. Existing monitoring can still
expire. [SWS_Com_00492][send]

A locked TP buffer defers the request with its metadata (00867, 00868).
Large Data Path uses `Com_Transmit` (00932). A 64-byte FD frame can still
be a normal I-PDU. [COM pp. 105–108][send]

## Acceptance contract

[Explicit sends](../tests/acceptance/test_com_trigger.c) exercise the real
route with cyclic MDT on or off. [Service checks](../tests/unit/Com/test_com.c)
cover TRG-01. [Shared owners](../tests/acceptance/test_com_retry.c) cover
TRG-11. [NONE-only and pull](../tests/unit/Com/test_com_layout.c) and
[confirmation](../tests/acceptance/test_com_groups.c) complete TRG-06 and TRG-14.

Derive test cases from [host-three](../config/host-three/src/Com_Cfg.c).
Record PduR attempts, payloads, results, confirmations and timeouts by tick.
Exercise both cyclic MDT settings. Check logical length at Com and padding
at the driver.
[SWS_Com_00832][meta] · [SWS_Can_00502][fd]

Use one `Com_MainFunctionTx_Host` call per tick. Unless stated otherwise,
confirm each accepted frame in the same tick and disable MDT and Retry.
Test N-Times without update bits. For TRG-09 set the repetition period to
5 ticks, MDT to zero and both deadlines beyond tick 10. Set a nonzero MDT
for TRG-08 and TRG-11. Enable Retry for TRG-12, TRG-13 and the retry paths
of TRG-15 and TRG-16. In TRG-16 reuse the caller buffer before dispatch.
Reject 64 bytes on FdStream, retry with 5 bytes and ID `0x4A5`, then verify
the default `0x423`. Check complete ID selection on Command, replacement
under MDT and isolation from triggers raised by a timeout callback.

For TRG-05 set the MIXED cycle to 8 ticks. Only repeats can send at ticks
2 and 4. Tick 6 must stay idle. For TRG-09 also reverse the order. Reject
an explicit request at tick 0, then start a DIRECT event just before tick
10. With all attempts rejected, the 17-tick deadline moves from 17 to 26.

For TRG-12 use DIRECT without repetitions. Trigger a send at tick 0 and
leave the hardware frame pending. At tick 1 switch to
`CANIF_TX_OFFLINE_ACTIVE` and trigger the same I-PDU for inline success.
Then inject bus-off. The older frame must receive exactly one failure
confirmation. Restore `CANIF_ONLINE` and expect no PduR call on the next tick.

For TRG-01 and the null input in TRG-16, check rejection and unchanged
state with detection off. With detection on, use an [isolated process][stop]
to verify the service ID, error code and exit status 70.

[stop]: ../tests/check_stop.cmake

| Case | Expected observation |
| --- | --- |
| TRG-01 | Reject uninitialized access and invalid Tx handles. |
| TRG-02 | Stopped returns E_NOT_OK. Restart never replays the trigger. |
| TRG-03 | With DIRECT and N=2, change only the excluded second member and read it back without sending. Changing the last member then sends both values. An explicit request alone sends the committed data once. |
| TRG-04 | Cycles at 0 and 10 stay in phase with an extra send at 4. |
| TRG-05 | MIXED event, cycle and trigger merge. One send, one credit. |
| TRG-06 | NONE sends once. Monitor only with no active alternative. |
| TRG-07 | MDT 3. Send at 0. Triggers at 1 and 2 send latest data at 3. |
| TRG-08 | Cyclic MDT off in PERIODIC. Only the explicit send starts MDT. |
| TRG-09 | DIRECT N=2. Extra success at 2 preserves sends at 0, 5, 10. |
| TRG-10 | Reject at 0 and 1. Retry on succeeds at 2, off stops at 0. |
| TRG-11 | MDT holds a trigger across mode changes until last group stop. |
| TRG-12 | After inline success, the older frame fails once. No retry. |
| TRG-13 | Retry expires on time. Timeout callback trigger sends next tick. |
| TRG-14 | No bit set by trigger or cleared by rejection. Check all policies. |
| TRG-15 | CAN, short FD, 9 padded to 12 bytes, 64 rejected, retry 5 bytes. |
| TRG-16 | Reject null. Reuse input. Retry keeps masked ID, then default. |

[timing]: com-tx-timing.md
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=104
[send]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[det]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[none]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=31
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=46
[sequence]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[direct]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53
[meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[fd]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=88
