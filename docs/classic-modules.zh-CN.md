# Classic 模块开发矩阵

[English](classic-modules.md) | 简体中文 |
[路线图](roadmap.zh-CN.md) | [需求覆盖](bsw-requirements.zh-CN.md)

<!-- Copyright 2026 AOSAR -->
<!-- SPDX-License-Identifier: Apache-2.0 -->

目标是完整支持 AUTOSAR Classic Platform。
[双语 CSV](classic-modules.csv) 覆盖 R26-11 清单，包含当前 CAN 工程尚未使用的模块。
按 `Priority`、`Status` 和 `Layer` 筛选开发任务。
具体条款、偏差与测试见[需求矩阵](bsw-requirements.csv)。

## 实现进度

**101 个模块**中，12 个已有可移植代码，SchM 已有主机绑定。
其余 **88 个**中，1 个有模拟驱动，3 个只有接口替身，84 个在本仓库尚无实现。
已启动的 13 个模块仍需继续开发。所有条目均未声明完全合规。

| 状态 | 模块数 | 本仓库证据 |
| --- | ---: | --- |
| Partial 部分实现 | 12 | CanIf、LSduR、PduR、Com、CanTp、CanSM、[ComM](comm.zh-CN.md)、Nm、CanNm、Det、[Dem 和 NvM](dem.zh-CN.md) |
| Binding 绑定 | 1 | SchM 主机独占区 |
| Sim 模拟 | 1 | Can 邮箱和确认模拟 |
| Stub 接口桩 | 3 | BswM 回调，IdsM 测试接口，Rte 仅有类型头 |
| Open 待开发 | 84 | 暂未找到实现 |

10 个库均待开发。4 类特殊文件已有部分头文件或绑定。
直接 [OsekNm](network-management.zh-CN.md) 是已有部分实现的项目扩展，
也是条款矩阵中的第 14 个模块。该矩阵的 BSW 行跟踪跨模块要求。
二者均不增加官方模块数。

## 清单来源和计数

按 [BSW General 第 11 章][bsw]的 API 前缀计数，编号使用十进制。

| 类别 | 来源 | 条数 | 计数规则 |
| --- | --- | ---: | --- |
| Module 模块 | SWS_BSW_91001 | 101 | 包含 Os、Rte、SchM，Cdd 按一个家族计 |
| Library 库 | SWS_BSW_91000 | 10 | 公共函数库单列 |
| File 特殊文件 | SWS_BSW_91002 | 4 | Platform、Std、Comtype、MemMap |
| Extension 扩展 | 项目 | 1 | 清单中没有为 OsekNm 分配 CP 编号 |

Cdd 覆盖 255 和 2048～4095，驱动实例不增加家族数。
SchM 和 Rte 共用 [RTE 规范][rte]。LinTp 归入 LinIf。
[版本说明][release]将 DMA 列为草案，并移除了 HWTestManager 和原 AUTOSAR FlexRay TP。
FrTp 仍为 ISO 传输协议。CAN XL 与经典 CAN、CAN FD 分开规划。

按文档交叉核对 [CP 发布目录][cp]。官方条目关联 113 份不同的 SWS 和
[CDD 指南][cdd]，加上跨模块的 [BSW General][bsw] 和 [Transformer General][xf]，
共计 115 份 SWS。[分层架构][layers]用于规划集成。
实现每个变体前还要核对[已知限制][limits]以及所链接规范中的依赖、接口及 ECUC 适用条件。

## 如何读一行

- `Layer` 按领域区分服务（`Svc`）、硬件抽象（`Hw`）和驱动（`Drv`）。
  `Device` 表示板载设备抽象，`Complex`、`OS` 和 `RTE` 分别对应各自层次。
- `Scope` 指明使用场景。`Uses`（→）列出目标集成路径的主要依赖，包括回调和配置输入。
  `Optional`（+）列出其他功能或替代项。选用后，相应依赖可能成为必需项。
  例如，MemIf 可用 Ea 替代 Fee。短横线表示该字段没有条目。
  公共类型、初始化、诊断与调度仍按规范适用条件处理。
- 这些依赖反映项目的集成选择。双向回调可能形成环，例如 PduR 与 LSduR 双向传递数据和确认。
  不能据此推导启动顺序或所有变体的强制依赖。使用当前 CanTp ECU 表时，
  即使关闭开发检查，[运行时上报仍链接 Det][tp-build]。是否接入 IdsM 取决于事件绑定。
- `Evidence` 指向代表性仓库文件，`Reference` 指向规范或项目契约。
  `Host`、`MCU` 和 `Tool` 列出验证任务。列入任务不代表测试已通过。

以 CanTp 为例，[主机帧测试](../tests/integration/cantp/test_frames.c)可验证超时顺序。
中断回调 00235、00236 需在目标环境验证。网络描述导入 00146 需要配置工具。
从手写表推导通道数 00289 只覆盖其中一个独立步骤。

## 依赖核对

按 CSV 链接的各模块规范区分以下情形。主机构建可能只覆盖目标依赖的一部分。

- **配置输入**　生成 ECU 头文件时，保持[ECU 类型检查](../config/check_metadata.c)中的
  `PduIdType`（`uint16`）和 `PduLengthType`（`uint32`），
  见 `SWS_COMTYPE_00005`、`SWS_COMTYPE_00008`。
  ComXf 配置时需要 Com 布局，运行时需要 Rte（ComXf 第 5 章）。
  [外部 ECU 回归](../tests/integration/ecu.cmake)核对目录信任声明，通过 Classic 构建验证手写 Com 表。
  Com 还校验每个发送 I-PDU 的填充字节，验证启动和带初始化重启时的[载荷初值](tx-contract.zh-CN.md)。
  构建和 Com 按信号及信号组的拍数推导最短发送超时（`SWS_Com_00445`）。
  主机验证 NORMAL 与 TP 的[最后一次停组错误回调](com-groups.zh-CN.md#尚未确认的发送触发)
  和 C99 返回码（`SWS_Com_00479`、`SWS_Com_00865`），
  覆盖同步和异步确认交错及回调中启动不同组。
  [发送成功通知](com-tx-timing.zh-CN.md#发送成功通知)覆盖周期及重复发送、
  显式请求和缓存式 TP 完成（`SWS_Com_00883`、`SWS_Com_91016`）。
  主机区分迟到的周期帧确认和已结束事件的重试。构建时检查[回调槽和信号组成员](../tests/integration/com_callbacks.cmake)，
  仅首引用拥有组回调绑定。外部 ECU 可选择[钩子与用户声明头文件](bsw-configuration.zh-CN.md#i-pdu-callout)。
  [C99 应用](../tests/consumer/CMakeLists.txt)在编译绑定表和函数实现时分别拒绝不匹配的 ECU 原型，
  在链接时验证缺失函数和表。七个独立链接的变体验证初始化时拒绝空槽。
  省略可选声明头时，逐一单开七项绑定并验证链接和运行结果。
  TP-14 核对任一成员的无效数据，
  TP-30 验证超时槽 65535。收发单侧用满 65535 组时分别编译全影子、全数组和混合访问配置。
  Com 检查未使用的信号字段、有符号替代值，并按已声明的[时间基准](bsw-configuration.zh-CN.md#com-分组与接收超时配置)
  校验首次和后续超时。TP-16 核对独立接收计时器和来自不同信号的共享最小值。
  `Com_Init` 线性扫描 NORMAL 和 TP 发送源句柄。DET 关闭和开启时均直接验证
  重复、跨区互换和越界句柄被拒绝。2 个 NORMAL 行与 5 个 TP 行的 21 种位置组合
  各有 823543 种映射，同一校验函数各接受 240 种。TP-30/31 在两路均开启、均关闭
  和仅开启一路取消时核对迟到的 CTS、
  CF 确认、同拍与错拍到期及恢复。[META-29](com-metadata.zh-CN.md#验收契约)
  核对初始化时的发送地址上限及独立的本地接收默认值。构建逐槽连续两次拒绝缺失及错序的地址项，
  并核对三个配置对象的恢复结果。
  大数据路径回调、ARXML 引用、秒值转换及构建后变体仍待补齐。
  [发送传输属性](bsw-configuration.zh-CN.md#发送传输属性)
  在主机上覆盖五种策略，按引用顺序校验成员选择，并在 FD 补齐前比较实际长度。
  独立配置器须从 ARXML 生成相同设置。[Com 诊断](host-runtime.zh-CN.md#com-诊断)
  覆盖 35 个开发错误服务号、非法确认与重试状态及 TP 同拍跳过。
  [独立 IF 对端](bsw-configuration.zh-CN.md#保留-if-缓冲区)在 DET 与 Retry 四种组合下核对
  发送镜像保留、独立取数确认、分组重启、接收成功通知时序、串行释放及丢失报告。
  延迟复制在监控重启后按字段保留共享超时处理结果，同时核对首次间隔为零和非零的字段、
  独立更新位及无监控字段。
  初始化时核对收发槽表，编译期拒绝 TP 和保留槽数合计超出容量。
  以每个方向各一个 TP I-PDU 填满容量后测试迟到复制，拒绝 IF 槽位互换、TP 绑定错误和 TP 保留。
  原生与交叉构建核对 DET 设置，
  在经典 CAN 和 CAN FD 上拒绝保留缓冲区。栈上限、中断时序、DMA 故障及缓存维护仍待 MCU 验证。
  [单实例 CanIf](bsw-configuration.zh-CN.md#canif-控制器归属)将稀疏主机 ID、HRH 和 HTH 映射到独立状态槽。
  ECU 检查器核对网络划分、NM 收发配对和反向 FC。验证分网及同网 Bus-off 恢复、轮询资格和
  清空邮箱后 BswM 回调期间的停发。
  配置器直接生成表和真实控制器时序仍待验证。
  [可选的 NORMAL 路由](bsw-configuration.zh-CN.md#可选的-normal-路由)覆盖纯 TP 和独立收发前缀，
  主机与目标编译器分别核对 CanIf 和 Com 总数。经 CanIf、LSduR、CanTp、PduR 验证
  禁用入口的拒绝行为、Com 交付、反向 FC 和确认。
  分别轮换三组 TP 槽映射。拒绝错误确认映射或目标端计数后，恢复配置并比对原生与 Generic 对象。
  [Com 元数据](com-metadata.zh-CN.md#验收契约)默认关闭。验证零槽配置，并在 NORMAL
  和缓存式 TP 分组重启前后核对带类型的默认值与单次覆盖。
  [TP 超时取消](com-tp.zh-CN.md#监控与停组)核对两级开关及映射后的 CanTp 路由。
  缩窄前检查[超时事件 ID](bsw-configuration.zh-CN.md#com-超时事件)，
  分别用 1、32768 和 65535 项表遍历全部 16 位 ID。编译时验证 Dem 函数原型和状态码。
  通过 `Dem.h` 引入带类型的 ID，拒绝末项越界的满表。
  对可选的[生成事件表](bsw-configuration.zh-CN.md#配置器生成的-dem-事件表)检查键顺序，
  核对 Com 事件的 BSW 归属、标准上报及可用的计数或时间去抖类，
  检查两种去抖开关在预处理和 C 中的值是否一致，核对阈值和步长的位宽与符号。
  验证两种去抖满表的末项、收发共享事件和仅目标端配置错误后的恢复。
  跨编译器比对 Com 时间基准、元数据容量和 Dem 设置，
  包括事件计数宏是否定义和生成的 Dem 事件符号值，覆盖 65535 个键的末项，恢复后检查六处绑定。
  本地生成的 ECU 样例覆盖周期换算、元数据与 TP 寻址以及共享事件引用。
  分别在收发侧缩容恢复和切换 Retry 时读回全部表项和六处绑定，检查 FD 组在上报 Dem 前已完成替换。
  通过 Dem 桩观测发送上报，以及分别刷新、20 种监控组切换、上报被拒、分组重启和 Com 重新初始化前后的
  [经典 CAN 与 FD 周期性接收超时](com-groups.zh-CN.md#验收契约)。
  验证 Dem 同步回调重写信号或重启分组。
  Comtype 和 Com 均保持部分实现。
  实际 ECU 仍需独立验证 ARXML 时间换算、元数据默认值、元数据项及 Dem 事件引用和 MCU ABI，
  并核对生产 Dem 的上报及去抖行为。
- **运行时上报**　LSduR、PduR 和 Spi 需要 `Det_ReportRuntimeError`
  （`CP_SWS_LSduR_91015`、`SWS_PduR_91001`、`SWS_Spi_00389`）。
  这项要求与[主机开发检查](../bsw/CMakeLists.txt)分开验证。
- **总线接口**　FrNm 从 FrIf 读取周期（`SWS_FrNm_00375`）。
  CanXL 回调 CanIf（`CP_SWS_CanXL_10022`）。
  LinSM、FrSM、EthSM 和 J1939Nm 需要通知 BswM，见 `SWS_LinSM_00229`、
  `SWS_FrSM_00096`、`SWS_EthSM_91002` 和 `SWS_J1939Nm_00040`。
- **选定功能**　WdgM 的截止时间监督使用各受监实体绑定的 OS 计数器
  （`ECUC_WdgM_00361`、`SWS_WdgM_00373`）。
  Mka 草案要求通过 NvM 保存动态 PAE 设置，需验证下次上电时生效
  （`CP_SWS_Mka_91006`、`CP_SWS_Mka_00027`）。

## 开发顺序

P0 建立清单，P1～P9 安排项目开发先后。依赖可提前启动，板级里程碑可与主机开发并行。
各组始终保留在目标范围内，具体 ECU 可按需裁剪。

| 优先级 | 模块数 | 首个集成结果 |
| --- | ---: | --- |
| P1 | 2 | 核对类型、外部 Com 表、信号布局、分组、回调、发送初始化、传输属性、超时间隔与事件、TP 取消、诊断、保留 IF 缓冲区、元数据及 TP 与可选 NORMAL 路由的组合，联调 ARXML 生成物与 CanTp 引用 |
| P2 | 2 | 通过 PduR 和 LSduR 路由、取消 IF 和 TP 传输 |
| P3 | 3 | 验证 CanIf、Det 和 SchM 失败路径 |
| P4 | 5 | 贯通 Dcm、事件存储和功能抑制。P1 已验证 Dem 循环、UDS 状态、DTC 查询、状态、严重度及 FDC 筛选、同步读取监测器 FDC、可选持久化的 FDC 峰值、RAM 运行循环计数器、严重度和功能单元读取、分配、溢出、置换与顺序恢复、清除、老化、DTC 记录锁定、主存储区冻结帧枚举、按事件及 DTC 读取实时内部扩展数据和可选持久化的外部扩展记录、按事件选择 RAM 或非易失预存储、按事件及 DTC 读取可选持久化的计算编号和配置编号冻结帧、普通指示灯及显式初始化存储块 |
| P5 | 6 | 协调启动、通信模式和网络休眠。P1 已联调直接关联通道的 ComM 用户、CanSM 和 Nm |
| P6 | 14 | 绑定 OS、RTE、驱动、持久化存储和 CRC 库。P1 已验证单个 NvM 块的永久和临时 RAM 排队、初值写入以及 DMC 版本 2～5 状态恢复、版本 9～24 竞争条目的首写和关机保存 |
| P7 | 30 | 集成输入输出、监督、保护、计时和其余 9 个库 |
| P8 | 19 | 扩展 CAN XL、LIN、FlexRay、J1939 和总线时间同步 |
| P9 | 20 | 验证以太网、IP 服务、DDS、充电和远端数据采集 |

## 跨模块平台工作

以下产物与模块并行推进。部分产物共享模型，均不另计模块编号。

- **ECU 与系统描述**　按 ECU 配置、系统和 ECU 资源模板导入导出 ARXML。
  在主机上重排输入并拒绝悬空引用，在目标端核对资源分配。
- **组件、RTE 与 OS**　处理软件组件、BSW 模块描述和时序扩展模板。
  主机核对可运行实体和端口连接，MCU 实测任务与中断截止时间。
- **应用接口**　导入标准应用接口模型及示例。在主机上验证数据类型与端口兼容性，
  再在目标端验证生成的组件之间的信号交换。
- **诊断**　从诊断提取模板解析服务表与事件表。在主机上用测试数据验证服务，在实物上验证时序和存储。
- **交付与集成**　管理共享模型、板级绑定和生成文件版本。
  主机重建生成的 ECU 并比对 CLI、GUI 结果，目标端验证启动、ABI 和分区。

采用 R26-11 [ECU 配置规范][ecuc]、[目录][cp]中的另外六份 CP 模板及适用的 Foundation 定义。
每次增量都要复核通用 BSW 条款和 [MISRA 阶段基线](misra-baseline.zh-CN.md)。
清单本身不能证明条款覆盖或功能安全水平。

## 逐模块验证

两种语言共用 [classic-modules.csv](classic-modules.csv)。
开始实现时，补上证据链接并将选定条款加入需求矩阵。
离线[文档检查][build]将双语页面的模块状态和优先级汇总与 CSV 比对，
并检查清单数量、本地证据文件、依赖名称以及规范引用的格式和数量。
外部链接、文档对应关系和依赖适用条件需另行对照发布版本核实。
站点按优先级在下方展开各行。更新预期数量前，先核对第 11 章的三张清单和发布目录。

[bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=95
[rte]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf
[release]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=17
[cp]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=21
[limits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=30
[cdd]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_EXP_CDDDesignAndIntegrationGuideline.pdf
[xf]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_TransformerGeneral.pdf
[layers]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_EXP_LayeredSoftwareArchitecture.pdf
[ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf
[tp-build]: ../bsw/communication/CanTp/CMakeLists.txt
[build]: ../CONTRIBUTING.zh-CN.md#文档站
