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
  use 65535 and take final results. With immediate storage they also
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
2. Call `Dem_SetEventStatus` with PASSED, FAILED, PREPASSED or PREFAILED.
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
nonrecoverable failure suppresses a pass until restart. WIR here reflects
only external requests. Reassert them after initialization (R26-11 Dem
§7.7.9.2). Native status keeps these requests in RAM and omits bit 7
from both first writes and shutdown. It checks the original CRC before
ignoring a legacy WIR bit. All other status and counter checks still
apply. Use the symbolic `DEM_E_NO_FDC_AVAILABLE` and
rebuild callers. Its R26-11 value is `0x0E` (previously `2`).

Client 0 selects a UDS value in primary memory (origin 1) or user memory
(`0x100 + identifier`). Query the combined status and availability mask
for that origin. Two memories may contain the same number. With combination
enabled, clearing the selected DTC resets every linked event. Select
`0xFFFFFF` to clear all DTCs in one memory. Poll `Dem_ClearDTC` after the
main function completes the request. Completion refers to RAM. Shutdown
commits deferred changes. The host has no entry displacement or snapshot
allocator.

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

In counter-only mode the header for fixed-size versions 2–8 also carries
cycle and event counts.
The minimum size in bytes is 18 plus four per slot, two per cycle and
five per event. The state owner checks any version-specific extension.
For nonzero slots, provide a valid image and give Dem exclusive access.
It checks the envelope, slots and padding and preserves the other bytes.
An invalid shared image blocks counter recovery until the state owner
repairs it. Dem does not interpret, migrate or initialize that state.

Native status can run in RAM without a block. For persistence, use DMC
v2 or v3. Both include qualification, event ID, status, previous failed
cycles and the effective threshold. Version 3 adds one byte per configured
immediate DTC. An invalid image resets the whole record and schedules a
repair. A first failure, confirmation or FDC trigger writes only the
selected DTC's changes into the last committed image. A failed write
restores that image for other DTCs. Shutdown retries the accumulated
changes. Later formats require a separate state owner.

## Evidence and limits

Counter-only regressions flip each bit separately in 32-byte v1 and
72-byte v3 blocks. A 99991 µs task checks both timer directions through
tick 36004 at the 3600 s limit and one microsecond below it.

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
aging, OBD, migration, enable conditions, monitor data, FiM, multiple
blocks, MemIf, real media, power interruption and concurrency still
need implementation or target evidence.
