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

### 内存映射偏差（MISRA C:2025 R8.9、R20.1）

R8.9 偏差限于以下九个私有对象。[SWS_MemMap_00018][scope] 要求支持可配置的段分配。
块作用域的 `static` 能保留静态寿命，但 [SWS_MemMap_00023][scope] 禁止在函数体内
包含映射头。这些对象保留文件作用域和内部链接，各自仅由一个函数按名访问。

- `VAR_CLEARED` — `CanSM_Init` 将 `CanSM_Controllers` 分片交给各网络处理后续事件。
  Com 串行调度复用 `Com_RxAckCounts`、`Com_RxInvalidCounts`、`Com_RxExpiredIds`、
  `Com_TxBatch` 和 `Com_TxExpired`，仅消费当拍写入的条目。
- `CONST` — `Nm_Bus` 返回已启用的 `Nm_CanApi`、`Nm_OsekApi` 表的地址。
  `Det_Init` 复制 `Det_EmptyConfig` 清空钩子。

R20.1 偏差仅适用于按 [SWS_MemMap_00003][mapping] 在段边界重复包含的
`<Module>_MemMap.h`。将它们移到文件开头会在对象定义前关闭映射。
可选数据的编译条件包围整对段标记。映射头不得引入符号或可执行代码，普通头仍置于文件开头。

对象归属、调度或段映射变更时复核。[主机模板][host-map]检查标记顺序并沿用默认段。
目标平台须通过链接映射和启动测试验证实际放置、初始化及清零。

### 缓冲区边界（MISRA C:2025 R21.17）

以下验证适用于 `host-three` 配置。

- **Com 信号**　`Com_ReserveArray` 按 I-PDU 剩余空间校验字段。
  `Com_RxFieldFits` 先检查接收前缀，再计算尾部长度。`Com_CopyArray` 跳过零长度传输，
  对省略的数据补零。`Com_ArraysEqual` 仅在等长且非空时比较内容。
  `Com_ValidateRxIPdu` 按剩余容量校验 `Com_RxStorageBytes` 计算的占用量，
  包括延迟接收数组和序列化信号组的已发布区和待发布区。
  [`com_groups`](../tests/acceptance/test_com_groups.c) 覆盖定长数组
  和 `Com_TriggerTransmit` 输出容量不足的情况。
  [`com_rx_timeout`](../tests/acceptance/test_com_rx_timeout.c) 验证无效值和替代值。
- **Com 信号组**　`Com_ValidateArrayLayout` 校验序列化范围。接收时所有成员都须完整。
  `com_groups` 验证 64 字节 CAN FD 帧内的 62 字节区间、输入复用、延迟发布和输出两端哨兵。
- **NM**　两种协议均要求接收长度为 8 字节。
  [`network_management`](../tests/integration/test_nm.c) 核对
  `Nm_GetPduData` 输出的全部 8 字节和两端哨兵，以及 OsekNm 转发和唤醒复位后的
  全部 6 字节环数据。

驱动须保证声明的字节数可读。调用方须按声明容量或配置的固定长度提供缓冲区，
并保证其在调用期间有效。每套目标绑定均需重新验证这些前提。

### Com 信号对象（MISRA C:2025 R11.5、R18.1）

AUTOSAR 通用信号接口保留两处 R11.5 偏差。只有 `Com_UpdateSignal` 和
`Com_ReadSignal` 将调用方指针转为 `uint8` 字节视图。逐一转换为各标量类型的指针
会增加 R11.5 偏差。将公共接口参数改为具体类型的指针会破坏 AUTOSAR 标准签名。

调用方须提供符合配置类型、正确对齐且在调用期间有效的对象。
即使报文字段较窄，标量也按本地对象大小传递。
浮点信号按整数位模式传递。更换平台或增加信号类型时，复核字符类型别名和本机字节序。

### Com 缓冲区（MISRA C:2025 R18.6、R21.17、D4.11、D4.14）

[`Com_ReadSignal`](communication/Com/src/Com_Rx.c) 检查句柄、类型和指针。
定长数据的大小由已校验的布局确定。动态读取时，Com 在接收独占区内比较输入容量
与已发布值或快照的长度。容量不足或读到空数组时跳过 `memcpy`。
Com 无法推断实际分配的空间。调用方须保证复制区间互不重叠，
复用回填长度前须核对实际容量。

`host-three` 的四组调用方均使用与字节数组分离的局部 `uint32` 变量。
`FdStream` 的前缀占一个字节，接收尾部包含 CAN FD 填充。

- [分组测试](../tests/acceptance/test_com_groups.c) 发送 0–63 字节，检查容量不足时的行为，
  核实总线帧的尾部长度后重试，并检查 63 字节输出区两端的哨兵。
- [超时测试](../tests/acceptance/test_com_rx_timeout.c) 用 4 字节缓冲区检查替换、
  停组读取及关闭 DET 时的非法调用。
- [路由测试](../tests/integration/test_config_rx.c) 提供 64 字节，按 DLC 和字段偏移核对长度。
  [外部调用方](../tests/consumer/receiver.c) 确认 1 字节缓冲区保持不变，
  再用 7 字节缓冲区读取 2 字节。

Com 在返回前将接受的写入和延迟接收样本复制到内部存储。即使稍后才确认发送，
同步路由也须在返回前使用完发送描述符并完成载荷复制。

### Com 与 Det 终止行为偏差（MISRA C:2025 R17.11）

开启 DET 且没有适用组时，Com 组服务及其内部函数必定终止执行。
初始化前或反初始化后上报 `COM_E_UNINIT`，其余情况上报 `COM_E_PARAM`，
调用方不会收到失败返回值。关闭 DET 后，这些调用保持状态不变，
信号组服务返回 `COM_SERVICE_NOT_AVAILABLE`。

`Det_ReportError` 的返回类型为 `Std_ReturnType`，但必须终止执行
（`SWS_Det_00009`、`SWS_Det_00026`）。R17.10 禁止对该函数及 Com 返回
`uint8` 的服务和内部函数使用 `_Noreturn`。返回 `void` 的组服务和内部函数
在配置了适用组或关闭 DET 时可以返回，因此各配置共用同一声明。
公共头还须兼容严格 C99，该标准不支持 `_Noreturn`。
仅主机终止函数 `Aosar_DetStop` 使用 `_Noreturn`。组配置、DET 策略或平台终止绑定
变更时复核此偏差。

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

[scope]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryMapping.pdf#page=38
[mapping]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryMapping.pdf#page=37
[host-map]: ../adapters/host/MemMap.h.in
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
