# Host CAN transmit contract

English | [简体中文](tx-contract.zh-CN.md) |
[Architecture](architecture.md) | [Roadmap](roadmap.md)

The serial host uses one mailbox per controller and static 1:1
[routes](../config/README.md). The reference profiles use one HTH.
With [multiple controllers](bsw-configuration.md#canif-controller-ownership)
the HTH selects the mailbox. The AUTOSAR CP R26-11 subset supports both
11-bit and 29-bit IDs for Classical CAN (1–8 bytes) and CAN FD
(1–64 bytes). The resolved CAN ID selects the format even for short
payloads. The driver [pads FD frames][fd] with zeros to the next legal
wire length when needed.

[Com](../bsw/communication/Com/src/Com_Tx.c) submits frames through PduR,
LSduR and CanIf to the host driver. The
[integration test](../tests/integration/test_com_can_tx.c) calls
`Aosar_HostCanComplete` to trigger asynchronous confirmation.
The [C99 caller](../tests/consumer/receiver.c) verifies a 64-byte CAN FD frame.

TX-01 through TX-10 cover the current host settings.
[MDT, N-Times and Retry](com-tx-timing.md) have a separate acceptance contract.

## From signal update to confirmation

At `Com_Init`, Com [fills each Tx I-PDU](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=29)
with its [configured byte](bsw-configuration.md#com-table-contract), writes
signal initial values and clears update bits. The pattern applies within
the I-PDU. It does not change the dynamic length, CAN FD padding or CanTp
frame padding.

[Grouped I-PDUs](com-groups.md#group-control) require an explicit start.
On reactivation, `Initialize = TRUE` repeats initialization. With `FALSE`,
Com retains the payload, including gaps written by a signal group array.
Both paths clear update bits.
While stopped, a valid write updates the buffer and returns
`COM_SERVICE_NOT_AVAILABLE` without queuing a request.

For a [shadow group][shadow], member writes and invalidation affect only
its shadow. `Com_SendSignalGroup` commits all members under `TxIPdu`,
sets the group update bit and applies the group trigger once.
`Com_InvalidateSignalGroup` first sets members with configured invalid
values, then commits the group. Other fields retain their latest values.
Writers must serialize the sequence of member writes and commit.

`Com_SendSignalGroupArray` copies the configured span in wire order,
including gaps, under `TxIPdu`. It applies the same update bit and trigger.
The caller may reuse the input immediately. Array groups reject individual
member access and shadow operations. Group invalidation preserves gaps.

[shadow]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=54

Pass the configured type. For `boolean`, Com writes `TRUE` as 1 and `FALSE`
as 0 in the selected bit. A signed 10-bit field accepts −512
through 511. Com packs the low 10 bits and rejects out-of-range values
before changing the I-PDU.

For `float32` and `float64`, [Com preserves the IEEE 754 encoding][float].
Little and big endian use the same bit mapping as equal-width integers.
`COM_OPAQUE` copies whole bytes in memory order.
For `UINT8_N`, `Com_SendSignal` copies exactly `ComSignalLength` bytes
before returning. The payload carries no length prefix.

`Com_SendDynSignal` accepts 0 to `ComSignalLength` bytes. A larger write
returns `E_NOT_OK` without changing the buffer or trigger. The scheduler
and `Com_TriggerTransmit` use the prefix size plus the last accepted
length, initially the configured initial length.

A 9-byte I-PDU occupies 12 bytes on CAN FD. Direct reception includes
all three padding bytes. For exact lengths, choose a representable total
or use [IpduM Multi-PDU Mapping][dynamic] outside this host profile.

[dynamic]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=66

[float]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=25

1. [`Com_SendSignal`][send] returns `E_OK` when Com accepts the update.
   Com packs the field into the I-PDU, preserving adjacent bits. In a stable
   [`DIRECT`][mode] or `MIXED` mode, `PENDING` only updates data. A
   `TRIGGERED` write requests transmission even for an unchanged value.
   [Change detection and single sends](com-tx-timing.md#transfer-properties)
   use the same path for signals and group commits.
2. The host advances [`Com_MainFunctionTx_Host`][schedule] explicitly. At the next
   tick, submit the latest image once per requested I-PDU. Use zero minimum
   delay, zero repetitions and [no automatic retry][retry]. Take a stable
   snapshot under SchM and leave the exclusive area before calling PduR.
3. [`PduR_ComTransmit`][pdur] → [`LSduR_PduRTransmit`][lsdur] →
   `CanIf_Transmit`. Both routers translate handles and preserve the result.
   [Pull routes](com-trigger-transmit.md) carry a null SDU until the free
   mailbox requests the bytes. The LSduR rules are draft.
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
6. Com delivers [success notifications](com-tx-timing.md#tx-success-notifications)
   to each bound signal or group using the application handle. A failed
   result never generates a success callback.

[`Com_InvalidateSignal`][invalidate] sends the configured invalid value
through `Com_SendSignal`. The same transfer property, update bit and group
state apply. Without an invalid value, the call returns
`COM_SERVICE_NOT_AVAILABLE` and leaves the I-PDU unchanged.

[invalidate]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=103

## Transmission mode selection

[Mode tests](../tests/acceptance/test_com_tx_modes.c) cover these rules.

- A write or group commit updates only the affected [conditions][tms].
  OR the configured conditions. With none, select true. Filters always
  preserve the write. Shadow staging leaves the selection unchanged.
- A data-driven switch to `DIRECT`, `MIXED` or `PERIODIC` schedules the
  next tick, even for `PENDING`. `NONE` cancels pending mode requests
  and permits both explicit services and `Com_TriggerTransmit`. Explicit requests,
  retries and driver-owned frames remain outstanding.
- `PERIODIC` ignores event triggers. In `MIXED` they leave the cyclic phase
  intact. Coincident requests share one submission.
- [`Com_SwitchIpduTxMode`][switch] applies the cyclic offset on a change.
  Switching a running I-PDU to `DIRECT` requests one send on the next tick.
  Repeating the selection has no effect. The next committed write evaluates
  the signal conditions again.

[tms]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=33
[switch]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=107

## Transmit update bits

Each valid `Com_SendSignal` sets the signal's configured update bit, even
for an unchanged value. Initialization and activation clear all bits. Starting
another group of an active I-PDU preserves them.

The I-PDU's [clearing policy][clear] applies to all its update bits.

| Policy | Clear after |
| --- | --- |
| `Transmit` | `PduR_ComTransmit` returns `E_OK` |
| `Confirmation` | `Com_TxConfirmation` reports `E_OK` |
| `TriggerTransmit` | `Com_TriggerTransmit` copies the marked image |

A failed operation leaves bits set. A success clears the live bits even if
a newer write followed the snapshot. Its data and queued trigger survive.
For a [retained IF route](bsw-configuration.md#retained-if-buffers), a
final stop revokes the old submission's remaining writes. Even after an
inline confirmation its return cannot clear updates made after restart.
[Pulling an I-PDU][pull] neither queues nor consumes a request. A stopped
I-PDU or short buffer returns `E_NOT_OK` without changing the descriptor or
payload. The host tests this callback directly at the Com boundary.

[clear]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=70
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=108

## Rejection and recovery

- With `CAN_CS_STARTED`, [`CANIF_TX_OFFLINE_ACTIVE`][simulate] confirms valid
  requests through LSduR before `CanIf_Transmit` returns. It leaves the
  mailbox, earlier hardware writes and confirmation polling history untouched.
- Only `CAN_CS_STARTED` with `CANIF_ONLINE` permits hardware writes. With
  [software buffering disabled][busy], `CAN_BUSY` and `E_NOT_OK` from the
  driver both yield `E_NOT_OK` from CanIf. Rejection creates no confirmation
  and leaves any earlier request intact. Each handle permits one outstanding
  write. Only `CANIF_OFFLINE` raises `CANIF_E_STOPPED` on a send attempt.
- Reject [excess length][len] before narrowing the byte count. Report
  `CANIF_E_DATA_LENGTH_MISMATCH` for empty or oversized frames and
  `CANIF_E_TXPDU_LENGTH_EXCEEDED` above the configured PDU length with
  truncation disabled. On a transmit-enabled channel, check length before
  rejecting unsupported IDs. Runtime reports remain enabled with DET checks off.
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

## Transmit deadline monitoring

Com tracks one deadline per monitored I-PDU.
Classical CAN and CAN FD use the same [configuration rules][cfg].
The timer is independent of the request flag and the CanIf pending record.
At initialization, Com caches one `uint32` per Tx I-PDU for the shortest
positive period among its signals and groups (`SWS_Com_00445`).
All transfer properties count, even without a callback (`SWS_Com_00481`).
No signal scan is needed to start or reload the timer.

For `NONE` alone, activation starts the first interval and success restarts
the regular interval. With a second, active mode, `NONE` disables monitoring.
The following rules cover transmissions without repetitions. In DIRECT with
N greater than zero, a new event resets an active timer as described in
[deadlines and transitions](com-tx-timing.md#deadlines-and-transitions).

- [Start][dm] just before `PduR_ComTransmit`, even on immediate rejection.
  Signal writes alone never start the timer. Use `ComFirstTimeout` on the
  first start after activation. After either success or expiry, the next
  start uses `ComTimeout`. Further requests leave a running timer unchanged
  (`SWS_Com_00878`, `SWS_Com_00879`).
- Only `Com_TxConfirmation` with `E_OK` ends a running timer early during
  operation (`SWS_Com_00880`). `E_NOT_OK`, bus-off and controller recovery
  leave the deadline intact. [Stopping the Com I-PDU][group] cancels
  monitoring. `Com_DeInit` discards it. Ungrouped I-PDUs start at
  [`Com_Init`][activation] and wait for the first submission.
- On [expiry][expiry] (`SWS_Com_00304`), stop the timer and invoke each
  configured `COM_TX_TOUT` callback once. Preserve any pending frame and new
  trigger. NORMAL routes keep [cancellation][cancel] disabled. For buffered
  TP, see [timeout cancellation](com-tp.md#deadlines-and-shutdown).
  Expiry schedules neither a retry nor another timer.

With `COM_TX_TIMEOUT_DEM` enabled, finish **all** timeout callbacks for
the I-PDU before reporting `DEM_EVENT_STATUS_PREFAILED` for each bound
`COM_E_TIMEOUT` in reference order. Report
[`DEM_EVENT_STATUS_PREPASSED`][dem] on each successful confirmation
received while monitoring is running (`SWS_Com_00909`). Sample the timer
before stopping or reloading it. For inline confirmation, keep that
decision until PduR returns `E_OK` and Com finishes MDT and update-bit
handling. A synchronous Dem monitor callback can then rewrite a signal
or restart its group without an old write overwriting the new state.
Asynchronous confirmations report immediately. Both paths call Dem
outside the Tx exclusive area. A rejected report leaves the remaining
bindings eligible.

A confirmation identifies the I-PDU only. Suppose A times out in the mailbox.
A new submission B for the same I-PDU starts a timer even if the busy mailbox
rejects B. A late success for A then stops that timer. It does not prove that
B was sent.

## Acceptance criteria

- **[TX-01](../tests/unit/Com/test_com.c)** —
  Before initialization, a scheduler tick has no effect and
  sending cannot reach the driver. After initialization, the first trigger
  preserves configured initial values in untouched fields.
- **[TX-02](../tests/integration/test_com_can_tx.c)** —
  Pack little-endian fields of 4, 12 and 8 bits at positions
  0, 4 and 16. Values `0x5`, `0x3CA`, `0x7E` yield `A5 3C 7E`.
  A 16-bit big-endian field starting at bit 7 packs `0x1234` as `12 34`.
- **[TX-03](../tests/integration/test_com_can_tx.c)** —
  In stable `DIRECT`, a `PENDING` write alone sends nothing. Multiple
  triggers before one tick submit one frame with the latest values.
- **[TX-04](../tests/integration/test_host_can_tx.c)** —
  Use [different handles](../tests/integration/test_pdur_can_tx.c) across
  layers. Check HTH, CAN ID, length and bytes at the driver.
  Preserve IDE even for small IDs and check the largest 29-bit ID in
  both formats. Reject reserved bit 29, oversized standard IDs and
  excessive lengths before loading the mailbox.
- **[TX-05](../tests/integration/test_pdur_can_tx.c)** —
  Change a signal after acceptance. The mailbox retains the
  original bytes. Completing the frame confirms the correct Com I-PDU once.
- **[TX-06](../tests/integration/test_pdur_can_tx.c)** —
  Exercise a busy mailbox and a rejected write separately.
  Neither queues a retry nor produces a confirmation for the rejected call.
- **[TX-07](../tests/integration/test_com_can_tx.c)** —
  [Reject writes](../tests/unit/CanIf/test_canif.c) while stopped, asleep or
  offline. In transmit offline mode, reception still works.
- **[TX-08](../tests/acceptance/test_com_timeout.c)** —
  Verify [tick ordering][ticks] with monitoring enabled.
  - Expire after 5 ticks on first submission and 3 thereafter. A pending
    signal sets the Command minimum. A group without a callback sets the
    FdData minimum. Restarting the stopped group with `FALSE` restores 5
    for the next submission, then 3. Before submission, idle ticks
    and `PENDING` writes alone start no timer. With
    [monitoring disabled](../tests/unit/Com/test_com_layout.c), a rejected
    submission produces no timeout.
  - Test immediate rejection, failed confirmation and missing confirmation
    separately. Without success each callback receives its configured handle
    once. Repeated requests and bus-off recovery cannot extend the deadline.
  - Success before expiry prevents notification. Late completion frees the
    mailbox without a second timeout and stops any new timer for that I-PDU.
    Verify independent timers for two I-PDUs sharing the mailbox, including
    the 64-byte FD route.
  - At expiry, send a queued request in the same tick. A trigger from the
    timeout callback waits until the next tick.
- **[TX-09](../tests/integration/test_pdur_can_tx.c)** —
  Stop the controller or inject bus-off during a send. Verify
  one failure and a free mailbox. Inject a duplicate before reuse and drain
  old events. After recovery, only the new completion may confirm the next
  frame on that handle.
- **[TX-10](../tests/consumer/receiver.c)** —
  Switch ECU tables without editing BSW or CMake. Pass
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
[simulate]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[offline]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=57
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[busoff]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=35
[activation]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41
[group]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=43
[expiry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[dem]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=76
[cfg]: bsw-configuration.md#transmit-deadline-configuration
[ticks]: host-runtime.md#transmit-deadline-scheduling
