# Working on AOSAR Classic

Preserve unrelated changes, including staged files.
Commit, push, tag or trigger remote workflows only when requested.
Keep suspected vulnerabilities private. Refer the user to
[SECURITY.md](SECURITY.md) and get approval before sending any report.

## Changing BSW behavior

Before editing an interface or ECU configuration, identify the applicable
AUTOSAR CP R26-11 requirements, configuration limits and acceptance cases.
Use the [matrix](docs/bsw-requirements.csv) to find related code and tests.
Check each affected clause before claiming coverage. A group test may
exercise only rejection. Record deviations and unverified assumptions.

- For routing, trace the [Rx](docs/rx-contract.md) or [Tx](docs/tx-contract.md)
  path across each module. Use the callee's handle, even when table indices
  happen to match. For [Com timing](docs/com-tx-timing.md), account for a
  confirmation arriving before the transmit call returns.
- Keep portable code in `bsw/` and host bindings in `adapters/host/`. The
  [ECU tables](config/README.md) in `config/host/` and `config/host-three/`
  are handwritten. For layout changes, check both profiles against the
  [configuration rules](docs/bsw-configuration.md) and review
  [the validator](config/check_config.c).
- Follow the [C](docs/c-coding-standard.md) and
  [comment](docs/c-comment-standard.md) standards. Keep public headers
  self-contained and compatible with strict C99. Use restricted C11 for
  internals and English for comments. Preserve bounds checks and runtime
  error reporting when development error detection is off.
- Add or extend tests in `tests/unit/`, `tests/integration/` or
  `tests/acceptance/`. Check outputs and state on success and rejection.
  Verify registration in [CTest](tests/CMakeLists.txt) for the affected ECU.
  The [RX-01 to RX-08 cases](tests/acceptance/CMakeLists.txt) run with
  `config/host/` and with compatible external ECUs that explicitly enable
  `AOSAR_TEST_REFERENCE_RX`.

## Code Review Rules

- Flag regressions against applicable AUTOSAR CP R26-11 requirements or
  documented contracts. Cite the clause or contract and identify the
  affected ECU profile. Account for documented limits and deviations.
- Check both host profiles for incorrect handle mappings, out-of-bounds
  access and use of borrowed buffers after return. Flag runtime checks
  lost when development error detection is disabled.
- Trace state changes through rejection, retry and recovery. Check that
  an inline Tx confirmation cannot be overwritten on return or processed
  twice.

Report actionable findings introduced by the change, including P2 where
supported. Assign priority by impact. Point to the changed lines and explain
the trigger and observable consequence. Leave formatting and lint to CI.

## Documentation and contributions

- Update English and `*.zh-CN.md` documentation together. Keep this file
  English-only. For docs-only changes, check links, commands and agreement
  between editions.
- When requirement status or evidence changes, reconcile the CSV with
  the [English](docs/bsw-requirements.md) and
  [Chinese](docs/bsw-requirements.zh-CN.md) summaries.
- Follow [CONTRIBUTING.md](CONTRIBUTING.md) for PRs and releases. Keep
  vendor SDKs, MCAL sources and proprietary material outside the repository.

## Verification

For code, tests or build changes, use the [host prerequisites](README.md).
From the repository root, initialize missing submodules with
`git submodule update --init --recursive`. Run the default ECU with
development error detection off and on, then the alternate ECU.

```sh
cmake --workflow --preset host-debug
cmake --workflow --preset host-debug-det
cmake --workflow --preset host-three
```

For public API, configuration or linkage changes, also test the external
consumer as in [CI](.github/workflows/host.yml).

```sh
cmake -S tests/consumer -B .build/consumer -G Ninja
cmake --build .build/consumer
ctest --test-dir .build/consumer --output-on-failure --no-tests=error
```

Report the platform, checks run, failures and any gaps. Serial host tests
with simulated CAN cannot establish MCU timing, concurrency, AUTOSAR
conformance or functional safety certification.
