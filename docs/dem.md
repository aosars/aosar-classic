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

Link the application with `AOSAR::Host`. It brings in `AOSAR::Dem` and,
when both storage files exist, `AOSAR::NvM`. Remove competing Dem and NvM
headers and service definitions. An application already linking its own
generated table objects may keep them. The fallback archive resolves only
missing definitions. Plain Dem examples need a communication ECU around
them. The [regression](../tests/integration/dem.cmake) uses the host ECU.

- Use nonzero, ascending `uint16` event IDs. Lookup accepts gaps. Class
  indices are zero-based within the algorithm. Monitor-internal events
  use 65535 and take only final results. Events requiring monitor data
  may coexist in the table but cannot use `Dem_SetEventStatus`.
- Com deadline and CanSM bus-off references select standard BSW events
  with counter or time debouncing. Zero means unbound. A shared event
  accumulates reports from both paths. Never use an event ID as a row.
- Each stored event needs one slot in increasing ID order with the
  matching event index. Without either storage file the host profile is
  volatile, even when a class requests storage. Supply the pair for any
  persistence claim. The checker rejects a lone file or mismatched slots.
- A shared state block may have zero counter slots. Omit the slots array.
  In this case Dem requires no backend and performs no block I/O. The state
  owner handles storage. The checker rejects any event that still requests
  counter storage. A counter-only block must have at least one slot.
- The native checker validates compiled tables. Generic also checks types,
  sizes, task period, layout ID, block dimensions and `CANSM_DEM_SUPPORT`
  against the native build. Target-only changes inside C initializers
  still require target validation.
  Enable development reports with `AOSAR_DEM_DEV_ERROR_DETECT` and
  `AOSAR_NVM_DEV_ERROR_DETECT`. Both default to off. ECU headers must
  preserve these settings.

## Run the services

Serialize API calls, scheduling and I/O. For stored counters, supply both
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
4. Stop producers and call `Dem_Shutdown()`. For stored counters, check
   `NvM_GetErrorStatus` for the block. Retry shutdown on write failure
   before a new startup. The stored counters stay frozen. Unchanged valid
   images skip the write. Use PreInit and Init again for a simulated restart.

## Whole-block boundary

[NvM](../bsw/memory/NvM/src/NvM.c) queues one permanent-block request.
Use a null data pointer. The request remains pending until
`NvM_MainFunction()` executes the synchronous backend once. The serial
[Dem binding](../bsw/system/Dem/src/Dem_Storage.c) services its own job
once during startup or shutdown and checks completion. A busy block
rejects another request. Temporary RAM, multiple blocks, MemIf and
independent target scheduling remain open.

The configurator's DMC format uses little-endian integers. Version 1 has
a ten-byte header (magic, version, layout ID, slot count), four bytes per
slot (ID and signed counter), zero padding and a trailing CRC-32/ISO-HDLC.
Validate the entire image before restoring any value. A failed read or
invalid counter-only image starts all stored counters at zero and schedules
repair at shutdown. A failed write keeps the frozen image for retry.

For fixed-size versions 2–8, the header also carries cycle and event counts.
The minimum size in bytes is 18 plus four per slot, two per cycle and
five per event. The state owner checks any version-specific extension.
For nonzero slots, provide a valid image and give Dem exclusive access.
It checks the envelope, slots and padding and preserves the other bytes.
An invalid shared image blocks counter recovery until the state owner
repairs it. Dem does not interpret, migrate or initialize that state.

## Evidence and limits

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
DTC semantics remain open. The host exposes
`Dem_GetFaultDetectionCounter` directly for testing. RTE integration
under SWS_Dem_00203 remains open.

The [R26-11 Dem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf)
and [NvM](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NVRAMManager.pdf)
specifications cover more than this host profile. Operation cycles,
UDS and OBD state, DTC memory, enable conditions, monitor-data APIs,
FiM, real nonvolatile media, power interruption and concurrency still
need implementation or target evidence.
