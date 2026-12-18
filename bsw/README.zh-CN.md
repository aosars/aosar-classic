# 可移植 BSW 与模块设计模板

[English](README.md) | 简体中文 | [架构](../docs/architecture.zh-CN.md) | [主机接收契约](../docs/rx-contract.zh-CN.md)

通过 `add_subdirectory()` 引入 Classic 根目录，链接所需目标。
`AOSAR::Types` 提供[公共基础类型](../docs/foundation-types.zh-CN.md)。
`AOSAR::Det` 实现 [Det 服务](system/Det/include/Det.h)，
`AOSAR::SchM` 导出 [SchM 接口](system/SchM/include/SchM_Com.h)。
串行主机通过 `AOSAR::Host` 绑定 `RxSignal` 和 `TxIPdu` 独占区和[只读配置表](../config/README.zh-CN.md#只读接收配置表)。

| CMake 目标 | 公共接口 | 只读配置 |
| --- | --- | --- |
| `AOSAR::CanIf` | [`CanIf.h`][canif] | [Rx][canif-cfg] / [Tx][canif-tx] |
| `AOSAR::LSduR` | [`LSduR.h`][lsdur] | [Rx][lsdur-cfg] / [Tx][lsdur-tx] |
| `AOSAR::PduR` | [`PduR.h`][pdur] | [Rx][pdur-cfg] / [Tx][pdur-tx] |
| `AOSAR::Com` | [`Com.h`][com] | [Rx][com-cfg] / [Tx][com-tx] |
| `AOSAR::CanSM` | [`CanSM.h`][cansm] | [CanSM_Cfg.h][sm-cfg] |
| `AOSAR::Nm` | [`Nm.h`][nm] | [Nm_Cfg.c][nm-cfg] |
| `AOSAR::CanNm` | [`CanNm.h`][cannm] | [Nm_Cfg.c][nm-cfg] |
| `AOSAR::OsekNm` | [`OsekNm.h`][oseknm] | [Nm_Cfg.c][nm-cfg] |

路由模块在 [`PduR_Com.h`](communication/PduR/include/PduR_Com.h) 和
[`LSduR_PduR.h`](communication/LSduR/include/LSduR_PduR.h) 声明发送请求，
在 [`LSduR_CanIf.h`](communication/LSduR/include/LSduR_CanIf.h) 和
[`PduR_LSduR.h`](communication/PduR/include/PduR_LSduR.h) 声明接收和确认回调。
[Com 直接发送](../docs/tx-contract.zh-CN.md)经 PduR、LSduR 和 CanIf 接入主机驱动。

## 目录与模块归属

`bsw/<domain>/<module>/` 中功能域用小写，模块名保留规范大小写。
依赖由[构建目标](../docs/architecture.zh-CN.md#cmake-构建职责)声明。

- `communication/` 管理通信、路由、传输协议和网络管理，`system/` 管理系统服务和调度契约。
- 诊断、存储、密码、I/O 和可复用 CDD 分别归入 `diagnostic/`、`memory/`、`crypto/`、
  `io/` 和 `complex/`。按需建目录，产品专用驱动留在集成工程。
- 模块根目录放 `CMakeLists.txt`。`include/` 导出公共接口，`config/` 声明表布局，`src/` 保存实现和私有头。
  仅在出现独立职责时拆分类型、回调或内部头。符号命名见 [C 编码规范](../docs/c-coding-standard.zh-CN.md)。

## 模块设计记录

说明职责、上下游、裁剪范围、配置约束和状态转换。接口契约链接到公共头，重点说明跨接口的
数据寿命、调用上下文、互斥和失败恢复。主机与目标证据分开记录。

按参考版本和条款关联适用条件、实现及用例。例如，R26-11 `SWS_CANIF_00829` 要求
[CanIf](communication/CanIf/src/CanIf.c) 在长度检查通过后交付实际长度，
[RX-03](../docs/rx-contract.zh-CN.md#rx-03-输入缓冲区复用)在各跳验证 8 字节。
偏差需说明原因、影响、替代方案、结论和复查条件。

### Com 命名偏差（MISRA C:2025 D4.5）

[`Com.h`][com] 保留 AUTOSAR CP R26-11 规定的状态值 `COM_INIT`
（`SWS_Com_00819`）和服务 `Com_Init`（`SWS_Com_00432`）。
两者仅大小写不同，重命名任一标识符都会破坏现有调用方的兼容性。
AUTOSAR 基线或 Com 公共接口变更时复核此偏差。

### Dem 上报偏差（MISRA C:2025 D4.7）

按 AUTOSAR CP R26-11 [SWS_BSW_00066 后的注记][dem]，BSW 忽略
`Dem_SetEventStatus` 的返回值。此偏差仅适用于 CanSM 的 Bus-off 上报
（`PREFAILED`、`PASSED`）和 Com 的接收超时监控上报（`PREPASSED`、`PREFAILED`）。
Dem 拒绝上报时可能丢失该次样本。重试可能让过期样本参与去抖。

主机测试 `can_mode_retries` 和 `com_rx_timeout` 注入 `E_NOT_OK`，
检查上报次数、Bus-off 恢复、超时节拍和回调顺序。
AUTOSAR 基线或 Dem 绑定变更时复核此偏差。

[dem]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=65
[canif]: communication/CanIf/include/CanIf.h
[canif-cfg]: communication/CanIf/config/CanIf_RxConfig.h
[lsdur]: communication/LSduR/include/LSduR.h
[lsdur-cfg]: communication/LSduR/config/LSduR_RxConfig.h
[pdur]: communication/PduR/include/PduR.h
[pdur-cfg]: communication/PduR/config/PduR_RxConfig.h
[com]: communication/Com/include/Com.h
[com-cfg]: communication/Com/config/Com_RxConfig.h
[canif-tx]: communication/CanIf/config/CanIf_TxConfig.h
[lsdur-tx]: communication/LSduR/config/LSduR_TxConfig.h
[pdur-tx]: communication/PduR/config/PduR_TxConfig.h
[com-tx]: communication/Com/config/Com_TxConfig.h
[cansm]: communication/CanSM/include/CanSM.h
[nm]: communication/Nm/include/Nm.h
[cannm]: communication/CanNm/include/CanNm.h
[oseknm]: communication/OsekNm/include/OsekNm.h
[sm-cfg]: ../config/host/include/CanSM_Cfg.h
[nm-cfg]: ../config/host-three/src/Nm_Cfg.c
