# BSW 配置与 CMake 集成

[English](bsw-configuration.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[接收配置](../config/README.zh-CN.md) | [路线图](roadmap.zh-CN.md)

用 `AOSAR_CONFIG_DIR` 选择与[主机配置](../config/host/)布局一致的 ECU 目录，无需改动模块源码及其构建文件。
串行主机程序链接 `AOSAR::Host`，关闭 `BUILD_TESTING` 后仍可使用。
交叉编译 Det 时通过 `AOSAR_DET_PLATFORM_DIR` 提供 `Det_Platform.h`，由集成工程绑定 SchM。
CanIf 需要 MCAL 的 `Can.h` 和驱动的 `Can_SetControllerMode`、`Can_GetControllerMode`，
启用发送时还需 `Can_Write`。`CanIf_Cfg.h` 绑定模式和 Bus-off 回调，
`CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT` 控制发送确认轮询。

交叉编译时，设置 `AOSAR_MEMMAP_DIR` 指向各模块 `<Module>_MemMap.h` 所在目录。
主机沿用默认段。`Aosar_Version.h` 声明 [R26-11][release] 对应的版本 `4.12.0`，
软件版本为 `0.0.0`。

## 配置归属

| 归属 | 内容 |
| --- | --- |
| BSW 模块 | 公共 API、配置类型、表声明及模块私有的运行状态 |
| ECU 工程 | `ComStack_Types.h`、模块开关、容量、符号句柄与只读配置表 |
| 平台适配 | Det 终止与递归保护、SchM 独占区绑定 |
| 测试工程 | 模拟设备、调用跟踪、故障注入与非法配置 |

主机在 `config/host/` 手写编译前配置。用 `<Module>_Cfg.h` 提供参数与符号，
用 `<Module>_Cfg.c` 定义只读表。表布局仅供所属模块与 ECU 集成使用。
Nm 和各 BusNm 共用只读通道表。Com 分别计算 I-PDU 数和信号数。
外部数组按 ECU 配置显式声明长度。CanIf、CanSM 和 Com 中要求填满的表
另行编译计数，去掉下标和指定长度，交叉编译时也检查。可用
`AOSAR_TABLE_CONST` 配合 `AOSAR_TABLE(name, count)` 断言推导出的长度，
也可像 Com 信号组那样对复合字面量计数。仅在计数时省略这些数组的声明及
依赖它们的校验函数，避免声明长度掩盖已有 ECU 表的缺行。

仅在 Clang 单独编译计数表时使用 `__attribute__((used))`
（[MISRA C:2025 D1.2](../bsw/README.zh-CN.md#主机与构建偏差)）。
参与链接的配置表使用标准 C11。

CMake 选项写作 `-DAOSAR_COM_DEV_ERROR_DETECT=ON` 或 `OFF`。
也接受 `TRUE/FALSE`、`YES/NO`、`Y/N` 和 `1/0`，不区分大小写。
其他输入在配置阶段报错，包括 CMake 原本会当成真值的 `STD_OFF`。

构建将 **C 宏** `COM_DEV_ERROR_DETECT` 定义为 `STD_ON` 或 `STD_OFF`。
在 `Com_Cfg.h` 提供默认值时使用 `#ifndef` 保护。
[Com 共享配置头](../bsw/communication/Com/config/Com_Config.h)
检查预处理器与 C 求值是否一致，[ECU 校验](../config/check_metadata.c)还会拒绝头文件反向覆盖。
原生和交叉测试分别在原构建目录中从 ON 切到 OFF，验证两个方向的覆盖均被拒绝，恢复头文件后可重新构建。
关闭开发错误上报时，仍检查参数并上报 TP 运行时错误。所有构建均公开两个运行时错误码，
请通过 `COM_TX_TP_COUNT` 判断是否支持 TP 发送。

LSduR 和 PduR 手写路由表在编译时检查条目数和源句柄位图，主机每张表最多校验 64 个源。

布尔开关在预处理和 C 编译阶段必须同为 `STD_ON` 或同为 `STD_OFF`。
派生开关使用整数字面量和已定义的宏，预处理器无法解析枚举常量。

添加 `Nm_Cfg.h` 启用[网络管理](network-management.zh-CN.md)，增删后需重新配置 CMake。

四个 PDU 模块和 CanSM 使用 `Init(NULL_PTR)`。[`LSduR_PBConfigType`][lsdur] 和
[`PduR_PBConfigType`][pdur] 保持不透明。若需在模块不重新编译的情况下替换配置，
再评估 Link-Time（`*_Lcfg.c`）。Post-Build 可支持启动选择或独立加载，
通过初始化指针绑定 `*_PBcfg.c` 中的配置。参数值和实例数量能否变化须分别核对。
参见 R26-11 [BSW General §5.1][files]、[§10][variants] 和 [ECUC §2.3.4.3.2][ecuc]。

## 可选的 NORMAL 路由

主机分收、发两个方向统计 NORMAL 路由。`LSDUR_RX_ROUTE_COUNT` 与
`PDUR_RX_ROUTE_COUNT` 必须相等，发送方向也须成对相等。
预处理和 C 编译阶段都要检查两端数量，两个阶段对空表与非空表的判断必须一致。
每个方向合计的槽位须落在 16 位句柄空间内。
[编译期检查](../config/check_metadata.c)在主机与目标端分别执行。各方向的 CanIf 数量
等于 NORMAL、NM 与 TP 帧槽之和。Com 数量等于 NORMAL 与 TP I-PDU 数量之和，
每个 I-PDU 对应一条 PduR 路由。原生检查器在查表前还会读回实际接收计数。

- NORMAL 接收为零时，保留 `LSduR_RxDestinationCount` 和
  `PduR_RxDestinationCount`，两者均置零，省略两张 `*_RxDestinations` 表。
- NORMAL 发送为零时，省略两个路由器的 NORMAL 发送目标表和确认表，保留 TP 请求和确认。
  若 CanIf 仍有发送帧，须同时关闭 `CAN_TRIGGER_TRANSMIT_ENABLE` 和四个
  `*_TRIGGER_TRANSMIT_SUPPORT` 开关。当前主机仅为 NORMAL 发送提供 LSduR 取数回调。
- LSduR 各方向的 TP 起始槽紧跟该方向的 NORMAL 和 NM，两者均为零时从槽零开始。
  反向流控帧（FC）计入相反方向。PduR 的 TP 发送源 ID 只需跳过 NORMAL 发送源。
  Com ID 和回调句柄分别按各自的表解析。

[external_tp_routes 测试](../tests/integration/tp_routes.cmake)固定 5 个接收、
4 个发送 N-SDU，收发各 8 个 TP 帧槽，不启用 NM。关闭 DET 后在同一构建目录依次切换下列配置，
再回到纯 TP。开启 DET 后复测两种没有 NORMAL 接收的配置。
纯 TP 另有两次仅切换元数据开关。启用元数据接口、槽数为零且 DET 关闭时，覆盖四种
NORMAL 组合。取消开关关闭和开启各六次构建，均覆盖四种 NORMAL 组合，
验证无用户超时回调时的发送监控事件。纯 TP 先检查全局开关，再对两条请求超时取消的
分段路由分别关闭 `CanTpTc`。上报事件 `0x604` 的单帧路由只监控，不请求取消。
混合配置分别拒绝重复的 NORMAL 和 TP 源句柄。仅对一条分段路由开启取消，再交换两路设置。
即使确认句柄和 N-SDU 句柄不同，也须核对所映射的通道。拒绝缺失的下层能力或多余的取消请求后，
Linux 比对恢复后的原生与 Generic 配置对象。

| NORMAL 收 / 发 | Com I-PDU 收 / 发 | CanIf 帧收 / 发 |
| --- | --- | --- |
| 0 / 0 | 5 / 4 | 8 / 8 |
| 0 / 2 | 5 / 6 | 8 / 10 |
| 2 / 2 | 7 / 6 | 10 / 10 |
| 2 / 0 | 7 / 4 | 10 / 8 |

[回环测试](../tests/integration/routes/test_routes.c)用经典 CAN 传输 8 和 10 字节、
CAN FD 传输 69 字节，核对应用回调句柄和回灌前后的通知次数。仅末个数据帧确认后才向 Com
通知成功。对帧索引 `i`，接收、发送及确认的本地 TP 槽依次为 `i+1`、`i+3`、`i+5`，
均对 8 取模。8 字节传输在槽零接收 FC，另一路 1 字节发送使用确认槽零。
没有 NORMAL 接收时，TP 单帧信号收到 `0x55` 后仍保留 `0xD5`。
启用 NORMAL 接收时，两个样本均通过。

Ninja 为接口、公共头和路由检查跟踪 ECU 头文件内容。Linux 两侧构建使用相同的编译器、
ABI 和基础 `CFLAGS`。Generic 另加测试标记以模拟仅目标端发生的变化。
每种配置先拒绝错位的 LSduR 确认映射，验证恢复后才测试 PduR，修复 PduR 后再次验证。
这样可避免先报出的 PduR 错误掩盖残留的 LSduR 映射错误。测试还仅在目标端移除两条
NORMAL 路由，分别保留 Com、CanIf 或两者的原始总数。两个方向的每种计数错误都必须连续
两次被拒绝。每次修复后 Linux 比对原生和 Generic 的六个配置对象及重定位信息，不执行目标代码。

## Com 配置表契约

[外部 ECU](../config/README.zh-CN.md#默认-ecu-与外部配置)提供 `Com_Cfg.h` 和 `Com_Cfg.c`。
布局头保持私有，复用两套内置 ECU 的[配置表宏](../config/config_table.h)。
`AOSAR_COUNT_ROWS` 计数阶段用 `AOSAR_CHECK_TABLE(name, count)` 核对实际行数。
链接使用的表用 `AOSAR_AT(handle)` 按配置 ID 指定行。引用按列表顺序填写。

| 各方向的数组 | 长度 | 下标 |
| --- | --- | --- |
| `Com_RxIPdus`、`Com_TxIPdus` | 本方向 I-PDU 数 | 方向内句柄 |
| `Com_RxSignalRefs`、`Com_TxSignalRefs` | 本方向信号数 | 从 `FirstRef` 起连续 `SignalCount` 项 |
| `Com_RxSignalConfigs`、`Com_TxSignalConfigs` | 本方向信号数 | 接收 ID 或（发送 ID − `COM_RX_SIGNAL_COUNT`） |

`Com_RxIPduCount` 和 `Com_RxSignalCount` 均定义为 `const uint32`。
引用保存全局信号 ID，接收从零开始，发送紧随其后，合计最多 65536 项
（`SWS_Com_00820`、`ECUC_Com_00165`）。当前实现要求至少一个接收 I-PDU，
每个 I-PDU 至少一个信号。这是实现对 `ECUC_Com_00518` 的限制。
即使另一个 I-PDU 已绑定全部信号且两者引用起点都有效，构建和 `Com_Init`
也会拒绝零信号的接收或发送 I-PDU。
发送计数为零时省略发送数组。[接口检查](../tests/communication_interfaces.c)
核对数组边界、元素类型和 32 位布局下标。

每个 NORMAL 或 TP 发送 I-PDU 通过 `Com_TxIPdus[id].UnusedAreasDefault`
配置填充字节。[ECUC_Com_00017](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=166)
规定预编译取值范围为 0～255，未指定默认值。原有指定初始化器省略此字段时，C 将其初始化为零。
私有表用 `uint32` 保存配置值，构建和 `Com_Init` 都能在转成字节前拒绝 256。
源值应在转换成 C 类型前完成校验。按位置初始化时，在 `ModeFalse` 前补上新成员。
需一起重新编译 Com 和 ECU 配置表。
初始化与分组重启行为见[发送契约](tx-contract.zh-CN.md)。

## 构建阶段的 ECU 校验

原生和交叉构建都会在主机运行链接 ECU 目标文件的检查器。除两套内置配置外，
配置时要求 `AOSAR_TRUSTED_CONFIG_DIR` 与 `AOSAR_CONFIG_DIR` 解析后的路径一致。
先审核源码及其依赖，再[显式信任目录](../config/README.zh-CN.md#默认-ecu-与外部配置)。
CI 应独立维护受信路径，避免直接沿用输入参数。

CMake 缓存该目录的信任声明。切换 ECU 时须匹配新目录，重新配置时可用
`-UAOSAR_TRUSTED_CONFIG_DIR` 清除声明。目录信任不验证文件内容，也不隔离检查器。
同一目录内的变更仍须复核，构建应在隔离环境中进行。嵌套的原生构建沿用受信路径。
即使设置 `BUILD_TESTING=OFF`，各项配置表校验仍然生效。

在 Windows 上，上一次检查结束后，可执行文件可能仍被映射。MSVC 构建会在链接前
[移走旧检查器](../config/retire_checker.cmake)，随后运行刚链接的检查器。
若读取句柄阻止重命名，构建会等待一秒后重试一次重命名。再次失败即停止构建。
链接和校验任一步失败都直接停止，不重试。

原生构建使用 `aosar_check_config`，交叉构建使用 `aosar_host_config`。
仅含 IF 的交叉构建现在也需要 Ninja 和原生 C 编译器，检查器沿用同一 ECU 目录、
构建类型和 DET 开关。表值应由 ECU 源文件确定。原生检查不继承目标专用参数和编译器宏。
两种构建均校验控制器分配，逐一检查 CanSM 网络。单控制器交叉构建仍可自行指定 HTH 编号。
只要有一个网络在总线关闭恢复时轮询发送确认（`ECUC_CanSM_00339`），
CanIf 就必须开启相应服务（`ECUC_CanIf_00733`）。
目标编译器也检查[通信类型](foundation-types.zh-CN.md)和实际表项数。

原生检查器验证 ECU 后提供生成私有头文件 [`Aosar_CheckedCom.h`](../config/check_com.cmake) 的设置。
目标编译器比对控制器数量、默认控制器、HRH 数量、HTH 数量或单个 HTH 编号、
轮询开关、网络数量和可选的默认网络句柄。两种构建须共用相同的表内容。
这些标量检查无法比对仅在目标端生效的 C 数组内容变化。
目标编译器还比对收发时间基准、接收超时监控、元数据开关和槽数（含延迟处理及影子存储）、
超时上报开关和可选事件数。提供 Dem 生成表时，还比对事件数、两种去抖类的数量和开关。
整数表达式只要求值相同，写法可以不同。某方向省略时间基准时只按拍数检查。
省略事件数允许使用数字 ID，显式设为零则不允许绑定。两端须同时核对宏是否定义及求值结果。
同名同值的 C 枚举常量不能启用由 `#ifdef` 选择的表。

使用可选 Dem 适配表时，[原生检查器](../config/ComSettings.h.in) 还会记录
`include/Dem_Cfg.h` 中直接定义且生效的 `DemConf_DemEventParameter_*` 宏值。
沿用配置器每行一个对象式宏的格式。CMake 只提取名称，两个 C 编译器分别计算表达式的值，
支持由 `Dem.h` 提供类型的 ID。即使事件数量和顺序仍合法，目标端也必须保持相同的 ID。
仅在其他头文件中声明的别名不在此检查范围内。

重新生成 ECU 时须同步更新这些设置和配置表。仅目标端的受检值发生变化会导致编译失败，
恢复一致后可在原目录重新构建。检查器读取原生表，不执行目标程序，也无法逐一比较
任意目标专用的 C 初始化值。

Ninja 逐个跟踪所选表源文件的内容。配置构建、各主通信库和主机 CAN 驱动独立跟踪
`include/` 下的文件和 `src/` 下的 `*.h`。这将 [ADR-45](cantp-addressing.zh-CN.md#验收契约)
扩展到无 CanTp 的 ECU。即使 WSL 时钟回退，单独构建一个库也不会把其他目标尚未处理的
头文件变更标记为已处理。仅在摘要变化时更新构建目录中的相应文件。

增删模块后重新配置。若上述范围外的依赖时间戳回退、需要重建其他使用方或使用非 Ninja 构建，
请从干净目录构建。构建系统提示文件时间超前时，先同步时钟。

## 模块边界与校验

- 按[被调用方的句柄][canif]分派。每个 CanIf 过滤项显式指定 LSduR 输入句柄，独立于过滤表下标。
  LSduR 和 PduR 通过目标符号解析路由，避免读取下游私有表。调用方使用
  [配置符号][symbols]，例如 `ComConf_ComSignal_StatusByte`。
- 原生和交叉构建均[检查所选表](../config/check_config.c)的过滤键、路由和信号布局。
  启动时核对设备资源，各模块检查本地配置。运行时检查状态、句柄和实际长度。
- CMake 为模块和调用方显式设置 `AOSAR_<MODULE>_DEV_ERROR_DETECT` 对应的开关。
  未指定时默认关闭，仍须[报告运行时错误][errors]。

## CanSM 网络配置设计

### CanIf 控制器归属

省略 `CANIF_CONTROLLER_COUNT` 或设为 1 时，沿用 `CANIF_CONTROLLER_ID`，
有发送时沿用 `CANIF_HTH`。多控制器共用一个 CanIf 和一个驱动，保留全局 PDU 和确认句柄。
在 `CanIf_Cfg.c` 用 `AOSAR_TABLE` 提供两张 `uint8` 表，与其他 ECU 表一样断言实际行数。

| 表 | 长度 | 示例 |
| --- | --- | --- |
| `CanIf_ControllerIds` | `CANIF_CONTROLLER_COUNT` | `{0, 9}` |
| `CanIf_HohControllers` | `CANIF_HRH_COUNT + CANIF_HTH_COUNT` | `{0, 9, 9, 0}` |

- 模拟驱动允许使用 0、9 这样的稀疏 ID，属于**主机扩展**。模拟驱动与 CanIf 共用 ID。
  按状态槽顺序列出互不重复的 ID（0～255），包含默认 `CANIF_CONTROLLER_ID`。
  每个控制器至少拥有一个硬件对象。标准 ECU 在每个驱动内须从 0 连续编号
  （[ECUC_Can_00316][driver-id]），生成表时单独解析 [CanIf 控制器引用][if-id]。
- HRH 从 0 开始，随后连续编号 HTH，本配置合计最多 255 个对象。至少配置一个 HRH。
  单独指定 `CANIF_HTH_COUNT`，仅当没有发送 PDU 时为零。
  允许某个控制器只有接收或只有发送对象。示例中 HRH 1 和 HTH 2 均属于控制器 9。
  各发送行显式指定 `Hth`。
- 接收时控制器与 HRH 必须匹配。NM 收发以及各 TP 数据帧和对应反向 FC 须分别使用同一控制器。
  [CanSM](cansm.zh-CN.md) 的 `CanSM_ControllerIds` 按网络顺序拼接，
  每行占用 `ControllerCount` 项，恰好覆盖所有 CanIf 控制器各一次。网络句柄可稀疏。
  若定义示例应用的默认句柄 `CANSM_NETWORK_HANDLE`，它须指向首行。
- 如需在切到 Silent 前结清在途帧，通过 `CANSM_TX_DRAIN_HEADER` 将
  `CANSM_CONTROLLER_TX_DRAIN` 绑定到 `Aosar_HostCanDrainController`。
  旧的 `CANSM_TX_DRAIN` 仅适用于单控制器。两个可选钩子最多选一个。
  即使邮箱已空，BswM 通知期间仍须保持停发。全部发送门关闭或撤销切换后传入 `FALSE` 解除限制。

[driver-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=111
[if-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=213

### 参考网络

两套配置均将网络 0 绑定到控制器 0。[状态机](cansm.zh-CN.md)每 10 ms 执行一次，每 20 ms 重试。
每个控制器在同一步骤中重试两次后，首次超限时报告一次，随后继续重试。

仅在对应数量为 1 时，才将 `CANSM_SINGLE_NETWORK` 或
`CANSM_SINGLE_CONTROLLER` 设为 `STD_ON`。编译器分别核对数量。
省略开关或设为 `STD_OFF` 时保留对应的查重。

首次故障等待 20 ms，连续第二次起等待 50 ms。[`host`](../config/host/src/CanSM_Cfg.c)
采用 30 ms 发送检查窗口。[`host-three`](../config/host-three/src/CanSM_Cfg.c)
轮询发送确认，禁用轮询时使用相同的计时窗口。两者均未绑定 Dem 事件。

两套配置默认不启用收发器。启用 PN 时，ECU 与应用均将 `CANSM_TRCV_SUPPORT` 设为 `STD_ON`，
并按 [C99 示例](../tests/support/host_pn.c)提供[主机绑定](../adapters/host/include/Aosar_HostCanPn.h)。

两套配置均启用 `CANSM_SET_BAUDRATE_API`、`CANIF_SET_BAUDRATE_API` 和
`CAN_SET_BAUDRATE_API`，上层依赖下层。同一网络的所有控制器须支持相同的
[驱动速率配置](../adapters/host/include/Can_Cfg.h) ID。主机默认仲裁段 500 kbit/s，
FD 数据段 2 Mbit/s。仅将数据段改为 4 Mbit/s 可在线完成。切到 250 kbit/s 和 2 Mbit/s
须先停机。模拟驱动在接收发送请求时记录配置 ID，不模拟总线位时序。

[ECUC §10.2][sm-ecuc] 定义以下参数。

- 全局配置 `CanSMMainFunctionTimePeriod`、`CanSMModeRequestRepetitionMax`、
  `CanSMModeRequestRepetitionTime`。主函数周期必须为正。主机将时长向上取整为周期数，保留零延时，拒绝溢出。
  开发错误检测按 ECU 能力选择。两套配置均启用 `CANSM_TX_OFFLINE_ACTIVE_SUPPORT`，
  依赖 `CANIF_TX_OFFLINE_ACTIVE_SUPPORT`。关闭前者时不提供 `CanSM_SetEcuPassive`。
  `CanSMPncSupport` 依赖 `ComMPncSupport`。
- 每个 `CanSMManagerNetwork` 通过 `CanSMComMNetworkHandleRef` 引用一个通道，
  绑定至少一个 `CanSMControllerId`、至多一个 `CanSMTransceiverId` 和可选的
  `CANSM_E_BUS_OFF` 事件。主机拒绝重复句柄、未知引用和控制器跨网络归属。
- 每网配置 `CanSMBorCounterL1ToL2`、`CanSMBorTimeL1`、`CanSMBorTimeL2`。
  `CanSMBorTxConfirmationPolling` 选择 CanIf 确认轮询或 `CanSMBorTimeTxEnsured`。
  两种构建均要求 CanIf 支持轮询，且轮询网络的每个成员都绑定发送 PDU。空置的 HTH 无法产生确认。
  网络包含仅接收的控制器或无法保证实际发送时，应采用计时方式。
  `CanSMEnableBusOffDelay` 启用时须绑定延时函数和声明头。

[`host-three`](network-management.zh-CN.md) 的两个 NM 通道共用一个控制器，
用于协议和邮箱竞争测试。[网络测试](../tests/integration/networks/test_networks.c)
另用两个控制器验证分属两个网络和同属一个网络两种配置。

## Com 分组与接收超时配置

[Com_RxIPduConfigType](../bsw/communication/Com/config/Com_RxConfig.h)
包含 `Layout` 和 `SignalProcessing`（[ComIPduSignalProcessing][processing]）。
每个 I-PDU 可选 `COM_IMMEDIATE` 或 `COM_DEFERRED`。
`host-three` 通过 `AOSAR_HOST_RX_ACK` 启用可选的 `Com_RxAckCallbacks` 回调表。
接收通知的回调函数和用户句柄与超时通知分开配置。

发送信号通过 `HasInvalidValue` 和 `InvalidValue` 配置无效值。启用 `COM_RX_INVALID` 后，
`Com_RxInvalid` 按接收信号配置无效值和 `COM_INVALID_REPLACE` 或 `COM_INVALID_NOTIFY`。
后者须绑定 `Com_RxInvCallbacks` 回调。收发两侧均按信号位宽校验无效值。

接收成功、无效值和超时通知各用一张表。与发送成功、超时表相同，每张表支持
0～65536 项。未使用的表可省略计数或将其设为零。启用时，`CallbackIndex`
必须小于本表容量，`Handle` 可使用包括零在内的任意 16 位用户句柄。
`Notify` 为假或无效值动作不选择通知时，两字段均须清零。迁移已有 ECU 时请清理残留字段。
构建时校验绑定，`Com_Init` 还会逐项检查已配置表中的应用函数指针。

[接收过滤](rx-contract.zh-CN.md#信号过滤)默认关闭。
在 `host-three` 中将 `COM_RX_FILTER` 设为 `STD_ON` 即可启用。
`Com_RxFilters` 按信号选择算法，省略的条目默认放行。周期至少为 2，偏移须小于周期。
收发过滤器中，算法未使用的参数须为零。零掩码和区间 `[0, 0]` 均有效。
先校验[`Mask`、`X`、`Min` 和 `Max`][filter-limits] 在 −2147483648 至 4294967295
范围内，再取低 `ComBitSize` 位。对于 64 位字段，`-1` 的所有位均为 1，
`0xFFFFFFFF` 仅低 32 位为 1。
范围比较遵循字段的有符号或无符号类型。

初值、无效值和超时替代值须能用字段直接表示。`COM_BOOLEAN` 占一位。
整数在 `Com_SignalValueType` 中做零扩展或符号扩展。
`COM_FLOAT32` 和 `COM_FLOAT64` 按类型确定 `BitSize`，低 32 或 64 位保存 IEEE 754 位模式。
例如，binary32 的 −1.0 编码为 `0xBF800000`。主机要求浮点与等宽整数的字节序一致。
`COM_OPAQUE` 接受按字节对齐的浮点字段，保留对象的原始字节。
信号接口按应用类型读写相应字节数。

**信号表迁移**　收发两侧的 `HasUpdateBit` 为假时，清零 `UpdateBitPosition`。
标志为真时，第零位是合法位置。发送侧的 `HasInvalidValue` 为假时，清零标量
`InvalidValue`。即使信号组选择了其他超时动作，接收侧每个成员的 `SubstituteValue`
仍须符合自身位宽。七位有符号字段的 −1 应保存为 `UINT64_MAX`，只填线上位模式
`0x7F` 会使表值变成 +127。字节数组的标量槽保留为零。

`COM_UINT8_N` 的 `Array.Length` 对应 `ComSignalLength`，单位为字节。
用 `COM_ARRAY_VALUE` 引用等长 `uint8` 数组。初值和超时替代值默认全零，无效值须显式配置。
`COM_RX_ARRAY_BYTES` 按立即接收数组一份、延迟接收数组两份计算总字节数。
容量可用枚举常量表示。仅当容量为零时，才能将 `COM_RX_ARRAY_STORAGE` 设为
`STD_OFF`，裁剪偏移初始化和延迟数组发布。

`COM_UINT8_DYN` 每份按 `Array.Length` 上限预留。每个 I-PDU 至多有一个动态信号，
按字节对齐，使用 `COM_OPAQUE`，位于其他字段和所有更新位之后。
主机 CAN 发送路由须保留至少一个前缀字节，确保动态部分为空时载荷仍非空。
初值、无效值和替代值可短于上限，省略的初值或替代值长度为零。

`Com_RxSignalGroups` 和 `Com_TxSignalGroups` 在同一 I-PDU 的引用表中选取连续成员。
范围不能为空或重叠。首成员承载组更新位、回调、计时和传输策略。
各成员的无效值可不同。配置了无效值的接收成员须与引用顺序的首成员采用相同动作。
选择 `COM_INVALID_NOTIFY` 时，后续成员的 `CallbackIndex` 和 `Handle` 均须为零。
即使由后续成员检出无效数据，也只使用首成员的函数和句柄。
主机内部将组索引零留给独立信号。任一方向均可用满 65535 组，支持全影子、
全数组或混合访问。收发两侧合计仍不得超过 65535 组。
`COM_RX_MAX_GROUP_SIGNALS` 不得小于最大接收组的成员数，且不得超过接收信号总数。
无接收组时默认值为 1。

收发各自优先分配使用影子缓冲区的组句柄。两方向使用影子缓冲区的组数分别由
`COM_RX_SHADOW_COUNT` 和 `COM_TX_SHADOW_COUNT` 指定。
预处理与 C 表达式对各方向是否启用影子组和数组组的判断须一致。
纯接收 ECU 可省略 `COM_TX_SHADOW_COUNT`，发送组数非零时必须有发送信号。
`COM_ENABLE_SIGNAL_GROUP_ARRAY_API` 置 `STD_ON` 后可配置[数组访问][group-array]。
`ArrayStart`、`ArrayLength` 指定定长成员按字节对齐的起点和跨度，与引用顺序无关。
使用影子缓冲区时两项均为零。启用数组访问的组独占整段字节，空隙内也不得放其他信号或更新位，
成员禁用范围过滤。`COM_RX_ARRAY_BYTES` 按整段长度计入一次，延迟接收计入两次。

[group-array]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=56

[filter-limits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=153
[processing]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=160

[Com 分组](com-groups.zh-CN.md)使用 `Com_IpduGroups` 和 `Com_IpduGroupMembers` 两张只读表。
构建时和 `Com_Init` [校验组成员][members]。Com 按 I-PDU 记录活动组数。
`Com_RxPolicies` 按信号配置计时、更新位和动作。`host-three` 采用 10 ms 周期。
`AOSAR_HOST_RX_NOTIFICATIONS` 启用 `Com_RxTimeoutCallbacks` 回调表。
`COM_RX_TIMEOUT_DEM` 需要[绑定 Dem](#com-超时事件)。两项开关默认关闭。

[members]: ../bsw/communication/Com/config/Com_GroupConfig.h

**超时单位**　在 `Com_Cfg.h` 中可按方向独立定义 `COM_MAIN_RX_TIME_BASE_US` 和
`COM_MAIN_TX_TIME_BASE_US`，分别填写对应主函数的周期。单位为微秒，取值为
1 至 `UINT32_MAX` 的整数。`host-three` 的接收周期配置为 10000。只提供拍数的旧表
可省略对应方向的定义。仅为启用的校验路径提供内部默认值。即使关闭接收监控或
没有发送 I-PDU，显式填零仍会被拒绝。宏描述调度周期，不负责驱动调度。

构建检查器和 `Com_Init` 在取最小值前逐项校验受监控信号或组的首次和后续间隔。
声明时间基准后，拍数乘以周期均不得超过 3600 秒，允许等于上限。两个 32 位数使用
64 位乘法。未声明时只能检查拍数。独立配置器须在缩窄前核对原始秒值、引用和
可表示范围，当前对接约定要求精确换算为整数拍。

- 每组只有一个方向。一个 I-PDU 可[引用多个组][groups]，拒绝重复引用、无效句柄和收发混组。
  主机要求受接收监控的 I-PDU 至少属于一个接收组。
- 按信号配置 `ComTimeout` 和 `ComFirstTimeout`。`ComTimeout` 缺省或为零时，两项均不参与计算。
  无更新位的项按 I-PDU 共享计时器，两个参数分别取[最小正值][disabled]，无正值时取零。
  有更新位的受监控项各自独立计时。
- 按所属实例的 [`ComMainRxTimeBase`][rxbase] 将秒数换算为拍数，
  拒绝非整数拍、计数溢出和无法唯一确定调度实例的配置。
  首次间隔为零时等待首帧，重复使能已运行的监控时保留剩余拍数。
- [`ComRxDataTimeoutAction`][timeout] 与可选的 `COM_RX_TOUT` 通知独立配置，动作默认为 `NONE`。
  选择 `SUBSTITUTE` 时，按信号类型和位宽检查 `ComTimeoutSubstitutionValue`。
  校验回调索引和函数指针，用户句柄独立于信号 ID。

[groups]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=161
[rxbase]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=149

## 发送更新位

按信号配置 `HasUpdateBit` 和 `UpdateBitPosition`。更新位和数据位共用占用掩码，拒绝重叠或越界。
带更新位的 I-PDU 通过 `ClearUpdateBit` 选择[清除事件][policy]，其余使用 `COM_NO_UPDATE_BITS`。

`ModeTrue` 默认为 `DIRECT`。已配置的 `Filter` 条件可能全部为假时，须提供 `ModeFalse`。
`PERIODIC` 和 `MIXED` 要求 `PeriodTicks` 为正，`OffsetTicks` 默认为零，表示下一拍。
其余模式两项均为零。`host-three` 的模式测试启用 `AOSAR_HOST_TX_MODES`。

[policy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=166

## 发送时序

[发送时序契约](com-tx-timing.zh-CN.md)采用以下预编译参数。
MDT 和重复次数默认为零。将 `COM_RETRY_FAILED_TRANSMIT_REQUESTS` 设为 `STD_ON`，
即可重试同步被拒的请求。`host-three` 通过 `AOSAR_HOST_TX_MDT`、`AOSAR_HOST_TX_N_TIMES`
和 `AOSAR_HOST_TX_RETRY` 选择不同的验收表。

| 作用域 | AUTOSAR 参数 | 主机配置 |
| --- | --- | --- |
| ComGeneral | [`ComEnableMDTForCyclicTransmission`][cmdt] | 默认开启 |
| ComGeneral | [`ComRetryFailedTransmitRequests`][cretry] | 默认关闭 |
| ComTxIPdu | [`ComMinimumDelayTime`][mdt] | `MinimumDelayTicks` |
| ComTxMode | [`ComTxModeNumberOfRepetitions`][count] | `NumberOfRepetitions` |
| ComTxMode | [`ComTxModeRepetitionPeriod`][gap] | `RepetitionPeriodTicks` |

间隔使用 `uint32` 拍，重复次数使用 `uint8`（0～255）。
同时检查 `ModeTrue` 和 `ModeFalse`。仅 `DIRECT` 和 `MIXED` 允许正重复次数。
只要任一模式启用重复发送，整个 I-PDU [禁止配置更新位][exclude]。
N-Times 变体的三条 FD 路由均不配置发送更新位。

写表前按 `ComMainTxTimeBase` 将秒数换算为拍数，拒绝溢出和正时长换算为零的配置。
关闭重复发送时周期填零，启用时至少为一拍。
信号、组或切入 DIRECT 能启动重复发送时，构建按即时确认估算两个监控窗口。
只按单次发送且无法切入 DIRECT 时无需重复发送窗口。
首次发送前预留一拍，后续事件还要考虑继承的完整 MDT。
若窗口在最后一次发送前或同拍到期，构建给出警告。

[cmdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=144
[cretry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=145
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=165
[count]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=185
[gap]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=186
[exclude]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202

## 主动发送

[主动发送](com-explicit-send.zh-CN.md)使用 Com 本地发送句柄
[`ComIPduHandleId`][tx-handle] 和现有时序配置。固定 ID 路由无需新增参数。
预编译开关 [`ComMetaDataSupport`][cretry] 默认关闭。`host-three` 启用
`COM_META_DATA_SUPPORT` 和 PduR、LSduR、CanIf 对应开关。
选定路由按[平台字节序][pdu-info]传递一个 4 字节的 `CAN_ID_32`。
Command 采用完整 ID（默认 `0x421`）。FdStream 用掩码 `0xFFFFFF00` 保留 FD 标志和高位
（默认 `0x423`）。主机 HTH 支持标准和扩展 ID。掩码可分别固定 IDE 和 FD 位。
对默认值和每次发送解析出的 ID，均按所选格式校验标识符位宽和载荷长度。

[pdu-info]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=16

元数据路由须在 Com、PduR、LSduR 和 CanIf 间保持条目顺序与长度一致，
[每项配置一个默认值][defaults]。仅为这些路由单独分配元数据空间，不计入 `SduLength`。

配置 [`CAN_ID_32`][id-mask] 时，掩码置位部分取配置的 CAN ID，其余位取元数据。
同时省略 ID 和掩码时，完整 ID 取自元数据。未配置 `CAN_ID_32` 时忽略掩码。

[tx-handle]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=159
[defaults]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=207
[id-mask]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=32

## 元数据

省略 `COM_META_DATA_SUPPORT` 时，`Com.h` 默认为 `STD_OFF`（`ECUC_Com_10004`）。
关闭时可省略 `COM_RX_METADATA_COUNT` 和 `COM_TX_METADATA_COUNT`，也可显式置零。
重新构建前须清除遗留的非零计数，预处理和 C 求值结果都应为零。开启时两个计数均须定义，
即使均为零也提供启用的接口。固定路由在主动触发时忽略非空的临时元数据。
四个模块的开关须保持一致。

NORMAL I-PDU 的[主机配置](com-metadata.zh-CN.md)在偏移零处支持一个四字节的
`CAN_ID_32`，缓存式 TP 使用 [CanTp 地址元组](#cantp)。
Com 每个槽位必须引用相应类型的[默认项][md-item]。对于 NORMAL，校验器沿
[PduR][pr-meta] 和 [LSduR][ls-meta] 核对 CanIf 的条目，两级路由均无法改变顺序和长度。

CAN TP 的构建检查和 `Com_Init` 共用元数据项顺序和默认值校验。Extended 使用 16 位目标地址，
Normal Fixed 和 Mixed 29 依次使用 16 位源地址、目标地址。各发送地址须能编码到帧中的一个字节。
按平台字节序存储各项。Mixed 11 和 Mixed 29 的地址扩展单独占 8 位。只检查已配置项所占的字节。
接收默认值用于收帧前的本地读取，每个地址保留完整 16 位。见 [META-29](com-metadata.zh-CN.md#验收契约)。

`host-three` 通过 ExtGroup 和 ExtWindow 接收实际 ID，接收测试还覆盖延迟处理和信号组。
MDT 验收表还为 FdData 和 FdPage 使用 FdStream 的掩码，验证影子组和数组组发送。

- 已启用元数据的自定义 ECU 将 `Com_TxMetaDataConfigType` 改为 `Com_MetaDataConfigType`，
  让 `DefaultValue` 指向静态 `Com_MetaDataValueType` 对象，并定义两个方向的计数。
  仅使用帧接口的 ECU 可沿用 `Com_CanId32Type`。
- 纯接收交叉构建也检查开关。`COM_TX_METADATA_COUNT` 和 `COM_RX_METADATA_COUNT`
  分别统计连续且唯一的槽位，任一方向可为零，未使用时不分配存储。
  带元数据的数组接口还须启用 `ComEnableSignalGroupArrayApi`。
- `COM_TX_METADATA_SHADOW_COUNT` 和 `COM_RX_METADATA_SHADOW_COUNT`
  只统计带元数据的影子组，默认均为零。非零时按本地影子组句柄提供对应的
  `Com_TxShadowSlots` 或 `Com_RxShadowSlots`。固定 ID 填零，其余按 I-PDU 句柄、
  组句柄的顺序从一连续编号。数组组没有影子缓冲区。
- `COM_RX_METADATA_DEFERRED_COUNT` 统计带元数据的延迟接收 I-PDU，默认为零。
  非零时按 I-PDU 句柄顺序将对应的 `DeferredSlot` 从一连续编号，其余填零。
- [动态接收][rx-id]要求掩码或范围软件过滤。保留实际 11 位或 29 位 ID
  及两个[格式位][id-type]。元数据独立于 FD 填充及信号字节序。

[md-item]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=163
[rx-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=33
[id-type]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=54
[pr-meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=30
[ls-meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=20

## I-PDU Callout

按 [Com 本地句柄][tx-handle]在只读配置表中绑定[同步回调](com-callouts.zh-CN.md)。
以下两项均为预编译可选函数名，每个 I-PDU 每项最多一个，缺省跳过。

- [ComIPduCallout（00387）][hook] 按方向绑定 `Com_RxIpduCallout` 或
  `Com_TxIpduCallout` 签名。
- [ComIPduTriggerTransmitCallout（00765）][pull-hook] 仅供发送取数，
  使用发送签名，可与普通发送回调并存。

外部 ECU 可在 `Com_Cfg.h` 分别选择以下两个声明头文件。两个宏都省略时沿用原绑定。

```c
#define COM_USER_CBK_HEADER_FILE "app/receiver_hooks.h"
#define COM_USER_HEADER_INCLUDE "app/receiver_notify.h"
```

- [ComUserCbkHeaderFile（10001）][hook-header] 指定接收、发送和取数回调声明。
  主机使用双引号包围的文件名，长度为 1～32 个 ASCII 字节，不计引号和终止符。
  有多个文件时，指定一个汇总头文件并在其中逐个包含。配置器在汇总前需逐个校验原始文件名。
- [ComUserHeaderInclude（10032）][user-header] 指定用户的信号及信号组通知声明，
  不受上述 32 字符上限约束。多个用户各自的可选头文件也可汇总到一个 ECU 头文件。

头文件放在 ECU 的 `include/` 目录中，需自包含并有包含保护。示例使用 `app/` 子目录，
避免双引号包含时优先读到应用源码旁的同名模板。钩子文件名长度包含该前缀。
Com 内部实现与表检查器
经 `Com_Config.h` 引入它们。公共 `Com.h` 只公开相关类型和表声明。
[应用绑定](../tests/consumer/bindings.c)和实现应包含同一组声明，以便编译器核对原型。
应用链接所有已配置的函数。[停组回调](#停组发送错误回调)由 ECU 表直接引用，
检查器也要链接该函数。检查器不执行应用回调。

`COM_RX_CALLOUT_COUNT` 和 `COM_TX_CALLOUT_COUNT` 分别指定收发回调数量，默认零。
启用时，`CalloutSlot` 从 1 开始选择 `Com_RxIpduCallouts` 或
`Com_TxIpduCallouts` 中的函数。取数用 `TriggerTransmitCalloutSlot`
独立索引同一发送表。零只跳过对应回调。原生检查器校验编号，
应用链接类型匹配的函数表，`Com_Init` 拒绝空表项。

自定义表使用指定成员初始化并重新编译。删除原发送预留字段 `Callout` 和
`TriggerTransmitCallout`，省略未用槽位。仅当发送回调数非零时声明对应的类型和表。
Large Data Path 禁用回调。

[hook]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=158
[pull-hook]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=160
[hook-header]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=146
[user-header]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=196

## 跨模块取数

[取数路由](com-trigger-transmit.zh-CN.md)按路径从
[CanIfTxPduTriggerTransmit][pull-pdu]（默认关闭）派生供数方式，
同步到 Com 和两级路由。Com 的可选回调槽位独立选择加工函数。共享 HTH 仍允许直接写入。

[host-three](../config/host-three/src/TxProvision.h) 默认对 FdStream 和 FdPage 取数。
四个模块的 `*_TRIGGER_TRANSMIT_SUPPORT` 与 `CAN_TRIGGER_TRANSMIT_ENABLE` 同步开关。
主机每个模块只有一个发送分区，`*_TX_PARTITION` 须一致。
用 `CAN_OBJECT_PAYLOAD_LENGTH` 指定 HTH 的字节容量。开启取数时，
两个路由模块都要提供 `*_TxPullSources` 和 `*_TxPullDestinations`。
纯直发表保留 `TriggerTransmit` 默认假值，无需取数映射。

- 要求 PduR 两侧的模块绑定支持 [PduRTriggertransmit][pull-pdur]，
  开启 [CanIfTriggerTransmitSupport][pull-if] 和 HTH 的
  [CanTriggerTransmitEnable][pull-can]。NM 保持直接发送。
- 校验 [PduR][pull-path] 和 [LSduR][pull-part] 各段均在同一分区、元数据类型一致，
  最大载荷符合帧格式。若配置 [CanObjectPayloadLength][pull-can]，
  容量须覆盖[共享 HTH 上的全部 PDU][pull-size]，包括直接发送和 NM。
- 逐条反查至原 Com 句柄，取数与确认共用 [PduRDestPduHandleId][pull-dest]。
  本地 Com 发送不使用网关参数 [PduRDestPduDataProvision][pull-gw]。

[pull-pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=115
[pull-dest]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=128
[pull-if]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=184
[pull-pdu]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=193
[pull-can]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=127
[pull-size]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=128
[pull-gw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=127
[pull-part]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=30
[pull-path]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=64

## 保留 IF 缓冲区

两套 CAN 主机只在调用期间借用载荷。
[CanIf 约束 00017][keep-can] 限定只有 CAN XL 可配置 `KeepLocalPduBuffer`。
经典 CAN 和 CAN FD 的原生及目标检查均拒绝任一方向保留槽数非零或启用 PduR 释放接口。
[Com 约束 00960][tp-copy] 还禁止 TP 收发两侧保留本地缓冲区。

[独立 Com 测试](../tests/unit/Com/retained/test_copy.c)使用带独立 PduR 绑定的串行 IF 对端。
仅此配置验证[缓冲式异步复制][copy-com]，没有接入 CAN XL 驱动。

- `COM_RX_RETAINED_COUNT`、`COM_TX_RETAINED_COUNT` 默认为零。启用时，
  各方向按 Com 句柄顺序从 1 连续分配 `Retention.Slot`，不得重复或跳号，
  实际用量须等于声明数量。编译期检查各方向的保留槽数与 TP 数之和不超过该方向的 I-PDU 数，
  `Com_Init` 再核对实际槽位。混合配置收发方向各有一条 TP 路由，另有三条接收、
  两条发送保留 IF 路由，正好占满四个接收位置和三个发送位置。仅借用载荷时槽号和对齐值均为零。
  保留缓冲区只适用于直接交付且无元数据的 NORMAL 路由，不支持经路由反向取数。
  独立调用 `Com_TriggerTransmit` 会复制到调用方缓冲区并占用下一次确认。
  已排入当拍提交或仍有结果待返回时，拒绝竞争取数并保留调用方输出。
  每次接受后须返回一次结果，停组后也一样。周期或重复发送须在下次到期前确认，
  串行对端不支持同一句柄的多笔发送同时在途。
- `Retention.Alignment` 填解析后的字节数。当前支持 1、2、4、8，ECUC 默认值为 2。
  任一方向启用保留时，本核 `COM_DMA_THRESHOLD` 须为 1～65535 字节
  （`ECUC_EcuC_00087`、`ECUC_EcuC_00088`、`ECUC_EcuC_00094`）。
  同一路径各层的保留与对齐设置应一致。
- 描述符只在调用期间有效。发送镜像保持至确认或最后一个所属组停止。
  停组后对端须停止访问。
  被拒绝的请求不占用镜像。
- 接收侧设置 `PDUR_COM_RELEASE_RX_BUFFER` 为 `STD_ON`，提供
  `PduR_ComReleaseRxBuffer` 和 `Aosar_ComStartRxCopy`。每个 Com 目标句柄至多对应
  一个未释放的可读源缓冲区。长度小于或等于阈值时同步处理，超过阈值时仅复制配置范围内的字节。
  DEFERRED 接收或 I-PDU 中任一信号或信号组配置了 Rx ACK 时，Com 将 `finishInline`
  设为真。适配层须在本次调用内返回最终结果，不再回调，无法按时完成则拒绝。
  该参数为假且复制获接受时，须在停止访问两侧缓冲区后同步或稍后回调一次
  `Aosar_ComRxCopyComplete`。拒绝后不得回调。共享计时器到期不会释放源缓冲区，
  仍须完成复制，让 Com 处理独立字段并归还源缓冲区一次，见 [DIAG-07](host-runtime.zh-CN.md#com-诊断)。
  目标区预留 64 字节及 7 字节对齐余量。适配层处理未对齐部分和缓存维护
  （[BSW General §7.1.21][copy-bsw]，草案）。反初始化前须结束复制，排空或中止发送。
  完成通知须与 Com 串行执行。

[keep-can]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=232
[copy-com]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=65
[copy-bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=53

## 缓冲式 TP

Com 表改用 32 位的位号和组字节范围，需重新编译。接收表的 `SignalProcessing`
移至末尾，请使用指定初始化器。`Layout.Type` 对应
[ComIPduType][tp-type]，取 `COM_NORMAL`（默认）或 `COM_TP`。
布局校验按表顺序累计 TP 容量上限，收发分别计量。两套 CAN 主机保留零 TP 容量。
[测试 ECU](../tests/unit/Com/tp/Com_Cfg.h) 通过 PduR 将测试替身接到 [Com 接收](com-tp.zh-CN.md)。

`PDUR_TP_RX_ROUTE_COUNT` 与 `COM_RX_TP_COUNT` 相等，默认零。
`PduR_TpRxRoutes` 按 CanTp 使用的本地回调句柄索引，与 LSduR 分开。
各源不得共用 Com 目的 I-PDU，仅开始接收时要求提供已配置的地址。

[主机检查器](../config/tp_routes.h)按对端 N-SDU 句柄索引 `Aosar_TpRxBindings` 和
`Aosar_TpTxBindings`，空闲项清零。核对 SDU 上限、地址宽度和回调。
测试对端的零字节地址表示普通寻址。8 字节帧预留一个 PCI 字节，长帧预留两个，
Extended 和 Mixed 另留一个地址字节。超过单帧容量时，接收数据需发送 FC，
发送数据需接收 FC。帧端点单独校验。

`COM_RX_TP_COUNT` 为 TP 接收项数，默认零。`TpSlot` 按句柄顺序从一编号，NORMAL 填零。
`COM_RX_TP_BYTES` 容纳各项上限之和，`COM_RX_TP_MAX_LENGTH` 容纳最大 SDU。

配置表含 `TpAddressLength` 时，NORMAL 和无元数据 TP 均填零。
其余按 [CanTp 布局](#cantp)填 1、2、4 或 5 字节。
旧的三字节 Mixed 29 地址改为两个 16 位地址加扩展字节，重新编译全部配置表。
Com 校验总长并仅复制相应字节。任一方向同时启用 TP 和元数据时，
该 ECU 的元数据槽位扩至五字节。NORMAL 仍只交换四字节。

[发送 ECU](../tests/unit/Com/tptx/Com_Cfg.h)沿用相同的槽位和地址规则。
`COM_TX_TP_COUNT` 默认零。实时数据池和快照池各占 `COM_TX_TP_BYTES` 字节，
`COM_TX_TP_MAX_LENGTH` 容纳最大 SDU。各影子区和各层主动发送回调预览按最大镜像预留空间。
预编译开关 `COM_CANCELLATION_SUPPORT` 默认为 `STD_ON`（`ECUC_Com_10000`）。
设为 `STD_OFF` 时，Com 不再引用 `PduR_ComCancelTransmit`，配置检查拒绝任何
`CancelOnTimeout` 请求。该 I-PDU 标志默认关闭，仅受监控的 TP 发送 I-PDU
且对应 N-SDU 已开启 `CanTpTc` 时可用。检查器按回程映射核对下层 ID 与 Com 句柄。
当前 CanIf 路径不支持取消 NORMAL 帧。Com 接收监控到期时不请求取消，
`SWS_Com_00708` 规定的是发送超时行为。

每个 Com 发送 I-PDU 独占一个 `PduRId`。PduR 源句柄先排 NORMAL，再排 TP，
与 Com 表顺序无关。`Com_Init` 在加载发送数据前核对范围、类型和唯一性，
查重时复用已完成信号归属检查的标记数组。构建时还核对下层往返映射。
每个 TP 源句柄映射到一个 CanTp N-SDU。回程句柄独立映射。需要地址的路由启用 `RequiresMetaData`。
测试 ECU 在启动前核对对端回程句柄和地址要求。停组后需排空旧结果再复用路由。

缓冲式 TP 要求关闭 `ComIPduLargeData` 和 [KeepLocalPduBuffer][tp-copy]。
长度和 UINT8_DYN 不决定接口。若已配置 NORMAL 路由，须予以保留。
TP 禁用取数回调和 TRIGGER_TRANSMIT 清位。
DIRECT 或 MIXED 启用重复发送时拒绝更新位（CONSTR_00310）。

仅为 TP 按配置的 SDU 上限分配互不重叠的静态空间。缩窄前检查总量、位号、组范围和偏移。
动态尾部最多一个，按字节对齐，位于其余字段和更新位之后。

## CanTp

提供 `include/CanTp_Cfg.h` 即启用运行库。仅用 IF 的 ECU 可省略该头文件。
若提供配置源文件却缺少对应头文件，构建拒绝该配置。

`CANTP_CHANNEL_CAPACITY` 限定静态容量（1～65535，默认 1）。两套主机均预留两个通道，
不启用 TP 路由。

在 `src/CanTp_Cfg.c` 中包含 `<CanTp_Channels.h>`，将手填通道数改成
`.ChannelCount = AOSAR_CANTP_CHANNEL_COUNT`。为每个收发 N-SDU 指定
`Link.Channel`，编号从零开始连续分配。主机工具先将通道数置零占位，
编译同一份配置表，合并收发方向的通道编号，共享通道只计一次（SWS_CanTp_00289）。
推导工具链接所选 ECU 的全部配置表。若数组定义在其他配置源文件中，
须在共享头文件中声明完整的数组长度。
路由为空、编号有空洞或超出静态容量时构建失败。生成的头文件保留在构建目录中。
该宏仅用于填写 `ChannelCount`，路由定义不能依赖推导结果。

`CanTp_Init` 按路由复核生成的通道数，同时复查周期、表边界和帧引用。
配置须保持只读，直至关闭或重新初始化成功。关闭 DET 时配置被拒仍保留旧状态。
开启 DET 时，[生命周期错误](cantp.zh-CN.md#生命周期)会终止主机。

启用 TP 接收路由和发送帧时，`AOSAR_CANTP_OVFLW_QUEUE_DEPTH`（1～65535，默认 2）
按通道预留待发 OVFLW 位置。按句柄释放前的最大突发量配置，通道间不再借用空位。
核对静态内存用量并确保每条回复能在 N_Br 内提交。提交后单独监控 N_Ar。

当 ECU 提供 `src/CanTp_Cfg.c` 时，[构建检查](#构建阶段的-ecu-校验)还会校验
[`CanTp_Config`](../bsw/communication/CanTp/config/CanTp_Config.h) 并推导通道头。
无这些表时，LSduR 收发 TP 帧计数在预处理和 C 编译阶段都必须为零。
`CanTp_Init` 在改变状态前复核编入的容量和计时参数。

用 `CANTP_TABLE(array)` 绑定完整的帧表和 N-SDU 数组，按数组推导行数，空表省略。
在 `CanTp_Cfg.h` 中独立设置 `CANTP_CHANGE_PARAMETER_API` 和
`CANTP_READ_PARAMETER_API`（均默认 `STD_ON`）。即使没有配置表，
预处理和 C 编译也必须对每个开关选中相同的 `STD_ON` 或 `STD_OFF`。
在同一头文件中用 `CANTP_RX_NSDU_COUNT` 和 `CANTP_TX_NSDU_COUNT` 声明各方向
本地 ID 空间的大小，包含空位。空方向可填零。最大合法 ID 为 65535，对应数量
65536（ECUC 00301、00268）。空位不产生路由。PduR 初始化时按每个可能的 ID
一位检查发送目标是否重复，按 32 位字向上取整。配置 65536 个槽位时，光是位图
就占用 8 KiB 栈。应在目标构建中测量完整初始化调用链的栈用量，计入其他局部数组
以及共用该栈的中断。栈空间有限时宜采用紧凑编号。
使用 ECU 表时，通道推导和初始化按方向检查 `Id` 是否在声明的 N-SDU 范围内，
按 PduR 的 TP 路由数校验 `CallbackId`。省略某方向的 PduR 路由数表示该方向没有回调，
即使 LSduR 仍传递反向 FC。按帧数校验所有槽的 `LSduRId`，包括备用槽。
未声明 N-SDU 数量的独立测试替身可使用 `PduIdType` 全范围。

例如，[ADR-46](cantp-addressing.zh-CN.md#验收契约) 的收发方向各有五条路由。
接收 ID 为 0–3 和 65535 时需要 65536 个槽位，发送 ID 为 0–4 时只需五个。
对调两组 ID 后，所需容量也随之对调。PduR 目标位图仅取决于发送容量。

[ADR-47](cantp-addressing.zh-CN.md#验收契约)用发送 ID 31 和 32 跨越位图的
字边界，所需容量分别为 32 和 33。Linux 夹具的 Generic 和原生构建使用同一
x86-64 ABI，因此每次修正头文件后都能读回两种配置表对象。

[ADR-48](cantp-addressing.zh-CN.md#验收契约) 将发送容量从 65 减至 64 后，
ID 64 越界。将第五条发送路由的 ID 和 PduR 目标一起改为 63 即可恢复有效绑定，
接收 ID 保持不变。接收方向也单独检查缩容后的恢复。

[ADR-49](cantp-addressing.zh-CN.md#验收契约)还检查缩容后 ID 的唯一性。
容量为 5 且 ID 0 至 3 已分配时，只有 ID 4 可替换 ID 5。收发方向
分别验证，恢复后读回原生和 Generic 配置表。

[ADR-50](cantp-addressing.zh-CN.md#验收契约)对稀疏 ID 验证同一查重规则。
容量从 1025 缩至 1024 时，最大合法 ID 从 1024 变为 1023。容量从
64513 缩至 64512 时，ID 64512 改为 64511。按每 1024 个 ID 分组，
这两次修正分别跨过第一条和最后一条组间边界。跨组前后 ID 0 至 3
都已被占用。

[ADR-51](cantp-addressing.zh-CN.md#验收契约)把已占用的 ID 分布到
位图分组 0、1 和 62。容量从 64514 缩小一位后，最大合法 ID 从
64513 变为 64512。第 62 组的 64511 仍已占用，修正后的 64512
属于第 63 组。整个测试中回调 ID 保持不变。

[ADR-52](cantp-addressing.zh-CN.md#验收契约)让第 63 组的 ID 64512 和
65533 保持占用。单侧从满容量缩减一个槽位后，最后一个合法 ID 为 65534。
原生和 Generic 两种对象中的收发回调 ID 都必须保持为 0 至 4，
恢复 ID 65535 后仍须逐行核对。

[ADR-53](cantp-addressing.zh-CN.md#验收契约)将第 63 组的两个 ID 降序排列。
收发两个方向均须拒绝重复绑定，结果与行序无关。从 65535 或 65536 个
槽位缩减一个后，最后一个合法 ID 分别为 65533 或 65534。

[ADR-54](cantp-addressing.zh-CN.md#验收契约)在收发容量为 65507/65536
和 65536/65507 时将 65504 排在 65503 前，跨越 32 位字边界。两侧容量
均为 65536 时将 64512 排在 64511 前，跨越第 63 和 62 组。每次只缩减
一侧的一个槽位，仅将该侧第五个 ID 修正为 65505 或 65534。每次构建
成功后，从原生和 Generic 目标对象核对两侧全部五行绑定和回调 ID。

[ADR-55](cantp-addressing.zh-CN.md#验收契约)在第 63 组内将 65472 排在
65471 前，跨第 62 和 61 组将 63488 排在 63487 前。分别将 65475 和 63491
个槽位与 65536 配对，互换收发方向。每次缩减一侧容量后，逐一拒绝四个
已占用的 ID。仅修正第五行，按容量改为 65473、63489 或 65534。每次
修正和恢复后均读回原生和目标对象。

[ADR-56](cantp-addressing.zh-CN.md#验收契约)在 65507 个槽位时将 65503
排在 65504 前，在 61443 个槽位时将 61440 排在 61439 前。分别与 65536
个槽位配对并互换收发方向。单侧缩容后逐一拒绝已占用 ID，只将该侧
第五行修正为 65505、61441 或 65534。修正和恢复后均核对原生和目标
对象的全部五行绑定、回调 ID 及 PduR 发送目标。

[ADR-57](cantp-addressing.zh-CN.md#验收契约)反转此前两组 ID 的排列。
61443 个槽位时将 61439 排在 61440 前，65475 个槽位时将 65471
排在 65472 前。分别与 65536 个槽位配对并互换收发方向。单侧缩容后
逐一拒绝四个已占用 ID，仅将第五行修正为 61441、65473 或 65534。
每次修正和恢复后均按 ADR-56 读回原生和目标对象。

[ADR-58](cantp-addressing.zh-CN.md#验收契约)在 60419 个槽位时将
60415 排在 60416 前，在 65443 个槽位时将 65439 排在 65440 前。
分别与 65536 个槽位配对并互换收发方向。单侧缩容后逐一拒绝四个
已占用 ID，仅将该侧第五行修正为 60417、65441 或 65534。每次修正
和恢复后均按 ADR-56 读回原生和目标对象。

[ADR-59](cantp-addressing.zh-CN.md#验收契约)将两对 ID 分别倒序排列为
60416/60415 和 65440/65439，容量与修正值不变。两个方向都必须拒绝
四个已占用 ID。修正与恢复后分别从原生和 Generic 构建读回 N-SDU ID、
回调句柄及 PduR 目标。

[ADR-60](cantp-addressing.zh-CN.md#验收契约)核对跨 1024 个 ID 分组的
倒序 ID 59392/59391 和跨 32 位字的 65408/65407。容量 59395 或 65411
分别与 65536 双向配对。单侧缩容一位后，四个已占用 ID 均须拒绝。
按原容量分别用 59393、65409 或 65534 修正。修正后及恢复原表和容量后，
均读回原生和 Generic 构建结果。

[ADR-61](cantp-addressing.zh-CN.md#验收契约)将相同 ID 改为升序
59391/59392 和 65407/65408，沿用上述容量与修正位置。分别缩小接收和
发送空间，逐个拒绝已占用的 ID。修正和恢复后均读回原生与 Generic
对象。仅 N-SDU ID 和 PduR 目标改变，回调句柄保持连续。

[ADR-62](cantp-addressing.zh-CN.md#验收契约)以倒序跨过 58368/58367
（每组 1024 个 ID）和 65376/65375（每字 32 位）。起始容量 58371 或
65379 分别与 65536 配对，互换收发方向复测。每次仅将一侧容量缩至
58370、65378 或 65535，拒绝原第五项 ID 和四个已占用 ID，再将第五项
分别修正为 58369、65377 或 65534。修正后及恢复原表和容量后均读回
原生和 Generic 对象。最后再次核对连续绑定。

[ADR-63](cantp-addressing.zh-CN.md#验收契约)以升序 ID 58367/58368
和 65375/65376 复测 ADR-62。沿用相同起始容量，单侧缩容一位后使用
相同的修复 ID。收发两侧均须逐个拒绝已占用 ID，并在修复及恢复后
从两种构建对象读回 N-SDU ID、回调句柄和 PduR 目标。

[ADR-64](cantp-addressing.zh-CN.md#验收契约)以 57343/57344 跨位图分组，
以 65343/65344 跨位图字。起始容量 57347 或 65347 分别与 65536
配对，收发互换。单侧缩容一位后，连续两次拒绝旧的末位 ID，再逐个
拒绝已占用的 0、1023 和两个边界 ID。仅修正缩容侧的末位 ID，按上述
三种起始容量分别改为 57345、65345 或 65534。修复和恢复后均从
原生及目标对象读回 N-SDU ID、回调句柄和 PduR 目标。

[ADR-65](cantp-addressing.zh-CN.md#验收契约)把第三、第四项绑定改为
倒序的 57344/57343 和 65344/65343，前两项仍为 0 和 1023。
收发互换，每次仅将一侧的容量 57347、65347 或 65536 减一。
连续两次拒绝旧末位 ID，逐个拒绝四个重复 ID，再将第五项分别
修正为 57345、65345 或 65534。修复和恢复后都从两种对象核对
N-SDU ID、连续的回调句柄及 PduR 目标。

[ADR-66](cantp-addressing.zh-CN.md#验收契约)保留 0 和 1023，随后
用 56320/56319 倒序跨越 1024 个 ID 的分组边界，或用 65312/65311
倒序跨越 32 位字边界。较小容量与 65536 配对，收发互换。每次只将
一侧容量从 56323、65315 或 65536 减至 56322、65314 或 65535。
连续两次拒绝旧末位 ID，逐一拒绝四个已占用的 ID，再把第五项分别
修正为 56321、65313 或 65534。修复后及恢复容量后，均从原生和
Generic 目标对象读回 N-SDU ID、回调句柄及 PduR 目标。

[ADR-67](cantp-addressing.zh-CN.md#验收契约)增加升序的
56319/56320 和 65311/65312，容量及修复 ID 沿用 ADR-66。
收发容量互换后同样执行增量构建。单侧缩容后连续两次拒绝旧 ID，
修正后构建通过，再次写回旧 ID 时仍须拒绝，随后恢复容量。

上述每组绑定均由[读回程序](../tests/integration/cantp/stack/check_pdur.c)
分别复制原生和目标对象中的收发两张五行表。每个方向用四个已占用
ID 逐一替换第五项，调用 `CanTp_DeriveChannelCount` 检查拒绝，再验证
恢复后的副本。每组收发容量不对称的稀疏绑定可少构建八次。密集绑定
和两侧满量程的稀疏绑定仍在实际构建中检查重复 ID。读回时还逐项
核对 PduR 接收路由的 `ComId`。仅在 Generic 目标对象中互换经典 CAN
和 FD 的接收目标，即使两个 ID 都在范围内且互不重复，读回仍须报错，
恢复后须通过。

[ADR-68](cantp-addressing.zh-CN.md#验收契约)保留 0 和 1023，
再用 55295/55296 跨越 1024 个 ID 的分组边界，或用 65279/65280
跨越 32 位字边界。较小容量与 65536 配对，收发互换。单侧容量由
55299、65283 或 65536 减至 55298、65282 或 65535 时，仅将第五个
ID 分别修正为 55297、65281 或 65534。查重、拒绝和恢复沿用 ADR-67。
读回失败时显示对象、四个固定 ID、第五行预期的收发 ID，以及实际
和预期退出码。

[ADR-69](cantp-addressing.zh-CN.md#验收契约)将 ADR-68 扩展到两张 PduR
表的全部两两互换。每次变更绑定并构建成功后，读回五条接收目标和回到
原 Com I-PDU 的发送确认。仅 Normal Fixed 和 Mixed 29 要求接收地址元数据。
两两交换接收目标或发送确认，各十种，或逐项翻转五个接收元数据标志。
原生检查器须拒绝这 25 种修改。再分别仅修改 Generic 对象，原生读回
仍须通过，目标读回应区分接收目标（2）、发送确认（3）或接收标志（4）
错误。即使退出码相同，不同修改的目标对象摘要也须不同。还原后再次
核对两种对象。

[ADR-70](cantp-addressing.zh-CN.md#验收契约)还将五个 Com ID 循环移位
一至四位，每次只改接收表或发送确认表。移位后 ID 仍然唯一，元数据标志
留在原位。包括八种移位在内，全部 33 种修改均执行上述检查。
这些检查只在 `cantp_cross_config` 中执行，稀疏 ID 组不重复执行。

Linux CTest 在独立目录中运行 `cantp_cross_config` 和 `cantp_cross_sparse`。
前者检查配置变动、稠密 ID、ADR-51 至 ADR-56 及路由映射，后者检查
ADR-57 至 ADR-69 的稀疏 ID 边界。在 ADR-68 相同的容量和修复位置下，
用 55296/55295 和 65280/65279 倒序复测。每次缩容、连续拒绝和恢复
都在同一个增量构建目录内完成。两组均恢复稠密绑定并读回原生和 Generic 对象。
运行 `cross.cmake` 时不指定分组，在同一个目录中依次运行两个默认组。

[ADR-73](cantp-addressing.zh-CN.md#验收契约)对每组原始容量只编译一次
PduR 绑定读回检查器。每次修复 ID 时单独编译。恢复头文件后复用
最初的检查器对象，重新构建 PduR。每次读回仍分别链接并运行当前的原生
和 Generic 配置对象。两个默认 CTest 组共检查 92 组容量，每组减少两次
检查器编译。连续拒绝、恢复和路由检查均保留。

[ADR-71](cantp-addressing.zh-CN.md#验收契约)在 Linux 上单独提供五条路由的
全排列检查。确认主机可找到 GCC 和 Ninja 后，在仓库根目录执行。

```sh
mkdir -p .build/cantp-permutations
CMAKE_BUILD_PARALLEL_LEVEL=2 cmake -E chdir .build/cantp-permutations \
  cmake -Droot="$PWD" -Dcompiler="$(command -v gcc)" -Dgroup=permutations \
  -P "$PWD/tests/integration/cantp/cross.cmake"
```

以正确顺序为对照。每张表的另外 119 种排列均须被原生检查器拒绝，
另一张表和全部元数据标志保持不变。随后只改 Generic 对象，核对接收或
发送确认的错误码。目标对象须有 238 份不同的摘要，最后恢复并读回两端
绑定。此组跳过 ID 遍历，仅按需执行。CTest 和 CI 保留 ADR-70 的 33 种检查。

启用配置表时，CanTp 每个方向最多支持 65536 个 PduR TP 回调和 65536 个
LSduR TP 帧。本地数据帧 ID 65535 直接使用行索引 65535。反向 FC 选择该 ID
时须将 `FcSlot` 设为 65536，零表示没有 FC。集成 ECU 时先预留 IF 和 NM
占用的前缀。面向 CanIf 的 LSduR 输入表和确认表各有 65536 个可寻址槽位，
须分别检查收发方向的剩余容量。例如 `host-three` 预留两个 NM 句柄以及
接收十个、发送四个 IF 句柄，留给 TP 的接收槽位最多 65524 个，发送槽位
最多 65530 个。其他模块可能有更严格的限制。

通道推导、[原生检查器](../config/check_cantp.c)和 `CanTp_Init` 分别对收发两个
方向的三类句柄查重。每条 N-SDU 各有独立的 `Id` 和 PduR 单播回调 `CallbackId`。
每个帧表行的 `LSduRId` 必须唯一，包括备用行。多条连接共享帧时引用同一行即可。
不同类别或相反方向可以复用相同数值。CanTp 每组检查 1024 个句柄，复用一张
128 字节位图，首轮后跳过空组。每类每方向最多扫描 64 次。目标栈预算须覆盖完整
调用链。原生检查器还校验实际跨模块路由，勿重复填写对端表。
通道从零连续编号。帧表按指示或确认句柄索引，`FcSlot` 为反向帧索引加一，零表示无 FC。
通道推导、原生检查器和 `CanTp_Init` 校验每个帧槽，包括备用槽。
经典 CAN 的配置容量为 8 字节。CAN FD 允许 8、12、16、20、24、32、48 或 64 字节，
即使容量为 8 字节也须开启 `FlexibleDataRate`。数据帧和反向 FC 的 FDF 必须一致，
容量可不同。线上实际帧长可以小于配置容量。

接收上限与 TX_DL 独立。例如，接收上限为 64 字节的 FD 路由可以收到 12 字节
的 FF。BS 为 2 时，后续两帧满长 CF 的有效载荷在 Normal Fixed 下共 22 字节，
在 Mixed 29 下共 20 字节。末块只需剩余载荷空间。计算缓冲区需求时排除 PCI、
地址前缀和 DLC 填充（[ADR-33](cantp-addressing.zh-CN.md#验收契约)）。

CanIf 输出长度须匹配路由指向的 CanTp **发送帧**。FD 接收容量为 12 字节、
发送容量为 64 字节时，输出须为 64 字节。收发容量对调时，输出须为 12 字节
（[ADR-34](cantp-addressing.zh-CN.md#验收契约)）。两者都小于 64 字节时
同样适用。接收 16 字节、发送 48 字节时，输出应为 48 字节
（[ADR-35](cantp-addressing.zh-CN.md#验收契约)）。

在 `CanTp_Cfg.h` 中设置 `CANTP_FLEXIBLE_DATA_RATE_SUPPORT`（ECUC 00305，
默认 `STD_ON`）。设为 `STD_OFF` 时，即使当前帧槽全部使用经典 CAN，各表也必须将
`FlexibleDataRate` 置为假。设为 `STD_ON` 时，各表仍须单独启用 FD。
通道推导、原生检查器与 `CanTp_Init` 均在接受配置前检查这一限制。
开关不改变表布局，收发仍复用原有帧处理代码。

无 FC 时，原生检查器与 `CanTp_Init` 执行相同的单帧上限。物理接收最多 7 字节，
带地址前缀时最多 6 字节。CAN FD 对端也可能以 8 字节 FF 起始，因此同样受限。
更大的物理接收上限须配置反向 FC 及其定时参数。功能寻址的 `FcSlot` 必须为零。
功能接收和本地发送可用配置帧的单帧容量（64 字节 FD 帧可承载 62 或 61 字节）。

N-SDU 载荷上限取 `Link.Length` 的完整 32 位。无 FC 时，65537 字节的低 16 位
虽为 1，仍超过单帧容量。有 FC 时，原生检查器分方向核对完整上限与 Com I-PDU 长度。
[TP-43](cantp.zh-CN.md#tp-43-扩展首帧长度)每次只给一个方向的上限增加 65536，
保持帧容量不变。

`LSDUR_TP_RX_ROUTE_COUNT` 和 `LSDUR_TP_TX_ROUTE_COUNT` 分别等于对应方向的帧数。
PduR 和 LSduR 各方向计数为零或为正的判断在预处理与 C 编译时必须一致。
即使数据单向传输，也要计入反向 FC 帧。
CanIf 指示和确认句柄排在 IF 与 NM 之后。`LSduRId` 从零索引本方向的 TP 表。
接收映射到 CanTp 帧，发送映射到 CanIf 直发 PDU，确认映射回原帧。
CanIf 发送行号可以与 `ConfirmationId` 不同。先检查确认句柄属于 TP 区间，
再减去 IF 和 NM 数量。数据帧和反向 FC 均以此槽位查
`LSduR_TpTxConfirmations`（[ADR-31](cantp-addressing.zh-CN.md#验收契约)）。
接收 N-SDU 的 `DataFrame` 索引 `RxFrames`，非零 `FcSlot` 选择
`TxFrames[FcSlot - 1]`。发送 N-SDU 的两张表对调。即使回环，两个索引也可不同。
分别按各自的表校验帧索引，并核对数据和 FC 的总线类型一致
（[ADR-32](cantp-addressing.zh-CN.md#验收契约)）。
[帧校验](../config/tp_frames.h)要求接收最小长度为 1，固定 ID 精确匹配，发送容量一致。

将标量 `Source`、`Target`、`Extension` 分别改为 `NSa`、`NTa`、`NAe`。
按[地址容器要求](cantp-addressing.zh-CN.md#地址来源)用 `{ value, TRUE }` 表示已配置，
零值也要显式填写。未用字段可省略。
关闭 DynId 时，静态 29 位数据 ID 可提供省略的地址字节，显式值和反向 FC 必须与之相符。
PF 与优先级、IDE 和 FDF 分开检查。收窄动态接收掩码后，CanIf 仍须能选中全部要求的
地址，包括反向 FC。动态 ID 固定连接开启 `DynId` 和 `CanId32`，关闭 `Generic`，
配置两个地址字节，Mixed 29 另配 `NAe`。仅帧路径携带元数据。

固定周期任务在 `CanTp_Cfg.h` 中定义 `CANTP_MAIN_FUNCTION_PERIOD_US`，
取 `uint32` 范围内的正整数，单位为微秒。调度任务和各表的 `PeriodUs` 使用同一
常量（ECUC 00240）。周期不一致时，通道推导、原生校验和 `CanTp_Init` 均在表生效前
拒绝该配置。省略此宏时仍沿用表中非零周期，由集成方确保任务与所选表的周期一致。

计时使用微秒，`NbrUs` 包含 N_Ar。分别向上取整两个计时间隔并各计一次调度抖动，
与对端超时的 90% 严格比较。N_Cs 已含剩余 STmin，再加 N_As。
即使只发单帧也需 N_Cs。`STmin` 采用 FC 线码。
物理接收按最短 RX_DL（8 字节）检查反向 FC 和 CF 间隔，CAN FD 也适用。
可能需要两个 CF 时，即使 BS 为 1，STmin 也必须小于 N_Cr 的 90%。
本地检查无法验证远端发送方的时钟和 N_As。
默认发送源地址和目标地址在编码前均须能用一个字节表示。

[计时运算](cantp.zh-CN.md#tp-44-计时预算与序号异常)须能容纳周期取整、两倍
`JitterUs` 和 90% 比较两侧的乘积。将取整后的预算与以微秒为单位的对端时限比较。
对端时限也向上取整可能误放行超预算配置。例如任务周期为 1 ms、无抖动且
N_Br 和 N_Ar 各为 2 ms 时，对端 N_Bs 至少需要 4445 微秒。4444 和 4445
微秒都在第五拍到期，但只有后者满足余量要求
（[ADR-36](cantp-addressing.zh-CN.md#验收契约)）。
`JitterUs` 为 1 时，两个计时器各加 1 微秒，本地预算增至 4002 微秒，
高于 4446 微秒的 90%，低于 4447 微秒的 90%。每条接收路由都要独立检查
（[ADR-37](cantp-addressing.zh-CN.md#验收契约)）。

[ADR-38](cantp-addressing.zh-CN.md#验收契约)还检查等值边界。每个计时器的
抖动为 7 微秒时，4014 微秒恰好是 4460 微秒的 90%。每条路由都应拒绝
4460 微秒、接受 4461 微秒。另一组配置将每个计时器的抖动设为 2 微秒。
前四条路由的 N_Br 和 N_Ar 分别为 1999 和 2000 微秒，四拍加抖动后满足
对端 N_Bs 为 4449 微秒的预算。末条路由将 4000 微秒拆为 2001 和 1999
微秒，分别需要三拍和两拍。本地预算为 5004 微秒，对端时限至少需要
5561 微秒。若对总和取整，或误用首条路由的任一计时配置，都会误放行
5560 微秒。

[ADR-39](cantp-addressing.zh-CN.md#验收契约)让五条接收路由轮流使用五拍
预算。每条路由都检查 N_Br 和 N_Ar 为 2001/1999 和 1999/2001 微秒的
两种组合，其余四条路由各自保留四拍预算。当 N_Ar 为 1999 微秒时，
误用相邻路由的 3999 微秒总预算会使 N_Br 缩短到两拍。当 N_Ar 为
2001 微秒时，同样的错误不会改变拍数。原生检查器还将两个区间分别取
1、999、1000、1001、1999、2000、2001、2999 和 3000 微秒，
每个计时器叠加 0、1、2 或 7 微秒抖动。本地预算为 B 微秒时，
对端时限为 `floor(10 × B / 9)` 微秒应拒绝，
再加 1 微秒应通过。测试使用预先列出的拍数，在经典 CAN 和 CAN FD 上
共检查 1296 个边界值。

[ADR-40](cantp-addressing.zh-CN.md#验收契约)在发送侧沿用相同的时长、
抖动和边界组合，新增 1296 次检查，双向共 2592 次。`NcsUs` 不含
`NasUs`，两者分别向上取整并各计一次抖动后，与 `PeerNcrUs` 比较。
接收端使用自己的 `NcrUs`。增量交叉构建逐条检查五条发送路由。
无抖动且两段时长为 3000/2000 微秒时，拒绝对端时限 5555 微秒，
接受 5556 微秒。再让五条路由轮流使用 2001/1999 和 1999/2001 微秒，
其余路由保持 2000/2000 微秒。每个计时器加 2 微秒抖动后，
5004 微秒恰为 5560 微秒的 90%，应拒绝等值，接受 5561 微秒。

[ADR-41](cantp-addressing.zh-CN.md#验收契约)分别在经典 CAN 的 8 字节路由
和 CAN FD 的 64 字节路由上检查全部 STmin 字节值。对 137 个有效编码
（0x00–0x7F 和 0xF1–0xF9），以微秒计，N_Cr 为
`floor(10 × 间隔 / 9)` 时拒绝，再加 1 微秒时接受。间隔为零时
N_Cr 仍须为正。其余 119 个保留编码即使在 N_Cr 为 150 毫秒时也应拒绝。
增量交叉构建在 1001 微秒时接受 0xF9，在 1000 微秒时拒绝，并在
150 毫秒时验证 0xF9 可用、0xFA 不可用。
STmin 为 0x7F 时，N_Cr 取 477218588、477218589 和 4294967295 微秒
均应通过。前两个值位于 N_Cr 乘以 9 超出 32 位范围的临界点两侧，
最后一个值为主机配置上限。

[ADR-42](cantp-addressing.zh-CN.md#验收契约)将本地 `NcrUs` 固定在
150000 微秒，独立校验发送路由的 `PeerNcrUs`。N_Cs 和 N_As 分别为
130000、2000 微秒时，拒绝 146666 微秒，接受 146667 微秒。
增量交叉构建中，仅将 N_Cs 增加 1 微秒，原先通过的配置应被拒绝。
原生检查中，在两个计时器之间双向调拨 1 微秒，分别按 100 微秒周期
向上取整后，总预算增至 132100 微秒。此时拒绝 146777 微秒，
接受 146778 微秒。恢复原始时长，每个计时器加 6 微秒抖动后，
拒绝恰好达到 90% 的 146680 微秒，接受 146681 微秒。

[ADR-43](cantp-addressing.zh-CN.md#验收契约) 在 1 毫秒周期下逐条检查
五条发送路由的增量交叉构建。每次只将一条路由的对端超时减少 1 微秒，
或只将该路由的 N_Cs 增加 1 微秒，通道推导均应拒绝。再将头文件和
配置表的周期同步改为 100 微秒，对整表复查上述两组取整和一组抖动
边界。最后恢复原周期，重新构建有效配置。

[ADR-44](cantp-addressing.zh-CN.md#验收契约) 将 100 微秒周期下的边界
检查细化到五条发送路由。两组取整和一组抖动分别先用最小可接受的
对端超时构建五条路由，再仅将选中路由的对端超时减少 1 微秒，要求
通道推导给出指定诊断。15 次拒绝均从有效表开始。失败提示列出路由、
N_As 和抖动值。1 毫秒周期的轮换也标明 N_Ar 或 N_As 的取值。

接入 [CanTp](cantp.zh-CN.md) 时，ECU 配置检查分别校验 Com–PduR–CanTp 的 SDU 和
CanTp–LSduR–CanIf 的各帧。核对双向句柄、回程映射、共享通道绑定及物理多帧的反向 FC。
两侧路由数无需相等。拒绝功能寻址多帧路由。只有 Extended、Mixed 或带元数据的接收
N-PDU 才允许跨通道共享（[00248][share]）。FC 帧句柄与寻址信息的组合须唯一确定一个
N-SDU（[00094][fc]）。原生检查器分别核对接收和发送方向带前缀的 FC 绑定。
同一句柄上，将 Extended 数据源地址与另一条连接的源地址或 Mixed N_AE 比较。
通用 Mixed 可能使用任意扩展值。若前缀重叠，应分用不同回复句柄，仅区分数据句柄或
CAN ID 地址对无法消除冲突。初始化前须逐表通过原生检查器的成对路由校验。

[共享接收句柄](cantp-addressing.zh-CN.md#验收契约)上的 PCI 偏移不同时，
固定地址字节须避开每种无前缀用途的 PCI 取值范围。数据帧保留 `0x00–0x2F`，
FC 保留 `0x30–0x3F`，包括无效流状态。通配地址与两段范围都重叠。
共享发送回复也要检查 FC 范围。即使数据目标地址动态指定，Extended FC
仍使用固定的数据源地址。

标准或扩展 ID 与经典 CAN 或 FD 分开选择。
Mixed 11 要求标准 ID，Normal Fixed 和 Mixed 29 要求扩展 ID。
通道推导和初始化双向校验静态 FC 地址反转和 ID 位宽。包括备用槽在内，
去掉 IDE 和 FDF 后，标准 ID 上限为 `0x7FF`，扩展 ID 上限为 `0x1FFFFFFF`。
凡启用 `CanId32` 均须开启 `DynId` 并使用扩展 ID。原生 ECU 检查器另行校验主机 PF 映射。

通用连接按 [ECUC 项][items]和[配置顺序][order]计算 `TpAddressLength`。
逐跳匹配类型、顺序和宽度。启用 TP 地址的 ECU 须按下表填写
`Com_MetaDataConfigType.Items` 并重新编译配置表。尾部空位填 `COM_NO_ITEM`。
NORMAL 帧 ID 单独使用 `COM_CAN_ID_32`。项宽由类型确定，长项在前。
等宽地址按主机约定先源后目标，项内采用[平台字节序][info]。
固定连接的 N-SDU 不带元数据。PduR 和 LSduR 分别原样转发对应布局。

| 格式 | N-SDU 元数据项 | 字节 | PCI 前 |
| --- | --- | ---: | --- |
| Normal | 无 | 0 | — |
| Extended | TARGET_ADDRESS_16 | 2 | N_TA |
| Mixed 11 | ADDRESS_EXTENSION_8 | 1 | N_AE |
| Normal Fixed | SOURCE_ADDRESS_16 + TARGET_ADDRESS_16 | 4 | — |
| Mixed 29 | Normal Fixed + ADDRESS_EXTENSION_8 | 5 | N_AE |

CanTp 将[地址][tuple]转换为帧字段。仅动态 Normal Fixed 和 Mixed 29 使用 CAN_ID_32
帧元数据。FC 交换源地址和目标地址。缩窄前拒绝不可编码的值。按各带地址 SDU
的完整布局预留默认值、待发及冻结副本。NORMAL 的 CAN_ID_32 仍为四字节。

TX_DL 取帧 PDU 配置长度。结合通道和调度周期校验 FD 支持、填充、BS、STmin、
WAIT 上限、取消及六类计时器。最小间隔向上取整。通用连接要求启用动态 ID 支持。
Com 超时取消仅绑定到启用 CanTpTc 的发送路由。

通过预编译开关 `CANTP_PENDING_TX_NSDU_SUPPORT` 配置[待发送队列](cantp-pending-tx.zh-CN.md)
（[CanTpPendingTxNSduSupport][pending]，默认 `STD_OFF`）。
只接受 `STD_ON` 或 `STD_OFF`，预处理与 C 求值必须一致。
开启时按单播发送路由数（`PDUR_TP_TX_ROUTE_COUNT`）静态分配，
配置和初始化时均校验容量。
使用行索引，跳过句柄空位。关闭或纯接收时不分配队列。

将[安全事件](cantp-security-events.zh-CN.md)的
[CanTpEnableSecurityEventReporting][sev] 映射到预编译开关
`CANTP_ENABLE_SECURITY_EVENT_REPORTING`（默认 `STD_OFF`），
沿用队列开关的校验规则。关闭时不依赖 IdsM。
CanTpGeneral 下的 [CanTpEnableSecurityEventRefs][refs] 可选。
每类事件在编译期至多绑定一个 IdsMEvent。启用时按 IdsM 符号校验引用。
缺少引用只关闭对应事件。[IdsM 连续分配本地 ID][local]，0 也有效。
无绑定时在 `CanTp_Cfg.h` 中省略 `CANTP_SECURITY_EVENT_REFS`。
否则定义 `CANTP_SECURITY_EVENT_REFS(bind)`，每类事件一行，
例如 `bind(WRONG_SN, Sequence);`。两端只填短名，CanTp 将其解析为
`CANTP_SEV_WRONG_SN` 和 IdsM 发布的 `IdsMConf_IdsMEvent_Sequence`。
重复绑定同一事件、短名无法解析、填入表达式或 ID 超出 uint16 均导致编译失败。

[local]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_IntrusionDetectionSystemManager.pdf#page=117
[sev]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=78
[refs]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=81
[pending]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=79

[share]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[fc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=39
[items]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=195
[order]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=198
[info]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=16
[tuple]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=28
[tp-type]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=161
[tp-copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=207

## 发送传输属性

独立信号直接设置 `TransferProperty`，信号组用 `Com_TxSignalRefs` **引用顺序首成员**
配置组属性，其余成员保留 `COM_PENDING`。五种[传输属性][property]适用于 DIRECT
和 MIXED 的事件部分，详见[计时与确认](com-tx-timing.zh-CN.md#传输属性)。

| 传输属性 | 请求事件的条件 | 所需成功次数 |
| --- | --- | --- |
| `COM_PENDING` | 写入本身不触发 | 0 |
| `COM_TRIGGERED` | 每次写入 | N+1 |
| `COM_TRIGGERED_ON_CHANGE` | 长度或值变化 | N+1 |
| `COM_TRIGGERED_WITHOUT_REPETITION` | 每次写入 | 1 |
| `COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION` | 长度或值变化 | 1 |

N 取自当前选中模式的重复次数。配置发送信号组时，须一起重编 Com 和 ECU 表。
新增的末尾字段 `GroupTransferProperty` 在指定成员初始化时默认取
`COM_GROUP_INHERIT`。仅 `COM_TRIGGERED_ON_CHANGE` 组可显式筛选成员。
默认比较全组。若要指定参与比较的成员，须给**每个成员**（含首成员）设置
`COM_GROUP_TRIGGERED_ON_CHANGE` 或 `COM_GROUP_PENDING`
（[ECUC_Com_00560][member]）。所有成员的值都会提交。

构建和 `Com_Init` 均拒绝未知属性、仅部分成员配置、在独立信号或其他组策略下指定成员。
参与比较的信号或成员要求配置位宽或数组容量非零（[SWS_Com_CONSTR_00762][empty]）。
不参与比较的影子组成员允许零容量，即使它是首成员。动态样本的实际长度仍可为零。数组容量以字节表示，主机表的 `BitSize` 留零。

[property]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=192
[member]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=179
[empty]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202

## 发送成功回调

在 `Com_Cfg.h` 中将 `COM_TX_ACK_CALLBACK_COUNT` 设为应用函数表
`Com_TxAckCallbacks` 的项数。省略或设为零时保留原有配置表和运行时布局。
正数要求配置发送 I-PDU，最多支持 65536 项，索引为 `uint16`。
Com、ECU 表和应用须使用同一份头文件重新编译。构建检查预处理与 C 对禁用、
部分容量或满容量的判断是否一致，并核对 `host-three` 开关 `AOSAR_HOST_TX_ACK`。
索引 65535 仅在满容量时有效，仍须检查组绑定位置和应用函数。

参与通知的信号通过 `AckNotification` 指向静态 `Com_TxNotificationType`。
`CallbackIndex` 选择函数，`Handle` 传递 0～65535 的应用句柄（`ECUC_Com_10033`）。
无需通知时指针留空。信号组只在 `Com_TxSignalRefs` 引用顺序的首成员上绑定。
五种传输属性均可配置成功回调，与超时监控和停组回调相互独立。

构建和 `Com_Init` 均拒绝越界索引和非首成员绑定。初始化还会拒绝应用表中的空函数指针。
主机对每个信号或信号组最多配置一个[即时成功回调](com-tx-timing.zh-CN.md#发送成功通知)。
大数据路径回调仍待实现。函数名解析和声明生成由独立配置器负责。

## 停组发送错误回调

将 `COM_TX_ERROR_NOTIFICATION` 设为 `STD_ON` 启用[最后一次停组通知](com-groups.zh-CN.md#尚未确认的发送触发)。
同时配置发送 TP 和 I-PDU 组时默认开启，其他情况默认关闭。开启时必须有发送 I-PDU 和分组。
Com 和私有表编译时须使用相同设置。

`NORMAL` 和 `TP` 均在触发型信号或触发型信号组的引用顺序首成员上
设置 `ErrorCallback` 和应用句柄 `ErrorHandle`，无需通知时函数指针留空且 `ErrorHandle` 置零。
主机拒绝为 `COM_PENDING` 项绑定此回调。超时监控和停组通知相互独立。
启用后每个发送信号占用一个字节记录触发状态。每次调用 `Com_IpduGroupStop` 还需在栈上
为每个发送信号预留一位，向上取整至整字节。host-three 的 23 个发送信号占 3 字节，
信号 ID 上限处位图最多占 8192 字节。MCU 仍须单独核算完整调用链的栈预算。
原生检查器需要链接已绑定的函数，检查时不会调用它们。

## 发送超时配置

主机沿用[手写配置](../config/README.zh-CN.md#手写发送配置)。
构建检查器和 `Com_Init` 在校验信号引用时，按 I-PDU 推导[发送超时监控](tx-contract.zh-CN.md#发送超时监控)的常规间隔。

- 受监控信号在 `Com_TxSignalConfigType.TimeoutTicks` 中配置周期数。
  信号组仅在引用顺序的首个成员上填写，其余成员必须为零。
  [`ComTimeout`][timeout] 缺省或为零时，排除该项并忽略其首次间隔
  （[`SWS_Com_00333`][disabled]）。
- 每个 I-PDU 取[最小正值][min]（`SWS_Com_00445`）。
  五种传输属性均参与计算，无需绑定通知。
  没有参与项时忽略 `FirstTimeoutTicks` 并关闭监控。
  否则主机要求各项共用相同的正值 [`ComFirstTimeout`][first]，
  存入 `Com_TxIPduConfigType.FirstTimeoutTicks`。最小值规则仅适用于常规间隔。
- 独立配置工具需校验两个参数的秒数范围（0～3600）和首次间隔的一致性，
  按所属实例的 [`ComMainTxTimeBase`][base] 换算为拍数。
  写表前拒绝溢出和非整数拍。参见[时间基准设置](#com-分组与接收超时配置)。

**迁移**　删除私有发送 I-PDU 初始化中的 `TimeoutTicks`，改用具名字段，
按信号和信号组填写各自的周期数。配置表与 Com 一起重新编译，公共 C99 API 不变。

每个受监控信号可选配一个 [`COM_TX_TOUT` 回调][tout]（`SWS_Com_91018`）。
ECU 配置绑定回调函数及 [`ComUserCbkHandleId`][user]。回调参数使用
[`CbkHandleIdType`][cbk]（`ComStack_Types.h` 中的 `uint16`，`SWS_COMTYPE_91001`）。
用户回调句柄独立于信号和路由句柄，零也是有效值。

无需通知时将 `TimeoutNotification` 留空。否则用 `CallbackIndex` 索引应用在链接时提供的
`Com_TxTimeoutCallbacks`。`COM_TX_TIMEOUT_CALLBACK_COUNT` 允许 0～65536 项。
省略或设为零表示不配置表。仅满表接受索引 65535。

构建检查和 `Com_Init` [共同校验](../bsw/communication/Com/config/Com_TxConfig.h)
首次间隔和回调索引。即使同一 I-PDU 的其他项启用了监控，也拒绝在未监控项上绑定超时通知。
初始化时还会拒绝空函数指针。

## Com 超时事件

有接收监控时可启用 `COM_RX_TIMEOUT_DEM`，有发送 I-PDU 时可启用
`COM_TX_TIMEOUT_DEM`，两者默认均为 `STD_OFF`。为受监控的信号或信号组的
首个引用成员绑定 [COM_E_TIMEOUT][timeout-event]。`TimeoutEvent` 填 Dem ID，
独立于用户回调、索引和句柄。零表示省略引用。未监控的成员不能借用其他成员的期限。
多个信号或组可以共用一个事件。同一 ID 的上报须按 `SWS_Dem_00183` 串行执行。

**迁移**　Com 与 ECU 表须一起重编。`Com_RxPolicyType` 和
`Com_TxSignalConfigType` 的可选字段从 `uint16` 扩为 `uint32`，
让校验器在缩窄前识别 65537 这类会误映射到 ID 1 的值。
原有数字初始化值可保留，关闭上报时省略该字段。公共 C99 API 不变。

`Com_Cfg.h` 中可选的 `COM_TIMEOUT_EVENT_COUNT` 决定构建及 `Com_Init`
如何[共同校验](../bsw/communication/Com/config/Com_Config.h)事件归属。

- 省略计数时沿用已解析的数字 ID，Com 核对本项监控条件和 1～65535 的 [Dem ID 范围][event-id]。
- 显式设为零表示没有可用事件，省略事件表和全部绑定。
- 计数为 1～65535 时至少开启一个方向的上报，在 `Com_Cfg.c` 提供
  `const uint32 Com_TimeoutEventIds[COM_TIMEOUT_EVENT_COUNT]`。
  可用 ID 严格递增，每个只列一次。[host-three 表](../config/host-three/src/Com_Cfg.c)
  通过 [`Dem.h`][event-symbols] 引入[符号值](../config/host-three/include/Dem_Cfg.h)，
  以支持带 `Dem_EventIdType` 的 ID。该子集允许空号。
  Com 在校验时检查一次顺序并查表，上报时直接使用已验证的 ID。

删除 ID 时同步更新表项数和所有引用。[外部 ECU 测试](../tests/integration/com_callbacks.cmake)
删除 50 后，Command 字节信号仍引用旧 ID。将其改绑到电池事件 1 后，五项表恢复有效。
另一组接收测试移除 32768，将 FD 组改绑到带类型的发送事件 49。
这里共用 ID 只为验证查表，实际诊断事件应按 ECU 需求选择。
反过来，取消绑定后仍可保留合格的 ID。本例关闭 Retry 后，两组 FD 发送信号和
CommandState 的绑定清零，表中保留全部六个 ID。

启用上报时，编译 Com 需提供 `Dem.h`，链接 [Dem_SetEventStatus][event-api]。
运行库构建检查函数原型、无限定符的 `uint16` 事件 ID 和 `uint8` 状态类型以及
`PREPASSED`、`PREFAILED` 的编码。表检查器不调用 Dem。

手写表和配置器均须将引用解析到所选 ECU 的 `DemEventParameter`，转换前检查
`DemEventId`。只选用 `STANDARD_REPORTING` 且由 Dem 按计数或时间去抖的
[BSW 事件][event-kind]。Com 上报的是预判结果。若采用
`DemDebounceMonitorInternal`，Dem 收到这两种结果时须报
`DEM_E_WRONG_CONFIGURATION`（[SWS_Dem_01408][debounce]）。
仅凭数值表无法确认 ARXML 引用目标或上述属性。

### 配置器生成的 Dem 事件表

将 `include/Dem_Cfg.h` 和 `src/Aosar_Dem_Cfg.c` 一起放入已显式信任的 ECU 目录。
存在该源文件时启用[构建校验](../config/check_dem.c)。缺少该源文件时，
沿用纯数字或仅有符号的约定。若应用尚未提供这些表，原生检查器从私有库链接。
启用该适配层时，MSVC 对检查器执行完整链接，确保连续更新静态库后读到最新事件表。
运行时默认由应用负责绑定。启用 [`AOSAR_ENABLE_DEM=ON`](dem.zh-CN.md) 后，Classic
链接生成表并校验 CanSM 引用、去抖参数和可选的存储槽。
没有事件请求计数存储时，纯状态块可省略槽表。Generic 构建运行原生检查器，
在目标端编译类型和容量检查并比对 `CANSM_DEM_SUPPORT`。
两种构建都拒绝 ECU 覆盖 Dem 和 NvM 的开发诊断开关。

**静态事件可用性。** 关闭运行时切换时，分配行号前先检查
`DemEventAvailableInVariant`（默认 true）和 `DemEventAvailable`。
任一为 false 时，仅为[可用性查询](dem.zh-CN.md#事件可用性)保留事件号，
从所有可用事件表中排除该事件。至少保留一个可用事件。Com 和 CanSM 的引用仍须指向可用的 BSW 事件。

- 在 `Dem_Cfg.h` 中定义 `AOSAR_DEM_UNAVAILABLE_EVENT_COUNT` 并声明等长的
  `const uint16 Aosar_DemUnavailableEvents[]`。在 `Aosar_Dem_Cfg.c` 中按严格递增顺序
  填入被排除的非零事件号，不得与 `Aosar_DemEvents` 重复。两表合计不超过 65,535 个事件。
- 删除映射前，找出原有成员且全部成员均不可用的 DTC。在 `Aosar_DemDtc_Cfg.h` 中
  声明长度为 `AOSAR_DEM_UNAVAILABLE_DTC_COUNT` 的 `const uint16 Aosar_DemUnavailableDtcs[]`。
  在对应源文件中按严格递增顺序列出这些 DTC 的零基行号，不得仍有可用成员指向这些行。
  编译后的表已省略被排除的映射，生成器须检查原始成员关系。
- 空列表及其数量宏均省略。DMC 不新增字段。可用成员变化时重新生成索引、容量与布局标识。
  布局不兼容时不得沿用旧镜像。

**可选的运行时可用性。** `DemAvailabilitySupport` 选择 `DEM_EVENT_AVAILABILITY` 时，
在 `Aosar_DemCycle_Cfg.h` 中将 `AOSAR_DEM_EVENT_AVAILABILITY` 定义为 `STD_ON`。
选择 `DEM_NO_AVAILABILITY` 时省略该宏。须启用原生状态。仅使用 RAM 时，DTC 映射可选。
使用 NvM 时须配置有序条目（DMC v9～v26），所有可切换事件初始可用，省略第 2 步的初始排除表。
否则重启后已保存的条目可能属于已停用的事件。更早的块格式不能启用此开关。
详见[请求处理](dem.zh-CN.md#在-ram-中切换可用性)。

1. `DemEventAvailableInVariant = false` 的事件仍按上文永久排除。静态抑制仅适用于成员全部
   永久排除的码。可在运行时切换的事件均保留在活动表中，包括 DTC、循环和回调绑定。
2. 对可切换且 `DemEventAvailable = false` 的事件，在循环头文件中定义
   `AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT` 并声明等长的
   `const uint16 Aosar_DemInitialUnavailableIndices[]`。在循环源文件中按严格递增顺序
   填入 `Aosar_DemEvents` 的零基行号。初始均可用时省略两项。
3. 每个事件增加两个布尔字段，每个 DTC 增加一个 16 位计数。启用实时监测数据时，每个引用
   DTC 另需一个 16 位来源标识。目标端须核对结构填充。DMC 不新增字段。

仅在至少一个监测器提供[同步 FDC 回调](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=527)时，
在 `Dem_Cfg.h` 中定义 `AOSAR_DEM_MONITOR_FDC_COUNT`。按事件 ID 升序给这些
内部去抖监测器的 `ClassIndex` 从零连续编号，其他内部去抖监测器保留
`AOSAR_DEM_NO_CLASS`。计数和计时类索引含义不变。原生检查器拒绝缺号、重复和
未使用的槽。Generic 构建比对数量。

在 [`Dem_Externals.h`](../tests/integration/dem/native/Dem_Externals.h) 中按
`Std_ReturnType Name(sint8 *value)` 声明各函数，按槽序用花括号初始化列表定义
`AOSAR_DEM_MONITOR_FDC_READERS`。Dem 在编译时检查数量，在 PreInit 拒绝空指针。
应用负责链接函数。暂不支持仅有 R-Port 的配置，请勿为其分配槽。
参见[监测器读数](dem.zh-CN.md#故障检测计数器)。

启用原生状态时追加 `AOSAR_ENABLE_DEM_STATUS=ON`，提供[循环和可选 DTC 表](dem.zh-CN.md#选择绑定)。
校验循环键递增、主循环索引无环、确认阈值非零和事件 ID 逐项对应。
每个存储区内的 DTC 值须递增。使用前校验属性、存储区和立即写索引。
非零 FDC 阈值要求同类至少一个事件使用 FDC 条目触发或快照触发。计数类与计时类索引独立。
计数阈值下限为 1，时间阈值下限为 1000 微秒，两者均不得超过失败阈值。
没有老化或首次写入规则依赖该阈值时，延期存储允许用零表示未配置。按 FDC 触发且配置
上述任一规则的 DTC，关联的各去抖类都须提供阈值。内部监测器直接报告越阈。

`DemGeneral/DemSuppressionSupport`（ECUC_Dem_00793）选择 `DEM_NO_SUPPRESSION`
时省略 `AOSAR_DEM_DTC_SUPPRESSION`。选择 `DEM_DTC_SUPPRESSION` 时，
在 `Aosar_DemCycle_Cfg.h` 中将该宏定义为 `STD_ON`，让包含 `Dem.h` 的调用方可见
[抑制接口](dem.zh-CN.md#dtc-抑制)。必须有 DTC 表，主机与目标定义必须一致。
无需更改 DMC 布局。

[事件数据变化通知](dem.zh-CN.md#事件数据变化通知)要求原生状态、DTC 映射以及
冻结帧或外部扩展记录。每个已映射事件最多配置一个
`DemEventParameter/DemCallbackEventDataChanged/DemCallbackEventDataChangedFnc`。

- 在 `Aosar_DemDtc_Cfg.h` 定义 `AOSAR_DEM_DATA_CHANGE_COUNT`（1 至映射行数）。
  在配套头和源文件中声明和定义等长的 `const uint16 Aosar_DemDataChangeIndices[]`，
  填入 `Aosar_DemEventDtcs` 中严格递增的零基行号。注意区分映射行号、事件表行号和事件 ID。
- 在 [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h) 声明
  `Std_ReturnType Fn(Dem_EventIdType EventId)` 并按相同顺序定义花括号列表
  `AOSAR_DEM_DATA_CHANGE_CALLBACKS`。多个事件可以复用同一函数。
  PreInit 拒绝空函数指针。无绑定时省略两个宏和索引表。
- 若要为这些事件绑定配套的通用回调，请启用 `DemGeneralInterfaceSupport`，
  将 `Aosar_DemCycle_Cfg.h` 中的 `AOSAR_DEM_GENERAL_INTERFACE_SUPPORT` 和
  `Aosar_DemDtc_Cfg.h` 中的 `AOSAR_DEM_GENERAL_DATA_CHANGE` 均设为 `STD_ON`。
  在 `Dem_Externals.h` 中声明相同签名的函数，将 `AOSAR_DEM_GENERAL_DATA_CALLBACK`
  定义为其函数名。该主机适配器对应 `GeneralCallbackEventDataChanged` 的
  `EventDataChanged` 操作。仅需事件专属通知时，即使启用了其他通用回调，
  也应省略通用数据开关和对应回调宏。

每次条目更新扫描一次绑定表。串行任务只使用一个更新标志。DMC v9～v26 布局不变。

[主区 DTC 状态变化通知](dem.zh-CN.md#主区-dtc-状态变化通知)要求原生状态和 DTC 映射。
在 `Aosar_DemDtc_Cfg.h` 定义 `AOSAR_DEM_DTC_CHANGE_COUNT`（1～65535 个绑定）。
在 [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h) 声明每个
`DemClient/DemCallbackDTCStatusChanged/DemCallbackDTCStatusChangedFnc` 对应的函数，
并按客户端 0 的配置顺序定义花括号列表 `AOSAR_DEM_DTC_CHANGE_CALLBACKS`。
返回类型为 `Std_ReturnType`，参数依次为 `uint32` 码值和两个 `Dem_UdsStatusByteType`
状态字节（旧、新）。数量必须匹配，PreInit 拒绝空指针。
不使用时省略这两项宏。事件通知可以单独配置。DMC 布局不变。

[事件 UDS 状态变化通知](dem.zh-CN.md#事件-uds-状态变化通知)要求原生状态。
开关和下标表声明放在 `Aosar_DemCycle_Cfg.h`，函数声明和绑定宏放在
[Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h)。两种绑定可单独使用，
未使用时省略。

- 全局回调将 `AOSAR_DEM_GENERAL_UDS_CHANGE` 设为 `STD_ON`，用
  `AOSAR_DEM_GENERAL_UDS_CALLBACK` 指定返回 `Std_ReturnType` 的 C 函数。
  参数依次是 `Dem_EventIdType` 事件 ID 和两个 `Dem_UdsStatusByteType` 值（旧、新）。
- 事件回调定义 `AOSAR_DEM_UDS_CHANGE_COUNT`（1～65535 个绑定），声明
  `extern const uint16 Aosar_DemUdsChangeIndices[AOSAR_DEM_UDS_CHANGE_COUNT];`。
  在周期配置源中按非递减顺序列出零基事件表下标。多次引用同一事件时下标相邻。
  `AOSAR_DEM_UDS_CHANGE_CALLBACKS` 是等长同序的花括号列表。每个函数仅接收旧值和新值，
  返回 `Std_ReturnType`。

主机和目标须保持开关和数量一致。PreInit 拒绝空函数指针。绑定不占用 DMC 字段。

[监测器状态变化通知](dem.zh-CN.md#监测器状态变化通知)需要原生状态。
在 `Aosar_DemCycle_Cfg.h` 选择下列绑定，函数声明和绑定宏放在
[Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h)。未用的配置省略。

- 全局通知要求 `DemGeneralInterfaceSupport` 为真。将
  `AOSAR_DEM_GENERAL_INTERFACE_SUPPORT` 和 `AOSAR_DEM_GENERAL_MONITOR_CHANGE`
  都定义为 `STD_ON`。用 `AOSAR_DEM_GENERAL_MONITOR_CALLBACK` 指定
  `Std_ReturnType App_DemGeneralTriggerOnMonitorStatus(Dem_EventIdType id);` 这类函数。
- 事件通知定义 `AOSAR_DEM_MONITOR_CHANGE_COUNT`（1～65535，按绑定数计），声明
  `extern const uint16 Aosar_DemMonitorChangeIndices[AOSAR_DEM_MONITOR_CHANGE_COUNT];`。
  在周期配置源文件中按非递减顺序列出事件表的零基下标。相同下标可连续出现。
  `AOSAR_DEM_MONITOR_CHANGE_CALLBACKS` 为等长、同序的花括号列表，函数签名如
  `Std_ReturnType Supply_DemTriggerOnMonitorStatus(void);`。

主机和目标须使用相同的开关及数量。PreInit 拒绝空指针。通知不增加 DMC 字段。

[监测器重新初始化](dem.zh-CN.md#监测器重新初始化)要求原生状态。未绑定时省略这些配置。
绑定 `DemCallbackInitMForEFnc` 时，在 `Aosar_DemCycle_Cfg.h` 定义
`AOSAR_DEM_INIT_MONITOR_COUNT`（1 至事件数）并声明
`extern const uint16 Aosar_DemInitMonitorIndices[AOSAR_DEM_INIT_MONITOR_COUNT];`。
在 `Aosar_DemCycle_Cfg.c` 中按严格递增顺序列出事件表的零基下标，勿填稀疏事件 ID。

在 [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h) 中使用
`Rte_Dem_Type.h`，声明 `Std_ReturnType App_DemInitMonitorForLow(Dem_InitMonitorReasonType reason);`
这类函数，以相同顺序定义花括号列表 `AOSAR_DEM_INIT_MONITOR_CALLBACKS`。
回调数量必须匹配，空指针使 PreInit 失败。主机固定采用
`DemTriggerMonitorInitBeforeClearOk = true`。每个绑定只增加一字节待处理原因，不改变 DMC。

[事件使能条件](dem.zh-CN.md#事件使能条件)用于原生状态配置，无需 DTC 或 NvM。
无条件时省略下列两项宏及数组。否则在 `Aosar_DemCycle_Cfg.h` 同时定义
`AOSAR_DEM_ENABLE_CONDITION_COUNT`（1～32）和 `AOSAR_DEM_ENABLE_INITIAL_MASK`。
条件 ID 从 0 连续编号，初值为真的条件在掩码中置对应位。主机和目标必须一致。

在同一头文件声明 `extern const uint32 Aosar_DemEnableMasks[AOSAR_DEM_EVENT_COUNT];`，
在 `Aosar_DemCycle_Cfg.c` 按事件表顺序定义。每个事件将引用组的条件转换为一个掩码。
零表示未引用组，`5u` 表示同时要求条件 0 和 2。初始掩码及各事件掩码都不得设置
范围外的位。此预编译配置支持最多 32 个条件。

**事件存储条件。** 启用[运行时存储控制](dem.zh-CN.md#事件存储条件)时，在 `Aosar_DemCycle_Cfg.h` 同时定义
`AOSAR_DEM_STORAGE_CONDITION_COUNT`（1～32）和 `AOSAR_DEM_STORAGE_INITIAL_MASK`。
在同一头文件声明 `extern const uint32 Aosar_DemStorageMasks[AOSAR_DEM_EVENT_COUNT];`，
在 `Aosar_DemCycle_Cfg.c` 中定义。不使用时省略三项。

条件 ID 从 0 连续编号。`DemStorageConditionStatus` 为真时，在初始掩码置对应位。
按活动事件表顺序将每个 `DemStorageConditionGroupRef` 引用的条件合成掩码。
例如 `5u` 要求条件 0 和 2 同时满足。零表示无引用组。未用位清零。主机和目标的数量与初始掩码必须一致。

仅用于原生 RAM 状态，DTC 表可选。支持计算编号和配置编号快照。配置编号时每个 DTC
增加一个布尔字段，跟踪批次内的首次失败。目标端须核对结构填充。不要配置替代事件。
此配置拒绝将存储条件与 NvM、老化、发生次数或循环计数器、外部扩展记录组合。

[控制 DTC 设置](dem.zh-CN.md#控制-dtc-设置)始终作用于主区。
用户区的 `DemAffectedByControlDTCSetting`（ECUC_Dem_00993）省略或为真时也受控。
仅有用户区显式取假时才在 `Aosar_DemDtc_Cfg.h` 定义
`AOSAR_DEM_DTC_SETTING_EXEMPT_MASK`。按存储区表的零基下标置位，例如用户区 7
位于下标 1 时用 `2u`。检查器拒绝零、主区位和表外位。计数和计时使用现有
`DemDebounceBehavior`（ECUC_Dem_00786），不增加存储区字段。

[清除未分配 DTC 的事件](dem.zh-CN.md#清除未分配-dtc-的事件)要求原生状态和 DTC 映射。
若 `DemGeneral/DemClearEventsWithoutDTCEventMemoryRef` 指向当前存储区集合的
`DemPrimaryMemory`，在 `Aosar_DemDtc_Cfg.h` 定义
`AOSAR_DEM_CLEAR_UNMAPPED_EVENTS STD_ON`。不配置引用时省略宏。
主机与目标必须一致。清空主区时按顺序扫描事件和映射表，无须额外的索引表。
DMC v9～v26 布局不变。

[事件清除许可](dem.zh-CN.md#事件清除许可)按
`DemEventParameter/DemCallbackClearEventAllowed` 绑定，每个已映射事件最多一个。
本配置使用 `DemCallbackClearEventAllowedFnc` 直接 C 回调，行为固定为
`DemClearEventAllowedBehavior` 默认值 `DEM_NO_STATUS_BYTE_CHANGE`。
不支持 RTE 或 `DEM_ONLY_THIS_CYCLE_AND_READINESS`，生成时不得静默替换。

- 在 `Aosar_DemDtc_Cfg.h` 定义 `AOSAR_DEM_CLEAR_ALLOWED_COUNT`（1 至映射行数）。
  在配套头和源文件中声明和定义等长 `const uint16 Aosar_DemClearAllowedIndices[]`。
  值是 `Aosar_DemEventDtcs` 的从零开始的行号，严格递增。不要填事件 ID 或事件表行号。
- 在 `Dem_Externals.h` 声明 `Std_ReturnType Fn(boolean *Allowed)`，用
  `AOSAR_DEM_CLEAR_ALLOWED_CALLBACKS` 按相同顺序提供花括号列表。
  函数可以复用。同步调用，成功时写入许可值，失败时保持输出不变。
  PreInit 拒绝空函数指针。没有绑定时省略两个宏及索引表。

[DTC 清除通知](dem.zh-CN.md#dtc-清除通知)要求原生状态和 DTC 映射。
按 `DemGeneral/DemEventMemorySet/DemClearDTCNotification` 配置。
在 `Aosar_DemDtc_Cfg.h` 定义 `AOSAR_DEM_CLEAR_NOTIFY_COUNT`（总数 1～255）
和 `AOSAR_DEM_CLEAR_START_COUNT`（0 至总数，含两端）。
在 [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h)
声明各 `DemClearDtcNotificationFnc` 函数，并以花括号列表定义
`AOSAR_DEM_CLEAR_NOTIFY_CALLBACKS`。按 `DemClearDtcNotificationTime`
将 START 排在 FINISH 前，同一阶段保持配置顺序。每个函数返回
`Std_ReturnType`，依次接收 `uint32`、`Dem_DTCFormatType` 和
`Dem_DTCOriginType`。编译时检查数量，PreInit 拒绝空函数指针。
不使用时同时省略三个宏。DMC 布局不变。

`DemGeneral/DemClearDTCLimitation`（ECUC_Dem_00790）默认取
`DEM_ALL_SUPPORTED_DTCS`，省略 `AOSAR_DEM_ONLY_CLEAR_ALL_DTCS`。
选择 `DEM_ONLY_CLEAR_ALL_DTCS` 时，在 `Aosar_DemDtc_Cfg.h` 中将该宏定义为
`STD_ON`。原生与目标定义必须一致。此预编译选项将[清除请求](dem.zh-CN.md#dtc-选择结果)
限定为所选存储区内的 `0xFFFFFF`，不改变配置表或 DMC 字段。

使用[事件存储条目](dem.zh-CN.md#事件存储条目)时，每行 `Aosar_DemMemoryType`
须提供生成的 `Displacement` 枚举（`NONE` 为 0、`FULL` 为 1、`PRIO_OCC` 为 2）
和 1～255 的 `uint8` 容量。旧手写子集须补齐字段并重编所有使用方。
保留生成的触发方式与 1（最高）至 255 的优先级。原生校验和初始化均拒绝未知策略、
零容量、零优先级。DMC 版本 2～5 还要逐存储区检查去重后的映射码数。
例如四个引用对应三个主存码时至少需要三槽。未映射码、用户存储区的同码都不占这三槽。
Generic 在目标端核对枚举编码与字段类型。仅目标端不同的表值还须由目标初始化校验。

启用[原生状态](dem.zh-CN.md#老化与普通指示灯)时，按 DTC 下标严格递增排列
`Aosar_DemAgingDtcs`，每行须有映射事件、有效循环下标和 1～255 的阈值。
两端核对三项老化开关。最多 255 个指示灯 ID 严格递增，允许空号。
`Aosar_DemIndicatorBindings` 按事件下标、灯下标排序，每对只出现一次，
使用受支持的点亮模式，失败阈值为 1～255，恢复阈值为 0～255。

[诊断快照](dem.zh-CN.md#诊断快照)为每个参与的 DTC 投影一个
`DemFreezeFrameClassRef`。入槽采用 TEST_FAILED，每个存储区通过
`Aosar_DemMemories[].Numeration` 选择编号方式。没有快照时省略元素表、
两个维度宏和读取函数。

**计算编号（0）**。将 `DemMaxNumberFreezeFrameRecords` 设为 1～255。
若任一计算编号的 DTC 需要多条记录，在 `Aosar_DemDtc_Cfg.h` 中定义
`AOSAR_DEM_FREEZE_MULTIPLE` 为 `STD_ON`，并声明
`extern const uint8 Aosar_DemFreezeLimits[AOSAR_DEM_DTC_COUNT];`。
在对应源文件中填入每个参与计算编号的 DTC 的上限。配置编号或没有快照的码填 0。
计算编号均不超过一条时，省略该宏和数组。

**配置编号（1）**。通过 `DemFreezeFrameRecNumClassRef` 引用记录号列表，
同一码内的 `DemFreezeFrameRecordClassRef` 按 INDEX 排列。
在 DTC 头文件中用 `AOSAR_DEM_FREEZE_RECORD_COUNT` 表示总行数，声明
`extern const Aosar_DemFreezeRecordType Aosar_DemFreezeRecords[AOSAR_DEM_FREEZE_RECORD_COUNT];`，
在对应源文件中定义数组。按 `uint16 DtcIndex` 升序排列，同一码内保留引用顺序。

| 字段 | 取值 |
| --- | --- |
| `uint8 RecordNumber` | 0x01～0xFE，同一存储区内唯一。0 保留给 WWH-OBD。 |
| `uint8 Trigger` | 单选。1 为 TEST_FAILED，2 为 TEST_FAILED_THIS_OPERATION_CYCLE，4 为 PENDING，8 为 CONFIRMED，16 为 FDC_THRESHOLD，32 为 EVERY_TEST_FAILED。 |
| `boolean Update` | FALSE 对应 DEM_UPDATE_RECORD_NO，TRUE 对应 DEM_UPDATE_RECORD_YES。 |

采用 FDC_THRESHOLD 时，同一码的所有成员须使用同一操作循环。
每个成员须配置非零计数或计时阈值，或使用内部监测器按配置的接口上报。
快照可以先于 testFailed 请求入槽。仅用 EVERY_TEST_FAILED 无需配置阈值。

启用 RAM 预存储时在 `Aosar_DemDtc_Cfg.h` 定义以下三个宏并声明事件表，
在对应 C 文件定义该表。禁用时全部省略。示例中三个事件共用两个槽，最大单帧宽度为 6 字节。

```c
#define AOSAR_DEM_PRESTORE_EVENT_COUNT 3u
#define AOSAR_DEM_PRESTORE_SLOTS 2u
#define AOSAR_DEM_PRESTORE_WIDTH 6u

extern const uint16 Aosar_DemPrestoreEvents[AOSAR_DEM_PRESTORE_EVENT_COUNT];
/* In the generated source */
const uint16 Aosar_DemPrestoreEvents[AOSAR_DEM_PRESTORE_EVENT_COUNT] = {
    1u, 2u, 11u
};
```

按 EventId 严格递增列出启用 `DemFFPrestorageSupported` 的事件。
每个事件都须映射到有快照元素的 DTC。槽数取 `DemMaxNumberPrestoredFF`，启用时为 1～255。
宽度取各启用事件单帧元素长度之和的最大值，与记录数无关。
样本区占槽数乘以宽度的字节数，另有管理字段。

若所有事件的 `DemFFPrestorageInNvm` 均省略或为假，省略下列四项，RAM 预存储不改变版本、
块长和布局 ID。否则启用有序存储，按 EventId 严格递增列出允许预存且需要持久化的事件。
下例中事件 1 和 11 的单帧分别占 6 字节和 1 字节，事件 2 仅驻留 RAM。

```c
/* Aosar_DemDtc_Cfg.h */
#define AOSAR_DEM_PRESTORE_NVM_COUNT 2u
extern const uint16 Aosar_DemPrestoreNvMEvents[AOSAR_DEM_PRESTORE_NVM_COUNT];
/* Aosar_DemDtc_Cfg.c */
const uint16 Aosar_DemPrestoreNvMEvents[AOSAR_DEM_PRESTORE_NVM_COUNT] = {
    1u, 11u
};
/* Aosar_DemNvM_Cfg.h */
#define AOSAR_DEM_NVM_PRESTORE_BASE 17u
#define AOSAR_DEM_NVM_PRESTORE_BYTES 9u
```

按下文规则计算基础版本（9～18）。未启用外部记录持久化时，奇数基础版本将 `AOSAR_DEM_NVM_STATE_VERSION`
设为 19，偶数设为 20。保留原快照段，每个列出的事件在 `AOSAR_DEM_NVM_RECORD`
中增加一个有效字节和一帧数据，块长不足时才扩容。例如 160 字节块中的版本 17 记录
从 129 增至 138 字节。新布局 ID 须绑定基础版本、持久化事件列表、预存池容量、DTC 映射、
DID、元素顺序、宽度和读取函数，即使正式记录仅驻留 RAM 也要绑定。
主机检查投影表和各处 ID 的一致性。语义变化时生成器须更新 ID。

每码的行数即容量。无配置编号记录时省略记录宏和数组。Classic 校验投影表，
生成器检查原始参数依赖（SWS_Dem_CONSTR_06127 和 06129）。

[R26-11 Dem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=533)
将 `DemFreezeFrameClass` 放在 `DemConfigSet` 下，
将 `DemDidClass` 和 `DemDataElementClass` 放在 `DemGeneral` 下。
计算编号隐含 TEST_FAILED 采集触发（SWS_Dem_CONSTR_06166）。
要求入槽也使用相同触发条件是主机实现的限制。外部 C 回调按外部类型和数组长度计算字节数，
`DemDataElementDataSize` 属于内部元素类。

- 在 `Aosar_DemDtc_Cfg.h` 定义 `AOSAR_DEM_FREEZE_ELEMENT_COUNT` 和
  `AOSAR_DEM_FREEZE_BYTES`，均为 1～65535。在对应源文件中定义常量数组
  `Aosar_DemFreezeElements`，每行 `Aosar_DemFreezeElementType` 包含
  `uint16 DtcIndex`、`uint16 DataId`、`uint16 Offset` 和 `uint8 Size`。
  从偏移零开始，每个元素 1～255 字节，每个 DTC 最多 255 行。
  每个码只列首条记录的元素和回调，按记录宽度乘容量为下一码计算起始偏移。
  `AOSAR_DEM_FREEZE_BYTES` 包含全部预留空间。例如两个码的记录宽度分别为
  1 和 6，容量分别为 2 和 3，起始偏移为 0 和 2，共需 20 字节。
- 按已映射的 DTC 下标升序排列。同一 DTC 内依次遵循 `DemDidClassRef` 和
  `DemDidDataElementClassRef` 的 INDEX 顺序。同一 DID 的各行必须相邻，
  跨区同号的 DID 不共享数据。
- 在 [Dem_Externals.h](../tests/integration/dem/native/Dem_Externals.h)
  声明普通 C 函数，并将 `AOSAR_DEM_FREEZE_READERS` 定义为花括号初始化列表，
  每个普通元素行对应一个函数，顺序与表一致。检查器无需链接应用符号，Dem 在编译时核对函数数量。
  同步回调 `Std_ReturnType App_DemReadX(uint8 *Buffer)` 成功时须写满配置宽度，
  不得越界、保留指针或修改 Dem 状态。调用栈须为临时缓冲区预留 255 字节。
  不支持 RTE 和代理读取函数。

**携带监测参数的冻结帧元素。** 仅当使用配置编号且相关记录的触发均为 FDC 越阈、
本循环测试失败（TFTOC）或待决时，才可将 `DemDataElementProvideMonitorData` 设为 true。
除下文共用的监测数据源配置外，还须满足以下规则。

- 在 `Aosar_DemDtc_Cfg.h` 中用 `AOSAR_DEM_FREEZE_MONITOR_COUNT` 定义此类元素行数，
  声明等长的 `const uint16 Aosar_DemFreezeMonitorIndices[]`。
  按严格递增顺序列出 `Aosar_DemFreezeElements` 的零基行号。重复引用分别计数。
- 在 `Dem_Externals.h` 中将 `AOSAR_DEM_FREEZE_MONITOR_READERS` 定义为按索引表排列的
  花括号初始化列表。按 SWS_Dem_00564 使用签名
  `Std_ReturnType Fn(uint8 *Buffer, Dem_MonitorDataType monitorData0)`。
  `AOSAR_DEM_FREEZE_READERS` 须跳过这些行。例如五行表中索引为 0、2、4 时，
  普通列表只含第 1、3 行。
- 空列表省略。没有带参读取函数时也省略计数宏和索引表。DID 顺序、偏移和宽度保持不变。
  持久化冻结帧或预存样本的采集语义变化时，须将变化绑定到布局标识。

[内部扩展数据](dem.zh-CN.md#内部扩展数据)可在已有的 `Aosar_DemDtc_Cfg.h`
及 `.c` 中定义 `AOSAR_DEM_EXTENDED_ELEMENT_COUNT`（1～65535）
和等长的常量数组 `Aosar_DemExtendedElements`。无记录时两者均省略。
每行 `Aosar_DemExtendedElementType` 包含从零开始且已映射的
`uint16 DtcIndex`、`uint8 RecordNumber` 和 `uint8 Element`。
先按 DTC 下标再按记录号升序排列。相邻同键行按 `DemDataElementClassRef`
的 INDEX 顺序组成一条含 1～255 个元素的记录。同一存储区内复用记录号时，
元素序列必须一致。主区允许 0x01～0xEF，用户存储区额外允许 0xF0～0xFE，
供[按 DTC 读取](dem.zh-CN.md#按-dtc-读取扩展数据)。两区事件接口上限均为 0xEF。
通配符 0xFF 不得配置为记录号。

| Element | 内部值 | 读取时的值 |
| --- | --- | --- |
| 0 | `DEM_CURRENT_FDC` | 有效 FDC 的有符号最大值，−128～−1 对应 0x80～0xFF，0～127 对应 0x00～0x7F |
| 1 | `DEM_AGINGCTR_UPCNT` | 已完成的有效循环数，默认 0 |
| 2 | `DEM_AGINGCTR_DOWNCNT` | 剩余循环数，默认 255 |
| 3 | `DEM_OVFLIND` | 所属存储区的溢出标志，0 或 1 |
| 4 | `DEM_DTC_PRIORITY` | 配置的优先级，1～255 |
| 5 | `DEM_OCCCTR` | 驻留条目的发生次数，1～255 |
| 244 | `DEM_MONITOR_DATA_0` | 第一个实时监测值，四字节 |
| 245 | `DEM_MONITOR_DATA_1` | 第二个实时监测值，四字节 |
| 246 | `DEM_EVENT_ASSOCIATED_IDENTIFICATION` | 静态事件关联标识，两个字节 |
| 247 | `DEM_AGINGCTR_UPCNT_FIRST_ACTIVE` | 老化正计数为 0 且本循环测试完成、未失败时读为 1 |
| 248 | `DEM_SIGNIFICANCE` | DTC 分类，OCCURRENCE 为 0，FAULT 为 1 |
| 249 | `DEM_CYCLES_TESTED_SINCE_LAST_FAILED` | 最近一次判定故障以来已完成测试的循环数 |
| 250 | `DEM_CYCLES_TESTED_SINCE_FIRST_FAILED` | 入槽以来已完成测试的循环数 |
| 251 | `DEM_CYCLES_SINCE_LAST_FAILED` | 最近一次判定故障以来的循环数 |
| 252 | `DEM_CYCLES_SINCE_FIRST_FAILED` | 条目建立以来的循环数 |
| 253 | `DEM_FAILED_CYCLES` | 至少一个成员判定故障的循环数 |
| 254 | `DEM_MAX_FDC_DURING_CURRENT_CYCLE` | 启用峰值时，循环重启以来的最大值，0～127 |
| 255 | `DEM_MAX_FDC_SINCE_LAST_CLEAR` | 启用峰值时，清除以来的最大值，0～127 |

仅当扩展记录使用元素 0 时，在 DTC 头文件中定义 `AOSAR_DEM_CURRENT_FDC` 为
`STD_ON`。其他配置省略该宏，继续拒绝元素 0。实时值不增加 DMC 块长度。

使用 [FDC 峰值](dem.zh-CN.md#fdc-峰值)时，定义 `AOSAR_DEM_FDC_MAXIMA`
为 `STD_ON` 并使用至少一个峰值选择器。两个峰值共用此开关，独立于
`AOSAR_DEM_CURRENT_FDC`。每个事件增加两个 RAM 字节，保留选择器 254、255。
默认只保存在 RAM 中。

使用[运行循环计数器](dem.zh-CN.md#运行循环计数器)时，定义
`AOSAR_DEM_CYCLE_COUNTERS` 为 `STD_ON`，并至少映射 249～253 中的一项。
使用 249 或 250 时还须定义 `AOSAR_DEM_TESTED_CYCLES` 为 `STD_ON`，两项均未
使用时省略此开关。引用这些元素的 DTC 各成员须使用同一个运行循环。每个分配的
槽位增加三个 RAM 字节，启用已测试循环计数时再增加两个，NvM 长度不变。

[携带监测数据上报](dem.zh-CN.md#携带监测数据上报)时，在扩展记录中使用 244、245，或在扩展记录或冻结帧中使用接收监测数据的读取函数。
上报数据的事件须将 `DemEventReportingType` 设为 `STANDARD_REPORTING_WITH_MONITOR_DATA`
（`Aosar_DemEvents` 中为 `AOSAR_DEM_WITH_MONITOR_DATA`）。
使用上述任一功能的每个 DTC 至少需要一个这样的成员。

- 在 `Aosar_DemCycle_Cfg.h` 中将 `AOSAR_DEM_MONITOR_DATA_COUNT` 定义为
  两张表中使用这些值的 DTC 去重后的数量。声明等长的 `const uint16 Aosar_DemMonitorDataIndices[]`。
  在周期源文件中，按 **DTC 行号** 严格递增的顺序，为每个引用 DTC 填入一个
  携带监测数据的成员在 `Aosar_DemEventDtcs` 中的零基行号。索引用于验证来源存在，
  所有成员仍按上报顺序更新同一对值。
- 在同一头文件中按 `DemDataElementDefaultEndianness` 定义
  `AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN`，小端用 `STD_ON`，大端用 `STD_OFF`。
  启用 246 时两者须同序。不支持 OPAQUE。若配置了 `DemDataElementDataSize`，须为 4。
- 表中每个 DTC 使用八字节易失 RAM。任一监测值启用后，外部读取函数限于 6～243。
  内部元素和外部读取函数都不需要监测数据时，省略两个宏和索引表，主机也不提供该上报接口。

仅在映射 246 时使用下列配置。除 244、245 和 246 外，内部元素各占一个字节。

- 在生成前检查引用此元素的 DTC。每个映射事件必须配置
  `DemEventAssociatedIdentification`（0～65535），组合成员必须取值相同。
  拒绝缺失或冲突的值。该预编译表只保留共享结果，运行时无法还原原始引用。
- 在 DTC 头文件定义 `AOSAR_DEM_ASSOCIATED_ID_COUNT`，取值为引用此元素的
  DTC 数量（至少 1）。声明等长的常量数组 `Aosar_DemAssociatedIds`，
  在 DTC 源文件中按 `DtcIndex` 严格递增定义。每个 DTC 仅一行，
  即使有多个引用。`Aosar_DemAssociatedIdType` 依次包含 `uint16 DtcIndex`
  和 `uint16 Value`。检查器拒绝缺行、重复、多余或错序。
- 按 `DemDataElementDefaultEndianness` 定义
  `AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN`。小端用 `STD_ON`，大端用 `STD_OFF`。
  不支持 OPAQUE。若配置了 `DemDataElementDataSize`，须为 2。
  该元素占一个选择器，不占外部样本空间。未映射监测值时，外部读取函数限于 6～245。
  未使用 246 时省略两个宏和标识表。

映射 248 时，在 `Aosar_DemDtc_Cfg.h` 中将 `AOSAR_DEM_SIGNIFICANCE` 定义为
`STD_ON`。每个引用该元素的 DTC 都必须配置 `DemDTCAttributes/DemDTCSignificance`。
属性表的 `Significance` 字段使用 `Aosar_DemSignificanceType`，枚举值依次为
`AOSAR_DEM_SIGNIFICANCE_UNSPECIFIED` (0)、`AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT` (1)
和 `AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE` (2)。未指定值只能用于不读取该元素的属性。
未映射该元素时省略开关，原有表可继续省略该字段。

仅在使用 247 时，在 DTC 头文件中将 `AOSAR_DEM_AGING_FIRST_ACTIVE` 定义为
`STD_ON`。该元素无需额外的老化配置或存储空间。
未使用 244～246 时，启用 247 将外部读取函数限制为 6～246，仅启用 248 时限于 6～247。
这两个元素均可与峰值和循环计数同时使用。若均未启用，且未使用峰值或循环计数，
外部读取函数可使用选择器 6～255。仅启用峰值时可用
6～253。启用循环计数时，无论是否启用峰值，均限于 6～250，额外启用已测试
循环计数时限于 6～248。表中已有读取函数超出对应上限时不得启用该开关。

纯内部记录不配置触发器和更新策略，不占用样本空间。
启用[外部或混合记录](dem.zh-CN.md#外部扩展数据)时，在 DTC 头文件同时定义下列三个宏，
在 DTC 源文件定义常量数组。原有纯内部配置继续省略三个宏。

| 宏 | 表定义 |
| --- | --- |
| `AOSAR_DEM_EXTERNAL_READER_COUNT` | 1～250，仅启用峰值时上限为 248，启用循环计数时上限为 245，额外启用已测试循环计数时为 243，启用 DTC 分类时为 242，启用 247 时为 241，启用 246 时为 240，启用监测值时为 238。选择器减 6 后索引 `const uint8 Aosar_DemExternalSizes[]`，每个读取函数对应 1～255 字节。 |
| `AOSAR_DEM_EXTERNAL_RECORD_COUNT` | 每条含外部元素的记录在 `Aosar_DemExternalRecords[]` 中对应一行 `Aosar_DemExternalRecordType`，按元素表顺序排列。 |
| `AOSAR_DEM_EXTERNAL_BYTES` | 所有引用的外部元素宽度之和，恰好占用 1～65535 字节 RAM。 |

`uint16 First` 从零开始指向记录首行，即使首行为内部元素也计入。
`uint16 Offset` 只累计前面外部元素的字节数。每条记录指定一个 `uint8 Trigger`，
1、4、8、16、64 分别代表测试失败、待决、确认、FDC 阈值、测试通过。
`boolean Update` 为 TRUE 时替换，为 FALSE 时保留首次样本。上述数值为项目内部编码。
同一存储区的同号记录必须采用相同策略。存储区须按测试失败入槽。
触发方式为 FDC 时，所有成员须共用操作循环，配置阈值或内部监测器。
携带监测数据的事件须启用对应的上报接口。

采用 `DemExternalCSDataElementClass`，`DemDataElementUsePort` 设为 false。
`DemDataElementProvideMonitorData` 默认为 false。`DemDataElementFncSignature`
选用 `DATA_FNC_NORMAL`，逐个绑定 `DemDataElementReadFnc`。
在 `Dem_Externals.h` 中将 `AOSAR_DEM_EXTERNAL_READERS` 定义为花括号包围的同步
`Std_ReturnType (*)(uint8 *)` 回调列表，顺序与宽度表一致。
成功时写满声明的宽度，返回后不得保留指针。
[测试表](../tests/integration/dem/native/Aosar_DemDtc_Cfg.c)的选择器 6 和 7 分别为一字节和两字节。
按 4、7、5、6 排列的记录占用三字节，读取时返回五字节。

**携带监测参数的扩展记录。** 仅在 FDC 越阈和待决触发的记录中按元素将
`DemDataElementProvideMonitorData` 设为 true。将对应读取函数排在宽度表末尾，
仍计入 `AOSAR_DEM_EXTERNAL_READER_COUNT`。在 `Aosar_DemDtc_Cfg.h` 中
用 `AOSAR_DEM_EXTERNAL_MONITOR_COUNT` 定义这部分的数量，须为正数。
在 `Dem_Externals.h` 的 `AOSAR_DEM_EXTERNAL_MONITOR_READERS` 中按表尾顺序列出回调。
所有读取函数都接收监测参数时省略普通列表。均不接收时省略两个新增宏。

直接 C 调用采用 SWS_Dem_00564 的签名
`Std_ReturnType Fn(uint8 *Buffer, Dem_MonitorDataType monitorData0)`。
虽然 ECUC_Dem_00951 的文字描述将监测值列为首参，本配置按接口原型将缓冲区放在首位。
禁止在两种签名之间强制转换。传入数值与实时元素的字节序无关。
任一类读取函数启用监测参数时，每个列出的 DTC 另需八字节 RAM，
启用计时类时每个事件另需四字节。两类读取函数共用这些资源。
DMC 布局不增加字节。持久化样本的读取函数变化时，须将变化绑定到布局标识。

**可选的持久化。** 使用 RAM 外部记录时省略以下两个宏。需要持久化时使用有序块，
先选择包含快照和事件候选段的实际前缀，再在 `Aosar_DemNvM_Cfg.h` 中同时定义两个宏。

| 宏 | 取值 |
| --- | --- |
| `AOSAR_DEM_NVM_EXTERNAL_BASE` | 追加外部记录前的实际版本号，范围 9～20 |
| `AOSAR_DEM_NVM_EXTERNAL_BYTES` | `AOSAR_DEM_EXTERNAL_RECORD_COUNT` + `AOSAR_DEM_DTC_COUNT` + `AOSAR_DEM_EXTERNAL_BYTES` |

前缀为奇数时将最终的 `AOSAR_DEM_NVM_STATE_VERSION` 设为 21，偶数时设为 22。
若前缀为版本 20，保留原 `AOSAR_DEM_NVM_PRESTORE_BASE` 和候选段长度。
将外部段长度加到 `AOSAR_DEM_NVM_RECORD` 一次，并检查块容量。
没有 FDC 记录的 DTC 也保留一个循环标志字节，始终为零。
13 条外部记录、5 个 DTC 和 15 字节样本共增加 33 字节。
新布局 ID 须绑定前缀和最终版本、记录所属 DTC、编号、顺序、触发及更新策略、
元素顺序、宽度、偏移、读取函数标识、FDC 来源及循环。主机只检查各表 ID 一致性，
其计算由配置器负责。布局变化后须显式初始化或由应用迁移。

要持久化 FDC 峰值，先启用峰值跟踪，再在 `Aosar_DemNvM_Cfg.h` 中定义
`AOSAR_DEM_NVM_FDC_BASE`，取追加峰值前的实际有序版本号（9～22）。保留原各段宏。
前缀为奇数时将 `AOSAR_DEM_NVM_STATE_VERSION` 设为 23，偶数时设为 24。
将 `AOSAR_DEM_NVM_RECORD` 增加两倍的 `AOSAR_DEM_NVM_EVENTS`，并检查块容量。
例如，6 个事件的 125 字节版本 22 记录将变为 137 字节的版本 24 记录。
新布局 ID 须绑定基础配置、两个版本号、事件顺序、FDC 来源、操作循环和元素映射。
显式初始化或在 Dem 外部迁移。省略该宏可保留原布局。

跨重启保存运行循环计数时，先启用循环计数器，再在 `Aosar_DemNvM_Cfg.h` 中
同时定义下列两项。只在 RAM 中计数时省略这两项，版本 9～24 保持原布局。

- `AOSAR_DEM_NVM_CYCLE_BASE` 填追加计数前的有序版本（9～24），保留前面各段的宏。
  基础版本为奇数时将 `AOSAR_DEM_NVM_STATE_VERSION` 设为 25，偶数时设为 26。
- `AOSAR_DEM_NVM_CYCLE_STRIDE` 填 3，启用已测试循环计数时填 5。
  将 `AOSAR_DEM_NVM_RECORD` 增加步长乘以 `AOSAR_DEM_NVM_ENTRY_COUNT`，
  包括空槽。核对块容量。例如，四槽、137 字节的版本 24 记录启用五项计数后为
  157 字节的版本 26 记录。

按基础布局、版本、步长、存储区顺序及容量、事件循环和计数元素映射更新所有布局 ID。
首次使用须显式初始化或由应用迁移。详见[计数段](dem.zh-CN.md#整块边界)。

使用编号 5 时，在 `Aosar_DemDtc_Cfg.h` 中将
`AOSAR_DEM_OCCURRENCE` 定义为 `STD_ON`，否则省略该宏。
若开启计数但没有映射记录使用编号 5，配置检查会拒绝该配置。
开启计数后，每个存储区提供 `Aosar_DemOccurrenceType Occurrence` 字段，
按[计数策略](dem.zh-CN.md#发生次数)选择 `AOSAR_DEM_PROCESS_OCCCTR_CDTC`（0）
或 `AOSAR_DEM_PROCESS_OCCCTR_TF`（1）。此配置面向非 OBD UDS，计数使用 RAM 或 DMC 版本 10、12、14、16、18、20、22、24、26。

版本 10、12、14、16、18、20、22、24 和 26 统计循环配置中 `Adaptable` 为真且所属存储区采用 CDTC 策略的映射事件数。
大于零时在 DTC 头文件中把 `AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT` 定义为该数值。
组合条目中的每个符合条件的成员单独计入。数量为零、仅用 RAM 或采用早期版本时省略此宏。
Dem 在 PreInit 接受上报前核对数量。该值仅决定启动所需 RAM。

竞争条目需要跨重启保留时，在 `Aosar_DemNvM_Cfg.h` 中启用[有序存储](dem.zh-CN.md#整块边界)。
版本 2～5 的 ECU 沿用原配置。

- 未启用发生次数时将 `AOSAR_DEM_NVM_STATE_VERSION` 定义为 9，启用时为 10。
  持久化计算编号快照时，单条分别使用 11 和 12，多条分别使用 13 和 14。
  持久化配置编号记录时分别使用 15 和 16，含 FDC 阈值记录时分别使用 17 和 18。
  版本 9 和 10 只在 RAM 中保存快照。
  `AOSAR_DEM_NVM_ENTRY_COUNT`
  等于所有存储区容量之和，含空槽。其他版本省略此宏。原生状态所有者要求有 DTC 表，
  MIL 和永久码仍由外部管理。
- 仅关机保存时省略首次写入列表。需要首次立即写入时，在 DTC 头中定义
  `AOSAR_DEM_DTC_IMMEDIATE_COUNT`，取 `const uint16 Aosar_DemImmediateDtcs[]`
  的正长度。声明须写明数组长度。按从零开始的 DTC 下标严格递增，每项均须映射事件。
  采用 FDC 触发的每个成员须有阈值或由监测器内部去抖。两种策略都省略
  `AOSAR_DEM_NVM_IMMEDIATE_COUNT`。有序键已能表达版本 3～5 单独保存的首次标志。
- `AOSAR_DEM_NVM_RECORD` 包含 CRC，不含填充。保持老化和灯段不变，
  在原关机记录上每区增加两字节，每个容量槽再增加两字节（版本 9、11、13、15、17）或三字节（版本 10、12、14、16、18）。
  例如容量 2 和 1 分别合计增加 10 或 13 字节。
- 仅版本 11～18 定义 `AOSAR_DEM_NVM_FREEZE_BYTES`，值为
  `AOSAR_DEM_DTC_COUNT` 加上 `AOSAR_DEM_FREEZE_BYTES`。
  版本 15～18 还要加上 `AOSAR_DEM_FREEZE_RECORD_COUNT`。
  仅在持久化记录包含 FDC_THRESHOLD 时使用版本 17、18，
  再增加 `AOSAR_DEM_DTC_COUNT` 字节保存循环状态。
  全部存储区之后只追加一次此长度。4 个 DTC 共 7 字节数据需另加 11 字节。
  有效标志或条数数组也包含未映射的 DTC。整块不超过 65535 字节。
- DTC 头声明 `extern const uint32 Aosar_DemDtcLayoutId;`，对应源文件定义该值。
  NvM、循环、DTC 以及已启用的老化表使用一致的新布局 ID。
  生成时应绑定版本、来源顺序和标识、容量、置换策略、触发方式、
  按序排列的 DTC、优先级和事件映射。版本 10、12、14、16 和 18 还要绑定各区计数策略。
  有非空首次写入列表时将其纳入布局 ID。版本 11～18 还须绑定 DTC 下标、
  有序的 DID 和元素、偏移、宽度及读取函数标识。从版本 13 起还须绑定各码的计算编号上限。
  版本 15～18 还要绑定编号方式、记录顺序、记录号、触发和更新策略。
  对 FDC 记录还需绑定阈值来源、阈值和操作循环。等长重排也要更换 ID。
  只定义一次 DTC 布局符号。配置器负责推导，Classic 比对各处提供的 ID。
- Generic 比对宏是否定义及其值、记录长度和布局 ID，并校验 DTC 布局标识和首次写入下标的类型。
  初始化时再次核对实际容量总和及列表值。

更改布局后，如确定要重置数据，只有 Classic 独占整块时才可
[显式初始化存储块](dem.zh-CN.md#显式初始化存储块)。
Classic 按镜像格式和原生状态支持推导 `DEM_OWNS_BLOCK`。
原生和 Generic 构建均拒绝预定义该宏，即使取值为 `STD_OFF`。
仅管理计数的客户端必须保留应用持有的其他状态。

布局 ID、DMC 版本（2～5、9～26）、分段数量和记录长度须匹配。只计算启用的段，
仅注册灯 ID 不占存储空间。两端检查字段位宽、表容量、组合和可选 FDC 设置。
目标端单独变更的表初始化值仍须另行核对。

CMake 选择事件表和跟踪头文件时均按解析后的 ECU 目录原样匹配。
Ninja 能识别两个文件在时间戳回退时的修改。

- `Aosar_DemEvents` 包含 1～65535 个严格递增的非零 `uint16` 键，允许空号。
  检查器逐一核对 Com 显式表中的 ID，包括当前未绑定的表项。
  省略表时，改为逐一核对收发两侧的非零绑定。
- 由应用提供 Dem 时，只有 Com 子集必须为采用标准上报的 BSW 事件。其他使用方可选择 SWC 事件、
  携带监测数据的上报或监测器内部去抖。
- `AOSAR_DEM_COUNTER_BASED_SUPPORT` 和 `AOSAR_DEM_TIME_BASED_SUPPORT`
  在预处理和 C 中的值必须一致。禁用算法时类数必须为零，启用时也允许为零。
  类数为零时省略数组。
- 选用的算法必须启用，`ClassIndex` 从零开始，在对应的计数或时间类表中必须有此行。
  多个事件可共享同一类。
- 引用的类允许冻结或复位。原生和目标编译器对每张非空只读类表检查字段类型。
  计数阈值采用 `sint16`，失败阈值为 1～32767，通过阈值为 −32768～−1。
  步长采用 `uint16`，递增为 1～32767，递减为 1～32768。
  时间阈值均采用 `uint32`，范围为 1000～3600000000 微秒，包含端点。

若外部适配表使用了更宽的字段，生成上述类型前须先核对输入范围。
例如 `sint32` 的 32768 虽是正数，但已超出计数失败阈值的上限。
仅在提供生成适配表时检查这些字段。

以上检查覆盖生成的 C 值。ARXML 引用解析及转换由配置器负责。
去抖状态、持久化及同一 ID 的串行上报仍需与生产 Dem 联调。

[Generic 回归](../tests/integration/dem/limits.cmake)对照满表检查 65535 个事件符号。
纯数字 ID 时移除 `Dem.h`，仅目标端末项符号变化时拒绝，再恢复接口并使用等值带类型 ID。
另行将计数宏替换为等值枚举或修改事件符号，分别验证连续两次拒绝。
恢复后从配置对象核对六处绑定，并确认 Com 表外的 ID 51 仍被拒绝。

[timeout-event]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=172
[event-id]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=340
[event-api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=271
[event-symbols]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=67
[event-kind]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=434
[debounce]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf#page=118

## CMake 目标

每个构建目录选择一个 ECU。模块编译时使用该 ECU 的头文件，每个最终程序只链接一套匹配的配置。

| 目标 | 类型 | 职责 |
| --- | --- | --- |
| `AOSAR::ConfigHeaders` | `INTERFACE` | 提供所选配置头，不依赖模块实现 |
| `aosar_host_config` | `OBJECT` | 编译手写或生成的配置表 |
| `AOSAR::Host` | `INTERFACE` | 汇集模块、平台绑定，显式传递配置对象 |

通信模块通过 `aosar_comm_headers` 引用其他模块的接口，由最终程序链接各模块实现，避免静态库依赖跟随回调方向。
保留可替换的 `AOSAR::SchM` 绑定。
非法配置测试单独绑定替代表，避免引入正常配置。对象传递规则见 [CMake 3.25][objects]。

[files]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=16
[variants]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=85
[ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=52
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=34
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=72
[canif]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=31
[symbols]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=143
[errors]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=62
[objects]: https://cmake.org/cmake/help/v3.25/command/target_link_libraries.html#linking-object-libraries
[timeout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=171
[disabled]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=48
[min]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[first]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=170
[base]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=150
[tout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=121
[user]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=197
[cbk]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=18
[release]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TR_ReleaseOverview.pdf#page=11
[sm-ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=81
