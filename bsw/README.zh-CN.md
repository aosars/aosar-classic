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
| `AOSAR::CanTp` | [`CanTp.h`][cantp] | [CanTp_Cfg.h][tp-cfg] |
| [`AOSAR::Dem`](../docs/dem.zh-CN.md) | [`Dem.h`](system/Dem/include/Dem.h) | `Dem_Cfg.h` |
| [`AOSAR::NvM`](../docs/dem.zh-CN.md) | [`NvM.h`](memory/NvM/include/NvM.h) | `Aosar_DemNvM_Cfg.h` |
| [`AOSAR::ComM`](../docs/comm.zh-CN.md) | [`ComM.h`][comm] | [ComM_Cfg.h][comm-cfg] |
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

### MISRA C:2025 偏差评审

以下记录仅适用于列明的位置。按 [MISRA Compliance:2020][process] 和项目最终分类处理。
强制级违规必须修正。保留要求级违规须正式批准。
建议级应记录处置结论和证据，项目升级分类或要求正式偏差时按更严格的流程处理。

| 原始等级 | 范围 | 待确认事项 |
| --- | --- | --- |
| 要求级 | D4.7 | 复核三处 Dem 调用和一处 TP 取消 |
| 要求级 | R21.8 | 确认主机终止是否纳入声明范围 |
| 建议级 | R8.9、R20.1 | 核查目标段放置和启动行为 |
| 建议级 | R2.3、R2.5、D4.8、D4.9 | 核查导出名称、使用方和宏 |
| 建议级 | R11.4、R11.5、R17.11、D4.5 | 核查主机对齐探针、字节访问、终止行为和命名 |
| 建议级 | D1.2、R20.5 | 核查编译器扩展和主机段标记 |
| 建议级 | R20.10 | 用 ECU 头文件核对 CanTp 事件短名 |

各例外处保留[源码说明][general-misra]。在模块记录中关联条目、位置、构建、
风险、缓解措施、未采用的替代方案和验证证据。正式偏差另关联决定编号、
适用范围、审批人、日期和结果。适用前提改变时重新评审。

两项要求级均未在此登记批准。Dem 注记给出行为依据，仍须履行审批。
若排除主机，需记录范围并单独评审目标终止机制。若纳入，需整改 R21.8 或取得批准。
R8.7 和 [R15.5 项目策略][exits] 不计入这 14 项待核条目。

[process]: https://misra.org.uk/app/uploads/2021/06/MISRA-Compliance-2020.pdf#page=20
[general-misra]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[exits]: ../docs/c-coding-standard.zh-CN.md#状态与错误

### CanTp 事件绑定（MISRA C:2025 R20.10）

仅在 [CanTp.c](communication/CanTp/src/CanTp.c) 的 `CANTP_BIND_EVENT`
使用 `##`。直接传数值会让无关枚举或事件表编号选错事件。拼接标识符可固定两端前缀，
无需引入生成器。局部变量声明可拒绝任一短名上的算术运算。合法短名的拼接结果与顺序无关。
预处理器、ECU 名称或 IdsM 头文件变更时重跑
[SEV-02～04](../docs/cantp-security-events.zh-CN.md#验收契约)。

### 内存映射偏差（MISRA C:2025 R8.9、R20.1）

R8.9 偏差限于以下十四个私有对象，至少在一种配置中仅由一个函数按名访问。[SWS_MemMap_00018][scope] 要求支持可配置的段分配。
块作用域的 `static` 能保留静态寿命，但 [SWS_MemMap_00023][scope] 禁止在函数体内
包含映射头。这些对象保留文件作用域和内部链接，按各配置复核实际引用。

- `VAR_CLEARED` — `CanSM_Init` 将 `CanSM_Controllers` 分片交给各网络处理后续事件。
  Com 串行调度复用 `Com_RxAckCounts`、`Com_RxInvalidCounts`、`Com_RxExpiredIds`、
  `Com_TxBatch` 和 `Com_TxExpired`，仅消费当拍写入的条目。
- `VAR_CLEARED` — 关闭路由取数时，仅 `Com_SubmitTxIPdu` 按名使用 `Com_TxFrames`。
  IF 对端可跨拍读取同句柄的保留镜像直到确认或最后一个所属组停止，栈上副本会过早失效。
- `VAR_CLEARED` — `Com_InitTx` 绑定 `Com_TpLive`、`Com_TpFrozen` 和可选的
  `Com_TxShadowBytes`。前两个池仅在初值打包前借作布局掩码。各切片在初始化返回后持续有效。
- `VAR_CLEARED` — `Com_PublishRxIPdu` 用 `Com_RxNotices` 暂存 TP 或元数据路由的回调和
  Dem 报告。每次接收在过滤前清空本帧各独立信号和组首信号的条目，退出 `RxSignal` 后派发。
  仅允许条目互不重叠的不同 I-PDU 重入。
- `CONST` — `Nm_Bus` 返回已启用的 `Nm_CanApi`、`Nm_OsekApi` 表的地址。
  `Det_Init` 复制 `Det_EmptyConfig` 清空钩子。

R20.1 偏差仅适用于按 [SWS_MemMap_00003][mapping] 在段边界重复包含的
`<Module>_MemMap.h`。将它们移到文件开头会在对象定义前关闭映射。
可选数据的编译条件包围整对段标记。映射头不得引入符号或可执行代码，普通头仍置于文件开头。

对象归属、调度或段映射变更时复核。[主机模板][host-map]检查标记顺序并沿用默认段。
目标平台须通过链接映射和启动测试验证实际放置、初始化及清零。

### 主机与构建偏差

以下 MISRA C:2025 处置仅适用于列出的绑定和构建步骤。
工具链或实现方式变化时复核对应条目，MCU 绑定单独评估。

- **D1.2 · [Clang 表计数](../config/config_table.h)** —
  用 `__attribute__((used))` 保留仅被 `sizeof` 引用的私有数组，
  保持 `-Wunneeded-internal-declaration` 开启。计数对象不参与链接。
  编译器根据初始化项推导数组长度，缺行时编译失败。
- **D1.2 · [Det 线程存储](../adapters/host/Det_Platform.h)** —
  使用 `_Thread_local`，仅在 [VS 2022 17.8][tls] 之前的原生 MSVC 上用
  `__declspec(thread)` 为每个线程提供独立的递归标志。共享标志可能抑制其他线程的上报。
  线程存储不能隔离 ISR。
- **R20.5 · [主机 MemMap][host-map]** — 每次包含时用 `#undef` 清除本次段关键字。
  段结束标记匹配后还须清除模块和全局的段状态，否则下一段合法的开始标记会被拒绝。
  该偏差独立于 R20.1，不适用于应用宏。
- **R21.8 · [Det 终止](../adapters/host/host_det_stop.c)** —
  `SWS_Det_00026` 要求终止执行。仅主机使用 `_Exit(70)`。
  直接返回会恢复调用方执行，`exit` 可能运行应用退出处理函数。
  测试须在终止前刷新报告，[终止检查][stop-test]同时核对退出码 70 和预期输出。

[tls]: https://devblogs.microsoft.com/cppblog/c11-threads-in-visual-studio-2022-version-17-8-preview-2/
[stop-test]: ../tests/check_stop.cmake

### 接口可见性与宏（MISRA C:2025）

以下处置按 ECU 配置核对。公共头、使用方、信号组、过滤器或错误策略变更时复查。

- **R2.3、R2.5** — 保留六个最小宽度整数类型、`VoidPtr`、`ConstVoidPtr`、
  与 OS 共用的 `StatusType`、模块版本（SWS_BSW_00059、SWS_BSW_00256）、
  `NM_MODULE_ID` 和 `COMM_FULL_COMMUNICATION_WITH_WAKEUP_REQUEST`。
  删除主机未用的名称可能导致外部构建失败。主机类型和常量检查不能证明交付
  ECU 实际使用了这些名称，须按其接口清单复核。例外不涵盖私有定义。
- **R2.5** — 为各 ECU 变体的诊断调用方在 [Com.h](communication/Com/include/Com.h)
  保留 `COM_E_SKIPPED_TRANSMISSION` 和 `COM_E_IPDU_LOST`（`SWS_Com_91015`）。
  未启用 TP 发送的构建可能不会报告前者。只有独立 IF 对端验证后者，两套 CAN 主机均拒绝保留。
  [C99 检查](../tests/public_macros.c)核对编码，交付时按 ECU 复核实际使用情况。
- **R2.3** — 两套主机的 `ComStack_Types.h` 均公开 [B18](../docs/bsw-requirements.zh-CN.md#跨模块要求)
  的 `BufReq_ReturnType`、`TpDataStateType` 和 `RetryInfoType`。为保持 C99 接口稳定，
  不用主机开关隐藏这些名称，因此未启用 TP 时也可见。`config/check_metadata.c`
  只验证编码和布局，按 ECU 复核实际使用方。TP 发送测试已使用全部三种类型。
- **R8.7、D4.8** — 标量打包采用内部链接，过滤状态仅对求值和管理状态的单元
  可见。部分单元只在原型中见到 `Can_HwType`、`Can_PduType`、
  `Det_ConfigType` 或 `Nm_ConfigType`。保留这项共享头依赖，改为不透明类型
  会使现有调用方无法构造描述符和配置表。按变体核对最终链接和头文件依赖。
- **D4.9** — `COM_ARRAY_VALUE` 需要在数组退化为指针前取得大小，并支持静态
  初始化。CanSM 的静态断言使用 `CANSM_TIMING_MINIMA_MET`，
  需要整数常量表达式。构建检查用 `AOSAR_TYPE_IS` 和 `AOSAR_TYPE_MATCH`
  完成 C11 类型选择，用 `AOSAR_CHECK_TABLE` 核对数组长度。
  这些检查必须能在链接前用于静态断言。
  CanIf、CanSM、Com、LSduR 和 PduR 的带返回值宏均退出调用方。
  单独看，只有开启 DET 的 `*_STOP_OR_RETURN_VOID` 上报可改用函数。
  关闭 DET 时须直接退出调用方并省去诊断参数，其中可能包含未定义的服务号。
  因此保留统一调用形式，实参不得有副作用，两条路径均须验证。

### 缓冲区边界与生命周期

沿调用链核对 MISRA C:2025 R21.17、R18.1、R18.6、D4.11 和 D4.14。
`host-three` 的 [host_can_decode](../tests/support/host_can.c) 按 DLC 解码长度并
检查输入容量。Com 在返回前复制接受的写入和延迟接收样本。发送路由同步使用描述符，
[Can_Write](../adapters/host/host_can_tx.c) 在返回前将载荷复制到邮箱，确认可稍后到达。
每套目标绑定均须重新验证实际容量和生命周期。
调用方须保证对象在使用期间有效，`memcpy` 的源和目的区间互不重叠。

- **保留 IF 缓冲区**　[串行对端](../tests/unit/Com/retained/test_copy.c)将静态源数据
  保留至释放。Com 在目标区旁只记录接收长度和阶段，描述符可在复制完成前失效。
  探针按 R11.4 记录指针转为 `uintptr_t` 的用途，仅观察地址对齐且不反向转换。
  目标端仍须结合链接器、内存段和 DMA 硬件复核对齐。
- **数组值**　`Com_ReserveArray` 按 I-PDU 剩余空间校验字段。
  `Com_ArrayValueFits` 按字段容量校验配置值长度。
  [配置值](../config/host-three/src/Com_Cfg.c) 使用静态数组，由 `COM_ARRAY_VALUE`
  取实际大小。`Com_CopyArray` 跳过空区间，对省略的数据补零。
  `Com_ArraysEqual` 仅比较等长且非空的数组。发送快照按当前镜像长度复制到 64 字节槽位。
  [分组测试](../tests/acceptance/test_com_groups.c) 检查 `Com_TriggerTransmit`
  在容量不足时保留描述符和全部输出字节。定长 FD 帧须先核实回填长度为 64 字节，
  再将其用作下次调用的容量。
- **延迟接收**　校验与初始化共用 `Com_RxStorageBytes`。立即接收占 1 字节，
  延迟接收的 1、7、62、63 字节各存两份，合计 267 字节。
  `Com_RxFieldFits` 先核对前缀再做减法。`Com_PublishDeferredRx` 仅在实际长度
  非零时按该长度从后一份移入发布区。[接收测试](../tests/acceptance/test_com_rx_timeout.c)
  验证偏移 50 的 7 字节块在收到 56 字节时被拒绝，收到 57 字节时可接受。
- **组数组**　`Com_ValidateArrayLayout` 校验 `FdPage` 的字节 2–63。
  `Com_LoadRxGroup` 使用局部镜像。`Com_DecodeMembers` 检查全部字段后，
  `Com_StoreRxMembers` 暂存整组。`Com_PublishDeferredRx` 将 62 字节复制到
  独立的发布区。`Com_CommitTxGroup` 和
  `Com_ReceiveSignalGroupArray` 分别要求调用方提供 62 字节可读和可写空间。
  测试覆盖 63 字节短 PDU、64 字节完整输入的复用及输出两端的哨兵。
- **NM**　[网络测试](../tests/integration/test_nm.c) 直接向两个接收回调传入
  7 和 9 字节，只有 8 字节长度有效。CanNm 保存副本，`Nm_GetPduData` 在哨兵间
  写入 8 字节。OsekNm 在唤醒时清零 6 字节环数据，收发均复制字节 2–7。
  拒绝错误长度后，调度发出的环帧仍须保留有效载荷。

### NvM 临时缓冲区（MISRA C:2025 R11.5、R18.6）

[`NvM_ReadBlock` 和 `NvM_WriteBlock`](memory/NvM/src/NvM.c) 将标准接口的数据指针
转换为字节指针，用于一次排队传输。调用方提供长度至少为配置块长的静态 `uint8` 数组。
写入保留只读限定。作业成功或失败后都先释放指针再接受新请求。接口无法推断数组长度和生命期，
须逐个检查绑定，并在作业完成前独占缓冲区。空指针使用永久镜像。

### Com 信号对象（MISRA C:2025 R11.5、R18.1）

AUTOSAR 通用信号接口保留两处 R11.5 偏差。只有 `Com_UpdateSignal` 和
`Com_ReadSignal` 将调用方指针转为 `uint8` 字节视图。逐一转换为各标量类型的指针
会增加 R11.5 偏差。将公共接口参数改为具体类型的指针会破坏 AUTOSAR 标准签名。

调用方须提供符合配置类型、正确对齐且在调用期间有效的对象。
即使报文字段较窄，标量也按本地对象大小传递。
浮点信号按整数位模式传递。更换平台或增加信号类型时，复核字符类型别名和本机字节序。

### Com 接收缓冲区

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

### Com、ComM、CanTp、PduR、Dem、NvM 与 Det 终止行为偏差（MISRA C:2025 R17.11）

[Dem_Error](system/Dem/src/Dem.c) 和 [NvM_Error](memory/NvM/src/NvM.c)
仅在开启各自 DET 时通过 Det 终止。关闭时保留相同声明，返回后调用方拒绝错误操作。
[整块测试](../tests/integration/dem/native/test_dem.c)核对错误路径和未完成请求保持，
[停止测试](../tests/check_stop.cmake)核对诊断字段和退出码。变更停止策略时重新评估。

开启 DET 时，[ComM_Error](communication/ComM/src/ComM.c) 总是通过 Det 终止执行。
各配置使用相同签名。关闭 DET 时，该函数返回，调用方仍须拒绝非法输入。
[终止测试](../tests/check_stop.cmake)核对服务号与错误码，
[运行时测试](../tests/integration/comm/test_comm.c)核对拒绝和状态保持。
Det 终止策略改变时需复核。

开启 DET 且没有适用组时，Com 组服务及其内部函数必定终止执行。
初始化前或反初始化后上报 `COM_E_UNINIT`，其余情况上报 `COM_E_PARAM`，
调用方不会收到失败返回值。关闭 DET 后，这些调用保持状态不变，
信号组服务返回 `COM_SERVICE_NOT_AVAILABLE`。

CanTp 缺少某个 N-SDU 方向时，开启 DET 后，该方向的路由服务和
[CanTp.c](communication/CanTp/src/CanTp.c) 中的 `CanTp_RejectUnrouted`
必定终止执行。仅无传输表时两个帧回调也适用。
[终止测试](../tests/check_stop.cmake)核对终止前的诊断。关闭 DET 后拒绝调用并返回，
状态不变。路由可用性变化时复核。

没有 NORMAL 接收路由时，[PduR_LSduRRxIndication](communication/PduR/src/PduR.c)
没有有效句柄。开启 DET 时该回调必定终止，初始化前上报 `PDUR_E_UNINIT`，
上线后上报 `PDUR_E_PDU_ID_INVALID`。关闭 DET 后直接返回，不读取描述符，也不转发到 Com。
保留公共 C99 入口，供各配置的同一批调用方使用。
[路由测试](../tests/integration/routes/test_routes.c)验证直接调用后 TP 信号保持不变，
[终止测试](../tests/check_stop.cmake)验证诊断优先级。若回调改为可选，须复核此偏差。

`Det_ReportError` 的返回类型为 `Std_ReturnType`，但必须终止执行
（`SWS_Det_00009`、`SWS_Det_00026`）。R17.10 禁止对该函数及 Com、CanTp
返回非 `void` 的服务和内部函数使用 `_Noreturn`。返回 `void` 的函数在配置了
适用组或路由、或关闭 DET 时可以返回，因此各配置共用同一声明。
公共头还须兼容严格 C99，该标准不支持 `_Noreturn`。
仅主机终止函数 `Aosar_DetStop` 使用 `_Noreturn`。组配置、DET 策略或平台终止绑定
变更时复核此偏差。

### Com 和 ComM 命名偏差（MISRA C:2025 D4.5）

[`Com.h`][com] 保留 AUTOSAR CP R26-11 规定的状态值 `COM_INIT`
（`SWS_Com_00819`）和服务 `Com_Init`（`SWS_Com_00432`）。
两者仅大小写不同。[`ComM.h`][comm] 同样保留
`COMM_INIT`（`SWS_ComM_00668`）和 `ComM_Init`（`SWS_ComM_00146`）。
重命名状态或服务会破坏调用方兼容性。保留标准拼写，在生命周期测试中区分状态检查与服务调用。
AUTOSAR 基线或任一模块的公共接口变更时复核这两组名称。

### TP 取消偏差（MISRA C:2025 D4.7）

仅 `Com_MainFunctionTx_Host` 按 SWS_Com_00708 后的说明忽略
`PduR_ComCancelTransmit` 的返回值。拒绝可能使路由保持忙碌，重试可能误取消下一次传输。
超时照常通知，快照保留至最终确认。[TP-30/31](../docs/com-tp.zh-CN.md#验收契约)
验证两种返回值和同步失败确认。接入实际 CanTp 或升级规范时复核。

### Dem 上报偏差（MISRA C:2025 D4.7）

按 AUTOSAR CP R26-11 [SWS_BSW_00066 后的注记][dem]，BSW 忽略
`Dem_SetEventStatus` 的返回值。此偏差仅适用于 CanSM 的 Bus-off 上报
（`PREFAILED`、`PASSED`）和 Com 的收发超时监控上报（`PREPASSED`、`PREFAILED`）。
Dem 拒绝上报时可能丢失该次样本。重试可能让过期样本参与去抖。
Com 在初始化时校验各项绑定，收发均经
[`Com_ReportTimeoutEvent`](communication/Com/src/Com_Internal.h) 上报。
即使 Dem 拒绝上一次上报，Com 也继续处理下一项绑定。

主机测试 `can_mode_retries`、`com_rx_timeout`、`com_tp_tx` 和 `com_retry_cyclic_ON`
注入 `E_NOT_OK`，检查上报次数、Bus-off 恢复、超时节拍、后续事件和回调顺序。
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
[cantp]: communication/CanTp/include/CanTp.h
[tp-cfg]: ../config/host/include/CanTp_Cfg.h
[comm]: communication/ComM/include/ComM.h
[comm-cfg]: ../config/host/include/ComM_Cfg.h
[cansm]: communication/CanSM/include/CanSM.h
[nm]: communication/Nm/include/Nm.h
[cannm]: communication/CanNm/include/CanNm.h
[oseknm]: communication/OsekNm/include/OsekNm.h
[sm-cfg]: ../config/host/include/CanSM_Cfg.h
[nm-cfg]: ../config/host-three/src/Nm_Cfg.c
