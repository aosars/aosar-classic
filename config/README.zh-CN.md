# Classic ECU 配置

[English](README.md) | 简体中文 |
[BSW 配置与 CMake 集成](../docs/bsw-configuration.zh-CN.md) | [路线图](../docs/roadmap.zh-CN.md)

Classic 通过 `AOSAR_CONFIG_DIR` 接收完整的 ECU 目录。
[默认配置表](host/src/)由人工维护。[早期 YAML 样例](examples/host-rx.yaml)仅供历史参考。
[AOSAR Configurator][configurator] 是正在开发的独立 Rust 工具，
用于校验 ARXML 中的 ECU 配置并生成 C 配置表。

使用[原生 ComM](../docs/comm.zh-CN.md) 时设置 `AOSAR_ENABLE_COMM=ON`，并提供
`include/ComM_Cfg.h` 和 `src/ComM_Cfg.c`。默认配置含两个 LIGHT 用户。
选项关闭时由应用实现 CanSM 模式指示，可沿用应用自带的通信管理器。

[原生 Dem 与 NvM](../docs/dem.zh-CN.md) 使用 `AOSAR_ENABLE_DEM=ON`，
复用配置器生成的事件和去抖表。需要存储计数时，应用须实现定长整块读取和原子写入。
共享块的计数槽为零时，Dem 无需这两个回调。
默认仍由应用负责 Dem。

运行 `cmake --workflow --preset host-three` 验证[另一套手写配置](host-three/)。
七条标准 ID 和三条扩展 ID 路由通往 Com，另有两个经典 CAN [网络管理通道](../docs/network-management.zh-CN.md)。
它们共用一个 HRH，LSduR 输入句柄均与 CanIf 过滤表下标不同。

[CanIf 过滤表](host-three/src/CanIf_Cfg.c)默认精确匹配。掩码模式下，`MaskOrUpper` 选择编码 ID 中参与比较的位。
忽略第 30 位时两种帧格式均可命中，配置布局最多 8 字节。范围模式下，`CanId` 编码下界，
`MaskOrUpper` 保存不含格式位的上界。扩展 ID 规则相互重叠，用于验证[优先级](../docs/rx-contract.zh-CN.md#canif-接收)。

- 掩码匹配 `0x1FFFFF01` 至 `0x1FFFFFFF` 中的奇数 ID。
- FD 闭区间覆盖 `0x1FFFFFF9` 至 `0x1FFFFFFF`。
- FD 精确 ID `0x1FFFFFFB` 优先于上述两条规则。

[路由测试](../tests/integration/test_config_rx.c)注入各规则的基准 ID 或区间下界。
若该 ID 优先命中其他规则，应为这条路由选取能单独命中的测试 ID。
开启 `COM_RX_FILTER` 时，测试按 ECU 过滤表判断各信号是否接收首个全 1 样本。
整组被过滤时组内标量保持原值。仅对通过过滤的数组核对注入字节。

默认 ECU 未分组。[host-three](host-three/src/Com_Cfg.c) 中，`VehicleRx` 控制
`BatteryIPdu`、`FdTailIPdu`、`FdStreamIPdu` 和 `FdPageIPdu`。
`VehicleTx` 控制 `Command`、`FdData`、`FdStreamTx` 和 `FdPageTx`。
`BatteryRx` 也包含 `BatteryIPdu`，`DiagnosticTx` 也包含 `FdData`。
在 `Com_Init` 后[启动所需组](../docs/com-groups.zh-CN.md#分组控制)。

默认 ECU 全部采用 `COM_IMMEDIATE`。`host-three` 对 `VehicleRx` 成员
采用 `COM_DEFERRED`。每 10 ms 调用 `Com_MainFunctionRx_Host` 更新延迟信号并推进接收超时计时。

`host-three` 的 `CommandValue` 和 `FdByte` 发送时用全 1 表示无效值。
`BatteryByte` 和 `FdTailValue` 收到全 1 时恢复初值。启用 `AOSAR_HOST_RX_INV` 后，
`StatusByte` 和 `FdSample` 收到全 1 时触发无效通知。

## 手写发送配置

`host-three` 默认由驱动同步取 FdStream 和 FdPage，其余直发。
[供数方式](host-three/src/TxProvision.h)同时生成两级路由的正反向取数许可。

[发送契约](../docs/tx-contract.zh-CN.md)采用独立的请求和确认映射。构建时沿两条路径往返校验，
确认须回到原 Com I-PDU。纯接收 ECU 将各层发送计数和 BusNm 路由数设为零，
省略全部发送表。公共头文件随之移除发送请求、发送确认和 Com 发送调度入口。
接收信号组的数组访问仍由 `COM_ENABLE_SIGNAL_GROUP_ARRAY_API` 控制。

| ECU | I-PDU | CAN ID | HTH | 触发信号 |
| --- | --- | --- | --- | --- |
| `host` | Command | `0x321` | 2 | `CommandByte` |
| `host` | Limit | `0x322` | 2 | `LimitValue` |
| `host-three` | Command | `0x421` | 1 | `CommandByte` |
| `host-three` | FdData | `0x422` (FD) | 1 | `FdByte` |
| `host-three` | FdStreamTx | `0x423` (FD) | 1 | `FdStreamTx` |
| `host-three` | FdPageTx | `0x424` (FD) | 1 | `FdPageTx` |

`host-three` 表中列的是默认 ID。单次发送可通过
[CAN_ID_32](../docs/com-explicit-send.zh-CN.md) 替换 `Command` 的完整 ID 或
`FdStreamTx` 的低字节。

`0x423` 收发共用一字节前缀，位 7 为更新位。`FdStreamTx` 和 `FdStream`
从字节 1 开始，最多 63 字节。接收长度包含 CAN FD 填充。

`host-three` 的 `FdByte` 位于字节 63，其[更新位](../docs/tx-contract.zh-CN.md#发送更新位)
为第 503 位（字节 62 的 `0x80`），成功确认后清零。默认 ECU 未配置发送更新位。

`0x424` 上的 `FdPageTx` 和 `FdPage` 覆盖字节 2–63。字节 0 为序号，位 15 为更新位。
大端 `uint16` 从字节 2 开始，标签位于字节 40，标志位于字节 63。整组复制含空隙的 62 字节。

`FdRecordTx` 也可触发 `FdData`，对应接收组 `FdRecord` 位于 `FdTailIPdu`。
组更新位为位 0。成员包括从位 4 开始的 12 位计数、字节 2 处的单字节数组和从位 392
开始的 4 位模式。两个整数均为小端。下表中的独立发送字段等待 I-PDU 触发。

| 方向 | 信号 | 类型 | 起始位 | 位宽 | 字节序 |
| --- | --- | --- | ---: | ---: | --- |
| Rx | `StatusTag` | `uint8[1]` | 8 | 8 | 原始字节 |
| Rx | `StatusOffset` | `sint8` | 16 | 7 | 小端 |
| Rx | `StatusReady` | `boolean` | 23 | 1 | 小端 |
| Rx | `FdDistance` | `float64` | 27 | 64 | 大端 |
| Rx | `FdRaw` | `float32` | 96 | 32 | 原始字节 |
| Rx | `FdTime` | `uint64` | 131 | 64 | 小端 |
| Rx | `FdBalance` | `sint64` | 211 | 64 | 大端 |
| Rx | `FdSpeed` | `float32` | 283 | 32 | 小端 |
| Rx | `FdTicks` | `uint32` | 323 | 32 | 小端 |
| Rx | `FdPosition` | `sint32` | 363 | 32 | 大端 |
| Rx | `FdBlock` | `uint8[7]` | 400 | 56 | 原始字节 |
| Rx | `FdDelta` | `sint16` | 459 | 10 | 大端 |
| Rx | `FdReady` | `boolean` | 465 | 1 | 大端 |
| Tx | `FdDistanceTx` | `float64` | 27 | 64 | 大端 |
| Tx | `FdRawTx` | `float32` | 96 | 32 | 原始字节 |
| Tx | `FdTimeTx` | `uint64` | 131 | 64 | 小端 |
| Tx | `FdBalanceTx` | `sint64` | 211 | 64 | 大端 |
| Tx | `FdSpeedTx` | `float32` | 283 | 32 | 小端 |
| Tx | `FdTicksTx` | `uint32` | 323 | 32 | 小端 |
| Tx | `FdPositionTx` | `sint32` | 363 | 32 | 大端 |
| Tx | `FdBlockTx` | `uint8[7]` | 400 | 56 | 原始字节 |
| Tx | `FdDeltaTx` | `sint16` | 459 | 10 | 大端 |
| Tx | `FdReadyTx` | `boolean` | 465 | 1 | 大端 |
| Tx | `FdTrim` | `sint8` | 496 | 7 | 小端 |

`CommandState` 和 `CommandValue` 只更新数据。发送信号句柄紧接接收句柄，
减去 `COM_RX_SIGNAL_COUNT` 后索引发送表。I-PDU 句柄按方向编号。
两套基础 ECU 均以 `Com_MainFunctionTx_Host` 为基准[监控发送超时][dm]，首次 5 拍，后续 3 拍。
`CommandState` 配置 3 拍，`CommandByte` 在 `host` 和 `host-three` 中分别配置 7 拍和 13 拍。
`CommandValue` 在 `host` 中不参与监控，在 `host-three` 中配置 15 拍。
备用 ECU 的 Command 按引用顺序依次为 13、3、15 拍。
`host` 的 `LimitValue` 配置 3 拍。FD 的 `FdRecordTx` 组通过 `FdCountTx` 配置 3 拍，
`FdByte` 配置 19 拍。检查器和 Com 按 I-PDU 取已启用项的最短周期。
默认关闭回调。将 Classic 和应用的 `AOSAR_HOST_TX_NOTIFICATIONS` 均设为 `STD_ON`，
即可启用 [TX-08](../tests/acceptance/test_com_timeout.c) 和
[C99 示例](../tests/consumer/receiver.c)中的超时回调绑定。
`host-three` 可单独设置 `AOSAR_HOST_TX_ACK` 为 `STD_ON`，
启用[成功回调](../docs/bsw-configuration.zh-CN.md#发送成功回调)。
索引 0 绑定 Command，索引 1 绑定 CAN FD。C99 示例同时启用超时和成功通知。

[dm]: ../docs/bsw-configuration.zh-CN.md#发送超时配置

## 默认 ECU 与外部配置

纯 TP 或 NORMAL 单向通信请遵循[路由计数和配置表约定](../docs/bsw-configuration.zh-CN.md#可选的-normal-路由)。

原生和交叉构建都会在主机运行链接所选 ECU 源码的检查器。
默认只信任 `config/host` 和 `config/host-three`。先审核外部 ECU 源码及其依赖，
再将 `AOSAR_TRUSTED_CONFIG_DIR` 设为审核目录解析后的绝对路径。
若与所选目录不一致，CMake 会在构建配置表前停止。
详见[构建校验](../docs/bsw-configuration.zh-CN.md#构建阶段的-ecu-校验)。

提供 `include/ComStack_Types.h`，以及 CanIf、LSduR、PduR、Com 和 CanSM 配套的
`include/<Module>_Cfg.h` 和 `src/<Module>_Cfg.c`。本例纯接收配置省略 CanTp 和 Nm 文件。
CanIf 的发送 PDU 数、两个路由模块的发送路由数、Com 的发送 I-PDU 数和信号数均设为零，
关闭发送回调。HRH1 有效但未配置路由。

[外部 ECU 测试](../tests/integration/ecu.cmake)在构建目录中组装这套配置。
外部目录使用下述参考句柄和帧且两个信号初值均为零时，可显式开启同一组验收用例。

```sh
cmake -S . -B .build/rx -G Ninja -DAOSAR_CONFIG_DIR=/path/to/ecu \
  -DAOSAR_TRUSTED_CONFIG_DIR=/path/to/ecu \
  -DBUILD_TESTING=ON -DAOSAR_TEST_REFERENCE_RX=ON
cmake --build .build/rx
ctest --test-dir .build/rx --no-tests=error --output-on-failure \
  -R '^RX-|^configured_routes$'
```

两种 DET 模式各运行 9 项 RX 用例（含 `RX-07-prepare`），另有一项组合错误测试和
`configured_routes`。错误配置表夹具仍仅用于内置 host。
其他布局保持选项关闭，运行 `configured_routes` 及 ECU 专用测试。

### 只读接收配置表

[模块配置头](../bsw/README.zh-CN.md)用 `extern const` 声明各表及 `uint32` 表项数。
路由到 Com I-PDU 为止均为一对一映射，查表前按目标表容量校验句柄。默认配置的两张路由表均为 `[1, 0]`，分别执行查表。

| 归属 | 索引 | 表项 |
| --- | --- | --- |
| CanIf | CanIf 接收句柄 | `CanIf_RxPduConfigType` |
| LSduR | LSduR 输入句柄 | 一个 `PduIdType`，指向 PduR 输入 |
| PduR | PduR 输入句柄 | 一个 `PduIdType`，指向 Com I-PDU |
| Com | Com I-PDU 句柄 | `Com_RxIPduConfigType` |
| Com | 引用下标 | `Com_SignalIdType` |
| Com | 信号句柄 | `Com_SignalConfigType` |

参考配置共用一个 `CANIF_CONTROLLER_ID`。
[多控制器配置](../docs/bsw-configuration.zh-CN.md#canif-控制器归属)按全局 HRH 编号选择所属控制器。
单目标路径以源句柄为下标、目标句柄为表值。
ECU 校验器核对跨层路径覆盖，各模块检查本层引用。

### 句柄分配与校验

各操作独立从零编号。保留显式 ID，逐跳遵循回调目标句柄，包括 `LSduRId`。
本例的两个 LSduR 输入恰好与过滤表下标相同。调用方使用符号。
重排无序输入时保留已分配的 ID。

| CAN0 / HRH0 | `0x123` | `0x456` |
| --- | --- | --- |
| CanIf → LSduR 输入 | `VehicleStatus` 0 | `WheelData` 1 |
| LSduR 输出 → PduR 输入 | `StatusRoute` 1 | `MotionRoute` 0 |
| PduR 输出 → Com 输入 | `StatusIPdu` 0 | `WheelIPdu` 1 |
| 信号 | `StatusByte` 0，偏移 0 | `WheelByte` 1，偏移 1 |

每次检查都从原始样例开始。C 回归覆盖前三类错误。ARXML 引用解析与版本检查留给配置器。

- **CFG-01**　将 WheelData 改为与 VehicleStatus 相同的 HRH、帧格式和 ID，拒绝重复键。
  经典 CAN 和 CAN FD 格式位不同时可以共用数值 ID `0x123`。
- **CFG-02**　拒绝目标缺失或两条路由都指向 WheelIPdu，核对 PduR 目标越界和 Com 信号重复归属。
- **CFG-03**　把 8 位 WheelByte 移到起始位 9，超出两字节最短帧。
  连续两次构建失败后改到 64 字节 FD 帧的起始位 504，核对恢复后的布局。
- **CFG-04**　遇到不支持的 ARXML 模式版本时拒绝输入，指出来源与版本，保留原文件且不发布输出。

## 多信号接收

[Com 公共布局](../bsw/communication/Com/config/Com_Config.h)描述信号与 I-PDU，
所属表决定方向。`Length` 按字节限制 I-PDU 布局，独立于 CanIf 的 `MinLength`。
主机的接收 I-PDU 上限为经典 CAN 8 字节、CAN FD 64 字节。发送调度和确认信息归发送侧。

[ECUC_Com_00518][refs] 允许一个 I-PDU 引用零个或多个信号。主机要求每个接收 I-PDU
至少有一个独立信号或组成员。`FirstRef` 和 `SignalCount` 指定
`Com_RxSignalRefs` 中的引用范围。每个句柄恰好出现一次，按句柄索引定义和值，与引用顺序无关。
[host-three 配置](host-three/src/Com_Cfg.c)有十个接收 I-PDU 和 33 个信号。
两条标准 FD 路由与经典帧共用 ID，通过 `AOSAR_CAN_FD_FLAG` 区分。`0x123` 至少需要 4 字节，
将偏移 3 的字节映射到 `FdStatusByte`。`0x456` 要求 64 字节，
将偏移 62、63 的字节按小端映射到 `FdTailValue`。
偏移 59 的 `FdCounter` 不受监控。偏移 60 的 `FdSample` 使用偏移 61 中的更新位 495。
详见[接收超时监控](../docs/com-groups.zh-CN.md)。

- 配置[起始位、位宽、字节序、类型和初值][fields]。
  `boolean` 占一位。整数类型支持 `uint8`、`sint8`、`uint16`、`sint16`、
  `uint32`、`sint32`、`uint64` 和 `sint64`。
  `float32` 和 `float64` 固定占 32 位和 64 位。
  标量位宽必须非零，初值须能用该位宽表示。
  拒绝信号重叠和位宽超过类型容量的配置（[SWS_Com_CONSTR_00102 和 SWS_Com_CONSTR_00785][packing]）。
- `UINT8_N` 用 `Array.Length` 指定字节数，`BitSize` 留零。起始位须按字节对齐，
  字节序固定为 `COM_OPAQUE`。
- 采用[锯齿形位编号][bits]，小端从最低有效位开始，大端从最高有效位开始。
  逐位检查信号是否超出 I-PDU 长度。CFG-03 要求固定字段和动态信号的起始偏移均在 `minLength` 范围内。
- 按 `SduLength` 只更新完整信号（[SWS_Com_00574][partial]），其余保留最近值或初值。
  [Com_ReceiveSignal][read] 按配置类型复制到调用方提供的同类型、正确对齐的缓冲区。

[refs]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=162
[fields]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=178
[packing]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202
[bits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_SystemTemplate.pdf#page=418
[partial]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[read]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=93

[configurator]: https://github.com/aosars/aosar-configurator/blob/main/README.zh-CN.md

## 配置生成计划

AOSAR Configurator 将解析选定 ECU 的 ARXML，首批计划生成 `ComStack_Types.h`、`Com_Cfg.h` 和
`Com_Cfg.c`。集成方提供其他模块的匹配配置。同一路径只有一个写入方。
Classic 可独立构建组装后的目录，无需安装生成器。

- 写入前校验全部输入，诊断包含规则、对象路径、位置和原因。冲突时列出双方。
- 按 ECU 生成 `ComStack_Types.h` 和模块配置，保持[类型布局](../docs/foundation-types.zh-CN.md)。
  C99 头写入构建树 `generated/include/`，C11 表写入 `generated/src/`。
  固定工具与模式版本，输出不含时间戳和绝对路径。
- 由一条[生成规则](https://cmake.org/cmake/help/v3.25/command/add_custom_command.html)跟踪输入、主机生成器和输出，
  编译前补齐缺失或过期文件。若输入决定模块集合，CMake 在配置阶段跟踪选择结果。
  失败时 CLI 返回非零，阻止复用旧文件。修复后重跑 [RX-09](../docs/rx-contract.zh-CN.md#rx-09-配置校验)。
