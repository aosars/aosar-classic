# 主机接收契约与验收用例

[English](rx-contract.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[配置与句柄表](../config/README.zh-CN.md) | [模块设计模板](../bsw/README.zh-CN.md)

主机在单个控制器上同步接收 11 位和 29 位数据帧。[默认路由](../config/README.zh-CN.md#句柄分配与校验)
使用经典 CAN，[host-three](../config/host-three/) 还接收 CAN FD 和扩展 ID。
`host_rx_inject` 返回 `TRUE` 只表示已调用 CanIf，需另行读取信号确认是否更新。

## 公共接口

| 头文件 | 服务 | ID | R26-11 |
| --- | --- | --- | --- |
| `CanIf.h` | `CanIf_RxIndication` | `0x14` | [SWS_CANIF_00006] |
| `LSduR_CanIf.h` | `LSduR_CanIfRxIndication` | `0x42` | [CP_SWS_LSduR_91011] |
| `PduR_LSduR.h` | `PduR_LSduRRxIndication` | `0x42` | [SWS_PduR_00362] |
| `Com.h` | `Com_RxIndication` | `0x42` | [SWS_Com_00123] |
| `Com.h` | `Com_ReceiveSignal` | `0x0B` | [SWS_Com_00198] |

五个接口均同步执行。CanIf 接收和信号读取可重入，其他三个回调只允许不同 PDU ID 之间重入。
LSduR 条款仍为草案。串行主机无法验证重入性。

## CanIf 接收

[模拟驱动](../tests/support/host_can.c)检查控制器、帧类型、原始 ID 和缓冲区容量。DLC 0～8 直接表示字节数。
DLC 9～15 在[经典 CAN][classic-dlc] 中均为 8 字节，在 [CAN FD][fd-dlc] 中依次为
12、16、20、24、32、48、64 字节。DLC 大于 15 或缓冲区小于解码长度时拒收。HRH 由 CanIf 检查。

[CanIf.c](../bsw/communication/CanIf/src/CanIf.c) 使用一套预编译配置，通过
[`CanIf_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=78)
初始化。初始化时核对过滤表项数、HRH、编码 ID、匹配键唯一性、LSduR 输入分配和最小长度。
经典 CAN 的最小长度可设为 1～8 字节，FD 为 1～64 字节。配置无效时保持未初始化。所有回调结束后才能调用
[`CanIf_DeInit()`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=79)。

初始化后通道处于 `CANIF_OFFLINE`。通过
[`CanIf_ControllerModeIndication`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=120)
通知实际控制器状态。仅在 `CAN_CS_STARTED` 时接受
[`CanIf_SetPduMode`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=89)
请求。纯接收使用 `CANIF_TX_OFFLINE`，`CANIF_ONLINE` 允许收发。
`CANIF_TX_OFFLINE_ACTIVE` 允许接收并模拟发送。控制器停止或休眠时禁止交付，休眠时 PDU 模式回到离线。

在所选 HRH 上匹配[编码 ID][format]（第 31 位为扩展标志，第 30 位为 FD 标志）。
[掩码][mask]同时作用于接收 ID 和配置 ID。闭区间沿用下界的帧格式。
[精确匹配优先][priority]，其次选覆盖有效编码 ID 最少的规则，数量相同时主机选较小的 CanIf 句柄。
有效 HRH 未命中时静默丢弃。仅检查选中路由的长度。
命中后长度小于 `MinLength` 或超过对应格式的上限，则拒绝该帧，
即使关闭开发检测也要报告一次 `CANIF_E_INVALID_DATA_LENGTH`。
检查通过后传递实际长度（[SWS_CANIF_00829][length]、`SWS_CANIF_00902`）。

## 路由

在 `PduR_Init` 之后、`Com_Init` 之前调用一次
[`LSduR_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=36)。
[LSduR.c](../bsw/communication/LSduR/src/LSduR.c)
检查预编译表所引用的 PduR 输入是否有效且无重复。映射无效或配置指针非空时保持 `LSDUR_UNINIT`，开启开发检测时报告
`LSDUR_E_INIT_FAILED`。进入 `LSDUR_ONLINE` 后重复初始化，开启检测时报告
`LSDUR_E_UNINIT`，关闭时保留原有路由。

初始化 Com 前调用一次
[`PduR_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=74)。
[PduR.c](../bsw/communication/PduR/src/PduR.c)
仅在预编译表包含 `PDUR_RX_ROUTE_COUNT` 项且 Com I-PDU 句柄有效、无重复时进入
`PDUR_ONLINE`。传入非空配置指针或映射无效时保持 `PDUR_UNINIT`，开启开发检测时报告
`PDUR_E_INIT_FAILED`。重复初始化在开启检测时报告 `PDUR_E_UNINIT`，关闭检测时保留现有路由。

两层路由只转换句柄，不检查长度，不保存指针，原样转发[借用的描述符](foundation-types.zh-CN.md)
（[CP_SWS_LSduR_00012](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=21)、[SWS_PduR_00744](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=34)）。

## Com 接收

接收前调用
[`Com_Init(NULL_PTR)`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=87)，所有调用结束后再执行
[`Com_DeInit()`](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=88)。两者均不可重入。[Com.c](../bsw/communication/Com/src/Com.c)
使用一套预编译配置。分别核对 I-PDU 数和信号数，每个信号句柄恰好出现一次。初始化时按信号句柄装入
`InitialValue`。配置选择或映射无效时，Com 保持未初始化，开启开发检测时报告 `COM_E_INIT_FAILED`（`0x04`）。

默认配置的两个 I-PDU 均未分组，在初始化时启动（[SWS_Com_00840](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41)）。
共享监控重置后，可选的[接收回调](com-callouts.zh-CN.md)可否决整帧（含 ID）。
通过后检查 `SduLength` 和[更新位](com-groups.zh-CN.md#接收超时监控)，跳过不完整或更新位清零的信号。
每个 I-PDU 独立选择[生效时机][processing]。

- `COM_IMMEDIATE` 在 `Com_RxIndication` 内更新信号并调用已配置的 `COM_RX_ACK` 回调。
- `COM_DEFERRED` 在返回前暂存通过过滤的信号值。下次调用 `Com_MainFunctionRx_Host` 前仍读到旧值。
  主机先让各信号最后一次有效接收的值生效，再按[成功接收次数][ack]派发回调，回调均可读到最新值。
  后到的短帧不覆盖缺失字段的待处理数据。最后一个组停止或重新初始化时丢弃待处理数据和通知。

先处理[无效值][invalid]。`REPLACE` 将初值送入过滤器。`NOTIFY` 跳过过滤、刷新接收期限，
仅派发 `COM_RX_INV`。最近有效值或初值和待发布样本均保留。

[sign]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=25
[invalid]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=39
[processing]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[ack]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53

字节序转换后先做[符号扩展][sign]，再处理无效值和过滤。10 位有符号字段 `0x3FD` 解码为 `-3`。
有效读取按配置类型复制一个对象，返回 `E_OK`。`boolean` 仅由信号所在位决定。
对 `float32` 和 `float64`，主机按 IEEE 754 位模式匹配无效值，可区分正负零和不同的 NaN 载荷。
`UINT8_N` 按全部字节匹配无效值，仅复制完整数组。延迟接收在发布前独立保存副本。
零长度信号的起始字节偏移不超过实收长度时才参与接收。

`UINT8_DYN` 的长度为 `SduLength` 减起始字节偏移。前缀不完整或结果超限时忽略该信号。
空数组有效。无效值匹配同时比较长度和内容。`Com_ReceiveDynSignal` 借用非空字节缓冲区
和独立的 `uint32` 长度对象。每次调用都要传入可用字节数，容量为零时也一样。
容量不足时只回填所需长度，即使 I-PDU 已停止也返回 `E_NOT_OK`。
重试前须将回填长度与缓冲区的实际容量比较。

关闭开发检测后，未初始化或参数无效的直接读取返回
`COM_SERVICE_NOT_AVAILABLE` 并保留输出。主机停收期间仍可读取。
按[分组设计](com-groups.zh-CN.md#分组控制)，I-PDU 停止后读取返回 `COM_SERVICE_NOT_AVAILABLE`，
同时复制最近值或初值（[表 7.3](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=44)）。

### 信号组

任一成员不完整或过滤未通过时丢弃整组。任一成员无效时对整组执行 `NOTIFY` 或 `REPLACE`。
延迟发布、超时处理和通知均以组为单位。

`Com_ReceiveSignalGroup` 在 `RxSignal` 独占区内对已发布成员取快照，停组时也会复制。
成员读取沿用该快照，直到再次取快照或初始化重启。多个读取方共享影子缓冲区，
须协调刷新时机，避免在一组读取中途切换快照。

`Com_ReceiveSignalGroupArray` 在 `RxSignal` 内复制最近发布的整段报文字节。
调用方按含空隙的配置长度提供缓冲区。停组时仍复制并返回 `COM_SERVICE_NOT_AVAILABLE`。
初始化和整组替换按配置值打包，空隙清零。

### 信号过滤

两种模式均在收帧时逐次[过滤已更新的字段][filter]。未通过的样本不触发正常通知，
不影响已发布值和待发布值。共享计时器随 I-PDU 接收重载，过滤未通过时不重载独立计时器。

[SWS_Com_CONSTR_00380][filter-types] 限定 `FLOAT32`、`FLOAT64`、
`UINT8_N` 和 `UINT8_DYN`
仅可使用 `ALWAYS`、`NEVER` 和 `ONE_EVERY_N`。
[SWS_Com_CONSTR_00439][filter-types] 允许 `BOOLEAN` 使用六种算法。
配置校验拒绝该类型的 `NEW_IS_WITHIN` 和 `NEW_IS_OUTSIDE`，一位整数仍可使用这两种算法。

- `ALWAYS` 全部放行，`NEVER` 全部丢弃。
- `MASKED_NEW_EQUALS_X` 和 `MASKED_NEW_DIFFERS_X` 将掩码后的值与 `X` 比较。
  `NEW_IS_WITHIN` 包含两个端点，`NEW_IS_OUTSIDE` 排除两个端点。
  这些参数只取低 `ComBitSize` 位。
- `MASKED_NEW_DIFFERS_MASKED_OLD` 与上次通过的值按掩码比较，初始基准为配置初值。
  [超时后首个参与过滤的样本][history]直接放行。
- `ONE_EVERY_N` 从零计数，先比较偏移再递增。I-PDU 每次转为活动时重置计数，
  仅在 `initialize = TRUE` 时同时重置比较基准。增加第二个活动组不改变两者。

[filter-types]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=204
[filter]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=26
[history]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=27

## 拒绝与诊断

先检查初始化状态，解引用或查表前验证指针与句柄。开启开发检测时，开发错误会终止执行。
关闭时拒绝非法请求且不分派。
错误定义见 [CanIf][canif-err]、[LSduR][lsdur-err]、[PduR][pdur-err] 和 [Com][com-err]。
[主机执行机制](host-runtime.zh-CN.md)给出状态转换、Det 参数及独占区边界。

## 验收与追踪

以下用例的 CanIf 条款见
[R26-11 CanIf 规范](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf)第
47–48、61、112 页。

除特别注明外，每个用例使用 `CAN0/HRH0`，独立从运行中、两信号均为 `0x00` 开始。载荷按十六进制字节顺序表示。
拒绝后正常返回时，检查没有后续分派且信号与更新次数不变。开发错误终止时，仅检查终止前及终止时可观察的证据。

[验收用例](../tests/acceptance/test_host_rx.c)通过
[回调观察点](../tests/acceptance/rx_trace.h)
核对描述符、句柄和长度。两次映射会使首尾句柄相同，RX-01 和 RX-02 必须核对中间 PduR 输入，
否则两层都透传也会通过。只统计 Com 接收期间进入 `RxSignal` 的次数，排除读取。

### RX-01 状态信号

- **操作**　`0x123`，`5A 11 22 33`。
- **预期结果**　句柄 `0 → 1 → 0`，长度 4，只有 `StatusByte` 更新为 `0x5A`。
- **依据**　`SWS_CANIF_00026`、`SWS_CANIF_00056` 及配置映射。

### RX-02 路由隔离

- **操作**　紧接 RX-01，`0x456`，`F0 3C`。
- **预期结果**　句柄 `1 → 0 → 1`，长度 2。`WheelByte` 为 `0x3C`，`StatusByte` 仍为 `0x5A`。

### RX-03 输入缓冲区复用

- **操作**　`0x123`，`A5 01 02 03 04 05 06 07`，回调返回后清零输入。
- **预期结果**　每一跳都传递 8 字节，读取仍为 `0xA5`。
- **依据**　`SWS_CANIF_00829` 及借用期。

### RX-04 短帧

- **操作**　开启长度检查，先执行 RX-01，再向 `0x123` 提交 `00 11 22`。
- **预期结果**　运行时错误 `CANIF_E_INVALID_DATA_LENGTH` 报告一次，报告服务返回 `E_OK`。
  当前帧被拒绝，随后仍读到 `0x5A`。关闭开发检测后重复。
- **依据**　`SWS_CANIF_00168`。

### RX-05 过滤与 HRH 检查

- **操作**　以 RX-01 帧为基准，分别只将 ID 改为 `0x321`、只将 HRH 改为 `HRH1` 或不存在的 HRH。
- **预期结果**　前两者静默过滤。非法 HRH 在开启开发检测时隔离验证 `CANIF_E_PARAM_HOH` 报告与终止，关闭时拒绝且不分派。
- **依据**　精确匹配及 `SWS_CANIF_00416`。

### RX-06 停收与拆除

- **操作**　RX-01 后停收，注入另一帧，读取，拆除环境后再次尝试读取。必要时在全新进程重建夹具。
- **预期结果**　停收后读取返回 `E_OK` 和 `0x5A`。拆除后主机拒绝读取且输出哨兵值不变。
  新夹具进入待启动后读取返回 `E_OK` 和 `0x00`。

### RX-07 准备失败与 Bus-off

- **操作**　分别使配置检查、主机资源准备失败。另一次运行中在 RX-01 后注入 Bus-off，在显式恢复前后各提交一次 RX-03 的帧。
- **预期结果**　准备失败时指出失败依赖，阻止读取和输入。停收期间 `StatusByte` 仍为 `0x5A`。仅恢复控制器时输入仍关闭。
  显式恢复后下一帧使其更新一次至 `0xA5`。

### RX-08 模块输入校验

- **操作**　在独立进程中分别向 LSduR 和 PduR 传入句柄 2。单独向 Com 的 I-PDU 1 传入 1 字节，其信号偏移为 1。
- **预期结果**　开启开发检测时两层路由各自报告句柄无效并终止，关闭时均不转发。Com 用例保留 `WheelByte` 及更新次数，独占区深度归零。

### RX-09 配置校验

[C 回归](../tests/integration/ecu.cmake)覆盖 CFG-01～03 的过滤键重复、路由错误和布局无效。
RX-09 仍待[独立配置器](roadmap.zh-CN.md#配置自动化)参与验收。

- **操作**　重排所选 ECU 的 ARXML 文件和无序元素，分别执行 CFG-01～04。
  删除一项输出，连续两次用错误输入构建后修复。
- **预期结果**　重排后句柄与生成文件逐字节一致。缺失输出须重新生成。
  无效输入应定位到对象并阻止复用旧产物。修复后读回新布局并运行匹配的接收测试。
- **依据**　[配置规则](../config/README.zh-CN.md)。

[SWS_CANIF_00006]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=112
[CP_SWS_LSduR_91011]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=40
[SWS_PduR_00362]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=79
[SWS_Com_00123]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=110
[SWS_Com_00198]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=93
[canif-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=74
[lsdur-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=33
[pdur-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=62
[com-err]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
[length]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=61

[classic-dlc]: https://www.vector.com/dam/jcr%3A562c2c58-d7b4-4cb1-b9c6-ee44598a4d56/CAN_CANFD_For_Beginners_A4.2026-09-09-06-07-24.pdf#page=41
[fd-dlc]: https://onlinedocs.microchip.com/oxy/GUID-999BFD8D-CFE5-4F54-AF70-76475125B7FB-en-US-2/GUID-B3CCEBA7-8270-4685-9C23-8B13FD477A55.html
[format]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=197
[mask]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=37
[priority]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=60
