# Classic 公共基础类型设计

[English](foundation-types.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[配置设计](../config/README.zh-CN.md) | [路线图](roadmap.zh-CN.md)

## 头文件与依赖

各目标使用[基础头](../bsw/include/)和一套
[ECU 通信类型](../config/host/include/ComStack_Types.h)。
平台、标准和通信栈类型头禁止项目或供应商扩展
（`SWS_Platform_00002`、`SWS_Std_00004`、`SWS_Comtype_00004`）。

| 公共头 | 直接依赖 | 职责 |
| --- | --- | --- |
| `Platform_Types.h` | C99 标准头与平台映射 | 标量、指针、CPU 属性 |
| `Std_Types.h` | `Platform_Types.h` | 返回值、状态和开关 |
| `ComStack_Types.h` | `Std_Types.h` | PDU 类型和回调句柄 |
| `Can_GeneralTypes.h` | `Std_Types.h`, `ComStack_Types.h` | CAN 收发类型 |

按 [BSW General §7.1.18][bsw] 使用整数与布尔类型（`SWS_BSW_00120`、`SWS_BSW_00142`）。
使用标准类型的模块头直接包含 `Std_Types.h`（`SWS_BSW_00024`）。
CAN 硬件类型止于 CanIf。`Com.h` 定义的 `Com_SignalIdType` 使用 `uint16`，
独立于 PDU 编号（[SWS_Com_00820][sig]）。

## 平台类型

v0.1 计划覆盖
[Platform Types §7–8](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PlatformTypes.pdf#page=14)
的类型集合。平台层用 `<stdint.h>` 的精确宽度整数映射标准名称。BSW 接口使用 AUTOSAR 名称，避免依赖编译器对 `long`
等原生类型的宽度选择。

- **`uint8`、`uint16`、`uint32`、`uint64` 及对应的 `sint` 类型**　分别保证 8、16、32、64
  位及相应值域。目标无法提供精确映射时阻止构建。相关条款见 `SWS_Platform_00013` 至 `00018`、`00066`、`00067`。
- **有符号和无符号的 8、16、32 位 `_least` 类型**　平台可选更宽的表示。仅用于模块内部，公共参数、共享表和报文字段使用固定宽度。
  相关条款见 `SWS_Platform_00020` 至 `00025`。
- **`boolean`、`TRUE`、`FALSE`**　底层采用 C99 `_Bool`。两个宏使用可供预处理器判断的逻辑表达式，避免重复定义。
  禁止假定对象占一个字节或直接序列化。相关条款见 `SWS_Platform_00027`、`00034`、`00054` 至 `00056`。
- **`float32`、`float64`**　核对 IEEE 754 binary32、binary64 表示。
  相关条款见 `SWS_Platform_00041`、`00042`。
- **`VoidPtr`、`ConstVoidPtr`**　分别描述可写输出缓冲区与只读输入缓冲区。模块接口保留规范规定的具体参数类型。
  相关条款见 `SWS_Platform_91001`、`91002`。

`CPU_TYPE` 表示 CPU 寄存器宽度，可选 8、16、32 或 64 位。`CPU_BIT_ORDER` 表示寄存器位序（`MSB_FIRST` 或
`LSB_FIRST`），`CPU_BYTE_ORDER` 表示内存字节序（`HIGH_BYTE_FIRST` 或
`LOW_BYTE_FIRST`）。各属性按目标选择并核对编译器设置（`SWS_Platform_00043` 至 `00046`、`00048` 至
`00051`）。

Windows x64 与 Linux x86-64 采用 `CPU_TYPE_64`、`LSB_FIRST`（寄存器第 0 位为最低有效位）和
`LOW_BYTE_FIRST`。未配置平台映射的架构在包含 `Platform_Types.h` 时会触发编译错误。CAN 信号的编码顺序由通信配置单独决定。

## 标准类型与诊断

[Standard Types §8](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_StandardTypes.pdf#page=14)
的首版范围如下。

- **服务结果**　`Std_ReturnType` 基于 `uint8`。`E_OK` 为 `0x00`，`E_NOT_OK` 为 `0x01`。按
  `STATUSTYPEDEFINED` 约定与 OS 共享 `StatusType` 和
  `E_OK`，避免头文件包含次序导致重定义（`SWS_Std_00005`、`00006`）。
- **模块返回值**　仅在接口允许且通用结果不足时使用 `0x02–0x3F`，名称带模块前缀。高两位留给 RTE。返回值、Det
  开发错误和运行时错误、Dem 事件、工具诊断分别管理（`SWS_Std_00011`）。
- **标准符号**　`STD_HIGH` / `STD_LOW` 表示物理电平，`STD_ACTIVE` / `STD_IDLE`
  表示逻辑状态，`STD_ON` / `STD_OFF` 表示配置开关。`NULL_PTR` 表示空的 `void`
  指针（`SWS_Std_00007`、`00013`、`00010`、`00031`）。

[R26-11 删除了 `SWS_Std_00015`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_StandardTypes.pdf#page=28)。`Std_Types.h`
不提供 `Std_VersionInfoType`。模块按
[BSW General 的发布信息要求](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=93)
管理软件与规范版本。配置格式和生成器各自维护版本。Transformer 和协议头处理类型留待对应模块评审。

## 通信栈类型与数据寿命

[R26-11 Communication Stack Types §8.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=15)
规定了 PDU ID、长度和句柄的基础类型。报文长度、路由数量和目标 CPU 均不改变这些定义。

- `PduIdType`　`uint16`。每个模块按操作范围从零连续编号。跨模块调用使用接收方所需的句柄。
  相关条款见 `SWS_COMTYPE_00005`、`SWS_Comtype_00006`、`SWS_Comtype_00007`。
- `NetworkHandleType`　`uint8`，网络句柄（`SWS_COMTYPE_00038`）。
- `CbkHandleIdType`　`uint16`，用户回调句柄（`SWS_COMTYPE_91001`）。
- `PduLengthType`　`uint32`，单位为字节。区分原始 DLC、配置最小长度和实际收到的字节数。
  相关条款见 `SWS_COMTYPE_00008`、`SWS_Comtype_00010`。
- `PduInfoType`　按顺序保留 `SduDataPtr`（`uint8*`）、`MetaDataPtr`（`uint8*`）、
  `SduLength`（`PduLengthType`）。长度仅计载荷。相关条款见 `SWS_COMTYPE_00011`。
- `BufReq_ReturnType` 表示 TP 缓冲区请求结果。`RetryInfoType` 包含 `TpDataStateType`
  和 `PduLengthType`，后者在 `TP_DATARETRY` 时表示回退的字节数。见
  [B18](bsw-requirements.zh-CN.md#跨模块要求)。

句柄值与表项数量分开校验。以 16 位句柄为例，若全部编号可用，最大编号 65535 对应 65536 项，数量本身已超出
`uint16`。生成器先核对模块上限、保留值、计数类型和目标容量，再做窄化转换。公共层不统一预留 `0xFFFF`。

即使设置 `BUILD_TESTING=OFF`，原生和目标构建也会对所选 ECU 头文件进行
[编译期检查](../config/check_metadata.c)，核对句柄、长度和指针成员的类型及限定符。
仅含 IF 的 ECU 也须提供 TP 类型和标准编码。对于缓冲区结果、参数选择和数据状态，
各编译器按独立常量核对编码，检查类型不带限定符且能保留编码 2。
误用布尔别名会把 2 转成 1。枚举的存储宽度仍由编译器决定。

对 `PduInfoType` 和 `RetryInfoType`，各编译器按标准字段顺序生成参考布局，
比对成员类型与偏移、结构体大小及对齐要求。插入字段可能占用填充空间，使 C99 按位置
初始化时写错成员，即使结构体大小不变。这些检查还不能排除头文件中的所有扩展，
MCU 上跨目标文件的调用约定仍须验证。

[双路由样例](../config/host/src/Com_Cfg.c) 使用固定 CAN ID，`MetaDataPtr` 置为
`NULL_PTR`。驱动绑定在回调期间借出描述符和缓冲区。即使描述符指针带
`const`，两个成员指向的字节仍可被写入，因此接收方必须按只读方式使用数据。同步转发期间不得保存借用指针。Com
在返回前复制信号值，延后处理时须先复制所需载荷和元数据。

[Communication Stack Types §7.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=14)
的 `SWS_Comtype_00015` 仍要求按 ECU 生成类型头。主机验证期间手写 `ComStack_Types.h` 属于临时偏差。
独立配置器将为选定 ECU 提供该头与 Com 配置表。手写主机夹具保留为独立回归输入。

## CAN 接收边界

[CAN Driver §5.5](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=23)
的 `SWS_Can_00436` 将 CAN 模块共享类型归入
`Can_GeneralTypes.h`。收发共用以下[硬件类型](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=54)。

- `Can_IdType`
  - **R26-11 约束**　`uint32`。最高两位 `00`、`01`、`10`、`11` 依次表示标准经典帧、标准 FD 帧、扩展经典帧、扩展
    FD 帧（`SWS_Can_00416`）。
  - **主机选择**　收发均支持 11 位和 29 位 ID。
    29 位 ID 设置 `AOSAR_CAN_EXTENDED_FLAG`。保留位 bit 29 必须为零。
    `AOSAR_CAN_FD_FLAG` 标识 CAN FD，与载荷长度无关。
- `Can_HwHandleType`
  - **R26-11 约束**　`uint8` 或 `uint16`。硬件对象数超过 255 时使用扩展范围（`SWS_Can_00429`）。
  - **主机选择**　HRH 和 HTH 共用 `uint8`。目标按硬件对象总数、最大句柄和 MCAL 接口核对，所有相关模块统一取值。
- `Can_HwType`
  - **R26-11 约束**　`CanId` 为 `Can_IdType`，`Hoh` 为 `Can_HwHandleType`，
    `ControllerId` 为 `uint8`（`SWS_CAN_00496`）。
  - **v0.1 选择**　驱动绑定提供三项，CanIf 区分有效但未命中的 HRH 和越界句柄。
- `Can_ControllerStateType`
  - **R26-11 约束**　[`SWS_Can_91013`][controller-state] 定义 `CAN_CS_UNINIT`、
    `CAN_CS_STARTED`、`CAN_CS_STOPPED` 和 `CAN_CS_SLEEP`。
  - **v0.1 选择**　CanIf 记录最近一次控制器状态通知。只有 `CAN_CS_STARTED` 时才接受 PDU 模式请求。

[CanIf §8.3.33](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=112)
的 `SWS_CANIF_00006` 规定 `CanIf_RxIndication` 同步执行，返回 `void`，输入为
`const Can_HwType*` 和
`const PduInfoType*`。主机串行用例只能验证功能，可重入性仍需单独验证。错误状态类型留待接入控制器错误处理时引入。

[发送描述符](../bsw/include/Can_GeneralTypes.h) `Can_PduType` 使用 `PduIdType` 保存
`swPduHandle`（`SWS_Can_00415`）。`CAN_BUSY` 是 `Std_ReturnType` 的扩展值
`0x02`（`SWS_Can_00039`）。数据寿命见[发送契约](tx-contract.zh-CN.md)。

## 移植验证

用 C11 编译期检查核对 8 位字节、整数值域、标准符号和类型映射。接入 OS 时验证两种包含次序。
按目标验证浮点表示、指针宽度、成员偏移、对齐、调用约定、MCAL 兼容性与回调重入。
`PduInfoType` 的总大小可因 ABI 而异。

[sig]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=85
[bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=48
[controller-state]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=56
