<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)"
            srcset="docs/assets/aosar-classic-dark.svg">
    <img src="docs/assets/aosar-classic-color.svg"
         alt="AOSAR Classic" width="420">
  </picture>
</h1>

<p align="center">Automotive Open Software Architecture</p>

[![CI][host-badge]][host-workflow]
[![BSW line coverage][coverage-badge]][coverage-report]
[![Version][version-badge]](CHANGELOG.md)
[![MPL-2.0 / commercial · Apache-2.0][license-badge]](LICENSE)
[![AUTOSAR CP R26-11][cp-badge]](docs/architecture.md)
[![C11 · C99 API][c-badge]](docs/c-coding-standard.md)
[![CMake 3.25+][cmake-badge]](CMakePresets.json)
[![Windows · Linux][platform-badge]](.github/workflows/host.yml)

English | [简体中文](README.zh-CN.md) | [Documentation](https://docs.aosar.org/aosar-classic/)

AOSAR Classic provides automotive basic software (BSW) for
[AOSAR](https://github.com/aosars/aosar). The host example sends and receives
Classical CAN and CAN FD frames through Com, PduR, LSduR and CanIf.

## Getting started

Use CMake 3.25+, Ninja and a C11 compiler. On Windows, use Visual Studio
Developer PowerShell. On Linux, use GCC or Clang. From the repository root,
initialize the dependencies, then build and test the host example.

```sh
git submodule update --init --recursive
cmake --workflow --preset host-debug
```

Recursive initialization fetches CMock and its Unity and CException submodules.
Host tests build Unity from `tests/vendor/cmock/vendor/unity`.

On Linux or WSL with Clang 18, LLVM 18, the Clang runtime and GNU ld.bfd, run
`cmake --workflow --preset host-coverage`. Find HTML and LCOV reports in
`.build/Linux/host-coverage/report/`.

## Documentation

- [Architecture](docs/architecture.md) · [BSW modules](bsw/README.md) ·
  [Module matrix](docs/classic-modules.md) · [Roadmap](docs/roadmap.md)
- [Reception](docs/rx-contract.md) · [Transmission](docs/tx-contract.md) ·
  [ECU configuration](config/README.md) · [AOSAR Configurator][configurator]
- [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md)

## License

Check the [license guide](LICENSE) and each file header.

- **Core software** — Files marked `MPL-2.0 OR LicenseRef-AOSAR-Commercial`
  are available under [MPL-2.0](LICENSES/MPL-2.0.txt), including for commercial
  use, or under a [written commercial agreement][commercial] covering the
  file and intended use. Downloading grants no commercial exception.
- **Other project materials** — Handwritten `config/` examples, tests, build
  scripts, `adapters/host/MemMap.h.in` and documentation remain under
  [Apache-2.0](LICENSES/Apache-2.0.txt) unless marked otherwise. Third-party
  materials and submodules retain their own terms.

This transition covers 70 C sources and headers in `bsw/` (including module
configuration headers) and 12 in `adapters/`. Earlier Apache-2.0 grants remain
in effect. When distributing executables under MPL, tell recipients how to
obtain all matching covered sources including changes in a timely manner.
Keep applicable notices and follow MPL Section 3.

Copyright 2026 AOSAR.

[host-badge]: https://github.com/aosars/aosar-classic/actions/workflows/host.yml/badge.svg
[host-workflow]: https://github.com/aosars/aosar-classic/actions/workflows/host.yml
[coverage-badge]: https://docs.aosar.org/aosar-classic/coverage.svg
[coverage-report]: https://docs.aosar.org/aosar-classic/coverage/
[version-badge]: https://img.shields.io/badge/version-dev-3156a3
[license-badge]: https://img.shields.io/badge/core-MPL--2.0%20%2F%20commercial-blue
[cp-badge]: https://img.shields.io/badge/AUTOSAR%20CP-R26--11-3156a3
[c-badge]: https://img.shields.io/badge/C11-C99%20API-00599C
[cmake-badge]: https://img.shields.io/badge/CMake-3.25%2B-064F8C
[platform-badge]: https://img.shields.io/badge/Windows%20%7C%20Linux-475569

[configurator]: https://github.com/aosars/aosar-configurator
[commercial]: LICENSES/LicenseRef-AOSAR-Commercial.txt
