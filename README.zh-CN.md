<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/aosar-classic-dark.svg">
    <img src="docs/assets/aosar-classic-color.svg" alt="AOSAR Classic" width="420">
  </picture>
</h1>

<p align="center">Automotive Open Software Architecture（汽车开放软件架构）</p>

[![CI][host-badge]][host-workflow]
[![覆盖率][coverage-badge]][coverage-workflow]
[![版本][version-badge]](CHANGELOG.zh-CN.md)
[![Apache-2.0][license-badge]](LICENSE)
[![AUTOSAR CP R26-11][cp-badge]](docs/architecture.zh-CN.md)
[![C11 · C99 API][c-badge]](docs/c-coding-standard.zh-CN.md)
[![CMake 3.25+][cmake-badge]](CMakePresets.json)
[![Windows · Linux][platform-badge]](.github/workflows/host.yml)

[English](README.md) | 简体中文

AOSAR Classic 是 [AOSAR](https://github.com/aosars/aosar/blob/main/README.zh-CN.md)
的汽车基础软件（BSW）。主机示例通过 Com、PduR、LSduR 和 CanIf
接收经典 CAN 帧，发送经典 CAN 和 CAN FD 帧。

## 快速开始

需要 CMake 3.25+、Ninja 和 C11 编译器。Windows 使用 Visual Studio 开发者 PowerShell，
Linux 使用 GCC 或 Clang。在仓库根目录运行以下命令，初始化依赖并构建、测试主机示例。

```sh
git submodule update --init --recursive
cmake --workflow --preset host-debug
```

Linux 和 WSL 安装 Clang 18、LLVM 18 和对应的编译器运行库后，
运行 `cmake --workflow --preset host-coverage`。
HTML 和 LCOV 报告位于 `.build/Linux/host-coverage/report/`。

## 文档

- [架构](docs/architecture.zh-CN.md) · [BSW 模块](bsw/README.zh-CN.md) · [路线图](docs/roadmap.zh-CN.md)
- [接收契约](docs/rx-contract.zh-CN.md) · [发送契约](docs/tx-contract.zh-CN.md) ·
  [ECU 配置](config/README.zh-CN.md)
- [贡献指南](CONTRIBUTING.zh-CN.md) · [更新日志](CHANGELOG.zh-CN.md)

## 许可证

AOSAR 自有代码和文档采用 [Apache-2.0](LICENSE)。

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
