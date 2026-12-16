<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/aosar-classic-dark.svg">
    <img src="docs/assets/aosar-classic-color.svg" alt="AOSAR Classic" width="420">
  </picture>
</h1>

<p align="center">Automotive Open Software Architecture</p>

[![CI][host-badge]][host-workflow]
[![Coverage][coverage-badge]][coverage-workflow]
[![Version][version-badge]](CHANGELOG.md)
[![Apache-2.0][license-badge]](LICENSE)
[![AUTOSAR CP R26-11][cp-badge]](docs/architecture.md)
[![C11 · C99 API][c-badge]](docs/c-coding-standard.md)
[![CMake 3.25+][cmake-badge]](CMakePresets.json)
[![Windows · Linux][platform-badge]](.github/workflows/host.yml)

English | [简体中文](README.zh-CN.md)

AOSAR Classic provides automotive basic software (BSW) for
[AOSAR](https://github.com/aosars/aosar). The host example routes frames from a
simulated CAN driver through CanIf → LSduR → PduR to Com. Applications can read
the signals as soon as reception returns.

## Getting started

Use CMake 3.25+, Ninja and a C11 compiler. On Windows, use Visual Studio Developer
PowerShell. On Linux, use GCC or Clang. From the repository root, initialize the
dependencies, then build and test the host example.

```sh
git submodule update --init --recursive
cmake --workflow --preset host-debug
```

On Linux or WSL with Clang 18, LLVM 18 and the Clang runtime, run
`cmake --workflow --preset host-coverage`. Find HTML and LCOV reports in
`.build/Linux/host-coverage/report/`.

## Documentation

- [Architecture](docs/architecture.md) · [BSW modules](bsw/README.md) · [Roadmap](docs/roadmap.md)
- [Host receive contract](docs/rx-contract.md) · [Configuration design](config/README.md)
- [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md)

## License

AOSAR-owned code and documentation use [Apache-2.0](LICENSE).

Copyright 2026 AOSAR.

[host-badge]: https://github.com/aosars/aosar-classic/actions/workflows/host.yml/badge.svg?branch=main&event=push
[host-workflow]: https://github.com/aosars/aosar-classic/actions/workflows/host.yml
[coverage-badge]: https://github.com/aosars/aosar-classic/actions/workflows/coverage.yml/badge.svg?branch=main&event=push
[coverage-workflow]: https://github.com/aosars/aosar-classic/actions/workflows/coverage.yml
[version-badge]: https://img.shields.io/badge/version-dev-3156a3
[license-badge]: https://img.shields.io/badge/Apache--2.0-blue
[cp-badge]: https://img.shields.io/badge/AUTOSAR%20CP-R26--11-3156a3
[c-badge]: https://img.shields.io/badge/C11-C99%20API-00599C
[cmake-badge]: https://img.shields.io/badge/CMake-3.25%2B-064F8C
[platform-badge]: https://img.shields.io/badge/Windows%20%7C%20Linux-475569
