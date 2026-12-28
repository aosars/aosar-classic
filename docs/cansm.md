# CanSM state machine and bus-off recovery

English | [简体中文](cansm.zh-CN.md) | [Architecture](architecture.md) |
[Configuration](bsw-configuration.md#cansm-networks) | [Roadmap](roadmap.md)

This design follows AUTOSAR CP R26-11 [CanSM Figures 7.1–7.10][bsm].
The host [state machine](../bsw/communication/CanSM/src/CanSM_State.c) handles
No, Silent, Full, wake validation, controller retries and automatic
bus-off recovery.
The tick that processes a fault is cycle zero. The current Full fault
counts toward the L2 threshold.

The [host application](../tests/consumer/receiver.c) schedules CanSM and
supplies `ComM_CanSM_ModeIndication` and `BswM_CanSM_CurrentState` by
default. With [native ComM](comm.md), keep only the BswM callback.
The [RX/TX fixture](../tests/support/host_comm.c)
controls CanIf directly and does not schedule CanSM.

## Execution and interfaces

Run one state machine per CAN network. Track the latest accepted request,
current communication mode, state and substate, actual controller modes and
fault time separately. Query CanIf for PDU modes.
No, Silent and Full denote ComM modes.
A controller stop alone establishes neither bus-off nor network mode.

- For [mode requests][api], `E_OK` from `CanSM_RequestComMode` means acceptance.
  Reject requests until initialization reaches `NOCOM` for the first time.
  `CanSM_GetCurrentComMode` returns `E_NOT_OK` before initialization and
  the current mode thereafter. Rejection preserves the last accepted request.
- [`CanSM_MainFunction`][main] executes state machine actions. Callbacks record
  events and actual modes. The host registers waits
  before calling out and holds no locks across calls. Accept synchronous
  and delayed indications. Request only controllers short of the target
  and advance when all have reached it.
- Retry rejected controller, transceiver and wake flag operations or missing
  indications as specified for each substate. Above the retry limit report
  [`CANSM_E_MODE_REQUEST_TIMEOUT`][error] via `Det_ReportRuntimeError`.
  A timeout cannot complete a transition. Report development errors for
  uninitialized calls, null pointers and invalid handles as each API requires.

## Network transitions

- Power up in `NOT_INITIALIZED`. `CanSM_Init` triggers `PRE_NOCOM` → `NOCOM`.
  `CanSM_DeInit` may return to the initial state only with all networks in `NOCOM`.
- A Full request in `NOCOM` enters [`PRE_FULLCOM`][start]. Set the transceiver
  to normal, stop and start the controllers, then enter `FULLCOM`. Skip
  transceiver operations if none is configured.
- Full and `SILENTCOM` switch on request. Both and `SILENTCOM_BOR` accept a
  No transition via `PRE_NOCOM` to `NOCOM`. Baud changes use `CHANGE_BAUDRATE`.
- For [wake validation][wake], EcuM calls `CanSM_StartWakeupSource` from
  `NOCOM` or `PRE_NOCOM` to enter `WUVALIDATION`.
  Set the transceiver to normal if configured.
  After all controllers stop and restart, `CANIF_TX_OFFLINE` permits reception.
  Bus-off or a late sleep indication restarts only the affected controller.
  Leave sleep via `STOPPED` and keep Tx blocked throughout validation.
  A Full request enters `PRE_FULLCOM` and repeats the stop/start sequence.
  `CanSM_StopWakeupSource` returns to `PRE_NOCOM` without a new BswM indication.
  Only an outstanding No request warrants a ComM No indication.
- [Normal shutdown][sleep] stops controllers, puts them to sleep, then sets
  the transceiver to normal and standby. With transceiver [partial networking
  (PN)][down], clear the wake flag, stop controllers, set normal then standby,
  and request controller sleep. Check the flag after sleep and exit. On sleep
  indication timeout check the flag and restart at the clear step.

For MISRA C:2025 R1.3 and D4.1, the network configuration stays fixed
from initialization through shutdown. Only networks with a transceiver
enter its normal or standby steps. Only PN networks enter the wake flag
steps, including the retry after a sleep timeout. The [two-network
test](../tests/unit/CanSM/test_wait.c) runs a controller-only network
alongside a PN network in the same build.

Apply [mode notifications][mode] left to right. `CanIf_SetPduMode` covers
all controllers. Sleep requests set `CANIF_OFFLINE`, stop requests set
`CANIF_TX_OFFLINE`.

| Transition | Ordered actions |
| --- | --- |
| Normal Full entry | PDU online → ComM Full → BswM Full |
| Full to Silent | BswM Silent → `CANIF_TX_OFFLINE` → ComM Silent |
| Begin shutdown | BswM No |
| Reach No | Store No, notify ComM only for an explicit No request |
| Resume transmission | PDU online → BswM Full → ComM Full |

On the host, a failed mode query requires a fresh stop indication. If a
Tx block fails during shutdown or rollback, retry it on the next tick
without delaying controller stops. Keep Full entry pending until all
affected controllers are blocked or stopped.

## Bus-off recovery

The [driver][driver] stops the affected controller, aborts pending frames and
disables autonomous recovery. After the stop, the driver calls
`CanIf_ControllerBusOff` for [transmit blocking][pdu] and [stop cleanup][stop].
CanIf sets `CANIF_TX_OFFLINE`, clears that controller's buffers and
confirmation polling history, and reports
`E_NOT_OK` once per outstanding request. Forward `CanSM_ControllerBusOff` even
with transmission disabled. CanSM records the stopped controller. An ordinary
mode indication cannot replace the fault event.

1. **Detect** — [`FULLCOM`][full] starts in `BUS_OFF_CHECK`. A [fault][event]
   here or in `NO_BUS_OFF` signals BswM Bus-off, ComM Silent and, if configured,
   Dem `PREFAILED` in order. Stop the other controllers on this network too.
2. **Restart** — `RESTART_CC` requests start. Wait in `RESTART_CC_WAIT` for
   outstanding indications after acceptance and retry on timeout. Once all
   starts are confirmed, enter `TX_OFF` with transmission still blocked.
3. **Wait** — Measure [delay][delay] from the latest bus-off. Use L1 while the
   consecutive recovery retry count since the last successful check is below
   the threshold and L2 at or above it (`SWS_CanSM_00514`, `SWS_CanSM_00515`).
   An enabled [delay callback][override] supplies main function cycles
   (`SWS_CanSM_00637`). `CANSM_BUSOFF_CONFIGURED` (255) selects L1/L2.
   The host keeps the remaining delay across Silent and No.
4. **Resume** — Only after all starts and expiry of the delay, execute `E_TX_ON`,
   notify in the order above and re-enter `BUS_OFF_CHECK`. Keep the retry count.
5. **Verify** — Only [`G_BUS_OFF_PASSIVE`][pass] admits `NO_BUS_OFF`, clears the
   retry count and reports `PASSED` to Dem if configured. Timed checks wait
   `CanSMBorTimeTxEnsured` from `E_TX_ON`. On first Full entry the host uses the
   first transmit enable as its time origin. [Polling][poll] requires
   `CANIF_TX_RX_NOTIFICATION` from `CanIf_GetTxConfirmationState` for every
   controller since start. With no traffic the check can remain pending.
   A fresh fault during the check restarts recovery.

[A fault in Silent][silent] enters `SILENTCOM_BOR` and reports `PREFAILED`
if configured. After restart confirmations return to Silent with transmission
blocked. Skip L1/L2 and stay out of Full until requested.

Before a voluntary switch to Silent the configured host hook blocks new
writes on every running member of the affected network, including empty
mailboxes. It still permits confirmations. Once all mailboxes are empty,
the task notifies BswM while holding writes. This prevents a synchronous
callback from inserting a frame whose confirmation would be suppressed.
It closes all Tx gates before releasing the hold and notifying ComM.
A return to Full cancels the hold. Other networks continue independently.
This keeps [NM](network-management.md) confirmations routable. A stop proceeds immediately.
If rejected, the host blocks new writes but can confirm the outstanding frame.
Recovery preserves [Com deadlines](tx-contract.md), discards
old frames and leaves [RX-07](rx-contract.md) ingress under explicit control.

## Optional paths

- **PN** — Report transceiver PN availability via `CanNm_ConfirmPnAvailability`.
  The controller notification remains draft. In `NO_BUS_OFF`,
  [`CanSM_TxTimeoutException`][timeout] stops and restarts controllers, restores
  `CANIF_ONLINE` and returns to the same substate. A pending Silent request
  then completes without waiting for the lost confirmation. Reapply passive mode
  before the next send.
  Handle `Nm_TxTimeoutException` and Com deadlines separately.
- **[ECU passive mode][passive]** — `CanSM_SetEcuPassive` switches only between
  `CANIF_ONLINE` and `CANIF_TX_OFFLINE_ACTIVE`. The host starts active.
  Switching uses the actual CanIf mode and preserves pending Tx block retries.
  While passive, Full entry and recovery restore simulated Tx with Rx enabled.
  With polling enabled, simulated confirmations cannot finish `BUS_OFF_CHECK`.
  A queued baud change can wait indefinitely for a real confirmation.
- **[Baud rate][baud]** — `CanSM_SetBaudrate` requires Full. Start the change
  from `NO_BUS_OFF`. Keep the latest pending profile separate from a change
  in progress. Notify BswM and try `CanIf_SetBaudrate` on each controller.
  If any fails, stop all, notify ComM No and retry the profile. The host retries
  at the mode request interval until all controllers accept the same profile.
  No can interrupt profile retries. Once restart begins, process No after the
  last start indication (Figure 7.10). A missing indication keeps Tx blocked
  while mode retries continue. An invalid profile requires shutdown and
  reinitialization of the stack.

## Acceptance contract

The [native network tests](../tests/integration/networks/test_networks.c)
use physical IDs 0 and 9. With handles 3 and 7, a bus-off on 9 leaves
controller 0 operational and restores the affected network after four
ticks. With both controllers on 7, the other member stops too. Both
resume after three ticks. Polling requires a hardware success on every
member before a queued baud rate change can proceed. Check staggered
confirmations and cancel a pending switch to Silent.

SM-01 through SM-18 pass on the host. The [driver tests](../tests/acceptance/test_cansm.c)
cover Classical CAN, CAN FD and both NM protocols. The [controlled tests](../tests/unit/CanSM/test_wait.c)
use two networks, three controllers and a Dem observer to check timing,
event order and isolation. SM-15 simulates the CanIf transceiver services,
observes the CanNm notification and injects the Tx timeout at the CanSM API.

| ID | Scenario and pass condition |
| --- | --- |
| SM-01 | Reject early requests, avoid unsolicited No, deinit only in No |
| SM-02 | No to Full enables Tx and notifies only after all starts |
| SM-03 | Full ↔ Silent preserves reception and blocks Tx in Silent |
| SM-04 | No from Full or Silent follows shutdown and notification order |
| SM-05 | Inline, late, duplicate or partial indications cannot skip steps |
| SM-06 | Retry rejection and loss, report excess, reject bad inputs safely |
| SM-07 | Full fault fails each write once, preserves order and skips replay |
| SM-08 | Check L1, L2 at saturation, L2 on refault, reset only on success |
| SM-09 | Swap delay and start order, require timer expiry or all polls |
| SM-10 | Silent stays Tx blocked, No can interrupt recovery |
| SM-11 | Callback values 0, positive and 255 select zero, cycles and fallback |
| SM-12 | Recover all local controllers, isolate other traffic, timers and Dem |
| SM-13 | Both NMs resume after mid-write switch or fault, ignore stale events |
| SM-14 | Test both wake entries with continuation and abort |
| SM-15 | Check flags on PN sleep and timeout, recover Tx exception separately |
| SM-16 | Passive preserves blocked channels and leaves mailboxes unused |
| SM-17 | Online change, stopped retry and no restart on partial failure |
| SM-18 | Rejection preserves requests, late events cannot revive a network |

[bsm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=19
[main]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=20
[mode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=23
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=63
[wake]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=26
[down]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=29
[sleep]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=36
[silent]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=41
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=43
[full]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=46
[event]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=48
[delay]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=49
[override]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=78
[pass]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=47
[timeout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=51
[baud]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=54
[error]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=58
[passive]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=59
[driver]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=35
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[pdu]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=57
[poll]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=100
