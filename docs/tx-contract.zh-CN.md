# 主机 CAN 发送契约

[English](tx-contract.md) | 简体中文 |
[架构](architecture.zh-CN.md) | [路线图](roadmap.zh-CN.md)

串行主机每个控制器使用一个发送邮箱，采用静态 1:1 [路由](../config/README.zh-CN.md)。
参考配置使用单 HTH。[多控制器配置](bsw-configuration.zh-CN.md#canif-控制器归属)由 HTH 选择邮箱。
设计以 AUTOSAR CP R26-11 为依据。经典 CAN（1～8 字节）和 CAN FD（1～64 字节）
均支持 11 位标准 ID 和 29 位扩展 ID。短帧也按解析后的 CAN ID 选择格式。
驱动按需[为 FD 帧补零][fd]至最小可编码长度。

[Com](../bsw/communication/Com/src/Com_Tx.c) 经 PduR、LSduR 和 CanIf 将帧提交给主机驱动。
[集成测试](../tests/integration/test_com_can_tx.c)通过 `Aosar_HostCanComplete` 触发异步确认。
[C99 调用方](../tests/consumer/receiver.c)验证 64 字节 CAN FD 帧。

TX-01 至 TX-10 覆盖当前主机配置。
[MDT、N-Times 和 Retry](com-tx-timing.zh-CN.md) 单独验收。

## 从信号更新到发送确认

`Com_Init` 先用[配置字节](bsw-configuration.zh-CN.md#com-配置表契约)
[填充各发送 I-PDU](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=29)，
再写入信号初值并清除更新位。该值只作用于 I-PDU 内部，不改变动态长度、CAN FD 的 DLC
补齐字节或 CanTp 的帧填充。

[已分组的 I-PDU](com-groups.zh-CN.md#分组控制) 需要显式启动。
重新激活时，`Initialize = TRUE` 重做初始化，`FALSE` 保留载荷及信号组数组写入的空隙内容。
两种方式均清除更新位。
停止期间，有效写入仅更新缓冲区，返回 `COM_SERVICE_NOT_AVAILABLE`，不触发发送。

使用[影子缓冲区][shadow]时，成员写入和单成员无效化只更新缓冲区。
`Com_SendSignalGroup` 在 `TxIPdu` 独占区内一次性提交全部成员、设置组更新位并应用组触发策略。
`Com_InvalidateSignalGroup` 先写入已配置的成员无效值，再提交整组。同帧其他字段保持最新值。
多个写入方须串行执行从成员写入到整组提交的完整序列。

`Com_SendSignalGroupArray` 在 `TxIPdu` 内按报文顺序复制整段字节，保留空隙内容，
并应用相同的更新位和触发策略。返回后可立即复用输入。启用数组访问的组禁止单独访问成员或操作影子缓冲区。
整组无效化保留空隙内容。

[shadow]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=54

写入时使用配置的类型。`boolean` 只更新所在位，`TRUE` 写 1，`FALSE` 写 0。
10 位有符号字段的取值范围为 −512 到 511。
Com 只打包低 10 位，越界写入不改变 I-PDU。

`float32` 和 `float64` [保留 IEEE 754 编码][float]，大小端位映射与等宽整数相同。
`COM_OPAQUE` 按内存顺序逐字节复制。
对 `UINT8_N`，`Com_SendSignal` 在返回前复制 `ComSignalLength` 个字节，报文中不附加长度。

`Com_SendDynSignal` 接受 0 到 `ComSignalLength` 字节。超长返回 `E_NOT_OK`，
保留缓冲区和触发状态。调度器与 `Com_TriggerTransmit` 使用固定前缀长度加最近写入长度，
首次写入前采用配置初值的长度。

9 字节 I-PDU 在 CAN FD 上占 12 字节，直接接收时包含 3 个填充字节。
需要精确保留长度时，应选择 DLC 能直接表示的总长度，或在主机范围外使用
[IpduM 多 PDU 映射][dynamic]。

[dynamic]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=66

[float]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=25

1. [`Com_SendSignal`][send] 返回 `E_OK` 表示 Com 接受更新。
   Com 写入信号并保留相邻位。保持 [`DIRECT`][mode] 或 `MIXED` 时，`PENDING` 只更新数据，
   `TRIGGERED` 即使值不变也请求发送。独立信号和组提交复用同一套
   [变化检测和单次发送逻辑](com-tx-timing.zh-CN.md#传输属性)。
2. 主机显式推进 [`Com_MainFunctionTx_Host`][schedule]。下一个调度周期对每个有发送请求的
   I-PDU 提交一次最新数据。最小发送间隔和重复次数均为零，[关闭自动重试][retry]。
   在 SchM 独占区内取得稳定快照，退出后再调用 PduR。
3. [`PduR_ComTransmit`][pdur] → [`LSduR_PduRTransmit`][lsdur] →
   `CanIf_Transmit`。两层路由分别转换句柄，原样返回下层结果。
   [取数路由](com-trigger-transmit.zh-CN.md)传递空 SDU 指针，由空闲邮箱同步取数。
   LSduR 相关条款仍为草案。
4. CanIf 选择 HTH 和 CAN ID。[`Can_Write`][write] 接受请求时，在返回 `E_OK`
   前复制帧并保存 `swPduHandle`。该返回值仅表示接受请求。调用返回后 Com 可复用快照。
   邮箱保持占用，直到发送完成或控制器停止。
5. 发送成功后，驱动调用 [`CanIf_TxConfirmation`][confirm]，只传入
   `swPduHandle`。CanIf 移除待确认记录，经 `LSduR_CanIfTxConfirmation` →
   `PduR_LSduRTxConfirmation` → `Com_TxConfirmation` 上报 `E_OK`。
   各层单独映射确认句柄，原样传递结果。
6. Com 用应用句柄向每个已绑定的信号或信号组发出[成功通知](com-tx-timing.zh-CN.md#发送成功通知)。
   确认失败时不调用成功回调。

[`Com_InvalidateSignal`][invalidate] 通过 `Com_SendSignal` 写入配置的无效值，
沿用信号的传输属性、更新位和组状态。未配置无效值时返回 `COM_SERVICE_NOT_AVAILABLE`，
I-PDU 保持不变。

[invalidate]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=103

## 发送模式选择

[模式测试](../tests/acceptance/test_com_tx_modes.c)覆盖以下规则。

- 写入信号或提交整组时，只更新相关[条件][tms]。对已配置的条件取逻辑或，无条件时选真。
  过滤结果不影响数据写入。暂存到影子缓冲区时不切换模式。
- 写入使模式切到 `DIRECT`、`MIXED` 或 `PERIODIC` 时，即使属性为 `PENDING` 也在下一拍发送。
  `NONE` 取消旧模式请求，允许两种主动发送服务和 `Com_TriggerTransmit` 取数。
  保留主动请求和重试，驱动已接收的帧仍待确认。
- `PERIODIC` 忽略事件触发。`MIXED` 中事件发送不改变周期相位，同一拍只提交一次。
- [`Com_SwitchIpduTxMode`][switch] 切换模式时应用周期偏移。
  已启动的 I-PDU 切到 `DIRECT` 时，下一拍发送一次。重复选择同一模式无效。
  下次提交数据时重新按信号条件选择模式。

[tms]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=33
[switch]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=107

## 发送更新位

每次有效调用 `Com_SendSignal` 都置位该信号配置的更新位，写入相同值也置位。
初始化和 I-PDU 转为活动时清零。再启动其他所属组不影响已活动的 I-PDU。

每个 I-PDU 的[清除策略][clear]作用于其全部更新位。

| 策略 | 清除时机 |
| --- | --- |
| `Transmit` | `PduR_ComTransmit` 返回 `E_OK` 后 |
| `Confirmation` | `Com_TxConfirmation` 上报 `E_OK` 后 |
| `TriggerTransmit` | `Com_TriggerTransmit` 成功复制带更新位的报文后 |

操作失败时保留更新位。取快照后若再次写入，清除事件仍清零当前更新位，保留新数据和待发请求。
对[保留缓冲区路由](bsw-configuration.zh-CN.md#保留-if-缓冲区)，最后一个所属组停止后，
即使旧发送已同步确认，也不得在其调用返回时清除重启后写入的更新位。
[按需取数][pull]不触发发送，也不消耗请求。I-PDU 已停止或缓冲区不足时返回 `E_NOT_OK`，
描述符和载荷不变。主机直接在 Com 边界验证该回调。

[clear]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=70
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=108

## 拒绝与恢复

- 控制器处于 `CAN_CS_STARTED` 时，[`CANIF_TX_OFFLINE_ACTIVE`][simulate] 对有效请求
  在 `CanIf_Transmit` 返回前经 LSduR 上报成功，不占用邮箱，不影响已有硬件请求和发送确认轮询记录。
- 仅在 `CAN_CS_STARTED` 且 `CANIF_ONLINE` 时允许硬件发送。
  [关闭软件发送缓冲][busy]后，驱动返回 `CAN_BUSY` 或 `E_NOT_OK` 时，
  CanIf 均返回 `E_NOT_OK`。拒绝请求不产生确认，也不影响已有请求。
  每个句柄最多一笔待确认请求。仅在 `CANIF_OFFLINE` 下尝试发送时报告 `CANIF_E_STOPPED`。
- 在缩窄长度类型前[检查长度][len]。空帧或超出帧格式上限时报告 `CANIF_E_DATA_LENGTH_MISMATCH`。
  关闭截断时，超过配置的 PDU 长度报告 `CANIF_E_TXPDU_LENGTH_EXCEEDED`。
  通道允许发送时，先检查长度，再拒绝不支持的 ID。关闭开发错误检测后仍报告运行时错误。
- 主动切换到 [`CANIF_TX_OFFLINE`][offline] 前先完成待发请求。
  该模式禁止新发送和常规发送确认回调，仍允许接收。切换模式本身无法撤回已提交的帧。
  离线期间驱动完成发送时，CanIf 静默释放句柄。
- [控制器停止][stop]或发生 [Bus-off][busoff] 时，驱动撤销待发帧。
  进入 `CAN_CS_STOPPED` 时，CanIf 对每个待确认请求沿确认链路上报一次 `E_NOT_OK`。
  恢复后处于 `CANIF_TX_OFFLINE`，须显式启用发送。
- 迟到的成功确认仍可结束尚未完成的请求。有效句柄没有待确认请求时，忽略重复确认。
  同一句柄的多次使用无法仅凭句柄区分。复用句柄或拆除前先清理驱动旧事件。

## 发送超时监控

Com 为每个启用监控的 I-PDU 独立计时。初始化时，每个发送 I-PDU 用一个 `uint32`
保存所属信号和信号组中最短的正周期（`SWS_Com_00445`）。
五种传输属性均参与计算，无需绑定回调（`SWS_Com_00481`）。
启动和重装计时器时无需重新遍历信号。
经典 CAN 和 CAN FD 共用[配置规则][cfg]。计时器、发送请求标志和 CanIf 待确认记录相互独立。

仅配置 `NONE` 时，激活即开始首次计时，成功确认后按常规间隔重新计时。
另有主动发送模式时，切入 `NONE` 即关闭监控。以下规则适用于无重复的主动发送。
`DIRECT` 且 N 大于零时，新事件会重置已启动的计时器，详见
[超时监控与状态切换](com-tx-timing.zh-CN.md#超时监控与状态切换)。

- 在调用 `PduR_ComTransmit` 前[启动计时][dm]，即使下层立即拒绝。仅写信号不计时。
  I-PDU 激活后仅首次计时使用 `ComFirstTimeout`，此后无论上次成功还是超时，均使用 `ComTimeout`。
  计时期间再次提交不改变截止时间（`SWS_Com_00878`、`SWS_Com_00879`）。
- 正常运行时，仅 `Com_TxConfirmation` 收到 `E_OK` 才提前结束计时（`SWS_Com_00880`）。
  `E_NOT_OK`、Bus-off 和控制器恢复均不改变截止时间。
  [停止 Com I-PDU][group] 时取消监控，`Com_DeInit` 清除监控状态。
  未分组的 I-PDU 在 [`Com_Init`][activation] 时启动，等待首次提交再计时。
- [到期][expiry]（`SWS_Com_00304`）时停止计时，对每项已配置的 `COM_TX_TOUT` 通知调用一次回调。
  保留待发帧和新触发的请求。NORMAL 路由保持[取消功能][cancel]关闭，
  缓存式 TP 见[超时取消](com-tp.zh-CN.md#监控与停组)。
  超时本身不触发重试或重新计时。

启用 `COM_TX_TIMEOUT_DEM` 后，先完成该 I-PDU 的**全部**超时回调，
再按引用顺序为各项 `COM_E_TIMEOUT` 绑定上报 `DEM_EVENT_STATUS_PREFAILED`。
每次成功确认都在停止或重载计时器前检查监控状态，正在计时才上报
[`DEM_EVENT_STATUS_PREPASSED`][dem]（`SWS_Com_00909`）。
同步确认时保留此判断，等 PduR 返回 `E_OK` 且 Com 处理完 MDT 和更新位后再上报。
若 Dem 监控回调同步重写信号或重启分组，旧请求不会覆盖新状态。异步确认时立即上报。
两条路径都在发送独占区外调用 Dem。单次上报被拒仍继续处理后续绑定。

确认只能标识 I-PDU。假设请求 A 超时后仍占用邮箱，同一 I-PDU 的新请求 B 即使因邮箱忙被拒绝，
也会启动新计时。此时 A 迟到的成功确认会结束这次计时，但不能证明 B 已发出。

## 验收条件

- **[TX-01](../tests/unit/Com/test_com.c)** —
  初始化前调度无副作用，发送请求不能到达驱动。
  初始化后首次触发发送，未更新字段保留配置初值。
- **[TX-02](../tests/integration/test_com_can_tx.c)** —
  从位 0、4、16 开始按小端打包 4、12、8 位信号。
  `0x5`、`0x3CA`、`0x7E` 得到 `A5 3C 7E`。
  从位 7 开始按大端打包 16 位值 `0x1234`，得到 `12 34`。
- **[TX-03](../tests/integration/test_com_can_tx.c)** —
  保持 `DIRECT` 时只更新 `PENDING` 信号不触发发送。一次调度前多次触发，只提交一帧最新数据。
- **[TX-04](../tests/integration/test_host_can_tx.c)** —
  各层使用[不同句柄](../tests/integration/test_pdur_can_tx.c)，
  在驱动端核对 HTH、CAN ID、长度和载荷。
  小数值扩展 ID 也须保留 IDE。经典 CAN 和 CAN FD 均验证最大 29 位 ID。
  保留位 bit 29 置位、标准 ID 超范围或载荷超长时不得写入邮箱。
- **[TX-05](../tests/integration/test_pdur_can_tx.c)** —
  接受请求后再更新信号，邮箱保留原始载荷。
  发送完成时，正确的 Com I-PDU 只收到一次确认。
- **[TX-06](../tests/integration/test_pdur_can_tx.c)** —
  分别验证邮箱忙和驱动拒绝写入。被拒请求不排队重试，也不产生确认。
- **[TX-07](../tests/integration/test_com_can_tx.c)** —
  控制器停止、休眠或通道离线时[拒绝发送](../tests/unit/CanIf/test_canif.c)。
  仅发送离线时仍能接收。
- **[TX-08](../tests/acceptance/test_com_timeout.c)** —
  启用监控后验证[调度顺序][ticks]。
  - 首次提交后 5 拍到期，后续为 3 拍。Command 的最短周期来自被动信号，
    FdData 的最短周期来自未绑定回调的信号组。停组后以 `FALSE` 重启，首次恢复为 5 拍，后续仍为 3 拍。
    首次提交前，空闲调度或仅写 `PENDING` 信号均不启动计时。
    [关闭监控](../tests/unit/Com/test_com_layout.c)后，即使提交被拒也不产生超时通知。
  - 分别验证立即拒绝、失败确认和未收到确认。若始终未成功，各回调只收到一次对应的配置句柄。
    重复提交和 Bus-off 恢复均不能推迟截止时间。
  - 到期前成功不通知超时。迟到的成功确认释放邮箱，不重复通知。若该 I-PDU 已重新计时，
    还须结束新计时。验证共用邮箱的两个 I-PDU 独立计时，覆盖 64 字节 FD 路由。
  - 到期当轮提交已排定的请求。超时回调中新触发的请求留到下一轮。
- **[TX-09](../tests/integration/test_pdur_can_tx.c)** —
  发送期间停止控制器或注入 Bus-off。只上报一次失败，释放邮箱。
  复用句柄前注入重复确认并清理旧事件。恢复后，同一句柄上的下一帧只能由新的完成事件确认。
- **[TX-10](../tests/consumer/receiver.c)** —
  切换 ECU 配置表无需改动 BSW 和 CMake。收发并存时通过
  [RX-01 至 RX-08](rx-contract.zh-CN.md)。设置 `BUILD_TESTING=OFF` 后，
  外部 C99 调用方可链接 `AOSAR::Host` 并提交帧，无需测试夹具。

[send]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=91
[schedule]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[mode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=35
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=40
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=24
[write]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=86
[fd]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=88
[len]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=84
[busy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=41
[confirm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=111
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[cancel]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=159
[simulate]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[offline]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=57
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[busoff]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=35
[activation]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41
[group]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=43
[expiry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[dem]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=76
[cfg]: bsw-configuration.zh-CN.md#发送超时配置
[ticks]: host-runtime.zh-CN.md#发送超时调度
