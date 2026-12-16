# 主机 CAN 发送契约

[English](tx-contract.md) | 简体中文 |
[架构](architecture.zh-CN.md) | [路线图](roadmap.zh-CN.md)

串行主机采用单控制器、单 HTH、单发送邮箱和静态 1:1 [路由](../config/README.zh-CN.md)。
设计以 AUTOSAR CP R26-11 为依据，使用 11 位标准标识符。经典 CAN 支持 1～8 字节，
CAN FD 支持 1～64 字节。短帧也按配置的 CAN ID 选择格式。
驱动按需[为 FD 帧补零][fd]至最小可编码长度。

[PduR](../bsw/communication/PduR/src/PduR_Tx.c) 和
[LSduR](../bsw/communication/LSduR/src/LSduR_Tx.c) 将原始描述符交给
[CanIf](../bsw/communication/CanIf/src/CanIf_Tx.c)检查长度。
[主机驱动](../adapters/host/include/Aosar_HostCan.h)通过 `Aosar_HostCanComplete` 返回帧并触发确认。
[集成测试](../tests/integration/test_pdur_can_tx.c)提供 `Com_TxConfirmation`，核对成功和失败通知。

## 从信号更新到发送确认

1. [`Com_SendSignal`][send] 返回 `E_OK` 表示 Com 接受更新。
   Com 将信号写入 I-PDU，保留相邻位。在 [`DIRECT`][mode] 模式下，`PENDING` 信号只更新数据。
   `TRIGGERED` 信号还会请求发送，即使值没有变化。
2. 主机显式推进 [`Com_MainFunctionTx_Host`][schedule]。下一个调度周期对每个有发送请求的
   I-PDU 提交一次最新数据。最小发送间隔和重复次数均为零，[关闭自动重试][retry]。
   在 SchM 独占区内取得稳定快照，退出后再调用 PduR。
3. [`PduR_ComTransmit`][pdur] → [`LSduR_PduRTransmit`][lsdur] →
   `CanIf_Transmit`。两层路由分别转换句柄，仅在调用期间借用载荷，原样返回下层结果。
   LSduR 相关条款仍为草案。
4. CanIf 选择 HTH 和 CAN ID。[`Can_Write`][write] 接受请求时，在返回 `E_OK`
   前复制帧并保存 `swPduHandle`。该返回值仅表示接受请求。调用返回后 Com 可复用快照。
   邮箱保持占用，直到发送完成或控制器停止。
5. 发送成功后，驱动调用 [`CanIf_TxConfirmation`][confirm]，只传入
   `swPduHandle`。CanIf 移除待确认记录，经 `LSduR_CanIfTxConfirmation` →
   `PduR_LSduRTxConfirmation` → `Com_TxConfirmation` 上报 `E_OK`。
   各层单独映射确认句柄，原样传递结果。

## 拒绝、超时与恢复

- 仅在 `CAN_CS_STARTED` 且 `CANIF_ONLINE` 时允许发送。
  [关闭软件发送缓冲][busy]后，驱动返回 `CAN_BUSY` 或 `E_NOT_OK` 时，
  CanIf 均返回 `E_NOT_OK`。拒绝请求不产生确认，也不影响已有请求。
  每个句柄最多一笔待确认请求。仅在 `CANIF_OFFLINE` 下尝试发送时报告 `CANIF_E_STOPPED`。
- 在缩窄长度类型前[检查长度][len]。空帧或超出帧格式上限时报告 `CANIF_E_DATA_LENGTH_MISMATCH`。
  关闭截断时，超过配置的 PDU 长度报告 `CANIF_E_TXPDU_LENGTH_EXCEEDED`。
  关闭开发错误检测后仍报告运行时错误。
- 向 PduR 提交时启动[发送超时监控][dm]，即使下层立即拒绝。
  首次采用 `ComFirstTimeout`，后续采用 `ComTimeout`。同一 I-PDU 取适用的最短超时。
  新请求不重置运行中的计时器。正常运行期间仅成功确认可提前停止计时。
  到期只通知一次，保留驱动中的待发请求。关闭 [`ComIPduCancellationSupport`][cancel]。
- 主动切换到 [`CANIF_TX_OFFLINE`][offline] 前先完成待发请求。
  该模式禁止新发送和常规发送确认回调，仍允许接收。切换模式本身无法撤回已提交的帧。
  离线期间驱动完成发送时，CanIf 静默释放句柄。
- [控制器停止][stop]或发生 [Bus-off][busoff] 时，驱动撤销待发帧。
  进入 `CAN_CS_STOPPED` 时，CanIf 对每个待确认请求沿确认链路上报一次 `E_NOT_OK`。
  恢复后处于 `CANIF_TX_OFFLINE`，须显式启用发送。
- 迟到的成功确认仍可结束尚未完成的请求。有效句柄没有待确认请求时，忽略重复确认。
  同一句柄的多次使用无法仅凭句柄区分。复用句柄或拆除前先清理驱动旧事件。

## 验收条件

- **TX-01** — 初始化前调度无副作用，发送请求不能到达驱动。
  初始化后首次触发发送，未更新字段保留配置初值。
- **TX-02** — 从位 0、4、16 开始按小端打包 4、12、8 位信号。
  `0x5`、`0x3CA`、`0x7E` 得到 `A5 3C 7E`。
  从位 7 开始按大端打包 16 位值 `0x1234`，得到 `12 34`。
- **TX-03** — 只更新 `PENDING` 信号不触发发送。一次调度前多次触发，只提交一帧最新数据。
- **TX-04** — 各层使用不同句柄，在驱动端核对 HTH、CAN ID、长度和载荷。
  超长帧不得进入邮箱。
- **TX-05** — 接受请求后再更新信号，邮箱保留原始载荷。
  发送完成时，正确的 Com I-PDU 只收到一次确认。
- **TX-06** — 分别验证邮箱忙和驱动拒绝写入。被拒请求不排队重试，也不产生确认。
- **TX-07** — 控制器停止、休眠或通道离线时拒绝发送。仅发送离线时仍能接收。
- **TX-08** — 分别验证立即拒绝、失败确认和未收到确认。开启监控且一直未成功时，
  每种情况只超时一次。迟到的完成事件释放邮箱，不再触发第二次超时。
- **TX-09** — 发送期间停止控制器或注入 Bus-off。只上报一次失败，释放邮箱。
  复用句柄前注入重复确认并清理旧事件。恢复后，同一句柄上的下一帧只能由新的完成事件确认。
- **TX-10** — 切换 ECU 配置表无需改动 BSW 和 CMake。收发并存时通过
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
[offline]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=57
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[busoff]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=35
