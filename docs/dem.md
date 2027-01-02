# Dem and NvM on the host

English | [简体中文](dem.zh-CN.md) | [ECU tables](bsw-configuration.md#generated-dem-event-tables) |
[Evidence](bsw-requirements.md#dem-nvm)

The optional [Dem implementation](../bsw/system/Dem/src/Dem.c) accepts
standard monitor reports from Com, CanSM and applications. Events sharing
a debounce class keep independent state. Reports with the same event ID
from different callers deliberately update one counter or timer.

## Select the binding

The default build keeps the application in charge of Dem. To use Classic,
select an explicitly trusted, complete ECU with the generated files below.
Replace the example path with the absolute path of that ECU.

```sh
ecu=/path/to/trusted/ecu
cmake -G Ninja -S . -B .build/dem -DBUILD_TESTING=OFF \
    -DAOSAR_CONFIG_DIR="$ecu" -DAOSAR_TRUSTED_CONFIG_DIR="$ecu" \
    -DAOSAR_ENABLE_DEM=ON
cmake --build .build/dem --target aosar_check_config aosar_dem
```

| ECU inputs | Meaning |
| --- | --- |
| `include/Dem_Cfg.h`, `src/Aosar_Dem_Cfg.c` | Event keys, reporting types and parameter classes |
| `include/Aosar_DemNvM_Cfg.h`, `src/Aosar_DemNvM_Cfg.c` | Optional pair describing one permanent RAM block and its counter slots |
| `include/Aosar_DemCycle_Cfg.h`, `src/Aosar_DemCycle_Cfg.c` | Required for native operation cycles, event rules and UDS status |
| `include/Aosar_DemDtc_Cfg.h`, `src/Aosar_DemDtc_Cfg.c` | Add both when the cycle configuration declares DTCs |

Add `-DAOSAR_ENABLE_DEM_STATUS=ON` to the command to let Classic own
diagnostic state. The switch requires native Dem. Leave it off when an
application already owns this state. Only one owner may update a block.

Link the application with `AOSAR::Host`. It brings in `AOSAR::Dem` and,
when both storage files exist, `AOSAR::NvM`. Remove competing Dem and NvM
headers and service definitions. An application already linking its own
generated table objects may keep them. The fallback archive resolves only
missing definitions. Plain Dem examples need a communication ECU around
them. The [regression](../tests/integration/dem.cmake) uses the host ECU.

- Use nonzero, ascending `uint16` event IDs. Lookup accepts gaps. Class
  indices are zero-based within the algorithm. Monitor-internal events
  take final results and use 65535 unless bound to an FDC reader. With a DTC table they also
  accept a monitor's FDC threshold notification. Events requiring monitor data
  may coexist in the table but cannot use `Dem_SetEventStatus`.
- Com deadline and CanSM bus-off references select standard BSW events
  with counter or time debouncing. Zero means unbound. A shared event
  accumulates reports from both paths. Never use an event ID as a row.
- Each stored event needs one slot in increasing ID order with the
  matching event index. Without either storage file the host profile is
  volatile, even when a class requests storage. Supply the pair for any
  persistence claim. The checker rejects a lone file or mismatched slots.
- A shared state block may have zero counter slots. Omit the slots array.
  In counter-only mode Dem skips I/O. With native status enabled, supply
  the backend even for zero slots. The checker rejects any event that still requests
  counter storage. A counter-only block must have at least one slot.
- The native checker validates compiled tables. Generic also checks types,
  sizes, task period, layout ID, block dimensions and `CANSM_DEM_SUPPORT`
  against the native build. Target-only changes inside C initializers
  still require target validation.
  Enable development reports with `AOSAR_DEM_DEV_ERROR_DETECT` and
  `AOSAR_NVM_DEV_ERROR_DETECT`. Both default to off. ECU headers must
  preserve these settings.

## Run the services

Serialize API calls, scheduling and I/O. For persistent state or counters, supply both
[backend functions](../bsw/memory/NvM/include/Aosar_DemNvM.h) and call
`NvM_Init(NULL_PTR)` before startup. An exact-length read returns `E_OK`.
A failed write must leave the previous block intact. Do not reenter these
modules from a backend or issue other jobs on this block.

1. Call `Dem_PreInit()` to clear progress. Volatile events may report
   before `Dem_Init(NULL_PTR)`. A storage request bars early updates.
   Init keeps early results and restores stored counters before opening
   them for reports. Query a known event with `Dem_GetMonitorStatus` to
   check readiness. A restored counter alone does not qualify a monitor.
   Early debouncing can qualify a failure or a pass. An FDC threshold
   crossing by itself is never queued before Init (SWS_Dem_00167).
2. Call `Dem_SetEventStatus` with PASSED, FAILED, PREPASSED or PREFAILED.
   For [reports with monitor data](#reports-with-monitor-data), use
   `Dem_SetEventStatusWithMonitorData` instead.
   Final reports immediately select their threshold. Preliminary counter
   reports jump when configured, then step with saturation. Disabled jumps
   have zero targets in the C table. The public FDC scales the two sides
   separately to −128 and +127, truncating toward zero.
3. Call `Dem_MainFunction()` once per `AOSAR_DEM_MAIN_PERIOD_US`
   (default 1000 µs, host range 1–100000 µs). Time classes use integer
   microseconds. Qualification occurs on the first tick reaching the
   limit. Repeating the direction keeps elapsed time. Reversing starts
   from zero. `Dem_ResetEventDebounceStatus` can freeze a timer or reset
   progress while keeping the last qualification.
4. Stop producers and call `Dem_Shutdown()`. For persistent blocks, check
   `NvM_GetErrorStatus` for the block. Retry shutdown on write failure
   before a new startup. The entire image stays frozen. Unchanged valid
   images skip the write. Use PreInit and Init again for a simulated restart.

## Event availability

After `Dem_Init`, call `Dem_GetEventAvailable(id, &available)` (0xBE).
With the native binding this reads the [selected variant](bsw-configuration.md#generated-dem-event-tables).
It needs neither a DTC nor a stored entry.

| Event ID | Result | Output |
| --- | --- | --- |
| Active event, including one without a DTC | `E_OK` | `TRUE` |
| Known but currently unavailable | `E_OK` | `FALSE` |
| Unknown or zero | `E_NOT_OK` | Unchanged |

A null destination or a call outside the active phase also fails.
Enable conditions, DTC setting, record locks and explicit DTC suppression
do not change availability. A permanent exclusion has no monitor, history,
callbacks or storage. While an event is unavailable its reports and ordinary
event services return
`E_NOT_OK` without reporting an invalid event ID to DET. A group clear
acts on the active members only. See [DTC suppression](#dtc-suppression)
for a code with no remaining members.

### Changing availability in RAM

With runtime availability enabled, call `Dem_SetEventAvailable(id, enabled)`
(0x37) after PreInit or during operation. A permanent variant exclusion
cannot be enabled. `E_OK` accepts the request. The last accepted request
for the event wins. Requesting its current state cancels a pending change
without resetting history. A query still returns the committed value.

The active main function or shutdown drains reports and admissions before
applying changes in event order, then handles cycle restarts and clears.
A request made before Init waits for active processing. For example,
after disabling one member of a pair, read availability after the next
main call. The DTC remains visible if the other member is available.

- Deactivation fails for a resident entry, including a shared entry,
  or an event with TF, pending, confirmed or WIR set. A queued failure
  or WIR request also blocks it. Dem checks again at commit. A fault
  or admission that arrived in the meantime keeps the event available.
- A committed deactivation changes UDS to 0x00 and releases debounce
  progress, lamp counts, peaks and the event's own prestored sample.
  The last unavailable member hides the DTC. Explicit suppression
  remains independent. An unavailable member does not receive record
  callbacks or vote on clears.
- Reactivation starts at 0x50 with reset debounce progress and requests
  `DEM_INIT_MONITOR_REENABLED`. Adapted confirmation thresholds survive
  a toggle. UDS and primary DTC callbacks see committed transitions.
  On deactivation use the callback's new byte, since the event getter
  already rejects the unavailable ID.

Availability returns to its configured value at startup. The switch
itself stays in RAM, even with ordered storage (DMC v9 through v26).
These blocks require all switchable events to start available. Dem
rechecks early requests after restoring the block. An event that has
regained a shared entry stays available.

When a write includes a disabled member, Dem stores 0x50 for restart.
Storing its live 0x00 would incorrectly mark a test as completed.
First storage of another DTC leaves that member's saved history and
prestored sample alone until shutdown. After aging removes an entry,
Dem keeps the final age while another member's history still justifies
it. Otherwise deactivation resets the age so the next startup can accept
the block. If a later unconfirmed failure reset the count without
taking a slot, disabling that member can leave only an aged pending
occurrence. Dem then restores the final count and keeps the pending
bit out of confirmation. This adds no field or layout version.
Component state and post-build switching remain outside this profile.

## Resetting an untested monitor

After Init, call `Dem_ResetMonitorStatus(id)` to clear the monitor's
test-failed bit and reset its counter or timer. The monitor stays untested
(`0x02`). A second reset before the first completed test is allowed.
The API is [draft in R26-11](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=266).

A completed pass or failure blocks the reset immediately, even before the
main function updates UDS status. The call returns `E_NOT_OK` and keeps
debounce progress. A queued cycle restart takes effect only when processed.
Use `Dem_ResetEventDebounceStatus` to reset progress alone.

With native status enabled, a reset leaves UDS history, combined DTC state
and prestored snapshots intact. Starting an operation cycle preserves the
monitor's own failure bit. A subsequent Init can recover a failure from the
stored UDS history. The reset adds no persistent flag or write request.
If a stored counter changed, ordinary shutdown can save its new value.

## Reports with monitor data

For `STANDARD_REPORTING_WITH_MONITOR_DATA` events in the
[generated Dem event tables](bsw-configuration.md#generated-dem-event-tables),
call `Dem_SetEventStatusWithMonitorData(id, result, word0, word1)`.
Both `Dem_MonitorDataType` values are unsigned 32-bit integers.
For example, report a failed test with a sample number and measured value.

```c
Std_ReturnType result = Dem_SetEventStatusWithMonitorData(
    event, DEM_EVENT_STATUS_FAILED, 42u, 0x12345678u);
```

The two report APIs use the same qualification, blocking and scheduling
rules. Use the API matching the event's reporting type. Rejections leave
both words unchanged. Early volatile results survive Init. An early
threshold notification alone still has no effect.

The serial host keeps the latest accepted pair per subscribing DTC.
A preliminary or repeated report can change the pair before the next
main call. A standard report from another member supplies two zeros.
Equal codes in different memories are independent. A successful clear
resets the affected pair. Record locking preserves sampled bytes while
the monitor words stay live. They start at zero after restart, including
when the rest of a mixed record is restored from NvM.

For extended records and configured freeze frames, a C reader can take word 0 of
the report that caused acquisition (SWS_Dem_01330, 01331). Within one
main period Dem keeps separate words for the first eligible FDC
crossing and the first failure eligible for storage. The latter supplies
a rising pending bit and, for freeze frames, a rising test-failed-this-cycle
bit (TFTOC) if that failure caused the edge.
A standard report supplies zero. A running timer uses its own event's
last accepted report even if another member reported more recently.
Later reports can change live elements 244 and 245 before the reader runs.

The usual admission, lock and update rules apply. Only the reader's
output can enter NvM. Restart and write retry do not call the reader.
Explicit prestorage calls the reader with zero. When a record consumes
that candidate it uses the stored bytes without calling the reader again.
For example, a threshold crossing with word 12 followed by a failure with
word 34 supplies 12 to an FDC frame and 34 to a pending frame. A prestored
sample for both replaces both reads.

The optional argument excludes calculated frames, TF, confirmed, passed
and every-test-failed triggers. All records sharing a frame layout must
use supported triggers.
Com and CanSM continue to use standard reports.

## Event data change notifications

[Bind a direct C callback](bsw-configuration.md) for a mapped event.
When main processing or shutdown actually writes a freeze frame or
external extended record, Dem notifies listeners synchronously after
sampling that entry and before processing the next DTC. Writing identical
bytes still counts as an update. Multiple records or repeated edges in one
entry update produce one call per binding with the final samples available.

- Combined members share records. Each bound member of the updated DTC
  receives its own `EventId` in mapping order. A matching numeric DTC in
  user memory is independent.
- With the optional general C adapter, the host calls the general listener
  immediately before the event listener for each bound member. Both receive
  the same ID. For example, if only event 2 has a binding and event 1 updates
  their shared record, both listeners receive 2. An entry without a bound
  member triggers neither listener.
- Inside the callback, read captured data with
  `Dem_GetEventFreezeFrameDataEx` and `Dem_GetEventExtendedDataRecordEx`.
  These calls leave the DTC selection cursors alone. Failed external
  elements still contain `0xFF`. Internal values are evaluated at read
  time. For example, a mixed record needing a current FDC can still return
  `E_NOT_OK` if no valid source is available.
- Prestorage alone, live status changes alone, rejected admission, locked
  records and updates skipped by all matching records are silent. Deletion,
  aging, displacement of a victim, startup restoration and retries of a
  shutdown write generate no notifications. A notification reports a RAM
  update and gives no guarantee of a successful NvM commit.

Keep callbacks short and reentrant and return `E_OK`. The host dispatches
serially and ignores the result. Avoid changing Dem state or scheduling
recursively in a callback. General and event-specific RTE ports remain open.

## Primary DTC status change notifications

Client 0 can [bind C callbacks](bsw-configuration.md). When a primary
member commits a new event UDS byte, Dem notifies the event listeners
first. It then combines the old and new bytes separately with the
current states of the other members. If the results differ, Dem calls
the DTC listeners synchronously in configuration order with the UDS
code, old byte and new byte. Unmapped events and user memories do not
trigger this notification, even for a matching numeric code.

For example, two members of one DTC fail in a batch. The first stays
below its confirmation threshold and the second confirms immediately.
Without a lamp request the listeners see `0x50 → 0x27` followed by
`0x27 → 0x2F`. If the first member then passes without changing the
combined status, only its event listeners run. The calculation includes
automatic and external WIR and applies the readiness rules in Table 7.3.

These direct C callbacks give the application the full status. The Dcm
availability mask, explicit suppression, selection and record locks do
not alter notifications. Changing suppression alone produces none.
External diagnostic output still requires masking and visibility checks.
The host omits Dcm ResponseOnEvent, OBD, J1939 and RTE ports.

With combination enabled, each primary event byte change costs one
scan of the mapping table and needs no cached copy of DTC history.
Disabling combination skips the scan. Keep callbacks short and reentrant
and return `E_OK`. The host ignores the result. Avoid recursive scheduling,
changes to Dem state and assumptions about other events finishing first.

## Event UDS status change notifications

Native status supports [general and event-specific C callbacks](bsw-configuration.md).
Monitor changes are synchronous with reporting or timer expiry. Event UDS
changes commit later, during main processing or shutdown. At each change
the general callback receives the event ID and the old and new bytes.
Event-specific callbacks then receive both bytes in binding order.
`Dem_GetEventUdsStatus` already returns the new byte for that event.

- Compare the full event byte, including WIR from both external requests
  and automatic indicators. Members of a combined DTC notify independently.
  The DTC memory's availability mask does not apply.
- Multiple reports for one event in a batch share one status commit.
  Displacement, aging, cycle restart or clear can produce further changes.
  For example, a failure changing `0x50` to `0x27` followed by a queued
  restart generates a second notification from `0x27` to `0x65`.
  Unchanged bytes are silent.
- Restoring history never notifies. Early reports can notify when first
  committed after Init. A failed shutdown write retries without repeating
  notifications.

Keep callbacks short and reentrant and return `E_OK`. The serial host
ignores the result. Avoid changing Dem state or recursively scheduling
from callbacks. Other events and storage entries may still be in progress.
RTE ports remain open. See also [primary DTC notifications](#primary-dtc-status-change-notifications).

## Monitor status change notifications

Native status supports [synchronous C callbacks](bsw-configuration.md).
While active, a change to an event's monitor byte (TF and TNCTOC)
calls the general callback with the event ID, then all no-argument
callbacks for that event in table order. Either binding can be used
alone. Members of a combined DTC notify independently.

- Final reports and counter qualification notify before
  `Dem_SetEventStatus` returns. Timer expiry notifies in the main
  function. Callbacks can read the new byte with `Dem_GetMonitorStatus`.
  The internal FDC is current. UDS processing may still be pending.
- Cycle restart, monitor reset and clear can also change the byte.
  Identical results, rejected reports, FDC threshold notifications alone
  and clears leaving the byte unchanged do not notify. Each transition
  in a batch is observable. [Monitor reinitialization](#monitor-reinitialization)
  has separate triggers.
- Reports accepted before Init or after shutdown do not notify. Init
  never replays them. A timer started then remains silent even if it
  expires after Init, unless another report for that event is accepted
  while active.

Use short, reentrant callbacks returning `E_OK`. The host calls them
serially and ignores the result. Avoid changing Dem state or recursively
scheduling from a callback. RTE ports and FiM integration remain open.

## Monitor reinitialization

With native status, [bind a C callback](bsw-configuration.md) per event
as needed. Main processing or shutdown first applies reports, cycle
restarts and clears, then calls the monitors synchronously in event
table order. Each bound event receives at most one notification per
batch. The first applicable reason in the table wins.

| Reason | Value | Trigger |
| --- | --- | --- |
| `DEM_INIT_MONITOR_CLEAR` | 1 | A full clear includes this event |
| `DEM_INIT_MONITOR_RESTART` | 2 | Its cycle restarts, including a qualified dependent cycle |
| `DEM_INIT_MONITOR_REENABLED` | 3 | The last enable condition becomes true or DTC setting resumes for the memory |
| `DEM_INIT_MONITOR_STORAGE_REENABLED` | 4 | Storage resumes after a qualified result while blocked |

These re-enable triggers are independent. Repeating an unchanged
setting creates no notification. Combined members have separate bindings.
Unbound events are skipped. Polling the same clear still returns
`DEM_PENDING` until the clear callbacks return. Callback results cannot
veto the operation or request retries. Retrying a failed shutdown write
does not repeat notifications.

Use short, reentrant callbacks. The host serializes dispatch. Avoid
recursive scheduling or changes to Dem state from callbacks. RTE ports
and partial clear remain unsupported.

## Event enable conditions

With native status and [enable conditions](bsw-configuration.md)
configured, `Dem_PreInit()` loads the initial values before early reports.
After Init, call `Dem_SetEnableCondition(id, fulfilled)`. The serial host
applies the change in the call. Repeating a setting returns `E_OK`.
An invalid phase or out-of-range ID returns `E_NOT_OK` without a change.

Each event requires every assigned condition and permission from DTC
setting. Members of a combined DTC are checked separately. Accepted
requests still run in order. Rejected final or preliminary results and
monitor FDC threshold reports return `E_NOT_OK` and are never replayed.
Explicit resets and clear retain their own rules.

When a condition becomes false, affected events reset or freeze debounce
progress according to their class. Restoring the condition alone never
restarts a timer. When a stored counter is restored with an unmet
condition, RESET starts at zero and FREEZE retains its value. Direct
`Dem_Init` after shutdown keeps the current conditions. A new
`Dem_PreInit` restores the configured defaults. Conditions have no DMC
storage. The host omits asynchronous dispatch and reentrancy guarantees.

## Event storage conditions

With [RAM storage conditions](bsw-configuration.md#generated-dem-event-tables)
configured, call `Dem_SetStorageCondition(id, fulfilled)` after Init.
The call is synchronous. PreInit and shutdown restore the initial mask.
An invalid phase or ID returns `E_NOT_OK`. Each event needs every condition
in its own group, including when several events share a DTC.

- Dem checks the group when a test qualifies or crosses an FDC threshold.
  Changing the mask after a result does not change that decision. For a
  timer the relevant instant is expiry. Enable conditions and DTC setting
  still control whether Dem accepts a report.
- A blocked failure still updates the monitor and test bits. From 0x50
  it produces 0x23. It cannot set pending or confirmed, increment the
  confirmation count, allocate a slot or trigger a snapshot.
  Existing pending and confirmed bits retain their normal clearing rules.
  A threshold adjustment while blocked changes the limit without
  confirming a fault.
- When the last missing condition becomes true, a bound monitor that
  qualified while blocked receives reason 4 at the next dispatch unless
  a higher priority reason wins. Dem does not replay results. A new
  eligible failure can set pending while TF is already high. A calculated
  snapshot still requires a new combined TF edge.

For configured snapshots, each edge belongs to the event that caused it.
For example, if member A fails while blocked and member B then fails
with storage enabled in the same batch, A raises TF and TFTOC without
capturing either record. B can capture pending, confirmed, FDC and
EVERY_TEST_FAILED records. It cannot capture A's earlier TFTOC edge.
A blocked crossing leaves the FDC record eligible for the next crossing
in the same cycle. Only eligible failures count toward EVERY_TEST_FAILED.

This serial profile covers RAM entries, internal records and both
snapshot numbering modes. It omits replacement events and RTE ports. See
[R26-11 Dem, pp. 128–130](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=128).

## Controlling DTC setting

With DTC mapping configured, call `Dem_DisableDTCSetting(0u)` after Init
to stop new reports for primary and affected user memories. No DTC
selection is needed. Call `Dem_EnableDTCSetting(0u)` to resume. The
serial host supports client 0. Both calls complete immediately and
return `E_OK` on repetition. A successful shutdown clears the switch.

- While disabled, affected event reports (including monitor FDC
  thresholds), WIR requests and confirmation threshold changes return
  `E_NOT_OK`. They cause no admission, capture or write and are never
  replayed. All members of a combined code follow its memory. Unmapped
  events and [exempt user memories](bsw-configuration.md) continue.
- On disabling, RESET clears counter or timer progress. FREEZE keeps the
  count or elapsed time. A frozen timer waits for a new report after
  enabling. Both policies retain the qualified monitor result.
- Already accepted requests still run in order. Reads, filters, record
  locks, suppression, explicit resets and clear retain their own rules.
  Cycle processing, aging and prestorage can continue, so the switch
  cannot guarantee an unchanged memory image.

The host omits Dcm service 0x85 request handling and asynchronous
polling. The switch adds
no DMC fields and changes neither Classical CAN nor CAN FD handling.

## Resetting event status

With native status enabled, include [Aosar_Dem.h](../bsw/system/Dem/include/Aosar_Dem.h)
for the host substitute for the RTE operation `Dem_ResetEventStatus(id)`.
After Init it queues a reset of the event's UDS test-failed bit. An
unknown event, invalid phase or completed test in this cycle returns
`E_NOT_OK`. A qualified report waiting for processing already counts
as a completed test. Repeated requests before testing are allowed.

| Operation | Change | When |
| --- | --- | --- |
| `Dem_ResetEventStatus` | Clear UDS TF and reset debounce progress | Deferred |
| `Dem_ResetMonitorStatus` | Clear monitor TF and reset debounce progress | Synchronous |
| `Dem_ResetEventDebounceStatus` with RESET | Reset debounce progress only | Synchronous |

The next main function or shutdown processes the UDS reset before
applying newer reports. A later report starts from zero debounce
progress. A queued reset cancels an old timer before its next tick.
The reset preserves monitor status, UDS test completion, prestored
samples and confirmation history. It cannot qualify a pass for aging
or lamp healing. Changing a confirmation threshold after a reset cannot
substitute for a pass. In a combined DTC only the last failed member's reset
can lower TF and trigger a resident extended record.

The DMC layout is unchanged. A stored event can now retain a pending
failure with TF clear and TNCTOC set. This can leave an aging entry
waiting for a pass or a lamp still on. Earlier readers that assumed
a cleared TF always meant a pass may reject these images. Check
downgrade compatibility before using the operation.

## Reading debounce state

After initialization, call `Dem_GetDebouncingOfEvent(id, &state)` for a
counter or timer managed by Dem. The result follows the scaled, signed
FDC. For example, resetting progress clears these bits even when
`Dem_GetMonitorStatus` still reports a qualified failure.

| FDC | State | Bits set |
| --- | --- | --- |
| −128 | `0x18` | `DEM_TEST_COMPLETE`, `DEM_DTR_UPDATE` |
| −127 to −1 | `0x04` | `DEM_TEMPORARILY_HEALED` |
| 0 | `0x00` | None |
| 1 to 126 | `0x01` | `DEM_TEMPORARILY_DEFECTIVE` |
| 127 | `0x1A` | `DEM_FINALLY_DEFECTIVE`, `DEM_TEST_COMPLETE`, `DEM_DTR_UPDATE` |

The table assumes all enable and storage conditions are met. Otherwise
an endpoint retains test completion but loses diagnostic test result (DTR)
update eligibility (`0x08` and `0x0A`, respectively). Reading this bit
does not submit a DTR. The query does not advance debounce progress,
call a monitor reader or write an NvM block. Monitor-internal events,
an unknown ID, an invalid phase or a null pointer return `E_NOT_OK`
with DET off. Errors preserve the destination. Use
`Dem_GetFaultDetectionCounter` for a monitor-supplied FDC.

## Explicit block initialization

When a configuration change invalidates the old data and discarding that
history is intentional, call `Dem_InitAllNvmBlocks()` after `Dem_PreInit()`
and before `Dem_Init(NULL_PTR)`. Check for `E_OK`. The request applies to
one DMC v1 counter block or a v2–v5 or v9–v26 block with native status.
A volatile ECU or a counter client of an application-owned state block
returns `E_NOT_OK`. No new ECU setting is needed. Back up data that must
survive the change and migrate it separately.

1. Repeated requests in the same window share one write. Init skips the
   old read and queues defaults with the current layout ID and CRC.
   A busy buffer keeps its old bytes. With DET off, finish that job and
   call Init again. Do not start competing jobs.
2. While active, query `Dem_InitAllNvmBlocksGetResult()`. `DEM_PENDING`
   means the job is queued. Polling never runs the backend. Run
   `NvM_MainFunction()` to complete it. The next `Dem_MainFunction()`
   or `Dem_Shutdown()` also completes it before processing DTCs.
3. `E_OK` confirms the initial write. `E_NOT_OK` indicates no request or
   a failed write. A failed initialization write leaves the old block
   intact for that attempt only. Dem continues with defaults. The next
   successful first-occurrence or shutdown write can replace the old
   block even before the caller checks the result. Later writes never
   change the initialization result.

Early volatile reports stay queued. The initial write excludes those
reports, any new occurrence and shutdown-only fields changed since Init.
With DET enabled, querying before Init or after shutdown and requesting
after shutdown stop in Det. Requesting before PreInit or during active
operation returns `E_NOT_OK`. These rules follow
[§7.11.5.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=232)
and the [two service definitions](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=274).

## Operation cycles and DTCs

With native status enabled, call the host entry point in
[`Aosar_Dem.h`](../bsw/system/Dem/include/Aosar_Dem.h) after PreInit.
`Dem_RestartOperationCycle` accepts one outstanding restart. Call
`Dem_MainFunction` after Init to complete it before starting a new trip.
A leading cycle restarts qualified dependents and clears their qualification.
Unqualified children keep their progress. A restart resets debounce state
and per-cycle bits. An untested cycle preserves pending history.

The monitor updates synchronously. The [status service](../bsw/system/Dem/src/Dem_Status.c)
processes timer crossings and pending reports before restart and clear.
Read `Dem_GetEventUdsStatus` after this step. A fresh event starts at
`0x50`. Failed cycles count once each. A configurable threshold of 1–255
controls confirmation. Only adaptable events accept threshold changes.
The order of a change and the first failure in a tick matters. A
nonrecoverable failure suppresses a pass until restart. The application must
reassert its external warning indicator request (WIR) after initialization
(R26-11 Dem §7.7.9.2). Native status keeps this request in RAM and omits
bit 7 from first writes and shutdown. For v2–v4 it checks the original
CRC before ignoring a legacy WIR bit. All other status and counter checks
still apply. Versions 5 and 9–26 require bit 7 to be clear in storage.
Use the symbolic `DEM_E_NO_FDC_AVAILABLE` and
rebuild callers. Its R26-11 value is `0x0E` (previously `2`).

Client 0 selects a UDS value in primary memory (origin 1) or user memory
(`0x100 + identifier`). Query the combined status and availability mask
for that origin. Two memories may contain the same number. With combination
enabled, an allowed clear resets every linked event. Select
`0xFFFFFF` to clear all DTCs in one memory. Poll `Dem_ClearDTC` after the
main function completes the request. Completion refers to RAM. Shutdown
commits deferred changes.

## Clearing events without a DTC

By default a DTC clear leaves events without a DTC mapping alone.
With the [primary memory reference](bsw-configuration.md), a full clear
of primary memory by client 0 (origin `0x0001`, group `0xFFFFFF`) also
clears those events. Single codes, user memory groups and requests
blocked by a lock do not qualify. The host treats a group with any veto
as an incomplete memory clear. Unassigned events then retain their state
even if the group returns `E_OK`.

The regular event reset clears UDS history, monitor status, debounce
progress, automatic indicators and FDC peaks. It preserves external WIR
requests and adjusted confirmation thresholds. Bound monitors receive
the clear reason before FINISH. Event changes can still notify listeners.
An unassigned event generates no DTC notification and occupies no slot.
For example, event 21 with an active external WIR request changes from
`0xA7` to `0xD0` on clear.

## Event clear permission

For client 0, the main function or shutdown calls START listeners, then
checks [permission callbacks](bsw-configuration.md) in mapping order
before deleting anything. Each bound member in scope gets one call, even
without a stored entry. Selection queries, repeated polls, lock conflicts,
shutdown retries and restoration do not invoke these callbacks. FINISH
signals the end of processing. Poll separately for the result.

- Only `E_OK` with `*Allowed == FALSE` vetoes deletion. A callback failure
  (`E_NOT_OK`) permits deletion, as does an absent binding.
- One veto protects the whole combined DTC, including status, debounce
  progress, entries, records and prestored samples. Its monitors get no
  clear reason. Reports and cycle restarts already processed in the same
  batch still take effect.
- A denied single code yields `DEM_CLEAR_FAILED` (`0x07`) on polling.
  An all-DTC request combines the single-code results of all configured
  DTCs in the selected origin. Only unanimous refusal yields this result.
  Otherwise the poll returns `E_OK` and denied codes remain intact.
  A valid code without events counts as a successful empty clear.
  Any veto preserves the memory overflow indication.

Only `DEM_NO_STATUS_BYTE_CHANGE` is supported. Each new request checks
permission again. Enabling this feature costs one temporary bit per
configured DTC, rounded up to whole bytes. DMC v9–v26 layouts stay unchanged.

## DTC clear notifications

Native status supports [direct C callbacks](bsw-configuration.md).
Each binding runs once per accepted request at its configured boundary,
even when client 0 clears several events. The arguments are the requested
UDS code (`0xFFFFFF` for all DTCs), UDS format and selected memory origin.
For example, user memory 7 reports `0x0107` even if primary memory has
the same numeric DTC.

1. `Dem_ClearDTC` queues the request and returns `DEM_PENDING` without
   notifying. The main function or shutdown commits reports and cycle
   restarts in the batch, then calls START listeners before removing any
   event state, records or prestored samples for the clear.
2. After clearing RAM and dispatching monitor initialization, Dem calls
   FINISH listeners with the selection still busy. An active client can
   then poll for the clear result. With `DEM_CLRRESP_VOLATILE`, FINISH says nothing
   about the success of a later NvM write.

A valid clear still notifies if no event maps to the code or no byte
changes. Invalid selections, scope restrictions, suppressed single DTCs
and conflicting record locks reject a request without notification.
Repeated polls, shutdown write retries and startup restoration do not
repeat notifications. Keep these non-reentrant callbacks short, return
`E_OK` and avoid changing Dem state or scheduling recursively. The host
ignores the return value and omits RTE ports.

## DTC selection results

After `Dem_SelectDTC`, client 0 can check the selection without starting a
clear. Both calls are optional. Neither advances a filter or record cursor,
changes a lock, nor consumes a completed clear.

- `Dem_GetDTCSelectionResult(0u)` accepts a configured UDS code even
  without an event or a stored entry. It also accepts the all-DTC group.
- `Dem_GetDTCSelectionResultForClearDTC(0u)` checks the same selection
  against `DemClearDTCLimitation`. In the clear-all-only profile a single
  code returns `DEM_WRONG_DTC`, even if a normal query succeeds.
  `Dem_ClearDTC` enforces this limit independently. A valid selection
  can still include a locked code, in which case clearing returns `DEM_BUSY`.

The host completes selection in the call. Both queries return `DEM_BUSY`
while a clear runs, `DEM_WRONG_DTCORIGIN` for an unknown memory and
`DEM_WRONG_DTC` for an invalid code or format. The API tables list
`E_NOT_OK` for no selection. For this case the host follows
SWS_Dem_01261 and 01299 as for status reads. It reports
`DEM_E_WRONG_CONDITION` with DET on and returns `DEM_WRONG_DTC` with
DET off. An invalid phase or client returns `E_NOT_OK` with DET off.

## Event memory entries

Each mapped DTC can occupy one slot in its origin. Members of a combined
code share that slot. The same numeric code in another origin has its
own slot. Client 0 can query either origin without changing its selection.

- `Dem_GetNumberOfEventMemoryEntries` counts every occupied slot,
  including an FDC entry before confirmation.
- `Dem_GetEventMemoryOverflow` becomes true on an attempt to store a
  new code in a full memory, even if displacement succeeds. Filling
  the last free slot, refreshing a resident and reading the memory
  do not set it. Only completing a clear of all DTCs in that origin
  resets it during operation.

Dem applies reports before a queued restart or clear. An FDC crossing
can allocate early. A failure or pending transition admits a code in
the failed or FDC profile. Confirmation also admits a code, including
when a lower confirmation threshold causes the transition. Dem folds
each code once per update. The first potential trigger queues it.
Each transition from zero to one failed member moves its request to
the tail. This includes a pass by one member followed by another
member's failure in the same main period. Overlapping failures keep
the combined test failed and do not refresh its position. If an
earlier admission displaces the code, its queued request expires.
A new report can request storage again.

A memory holds 1 to 255 entries. `NONE` keeps every resident. For
`FULL` and `PRIO_OCC`, a smaller priority number wins. A tested
resident is protected against equal priority this cycle. Among eligible
residents, choose the lowest priority first. `FULL` prefers a passive
entry at that priority. Both policies break remaining ties by taking
the oldest. Rejection leaves the resident intact. Displacement resets
pending, confirmed and confirmation progress for every victim member.
The generated aging policy controls bit 5 when present.

**Legacy storage.** DMC v2–v5 have no victim, order or overflow fields.
A native state owner requires enough slots for every distinct mapped
code in each origin. Restore
uses the aging phase, then the first-write flag where available,
otherwise confirmed or failed-since-clear history. A preliminary
FDC-only entry without either marker lasts for the current boot.
Changing capacity does not change a legacy block or consume padding.

**Ordered storage.** Use the opt-in [DMC v9–v26 configuration](bsw-configuration.md#generated-dem-event-tables)
when mapped codes compete for slots across restarts. Each origin keeps
its residents in oldest-first order and preserves overflow even when
aging or individual clears release every slot. A combined code consumes
one slot. A rejected candidate can still be confirmed. A displaced
member can retain a failed monitor and lamp progress after pending
clears. Restoring the recorded order avoids re-admitting either from
UDS history. A preliminary FDC entry survives even without aging.

Init checks early failures against the restored TF of every
member. A continuous failure keeps the original position. A pass
must clear the last failed member before the next failure can move
the code. Until Init, Dem reserves two 16-bit positions per mapping
for the first request and the last possible rise, plus one flag per
event. Repeated reports reuse these positions.

**First occurrence under contention.** For
[SWS_Dem_01237 and SWS_Dem_01238](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=231),
select the DTCs that need an immediate write. The first trigger
is the admission of a code to its origin. A combined code has one key.
Process new keys in admission order, even within one main call. A rejected
candidate, another failed member or a refresh of an existing key causes
no first write. Clearing, aging or displacement frees the key. The next
successful admission can write again.

Each first write starts from the last committed image or the defaults.
It updates the selected members, their stored counters, aging, lamp
state and any persistent frame. It moves the key to the newest position. Other keys keep their
committed order. Displacing a committed key applies the removal rules
to its saved history. If an earlier release still occupies the last
available slot on disk, retire just one absent key before appending.
Use that key's last release reason, even across a deferred or failed
write. An eviction retains the saved monitor and lamp progress.
An explicit clear cancels that history.
Preserve committed overflow. Record a new overflow only for a committed
victim or to explain displaced history in a returning combined code.
An unrelated rejection, pending clear or change of cycle qualification
waits for shutdown.

For example, if A waits for shutdown and B needs immediate storage,
admitting A then B to an empty two-slot memory persists B alone.
Shutdown saves A then B. A failed first write rolls back the image
used by the next code. Dem keeps the live changes for shutdown. A
failed shutdown freezes the complete image for retry.

Migrate or explicitly initialize when changing the layout. A version
or layout ID mismatch selects defaults. The next successful first
write or shutdown can replace the old image.

## Internal extended data

With native DTC mapping, call `Dem_GetEventExtendedDataRecordEx` after
Init. Pass the event ID, a record number from 0x01 to 0xEF, a writable
byte buffer and a separate `uint16` capacity. On success, the service
returns `E_OK` and replaces the capacity with the byte count. The bytes
follow the [configured element order](bsw-configuration.md#generated-dem-event-tables)
without a record header. For example, priority 42, no overflow and
one completed cycle out of three give `2A 00 02 01` in priority,
overflow, down, up order.

`DEM_EVENT_ASSOCIATED_IDENTIFICATION` returns the configured two-byte
identifier, independent of the event ID and DTC number. For example,
0x1234 reads as `12 34` in big endian and `34 12` in little endian. Both
zero and 65535 are valid. Combined members must share the identifier.
The same code in a different memory can use a different value. Each
reference contributes two bytes to the length, even in a mixed record
with stored external samples. The identifier is available only in
extended records and adds no bytes to the DMC image.

`DEM_AGINGCTR_UPCNT_FIRST_ACTIVE` reads the aging up-counter. If the count
is zero and this cycle's test completed with no failure (TFTOC and TNCTOC
both clear), the byte is 1. Without a threshold the same rule applies to
the default count of zero. Nonzero counts pass through unchanged. Reads
leave aging progress and the down-counter untouched.

A combined DTC uses the combined status before the origin mask. For a
zero count in a new cycle, the first member passing leaves the byte at 0
until all members pass. A failure followed by a pass in that cycle still
leaves it at 0. Only processed reports affect the value. A record lock
protects sampled bytes while this internal value stays live.

`DEM_SIGNIFICANCE` reports the DTC's static classification. OCCURRENCE
returns `00` and FAULT returns `01`. Combined members share this value.
The same code in another memory can have a different classification.
This byte is independent of the occurrence counter. Dem computes it at
read time without using sample storage or adding bytes to the DMC image.

`DEM_CURRENT_FDC` returns the highest available signed counter among
the DTC's members. For example, −2 and −1 yield FF. A real zero beats
both. Event and selected DTC reads sample each member once per record,
even if the element occurs twice. Length queries and short buffers
skip the callbacks. Locking the record protects stored samples while
the counter remains live.

The host skips members without a valid counter. If none are available,
the read returns `E_NOT_OK` with the buffer, size and cursor unchanged.
Retry the same record after the reader recovers. The zero fallback for
filtering does not apply here.

An event resolves its own memory and DTC. Combined members share one
resident entry. The same UDS code in another origin can have a different
record. Reads leave client selection, clear polling and NvM untouched.
Serialize them with updates. A queued clear takes effect in
`Dem_MainFunction`. After removal by clear, aging or displacement, the
record remains unavailable until admission.

Failures leave both outputs unchanged.

- `DEM_NO_SUCH_ELEMENT` covers a valid event with no mapping, no resident
  entry or no matching record, including ECUs without the optional table.
- `DEM_BUFFER_TOO_SMALL` means the full record cannot fit.
- `E_NOT_OK` covers invalid state, event ID, record range or pointers.
  With DET enabled these errors stop the host under service ID 0x6D.

## Extended data by DTC

After Init, use client 0. Serialize the sequence with status updates,
clear and shutdown. If Dem must process events between calls, use
[DTC record locking](#dtc-record-locking) after step 1. Selection alone
neither locks nor copies a record.

1. Call `Dem_SelectDTC` with one UDS code and its origin. A group cannot
   select extended data. An outstanding clear returns `DEM_BUSY`.
2. Call `Dem_SelectExtendedDataRecord` with a single number or 0xFF for
   all stored records. Primary 0xFE selects stored records 0x90–0x9F
   when configured. In user memory 0xFE selects just record 0xFE.
3. `Dem_GetSizeOfExtendedDataRecordSelection` returns a `uint32` byte
   count for the full selection, including one number per stored record.
   Measuring leaves the cursor unchanged.
4. Supply a `uint16` capacity on each `Dem_GetNextExtendedDataRecord`
   call. It writes one number followed by the event payload in ascending
   record order. For example, the payload above under record 0x21 gives
   `21 2A 00 02 01`. Retry `DEM_BUFFER_TOO_SMALL` with more space.
   The destination, length and cursor remain unchanged on error.

An unsupported number returns `DEM_NO_SUCH_ELEMENT` on size or read.
A configured single record without data measures zero and yields one
successful zero-byte read. Ranges skip absent records. The end result
is `DEM_NO_SUCH_ELEMENT`. Select again to rewind. DTC reselection, clear
and PreInit discard the record selection. This profile completes each
operation synchronously.

## DTC occurrence order

Call `Dem_GetDTCByOccurrenceTime(0u, request, &code)` for a visible
resident primary DTC. Success writes the UDS code. No match returns
`DEM_NO_SUCH_ELEMENT`. Invalid phase, client, request or pointer is
rejected. Failures leave the output unchanged. The query needs no DTC
selection and preserves the filter cursor.

| Request | Result among current primary entries |
| --- | --- |
| `DEM_FIRST_FAILED_DTC` | First to show failure since clear |
| `DEM_MOST_RECENT_FAILED_DTC` | Newest with failure history in admission and combined TF rise order |
| `DEM_FIRST_DET_CONFIRMED_DTC` | First to reach confirmation |
| `DEM_MOST_REC_DET_CONFIRMED_DTC` | Last to reach confirmation |

The host ranks unmasked combined history when processing reports.
Within a batch, admission processing breaks ties. An FDC crossing alone
does not qualify as a failure. A record lock leaves ordering live.
Clearing, aging or displacement removes the entry from consideration.
Lowering a threshold can confirm a code without refreshing failure order.

**Restart limit.** The two ranks use two bytes per possible primary
slot and two counters in RAM. DMC v9–v26 preserve slot order without
separate first-failure and confirmation orders. Startup seeds the ranks
from recovered slot order and history bits. DMC v2–v5 use inferred entry
order. If requalification or delayed confirmation changed the relative
order, the reconstructed result can differ from the pre-shutdown query.

## DTC translation format

With a DTC table, call `Dem_GetTranslationType(0u)` from
[Dem.h](../bsw/system/Dem/include/Dem.h) after initialization. Client 0
uses one event memory set for primary and user memory. Both report
`DEM_DTC_TRANSLATION_ISO14229_1` (0x01) from `DemTypeOfDTCSupported`
via `AOSAR_DEM_DTC_TRANSLATION`. This profile accepts only ISO 14229-1.
Keep using `DEM_DTC_FORMAT_UDS` for filter and selection arguments.

The query needs no DTC selection, preserves cursors and does no NvM I/O.
Service 0x3C reports `DEM_E_UNINIT` for an invalid phase or
`DEM_E_PARAM_DATA` for an invalid client. The standard specifies no
error result. With DET off this implementation returns 0xFF on misuse.

## DTC suppression

To hide a DTC from diagnostic output, enable `DemSuppressionSupport`
at [build time](bsw-configuration.md#generated-dem-event-tables).
Select a single UDS code and origin using `Dem_SelectDTC`. Call
`Dem_SetDTCSuppression(0u, TRUE)` to hide it or pass `FALSE` to remove
explicit suppression. `Dem_GetDTCSuppression(0u, &hidden)` reads the explicit flag, even
for a configured code without an event. Both services reject groups and
return `DEM_BUSY` during a clear. The rules for missing selections
match [status reads](#dtc-severity-and-functional-unit).

The flag belongs to a DTC table row. It covers every combined member
and leaves the same code in another origin alone. A suppressed code
can still be selected to change the flag. Selection checks and record
locks are independent of visibility.

- Status, severity, functional unit and single-code clearing return
  `DEM_WRONG_DTC`. A clear completed before suppression can still be
  polled. Clearing all DTCs includes hidden codes and preserves the flags.
- Record selection, size and next also return `DEM_WRONG_DTC`. If a
  record was already selected, revealing the code lets the client
  retry with the previous cursor. Failed reads preserve the output.
- Status, severity, FDC, supported-record and freeze frame filters skip
  hidden codes, including in counts. Changing a flag does not rewind
  an iterator. Occurrence queries compare only visible residents.
- Event reporting, event reads, capture, displacement and NvM writes
  continue. Physical slot counts and configuration masks stay unchanged.
  PreInit resets the flags. They occupy one bit per configured DTC,
  rounded up to a whole byte, outside the DMC block.

If every member of a DTC is unavailable in the variant, Dem hides it even
when explicit suppression is disabled. Clearing the explicit flag cannot
reveal that code. One available member keeps a combined DTC eligible.
A code configured without any event keeps its existing behavior.
OBD and J1939 reporting are outside this profile.

## UDS DTC status filter

For client 0, call `Dem_SetDTCFilter` with `DEM_DTC_FORMAT_UDS` and the
primary or a configured user origin. `Dem_GetNumberOfFilteredDTC` counts
all current matches without moving the cursor. `Dem_GetNextFilteredDTC`
returns one code and its available status per call until
`DEM_NO_SUCH_ELEMENT`. Neither service overwrites outputs on failure.
See [R26-11, pp. 217–221](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=217).

- A zero status mask selects visible event-mapped codes, including those
  without a memory entry or with status zero. A nonzero mask requires
  at least one matching available bit. Unsupported bits alone match
  nothing. Combine member status before applying the origin mask.
- With severity filtering, at least one requested bit must match the
  configured severity. Generated tables declaring
  `AOSAR_DEM_SEVERITY_NO_SEVERITY` supply `HasSeverity` and `Severity`.
  The host accepts zero, 0x20, 0x40 or 0x80 for a configured severity.
  Without a severity or with compact tables, no severity bit matches.
- For pending and/or confirmed bits alone, visit stored matches newest
  first, then matches without a slot in DTC table order. Other queries
  use table order throughout. DMC v9–v26 preserve occupied order.
  The filter adds no saved fields. Older layouts cannot recover the
  original order across restart.
- Reset the filter before repeating a query. Selection, record locking
  and the [snapshot list](#primary-freeze-frame-filter) use separate
  cursors. These calls read live status. Serialize event updates with
  the entire enumeration for stable counts and order. A record lock
  does not freeze status.

The host completes queries synchronously. An invalid format or origin
reports `DEM_E_WRONG_CONFIGURATION`. Rejection for client 0 or
reinitialization invalidates the filter. Calls for another client
leave it intact.

### Filter by supported extended record

Include [Dem_Dcm.h](../bsw/system/Dem/include/Dem_Dcm.h) and call
`Dem_SetDTCFilterByExtendedDataRecordNumber(0u, DEM_DTC_FORMAT_UDS, number)`
for the Dem part of UDS 0x19/0x1A. Use `Dem_GetNumberOfFilteredDTC` and
`Dem_GetNextFilteredDTC` on the same client. Each matching primary DTC
appears once in table order with its live, masked status. A record
reference suffices before capture, after displacement and after clear.
The query does not call data readers or change the selected record or lock.

Numbers 0x01–0xFD are exact. An unsupported number in this range sets
an empty filter. Primary tables end at 0xEF, so user records cannot add
matches above that limit. Zero, 0xFE and 0xFF return `E_NOT_OK` and
invalidate client 0's filter. Setting either DTC filter restarts traversal.
The severity and FDC iterators require `Dem_SetDTCFilter` and cannot
advance a record filter. See [R26-11 Dem, pp. 218–221 and 284](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=218).
[Dcm response handling](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticCommunicationManager.pdf#page=125)
including NRC 0x31 for no matches is outside this profile.

### Fault detection counter

Set the final argument of `Dem_SetDTCFilter` to `TRUE` to require
a live FDC of 1 through 126 in addition to the other criteria.
For a combined DTC, take the highest member value before applying
the range. For example, 42 and 84 return 84, but 42 and 127 exclude
the code. Counter and timer values use the event API's scaling.
An unbound monitor or a failed callback contributes zero. A different
member can still match. RTE ports and asynchronous reads remain open.
See [R26-11, p. 121](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=121)
and [p. 279](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=279).

For monitor-internal debouncing, `Dem_GetFaultDetectionCounter` calls
the [bound reader](bsw-configuration.md#generated-dem-event-tables) on
each request. Success copies the signed byte unchanged. Failure propagates
the return code and preserves the caller's byte. An absent reader returns
`DEM_E_NO_FDC_AVAILABLE`. Neither a read nor a count reports a threshold,
changes qualification or writes NvM. A monitor must still report its own
threshold crossings. Use a short, reentrant reader. Write only the lent
byte during the call, retain no pointer and never call back into Dem.
See [R26-11, p. 120](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=120) and [p. 334](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=334).

`Dem_GetNextFilteredDTCAndFDC(0u, &code, &fdc)` returns the code
and signed counter. It shares the status and severity cursor.
Counting does not consume a match. Calling this reader without
FDC filtering returns `E_NOT_OK` and reports `DEM_E_WRONG_CONDITION`
with DET enabled. Errors and exhaustion leave both outputs unchanged.
Neither record locking nor an earlier count freezes the live values.
The filter adds no bytes to DMC v9 through v26.

## Operation cycle counters

Map any of these one-byte [internal elements](#internal-extended-data)
to a resident DTC. Its combined members must reference the same operation
cycle. One restart advances their shared entry once, before TFTOC resets.
A dependent cycle advances only when it actually restarts.

| Element | On a qualified failure | At cycle end |
| --- | --- | --- |
| `DEM_CYCLES_SINCE_LAST_FAILED` | Reset to zero, even if another member keeps TF set | Add one |
| `DEM_CYCLES_SINCE_FIRST_FAILED` | Keep the count | Add one |
| `DEM_FAILED_CYCLES` | Keep the count | Add one if any member set TFTOC |
| `DEM_CYCLES_TESTED_SINCE_LAST_FAILED` | Reset to zero | Add one if tested |
| `DEM_CYCLES_TESTED_SINCE_FIRST_FAILED` | Keep the count | Add one if tested |

The last two use the unmasked combined status. TNCTOC clears when any
member fails or all members finish testing. A pass with an untested
peer or a TF carried over from an earlier cycle is insufficient.

All five start at zero on admission, including an early FDC entry.
They saturate at 255. The first two include untested cycles.
For example, a failed cycle followed by an untested one reads
`02 02 01 01 01` in table order. Another failure changes it to `00 02 01 00 01`
before the next restart. Reading or locking the record does not
advance the counters.

The counts follow the slot through reordering. Clear, aging or
displacement releases them. A locked reader can still obtain the
stored bytes after aging, with zero counts until readmission.
By default the counts live in RAM and start at zero after restore.
With [counter storage](bsw-configuration.md#generated-dem-event-tables),
DMC v25 and v26 restore them with the slot. In either mode, restored
TFTOC and TNCTOC apply at the next actual cycle end. Startup and reads
do not advance the counts.

## FDC peaks

With [peak tracking](bsw-configuration.md#generated-dem-event-tables),
events start with two zero bytes in RAM. Positive counter steps, timer
advances and final failures raise both peaks immediately. Resetting or
reversing debounce progress cannot undo a peak. A bound monitor contributes
its successful FDC reads, including filter counts and reads of records
containing a peak. Dem does not poll it in the background. Values between
requests are unknown.

- `DEM_MAX_FDC_DURING_CURRENT_CYCLE` resets when the event's operation
  cycle actually restarts, including a qualified dependent restart.
- `DEM_MAX_FDC_SINCE_LAST_CLEAR` survives cycle restarts. A completed
  clear resets both peaks for the affected events.

Each DTC read takes the highest member value independently for each
element. For example, after a cycle restart a new sample of 42 can
return 42 for this cycle and 126 since clear. A failed reader does not
erase a previous peak. A peak-only record can return zero without a
current observation. A record also requesting `DEM_CURRENT_FDC` still
requires a valid current value. Both use one sample per member, even
while locked. A short buffer consumes none.

The peaks belong to events, so admission, displacement and aging do not
reset them. Reads still require a resident entry. DMC v9 through v22 do
not persist peaks. Init seeds them from positive debounce progress,
including restored counters and volatile timers retained across a direct
Shutdown to Init transition. PreInit clears volatile progress. Earlier
peaks cannot be reconstructed on these layouts.

DMC v23, v24 and layouts based on them retain both values, even for
events without an entry.
Init takes the higher of each saved peak and the corresponding early
observation, then accounts for restored debounce progress. A restart
of the ECU alone does not restart an operation cycle. A first write
includes only the admitted DTC's member peaks. Changes to other peaks,
including a reset or a new observation under a record lock, wait for
shutdown. A failed first write restores the previous block. A failed
shutdown keeps the pending image available for explicit retry.
See [R26-11, p. 120](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=120)
and [p. 121](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=121).

## DTC severity and functional unit

Call `Dem_GetDTCSeverityAvailabilityMask(0u, &mask)` to read the severity
bits supported by client 0. The host takes the bitwise union over DTCs
mapped to events in primary and user memory. For example, 0x80 and 0x20
in primary memory plus 0x40 in user memory yield 0xE0 before any fault
is stored. Repeated links to a combined code have no effect. An empty
mask returns `E_OK` with zero.

The query needs no selection, preserves cursors and works during a record
lock or pending clear. Invalid phase, client or pointer leaves the output
unchanged. WWH-OBD class bits are disabled.

Select one UDS code and its origin with `Dem_SelectDTC`. Read the
configured fields with `Dem_GetSeverityOfDTC(&severity, 0u)` and
`Dem_GetFunctionalUnitOfDTC(0u, &unit)`. The severity pointer comes
first in [R26-11, page 277](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=277).
A code needs a configuration row for that origin. It can have no mapped
event or stored entry. An absent field reads as zero, independently of
the other field. The functional unit ranges from 0 to 255.

`Dem_GetNextFilteredDTCAndSeverity` returns the next matching code,
available status, severity and functional unit. After `Dem_SetDTCFilter`,
it shares the cursor with `Dem_GetNextFilteredDTC` even when severity
filtering is off.
Both enumerate only mapped codes. Neither changes the selected DTC
or record lock. A rejected read preserves the outputs and cursor.

A pending clear blocks the two selected reads with `DEM_BUSY`. An
unknown origin returns `DEM_WRONG_DTCORIGIN`. A group or invalid code
returns `DEM_WRONG_DTC`. The API tables list `E_NOT_OK` for no selection.
As for status, the host follows SWS_Dem_01261 and 01299 in this case.
With DET off it returns `DEM_WRONG_DTC`. With DET on it reports
`DEM_E_WRONG_CONDITION`.

The full generated table also defines
`AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY`. This identifies the layout with
`HasFunctionalUnit` and `FunctionalUnit`, including when no code has that
severity. The severity-only fixture defines just the zero severity
constant. Compact tables omit both pairs. The native and Generic builds
check the layout markers and the types of the active fields. The reads
use the current table and add no bytes to DMC v9–v26.

## Primary freeze frame filter

Use this sequence to list visible stored UDS snapshots in primary memory
([R26-11, p. 222](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=222)).

1. Call `Dem_SetFreezeFrameRecordFilter(0u, DEM_DTC_FORMAT_UDS)` to start
   or restart. An unsupported format invalidates the filter. PreInit
   also resets it. A call for an unknown client leaves client 0 alone.
2. `Dem_GetNumberOfFreezeFrameRecords` counts the whole current set,
   including already returned records. A profile without snapshots
   returns zero. Each combined DTC contributes its stored records once.
3. `Dem_GetNextFilteredRecord` returns a DTC and one record number per
   call, in DTC table order, until `DEM_NO_SUCH_ELEMENT`. Calculated
   numbers run from 1 through the stored count. Configured records
   follow reference order and skip empty slots. Number 0xFF in this
   output identifies calculated record 255. As an input to
   [selection by DTC](#freeze-frames-by-dtc), 0xFF requests all records.

Count and next leave outputs unchanged on failure or `DEM_PENDING`.
Retry after an active capture callback returns. Neither service reads
sensors or NvM. The filter has its own position, independent of the
selected DTC, the two data cursors and record locking. It excludes
user memories, prestored candidates and aged samples retained only
by a lock. A single DTC lock does not stabilize the entire list.
Serialize calls with event processing for a stable count and sequence.
Restart to include new records in slots already passed or after reaching
the end. No filter state is stored in DMC v9–v26.

## Freeze frames by DTC

1. Use `Dem_SelectDTC` with client 0, one UDS DTC and its origin. For a
   consistent multi-call read, [lock the records](#dtc-record-locking).
2. Call `Dem_SelectFreezeFrameData` with one number or 0xFF for all stored
   frames. Unlike the event API, 0xFF iterates the set, including calculated
   record 255. Calculated frames follow capture order. Configured frames
   follow ECUC reference order, skipping empty slots.
3. `Dem_GetSizeOfFreezeFrameSelection` returns the total byte count, including
   headers, without moving the cursor. `Dem_GetNextFreezeFrameData` copies
   one complete record per call. Its first two bytes are the record number
   and DID count. Each DID appears once, high byte first, followed by all
   its stored elements in order. Reading never invokes a sensor callback.
4. On `DEM_BUFFER_TOO_SMALL`, retry with more space. The buffer, capacity
   and cursor are unchanged. The total is 32-bit. A single record larger
   than 65535 bytes cannot fit the 16-bit read interface. Release any lock
   on completion, error or cancellation.

Selection defers number validation. An unsupported number (including OBD
0x00 in this profile) yields `DEM_NO_SUCH_ELEMENT` on size or read.
A valid but missing single frame has size zero and returns `E_OK` with
zero bytes once. An empty wildcard has size zero and ends immediately.
End of iteration returns `DEM_NO_SUCH_ELEMENT`. Selecting a frame resets
only its cursor. DTC reselection resets both frame and extended data
selections. Neither cursor changes the DMC v9–v26 layout.

## DTC record locking

After selecting one DTC, call `Dem_DisableDTCRecordUpdate(0u)` before
selecting and measuring records. On `E_OK` keep the lock through the last
read, including buffer retries. Call `Dem_EnableDTCRecordUpdate(0u)` on
completion or cancellation. Serialize each call with Dem processing.
The lock belongs to client 0 and the selected DTC in its origin. Repeating
the same lock succeeds. Reselecting does not move the lock. A second DTC
requires release first. A pending clear prevents locking. A clear covering
the protected DTC returns `DEM_BUSY` without advancing the read cursor.

While locked, the stored freeze frames and external bytes stay readable.
An initially absent entry still reads as empty. UDS status, internal
elements and other DTCs remain live. Displacement skips the protected
entry. Aging can free its slot, but the old samples remain available to
the reader until release. They cannot enter a new entry's NvM image.
The lock has no DMC representation and PreInit resets it.

Dem checks the lock when processing a trigger. It skips capture and
discards a matching prestored sample. Release does not replay that trigger.
A report still queued at release follows the normal rules when processed.
The host serializes client 0. Concurrent clients remain open.

## External extended data

Use the [same event API](#internal-extended-data) for stored external bytes
and mixed records. A first-only voltage followed by a live occurrence
count can change from `12 34 01` to `12 34 02` without resampling voltage.
Before capture, even a resident mixed record returns `DEM_NO_SUCH_ELEMENT`.
A nested read of the record being sampled returns `E_NOT_OK`.
Neither case changes either output.

| Trigger | Combined DTC transition |
| --- | --- |
| FDC threshold | Positive crossing or internal monitor notification, at most one capture per operation cycle |
| Test failed | TF rises, including a transient failure before task processing |
| Pending | PDTC rises |
| Confirmed | CDTC rises, possibly through another member |
| Passed | Combined TF falls on a pass or event reset, only for a resident entry |

A pass on a nonresident DTC leaves the admission order unchanged, even
if the DTC crosses its FDC threshold later in the same batch. An early
pass can use an entry restored at Init.
Matching triggers except passed retry admission. Rejection runs no readers
and leaves FDC armed. Clear, aging and displacement invalidate the DTC's
samples. Only a cycle restart rearms FDC during operation. A record keeps
its first sample or updates on every trigger. A failed callback fills its
entire element with 0xFF and reports `DEM_E_NODATAAVAILABLE`. Later
elements are still acquired.

Readers observe task-time inputs during main processing or shutdown.
They cannot reconstruct intermediate signals. Each batch counts up to 255
TF rises per DTC and derives falls from the initial and final combined TF.
Records run in table order. Serialize updates and reads.

**Restart.** By default external samples and their cycle gates live in
RAM. A saved frame gate can still inhibit a snapshot when a RAM threshold
admits the DTC again. DMC v9–v20 retain their formats. Bind changes to
admission rules such as FDC ownership to the ECU layout ID.

With [nonvolatile external records](bsw-configuration.md#generated-dem-event-tables),
v21 and v22 restore samples and gates before processing early reports.
A combined entry has one sample per record, shared by its members.
A first write takes one sample per matching rising trigger after admission.
A later TF rise or pass in the same batch, changes to a surviving entry
and unrelated captures wait for shutdown. Displacing a saved entry
removes its samples without copying subsequent changes to its cycle gate.
A failed write leaves the samples in RAM. A shutdown retry does not call
the readers again. A cycle restart rearms FDC without discarding a
first-only sample.

**Integration checks.** Four generated v9/v10 RAM configurations on
Classic CAN and CAN FD reproduced 44 files and matched the previous
runtime's shutdown images. The combined DTC retained the first voltage
in 0x21, refreshed 0x22 and captured 0x25 only on the last member's pass.
On four generated single-slot variants the pass left admission order
intact and FDC retried in the same cycle. Eight directly generated v21/v22
configurations on both buses reproduced 88 files. With bases v9, v10,
v19 and v20 the records used 121, 125, 155 and 159 bytes respectively.
Native and Generic builds passed. All 56 images matched the reference
across process restarts. A separate client read 0x21–0x26 by DTC,
including absent samples and short retries. On all eight configurations
a locked read of 0x22 returned `12 34` after both members failed. The
same bytes survived a failed shutdown write, retry and restart. Releasing
the lock before the next failure allowed 0x22 to change to `55 AA`.

Eight additional generated configurations covered DMC v9, v10, v21
and v22 on both buses. With DTC 0x123456 locked in primary memory, the
same code in user memory 7 still captured 0xF0. Before and after restart,
0xFE selected 0x90 and 0x9F in primary memory and only 0xFE in user
memory. All eight images matched the unlocked reference byte for byte.

## Diagnostic snapshots

With the optional [freeze frame table](bsw-configuration.md#generated-dem-event-tables),
a memory can use calculated or configured numbering. The next
`Dem_MainFunction` or `Dem_Shutdown` admits the DTC before running its
readers. Combined members share their DTC's status transitions. Overlapping
failures do not cause a second testFailed edge, but a member can still
confirm the DTC. Equal DTC values in different memories have separate
records. Clear, displacement and aging release the affected entry's data.

**Configured numbering.** Select a record by its configured number.
0xFF returns `E_NOT_OK`. Records can arrive out of order. For example,
store 0x31 once and update 0x11 on each testFailed rise. Store 0x80 on
confirmation even if testFailed stays set. Until confirmation, 0x80
returns `DEM_NO_SUCH_ELEMENT`. Reading 0x11 never depends on 0x80.

Use a rising testFailed, testFailedThisOperationCycle, pendingDTC or
confirmedDTC bit. A matching trigger can retry allocation when an earlier
request was rejected. For DEM_UPDATE_RECORD_NO keep the first sample
until release. For DEM_UPDATE_RECORD_YES replace only the matching record.
The host evaluates cycle, pending and confirmation transitions at the
batch boundary. Use TEST_FAILED for entry storage.

**FDC threshold.** An upward crossing by a counter or a timer, or an
internal monitor's `DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED`, can capture a
record before a qualified failure. An unsuccessful admission leaves the
next crossing eligible. Once a record is sampled, a second crossing by
any member in that operation cycle cannot sample it again. Clear and
displacement release the samples but do not restart the cycle. A restart
of the owning cycle permits another capture. DMC v17 and v18 preserve
this state across shutdown. RAM-only records lose it at PreInit.

**Every failed report.** EVERY_TEST_FAILED accepts each FAILED and each
qualification from debouncing. A repeated failure or another member can
therefore update its record even while the combined testFailed bit stays
set. An unqualified PREFAILED cannot. A batch holds up to 65535 such
reports per DTC. Choose a shorter task period if necessary. With updates
disabled the first sample stays until the entry is released.

**Event prestorage.** With [event prestorage enabled](bsw-configuration.md#generated-dem-event-tables),
call `Dem_PrestoreFreezeFrame(EventId)` while Dem is active. Use the
[host binding](../bsw/system/Dem/include/Aosar_Dem.h) in place of an RTE
operation. The call reads one complete sample synchronously. A failed
element reads back as `0xFF` bytes. A repeat replaces the same event's
sample even when all slots are occupied. A disabled event or a new owner
without space gets `E_NOT_OK`. This does not allocate a DTC entry or
write a block. Only committed records are visible to diagnostic reads.

For example, prestore a voltage of 12 V on event A, then report a failure
when it drops to 9 V. The first matching records for A receive 12 V.
A different member B of the same DTC can supply its own confirmation
sample. The task uses the candidate available at capture time, including
one supplied between report and task execution. Matching records share
one candidate. Later repetitions of the same trigger use live readers.
A rejected admission discards the candidate. A write failure leaves the
captured record in RAM for shutdown retry.

If you prestore between Init and the first task, Dem first checks early
reports against the restored history. A repeated failure of a member
that remained failed cannot take another member's TF sample. If several
members qualify for confirmation at Init, the first to report a failure
or request a threshold change among those qualifying supplies the sample.
With stored status, each enabled event needs a 32-byte bitmap for up to
255 provisional rises. Each DTC keeps the provisional count. Configured
numbering adds one 16-bit position per mapped event for confirmation
order. This scratch space holds no sensor data and does not change DMC.

`Dem_ClearPrestoredFreezeFrame(EventId)` releases a candidate immediately
and returns `E_NOT_OK` if none exists. A pass that clears event TF
also releases it after any earlier capture in the batch. DTC clear drops
all affected candidates. An operation cycle restart alone does not.
Serialize calls with task processing and keep reader callbacks free of
state changes. The host does not implement RTE concurrency.

**Across restarts.** By default, PreInit and successful shutdown discard
unused samples. For events with `DemFFPrestorageInNvm` enabled, shutdown
saves the latest unused sample in the same block as the event history.
Init validates the whole image and restores the pool before returning,
without calling readers. A pass reported before Init releases a candidate
only on a falling event TF. An earlier queued failure or a confirmation
triggered by lowering the threshold can still use it. A repeated failure
before the pass can supply an EVERY record. A new TF rise or a confirmation
triggered after the pass uses fresh inputs, even in the same task batch.

For example, A and B share a DTC but only A persists. After restart B
cannot use A's sample. An immediate first write retires consumed samples
of its DTC without publishing pending replacements. Shutdown commits the
remaining changes. A failed first write rolls back the mirror. A failed
shutdown keeps the image for retry. Power loss before commit can leave
the last successful image in storage.

**Calculated numbering.** A rising testFailed bit requests capture.
Each participating UDS DTC retains 1–255 records.
Number records from 1. At capacity one, keep the first sample. At a
larger capacity, replace only the newest record when full. For example,
four failures A, B, C and D with capacity three leave A, B and D.

A batch can represent up to 255 combined testFailed rises per DTC.
Without a candidate the host calls readers at processing time. Apart from
the optional monitor argument, intermediate inputs between reports are
unavailable. Size the task period for this callback load.

`Dem_GetEventFreezeFrameDataEx` selects the event, record and DID.
For calculated numbering, 0xFF selects the most recent sample, including the 255th when
full. Success returns just the DID bytes in reference order and
sets `BufSize` to the number copied. Failure preserves both outputs.
A missing record, missing DID or record 0 in this non-WWH-OBD profile
returns `DEM_NO_SUCH_ELEMENT`. A short buffer returns
`DEM_BUFFER_TOO_SMALL`. Reading the same DTC during capture returns
`E_NOT_OK`. A failed reader contributes 0xFF for its entire element,
even after a partial write. Dem reports `DEM_E_NODATAAVAILABLE` to Det
and continues with the remaining elements.

DMC v2–v5 and v9–v10 keep frames in RAM only. Startup restores the
entry without sampling current inputs. A new matching trigger can capture
a missing frame. Keep readers available through shutdown.

For v11–v18, first storage includes the new entry's first capture and
any necessary eviction. In configured mode this includes all records
requested by the batch, once per matching record. Further failures,
later replacements and deferred entries wait for shutdown. A failed
first write leaves the live sequence available. Retrying shutdown reuses
the frozen bytes. Recovery runs no reader.

Twelve v13/v14 packages generated with `--dem-freeze-nvm` cover default
order, reordered references and deferred storage on Classical CAN and CAN FD.
All 132 regenerated files and 32 first, shutdown and full images matched.
Eight generated v15/v16 packages covered both buses and two record orders.
All 88 regenerated files and 24 runtime images matched. Loading the
other order's block with a different layout ID exposed no stale record.
Nine generated configurations covered v9/v10, v15/v16 and v17/v18.
All 81 regenerated C files and headers matched. Four of these cases
paired v17 and v18 with Classical CAN and CAN FD. Their 20 images
matched at first write, shutdown, subsequent capture, clear and rearming.
Two generated RAM prestorage cases reproduced the same six first,
shutdown and subsequent images. Separate v19 and v20 previews checked
mixed RAM and NvM events across processes on Classical CAN and CAN FD.
The generated cases used 0x31 for FDC,
0x11 for every failure
and 0x80 for the first testFailed rise. After restart, DID F1A1 retained
`12 34 FF` in 0x31, changed to `77 DD 56` in 0x11 and held `55 AA 56`
in 0x80. Native C99 and Generic builds passed.

Eight configurations generated with `--dem-freeze-nvm` paired default
and GUI reference orders with v11 and v12 on Classical CAN and CAN FD.
The generated files matched the supplied packages. The native C99
reader and Generic build used the generated Dem tables. All 16 first
write and shutdown images matched the earlier single-record runtime
byte for byte. A new process read the combined sample, recovered the
deferred DTC only from shutdown and captured fresh data after clear.

The [host tests](../tests/integration/dem/native/test_freeze.c) cover
volatile entries, v2–v5, v9 and v11–v18, plus v19 and v20 on all ten
ordered base versions. Two isolated v10
configurator previews used Classical CAN with combined events and CAN FD with combination
disabled. Both returned `12 34 FF` for DID F1A1 on a failed quality
read and `12 34 56` after clear and recapture. DID 0123 stayed
`AB CD EF`.

Six further ECUC previews paired default and GUI reference orders on
v5, v9 and v10. Reordering moved the failed element to the first byte
of F1A1 (`FF 12 34`). Both the first write and shutdown images matched
byte for byte within each pair. Repeating a stored failure before Init
did not invoke the reader. Passing first and then failing did. These
previews test the table contract independently of the released generator.

## Occurrence counters

[Section 7.3.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=51)
defines `DEM_OCCCTR` per entry. Configure element 5 to read it through
the same event API. Each successful admission starts at 1, including
preliminary FDC storage and readmission after removal. A rejected code
has no counter. Counts stop at 255.

For an existing entry, TF processing counts each 0 to 1 transition of
the combined, unmasked TestFailed bit. CDTC processing also requires
ConfirmedDTC at that edge. Confirmation on the edge qualifies. A later
threshold change alone adds nothing. Overlapping member failures share
one edge. A pass that clears the last failed member permits another edge.

Dem commits the batch in `Dem_MainFunction`. New codes get one admission
per batch. Resident entries retain multiple edges. Before Init, restored
TF can invalidate early edges. For an adaptable member in a v10, v12, v14, v16, v18, v20, v22, v24 or v26 CDTC
memory, Dem also needs the threshold that applied at each early edge.
Only the last 254 can contribute before saturation. Each such member
uses 254 bytes and one cursor byte in static RAM. This history is
consumed at Init. Later changes use the live confirmation state.

The first write stores 1 for a newly admitted key. When compacting slots
it copies other entries from the last saved image. Shutdown saves their
live counts even if no key changed. Reads never trigger a write.

Four Configurator cases generated v10 tables and layout IDs directly
from ECUC. Each pair used TF and CDTC in primary memory and TF in user
memory. Classical CAN used combined events and immediate writes. CAN FD
disabled combination and saved at shutdown. A second unconfirmed TF
edge left the primary count at 2 for TF and 1 for CDTC. In the combined
CDTC case a failure in the next ignition cycle raised the count to 2.
All four cases kept the user count at 1 after clearing the same UDS code
in primary memory.

Four additional ECUC cases fixed the primary policy at TF. On each bus
the user entry used test-failed admission and a confirmation threshold
of two. Its second unconfirmed rise produced 2 under TF and 1 under CDTC.
The primary count stayed at 2. The
[host regression](../tests/integration/dem/native/test_occurrence.c)
also checks the next confirmed rise after restart.

## Aging and ordinary indicators

Select one mapped DTC as client 0 and call `Aosar_Dem_GetAging` for the
host view. `Stored` covers a DTC admitted by the memory trigger, including
one awaiting a pass. `Up` counts completed eligible cycles and `Down`
counts those remaining. Without aging, `Stored` still reports occupancy
and the counters return 0 and 255. Selection of all DTCs cannot return an individual counter.

1. A failed result restarts progress. Only a rising counter or timer
   crossing the FDC threshold can create a preliminary entry. A later
   pass from a member can start aging if the combined failure has cleared.
   Reports in one tick follow arrival order, regardless of event ID.
   A confirmed-only memory waits for confirmation.
2. On restart, Dem evaluates the configured aging cycle, including a
   qualified child of a restarting leader. It combines all member states
   before applying the destination mask. Active failure or WIR blocks
   aging. The tested and failure-free switches additionally check bits
   6 and 1. The cycle that completes lamp healing cannot also count.
3. At the threshold, Dem removes the entry, clears confirmation, applies
   the bit 5 policy and rearms first storage. Pending can survive until
   a clean operation cycle. That old failure cannot confirm a new trip.
   The terminal count remains visible until clear or a new occurrence.

Call `Dem_GetIndicatorStatus` with the generated ID after the scheduled
update. Each event and lamp pair counts the first failure in a cycle
once. Displacement clears pending but leaves the lamp's failed cycle
count intact. A failure resets healing. Untested cycles pause both counters.
A clean cycle resets partial activation or advances healing. If all
healing limits for the event are zero, a qualified pass releases the
active requests in that update. A subsequent failure starts at one even
within the same tick. Mixed limits need a clean cycle.

The first active mode in this list wins across events, in descending
priority from `BLINK_CONT` through `BLINKING`, `FAST_FLASH`,
`SLOW_FLASH` and `CONTINUOUS` to `OFF`. The API uses the R26-11 service
encoding. Bit 7 combines all active requests with `Dem_SetWIRStatus`.
An external request selects no display mode and survives DTC clear.
Applications that relied on clear to release an external request must
call `Dem_SetWIRStatus(event, FALSE)` and process the next main function.
Reassert active requests after startup. Clearing
a DTC resets its automatic counters without affecting other owners.

## Whole-block boundary

[NvM](../bsw/memory/NvM/src/NvM.c) queues one request. A null data pointer
selects permanent RAM. Otherwise pass a static byte array covering the
entire block and reserve it until the job completes. Keep write data
unchanged and read destinations writable. A busy block rejects another
request. `NvM_MainFunction()` calls the synchronous backend once and
releases the borrowed buffer even on failure. The [Dem binding](../bsw/system/Dem/src/Dem_Storage.c)
services its own requests inline and checks the result.

The configurator's DMC format uses little-endian integers. Version 1 has
a ten-byte header (magic, version, layout ID, slot count), four bytes per
slot (ID and signed counter), zero padding and a trailing CRC-32/ISO-HDLC.
Validate the entire image before restoring any value. A failed read or
invalid counter-only image starts all stored counters at zero and schedules
repair at shutdown. A failed write keeps the frozen image for retry.

In counter-only mode the header for fixed-size versions 2–26 also carries
cycle and event counts.
The minimum size in bytes is 18 plus four per slot, two per cycle and
five per event. Ordered storage also needs at least one two-byte origin
header and two (v9, v11, v13, v15, v17) or three (v10, v12, v14, v16, v18) bytes per slot.
Add the declared frame section in v11–v18. For v19 and v20 apply these
rules to the configured base version, then add the candidate section.
For v21 and v22 add the external section to the selected v9–v20 layout.
For v23 and v24 add two bytes per event to the selected v9–v22 layout.
For v25 and v26 add three or five bytes per capacity slot to v9–v24.
The state owner checks the exact sections.
For nonzero slots, provide a valid image and give Dem exclusive access.
It checks the envelope, slots and padding and preserves the other bytes.
An invalid shared image blocks counter recovery until the state owner
repairs it. Dem does not interpret, migrate or initialize that state.

Native status can run in RAM without a block. Persistent profiles
share the v2 prefix for cycle qualification, event ID, status, previous
failed cycles and effective threshold. Select v2–v5 by the last enabled
section or opt into v9–v26 for ordered entries.

| DMC | Additional state in the block |
| --- | --- |
| v3 | One byte per first-write DTC |
| v4 | One extra byte per event for pending after aging and two per aging rule for phase and count |
| v5 | Two bytes per indicator binding for failed and healing cycles |
| v9 | After optional aging and ordinary lamps, two bytes per origin plus two per capacity slot |
| v10 | Same sections as v9 with one more byte per capacity slot |
| v11 | v9 sections followed by frame validity and payload |
| v12 | v10 sections followed by frame validity and payload |
| v13 | v9 sections followed by record counts and reserved frame data |
| v14 | v10 sections followed by record counts and reserved frame data |
| v15 | v9 sections followed by counts, configured validity flags and data |
| v16 | v10 sections followed by counts, configured validity flags and data |
| v17 | v15 with FDC cycle state between validity flags and data |
| v18 | v16 with FDC cycle state between validity flags and data |
| v19 | Odd v9–v17 base followed by event candidates |
| v20 | Even v10–v18 base followed by event candidates |
| v21 | Odd v9–v19 base followed by external records |
| v22 | Even v10–v20 base followed by external records |
| v23 | Odd v9–v21 base followed by FDC peaks |
| v24 | Even v10–v22 base followed by FDC peaks |
| v25 | Odd v9–v23 base followed by operation cycle counts |
| v26 | Even v10–v24 base followed by operation cycle counts |

In v25 and v26 append one row per capacity slot in origin and slot
order after all other sections, before padding and CRC. Store cycles
since last failure, cycles since first failure and failed cycles.
When enabled, append the two tested counts in last, first order.
Empty rows must be zero. No count may exceed cycles since first
failure. Each tested count is bounded by its elapsed count and tested
cycles since first failure. Failed cycles cannot exceed tested cycles
since first failure. A violation invalidates the entire image.

An immediate first write starts the new row at zero. Compaction moves
each surviving key with its saved counts. Later live changes wait for
shutdown. Write failures use the existing block rollback and retry paths.

In v23 and v24 append the cycle peak followed by the peak since clear
for each event in table order, before padding and CRC. A pair such as
`2A 7E` means 42 and 126. Require `0 <= cycle <= since clear <= 127`.
The state owner rejects the entire block if any pair is invalid, even
with a correct CRC. A counter-only client preserves the pairs as opaque
data.

In v21 and v22 append one validity byte per external record in table
order, one FDC gate byte per DTC in index order, then the external byte
pool in offset order. Flags and gates are 0 or 1. A valid sample needs
a resident owner and may be all zero. An absent sample requires zero
bytes. A set gate needs an FDC record but may survive a clear or
displacement. A gate alone cannot justify admission. For example, a
v20 record of 142 bytes with two external records, four DTCs and four
external bytes becomes a 152-byte v22 record including the same CRC
field. No internal element is copied into this section.

In v19 and v20 the base determines all preceding sections. For example,
a v9 base keeps captured records in RAM even when candidates persist.
Before padding and CRC, each selected EventId has a one-byte flag and
one frame in reader order. A flag of 1 permits any payload, including
all zeros. A flag of 0 requires all zeros. Gaps are legal. Other flags,
too many occupied rows or an incompatible layout invalidate the block.
Changing the layout requires explicit initialization or external migration.

In v17 and v18 write one extra byte per DTC in index order. A value of 1
means the DTC has sampled an FDC record in the current operation cycle.
It can outlive a released entry. Only a DTC with an FDC record may set
this byte. A value above 1 invalidates the block. Four DTCs,
four configured records and 19 data bytes require 31 snapshot bytes.

In v15 and v16 write a count per DTC, one validity byte per configured
record in table order, then the reserved data pool. A configured count
equals the sum of its flags, each 0 or 1. A flag of 0 requires a zero
slot. Calculated DTCs keep their populated prefix and zero tail.
A count mismatch or data without a resident owner invalidates the image.
No automatic migration is performed.

In v13 and v14 the count byte replaces the validity byte. For each DTC
store the used prefix in record order, followed by zeroes up to its
configured capacity. The count must fit the limit. A nonzero count
requires a configured resident. Reject any nonzero unused byte, even
with a valid CRC. The occurrence counter remains independent. Its CDTC
policy never filters the testFailed edges used for snapshots.

After all origins, v11 and v12 store one byte per DTC in table order,
then the packed data in freeze element offset order. A flag of 1 requires
a configured, resident owner. A flag of 0 requires all of that DTC's
bytes to be zero. No other flag is valid. A valid all-zero sample is
distinct from an absent one. Validate the entire block before restoring
any sample. The record length includes the CRC and excludes padding.

For v9 follow the order of `Aosar_DemMemories`, starting with
primary memory. Each origin begins with an occupied count and an overflow
byte (0 or 1). Write exactly `Capacity` little-endian 16-bit
values. Each occupied value is the index in `Aosar_DemDtcs`
plus one. Zero every unused slot. For example, two occupied slots with
indices 1 then 0 and no overflow encode as `02 00 02 00 01 00`.
In v10 each key is immediately followed by its count. Counts 3 and 1
in the same example give `02 00 02 00 03 01 00 01`. All three bytes
of an unused slot must be zero. A resident count of zero invalidates
the block. Pad with zeros before the final four CRC bytes. Existing
v9 and v10 builds keep their original formats. Changing versions requires a new
layout ID and external migration or an intentional reset.

Check count, origin, mapping, duplicates, unused slots and agreement
with the trigger, aging phase and event history before restoring any
counter. An origin that can hold all mapped codes cannot have overflow.
Even after overflow, a failed member with pending cleared cannot
justify a resident entry on its own. Another member or an FDC trigger
can bring the code back.
A failed read or an invalid record resets all origins together. A failed
write retains the complete frozen image for an explicit shutdown retry.

Omit absent sections. Without aging, v5 and v9–v26 use five-byte event
rows. Dem reconstructs automatic WIR from the counters on startup.
In v5 partial activation requires pending status. A lamp that stays on
after pending clears must have started healing. Ordered storage also allows
displacement in the same origin to clear pending independently. A contradiction resets the
whole record and schedules a repair even when the CRC is correct.
A first failure, confirmation or FDC trigger adds only the selected
DTC's changes to the current RAM image. Dem starts with a valid restored
image or the defaults after repair or explicit initialization. Each
successful write advances that baseline. A failed first write restores
the previous RAM image for other DTCs. Shutdown saves the accumulated
changes. Versions 6–8 require a separate state owner.

## Evidence and limits

The [RAM](../tests/integration/dem_memory.cmake) and
[ordered storage](../tests/integration/dem_entries.cmake) suites check
live data, a 255-byte record, malformed layouts and unchanged outputs.
In a separate C99 check, eight configurator development ECUs used
temporary extended tables and their original v9 images. The probe
checked 26 resident event handles, absent entries and shutdown without
extra writes. Native and Generic builds accepted the corrected tables.
Direct generator output for these records remains pending.

Counter-only regressions flip each bit separately in 32-byte v1,
72-byte v3, 80-byte v9–v12, 84-byte v13–v16, 88-byte v17–v20,
92-byte v21–v22, 106-byte v23–v24, 112-byte v25 and 116-byte v26 blocks. A 99991 µs task
checks both timer directions through tick 36004 at the 3600 s limit
and one microsecond below it.

The [status regression](../tests/integration/dem_status.cmake) exercises
cycle graphs, sparse IDs, combined DTCs, repeated shutdown failure, DET,
invalid records with a recomputed CRC and target-only header changes.
Separate C99 applications used the configurator's `dem-cycles`, `dem-state`,
`dem-immediate`, `dem-confirmed`, `dem-fdc` and `dem-mixed-can` outputs.
Across processes the first bus-off write preserved the prior Com state.
Shutdown saved both. Of six v2/v3 images, four held a legacy WIR
request on event 65535. At shutdown only its status byte (`0xAF` to
`0x2F`) and the CRC changed. The other two needed no write. The
configurator's status reader also accepted a fresh event with an
external request, saved as `0x50` while its live status was `0xD0`.

The [memory regression](../tests/integration/dem_memory.cmake) exercises
one, two and 255 slots, all three displacement policies and a 256th
mapped primary code. It checks a shared code, an independent user
origin, interleaved reports on both bus profiles, aging and full
versus single clear. It also checks that a second failure following
displacement cannot light a two-cycle lamp in the same cycle.
The policy tests also replay 20736 v4 and 65536 v5 report sequences
and scheduling combinations, comparing the full image and restart.

The [occurrence regression](../tests/integration/dem_occurrence.cmake)
checks both policies, shared and independent entries, early reports, clear,
aging, displacement, repeated edges, saturation, saved-slot isolation,
failed writes and malformed images with valid CRCs. The four
[directly generated cases](#occurrence-counters) passed native checks
and Generic builds. Regeneration reproduced all 40 Dem files. A C99
host probe reproduced each 128-byte image and restored it in a new
process without an extra write. Eight more cases used the original
preview policies with directly generated tables and fresh layout IDs.
They passed native and Generic builds. The host probe checked 25 resident
event handles after restoring counts from 253 to 255. Target persistence
remains open.
A separate compatibility run used 20 generated v9 images, read 61
resident event handles and shut down without an additional write.

The [v9 regression](../tests/integration/dem_entries.cmake) checks
replacement after restart, repeated and overlapping failures, three
policies, sparse keys 256 and 257, an FDC-only entry, aging release,
a failed shutdown write and invalid images with a recomputed CRC.
With no persistent counters, it also varies early member order,
repeated rises and FDC crossings with DET both off and on.
For integration, copies of the configurator's `dem-state`,
`dem-aging-shutdown` and `dem-indicators-deferred`
tables were paired with `comm` and adapted to v9. A separate C99
application checked occupancy, overflow and unchanged second shutdown
across 54000 steps per variant with one and two primary slots. All
six variants also built with Generic. An independent 65535-row DTC
table used a 64-byte record with no counter slots or padding. Its last
two keys (65534 and 65535) survived restart. Clearing the user code
preserved the primary entry. These are adapted inputs.

A separate C99 application checked explicit initialization with those six
adapted inputs, the three original Dem tables paired with `comm` and
the complete `dem-mixed-can`, `dem-aging-can` and `dem-indicators-can`
ECUs. Each passed native and Generic builds. Four host runs per input
covered completion by NvM, by Dem, at shutdown and with a new fault.
The first three produced the same bytes as a clean startup. The fourth
preserved the new fault across restart.

The configurator development build (`0.1.0-dev`, `--dem-entries`) supplied
eight more v9 samples for Classic `b46cc95`. Each used the generated Dem
tables unchanged. Six 80-byte images cover NONE, FULL and PRIO_OCC in
primary and user memory. Two 128-byte images cover aging and ordinary
indicators with no counter slots. Layout IDs and CRCs matched. The C99
application restored each image without rewriting it and repeated all
four initialization checks. Native and Generic builds passed. These
samples cover shutdown storage only.

For a second run, independent copies of the same eight ECUs added a
sorted first-write list and a new layout ID. The C99 application
checked rejection of the old layout, first admission, isolation of a
deferred neighbor, capacity decisions and restart on native builds.
Generic compiled the same tables. In the two zero-counter examples
event 65535 requires monitor data, so standard reporting rejects it.
The other six exercise the same UDS code in separate origins.
Direct generation of the combined policy still needs verification.

In copies of the configurator's `dem-aging` and `dem-indicators`
packages paired with `comm`, native and Generic checks accept three
primary slots, reject two and one with state storage, then accept
three again. Volatile copies without the block or immediate list
exercise one and two slots. A C99 application reopens four existing
v4/v5 CAN images with one primary entry and no extra write.

The [policy regression](../tests/integration/dem_policy.cmake) checks
v4 and v5 with thresholds 1 and 255, same-cycle reports, healing, WIR,
independent memories, invalid records and target-only policy changes.
The status suite also checks 59049 five-action sequences, eight pending
read and shutdown combinations, and FDC class indices 255, 256 and 65534.
Separate C99 probes used generated aging, indicator, shutdown-only,
relaxed, confirmed and FDC configurations. Four mixed CAN v4/v5 images
survived restart without a write. Event 65535 read back as `0x2F` in
v4 and `0xAF` in v5 with an active automatic request. The configurator's
reader also resumed a v4 record aged by Classic and a v5 record with
one healing cycle left. Both matched the reference bytes. The v4 input
already carried event status for a reporting type that requires monitor
data and remains outside this API.

The [C99 application](../tests/integration/dem/native/test_dem.c) checks
independent fixed records, read failure, CRC and slot rejection, signed
limits and two failed writes before a successful retry. Com timeout and
CanSM bus-off reports use shared and separate event IDs on Classical CAN
and CAN FD. Both use the three-byte Command payload. A [second
application](../tests/integration/dem/native/test_monitor.c) links without
a backend for a shared block with zero slots, then runs without class
tables and finally without a block. Event 65535 still qualifies. A missing
FDC leaves the caller's output unchanged.

Separate native and Generic runs used copies of generated ECUs. Fixed
images covered DMC versions 1–8 from `dem-nvm` through `dem-obd-separation`.
The host probe independently checked the CRC, repeated write failures,
counter readback and preservation of opaque bytes. A `classic-dem-immediate`
variant disabled counter storage while retaining the shared state block.
Counter-only writes matched ten reference images byte for byte across
versions 1–8, including the CRC and untouched extensions.
The host exposes `Dem_GetFaultDetectionCounter` directly for testing. RTE integration
under SWS_Dem_00203 remains open.

The [R26-11 Dem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf)
and [NvM](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NVRAMManager.pdf)
specifications extend beyond this serial profile. Multiple Dcm clients,
additional external reader signatures, physical lamps,
SHORT and ON_DEMAND modes, OBD
MIL, migration, storage conditions with NvM, FiM, multiple
blocks, MemIf, real media, power interruption and concurrency still
need implementation or target evidence.
