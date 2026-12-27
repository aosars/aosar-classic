<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)"
            srcset="docs/assets/aosar-classic-dark.svg">
    <img src="docs/assets/aosar-classic-color.svg"
         alt="AOSAR Classic" width="420">
  </picture>
</h1>

<p align="center">Automotive Open Software Architecture（汽车开放软件架构）</p>

[![CI][host-badge]][host-workflow]
[![BSW 行覆盖率][coverage-badge]][coverage-report]
[![版本][version-badge]](CHANGELOG.zh-CN.md)
[![MPL-2.0 / 商业授权 · Apache-2.0][license-badge]](LICENSE)
[![AUTOSAR CP R26-11][cp-badge]](docs/architecture.zh-CN.md)
[![C11 · C99 API][c-badge]](docs/c-coding-standard.zh-CN.md)
[![CMake 3.25+][cmake-badge]](CMakePresets.json)
[![Windows · Linux][platform-badge]](.github/workflows/host.yml)

[English](README.md) | 简体中文 | [文档站](https://docs.aosar.org/aosar-classic/zh/)

AOSAR Classic 是 [AOSAR](https://github.com/aosars/aosar/blob/main/README.zh-CN.md)
的汽车基础软件（BSW）。主机示例通过 Com、PduR、LSduR 和 CanIf
收发经典 CAN 和 CAN FD 帧。

## 快速开始

需要 CMake 3.25+、Ninja 和 C11 编译器。Windows 使用 Visual Studio 开发者 PowerShell，
Linux 使用 GCC 或 Clang。在仓库根目录运行以下命令，初始化依赖并构建、测试主机示例。

```sh
git submodule update --init --recursive
cmake --workflow --preset host-debug
```

递归初始化会检出 CMock 及其子模块 Unity 和 CException。
当前主机测试从 `tests/vendor/cmock/vendor/unity` 构建 Unity。

Linux 和 WSL 安装 Clang 18、LLVM 18、对应的编译器运行库和 GNU ld.bfd 后，
运行 `cmake --workflow --preset host-coverage`。
HTML 和 LCOV 报告位于 `.build/Linux/host-coverage/report/`。

## 文档

- [架构](docs/architecture.zh-CN.md) · [BSW 模块](bsw/README.zh-CN.md) ·
  [模块开发矩阵](docs/classic-modules.zh-CN.md) · [路线图](docs/roadmap.zh-CN.md)
- [接收契约](docs/rx-contract.zh-CN.md) · [发送契约](docs/tx-contract.zh-CN.md) ·
  [ECU 配置](config/README.zh-CN.md) · [AOSAR Configurator][configurator]
- [贡献指南](CONTRIBUTING.zh-CN.md) · [更新日志](CHANGELOG.zh-CN.md)

## 许可证

请按[许可说明](LICENSE)和文件头选择适用条款。

- **核心代码**　标有 `MPL-2.0 OR LicenseRef-AOSAR-Commercial` 的文件可按
  [MPL-2.0](LICENSES/MPL-2.0.txt) 使用，包括商用。也可按覆盖该文件和用途的
  [书面商业协议](LICENSES/LicenseRef-AOSAR-Commercial.txt)使用。下载代码不授予商业例外。
- **其他自有材料**　除另有标注外，`config/` 中的手写配置、测试、构建脚本、
  `adapters/host/MemMap.h.in` 和文档继续采用 [Apache-2.0](LICENSES/Apache-2.0.txt)。
  第三方材料与子模块遵循各自条款。

本次切换覆盖 `bsw/` 的 70 个和 `adapters/` 的 12 个 C 源文件与头文件，包括
`bsw/` 内的模块配置头。先前按 Apache-2.0 取得的权利继续有效。
按 MPL 分发二进制时，须告知接收者如何及时取得对应版本的全部受覆盖源码及修改，
保留适用声明，遵守 MPL 第 3 节。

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

[configurator]: https://github.com/aosars/aosar-configurator/blob/main/README.zh-CN.md
