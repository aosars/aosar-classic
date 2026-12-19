# Com I-PDU 主动发送

[English](com-explicit-send.md) | 简体中文 |
[发送时序](com-tx-timing.zh-CN.md) | [配置](bsw-configuration.zh-CN.md#主动发送)

经典 CAN 和 CAN FD 普通 I-PDU 已通过 TRG-01 至 TRG-16 主机验收。
两套主机均支持普通触发，`host-three` 的指定路由还支持一个 `CAN_ID_32` 元数据项。

## 接口契约

规范为 `Com.h` 定义两个同步、不可重入的服务，返回 `Std_ReturnType`。
[AUTOSAR CP R26-11 COM 第 8.3.3.19–20 节][api]

| 服务 | 服务 ID | 输入 |
| --- | --- | --- |
| Com_TriggerIPDUSend | 0x17 | PduIdType PduId |
| Com_TriggerIPDUSendWithMetaData | 0x28 | PduId 和 const uint8 *MetaData |

使用 Com 本地发送句柄。`E_OK` 表示已接受请求，即使最小发送间隔（MDT）使提交推迟。
总线发送完成另行确认。I-PDU 已停止或 `ComIPduLargeData = true` 时返回 `E_NOT_OK`，
不保留触发请求。[SWS_Com_00348、00861、00930、00858、00862][api]

未初始化、句柄无效或必需指针为空时拒绝请求，保持状态。关闭开发错误检测时返回 `E_NOT_OK`。
开启时分别报告 `COM_E_UNINIT`、`COM_E_PARAM` 或 `COM_E_PARAM_POINTER`，
随后[主机终止执行](host-runtime.zh-CN.md#主机实现)。[SWS_Com_91014][det]

发送已提交的 I-PDU 数据。请求本身不更新过滤条件、不提交影子缓冲区、不置更新位。
仅按配置的[清除时机](tx-contract.zh-CN.md#发送更新位)清除更新位。
[Com_TriggerTransmit][pull] 仍由下层按需取数，不受 MDT 限制。

## 调度规则

[SWS_Com_00388][send] 要求遵守 MDT，主动请求自身不启动重复发送。
以下为主机结合[发送时序契约][timing]对交叉场景的约定。

- 单独标识主动请求及其重试，与信号事件区分。在下一可发送拍一起读取已提交的数据和实际长度。
  同一 I-PDU 每拍合并提交至多一次，保持周期相位。切换模式保留待发的主动请求。
  最后一个所属组停止时取消请求及重试。
- `NONE` 禁止自主调度，已启动的 I-PDU 可接受外部主动请求。
  即使关闭周期 MDT，主动发送仍适用 MDT，包括 `PERIODIC` 模式。
  [SWS_Com_00135][none]、[SWS_Com_00789][mdt]
- 独立主动请求不替换 N-Times 序列，不改变重复计划或确认计数。
  合并帧满足序列条件时只计一次。调用 PduR 前记录来源，避免同步确认占用旧帧的确认次数。
  [SWS_Com_00279、00305][sequence]、[00494][retry]
- 开启 Retry 后，同步拒绝不启动 MDT。下一拍用最新已提交的数据和长度重试，
  保留原截止时间和 MDT 适用性。关闭 Retry 时拒绝也启动 MDT。
  下层接受时启动 MDT，仅具备资格的成功确认重载运行中的 MDT。失败确认不触发重试。
  [SWS_Com_00773–00775][retry]
- 普通监控从首次提交开始，同步拒绝也计时。独立主动请求保持已有截止时间，成功也不结束序列监控。
  新的 `DIRECT` N-Times 事件会重置运行中的计时器，即使此前由主动请求启动。
  另有可发送模式时，切入 `NONE` 关闭监控。仅配置 `NONE` 时，组启动即监控，成功确认后重载。
  [SWS_Com_00878、00696、00697、00835][dm]、[00308、00739][direct]
- 超时终止重复序列、解除 MDT 并通知一次。开启 Retry 时先清除旧待发请求，再处理新请求。
  关闭 Retry 时当拍提交仍独立有效的 MDT 延迟请求。

## 元数据与扩展

Com 在返回前复制 4 字节。最后一次主动请求决定本次发送及重试是否使用临时 ID。
回调前冻结临时 ID，下层接受、最终拒绝、取消或超时后失效。
普通触发和常规发送使用默认值。引入[持久元数据](com-metadata.zh-CN.md#发送)后，
二者将随载荷一起读取最近提交的 ID，重试时在回调后读取。
固定 ID 路由忽略非空元数据。
[SWS_Com_00887][meta]

若配置发送 Callout，在独占区外、调用 PduR 前执行。回调中的新请求留待后续拍处理，避免递归提交。
否决时不提交、不触发 Retry，已监控的发送仍可能超时。[SWS_Com_00492][send]、[00719、00381][callout]

TP 缓冲区被锁定时，保留请求及元数据等待解锁（00867、00868）。
Large Data Path 使用 `Com_Transmit`（00932）。64 字节 FD 帧仍可属于普通 I-PDU。
[COM 第 105–108 页][send]

## 验收契约

[主动发送用例](../tests/acceptance/test_com_trigger.c)在周期 MDT 开关两侧验证实际路由。
[服务检查](../tests/unit/Com/test_com.c)覆盖 TRG-01，
[多组共享](../tests/acceptance/test_com_retry.c)覆盖 TRG-11。
[仅 NONE 模式与下层取数](../tests/unit/Com/test_com_layout.c)及
[确认清位](../tests/acceptance/test_com_groups.c)补齐 TRG-06 和 TRG-14。

基于 [host-three](../config/host-three/src/Com_Cfg.c) 派生测试配置。
逐拍记录 PduR 调用次数、载荷、返回值、确认及超时。覆盖周期 MDT 开关两侧。分别核对 Com 的逻辑长度与驱动补齐后的帧长。
[SWS_Com_00832][meta]、[SWS_Can_00502][fd]。

每拍调用一次 `Com_MainFunctionTx_Host`。除非另有说明，下层接受后当拍确认，关闭 MDT 和 Retry。
N-Times 用例不配置更新位。TRG-09 使用 5 拍重复间隔、零 MDT，首次与常规监控均须覆盖第 10 拍。
TRG-08、TRG-11 配置非零 MDT。TRG-12、TRG-13 及 TRG-15、TRG-16 的重试路径开启 Retry。
TRG-16 在调度前复用入参缓冲区。FdStream 的 64 字节请求被拒后，以 5 字节和 ID `0x4A5`
重试，随后恢复默认 ID `0x423`。同时核对 Command 的完整 ID、MDT 期间覆盖及超时回调隔离。

TRG-05 将 MIXED 周期设为 8 拍，第 2、4 拍只能由重复发送触发，第 6 拍必须空闲。
TRG-09 还需验证反向顺序。第 0 拍主动请求被拒，第 10 拍调度前发起 DIRECT 事件。
持续拒绝所有提交时，17 拍监控的到期时刻从第 17 拍移至第 26 拍。

TRG-12 使用无重复的 DIRECT 模式。第 0 拍主动发送，保留硬件帧待确认。
第 1 拍切至 `CANIF_TX_OFFLINE_ACTIVE`，再次触发同一 I-PDU 并同步确认成功。
随后注入 Bus-off，旧帧应恰好收到一次失败确认。恢复 `CANIF_ONLINE` 后，
下一拍不得再次调用 PduR。

TRG-01 全部场景及 TRG-16 的空指针场景在关闭开发错误检测时验证拒绝返回值和状态不变。
开启时用[独立进程](../tests/check_stop.cmake)核对服务 ID、错误码和退出码 70。

| 编号 | 预期结果 |
| --- | --- |
| TRG-01 | 拒绝未初始化调用和无效发送句柄。 |
| TRG-02 | 停止时返回 E_NOT_OK，重启不补发。 |
| TRG-03 | DIRECT 配置 N=2，单独触发只发送一次已提交的数据。 |
| TRG-04 | 第 0、10 拍周期发送，第 4 拍额外发送不改变相位。 |
| TRG-05 | MIXED 事件、周期和主动请求合并，提交一次，成功只计一次。 |
| TRG-06 | NONE 主动发送一次，仅在没有其他可发送模式时监控。 |
| TRG-07 | MDT 为 3，第 0 拍发送，第 1、2 拍请求，第 3 拍发送最新数据。 |
| TRG-08 | PERIODIC 关闭周期 MDT，仅主动发送启动 MDT。 |
| TRG-09 | DIRECT 配置 N=2，第 2 拍额外成功不影响第 0、5、10 拍发送。 |
| TRG-10 | 第 0、1 拍拒绝。开启 Retry 时第 2 拍成功，关闭时仅第 0 拍尝试。 |
| TRG-11 | MDT 阻塞期间切换模式并依次停组，仅最后一个所属组停止时取消请求。 |
| TRG-12 | 同步成功后，旧帧单独失败一次，恢复后不重试。 |
| TRG-13 | 重试不延长监控期限。超时回调新触发的请求在下一拍发出。 |
| TRG-14 | 主动请求不置更新位，拒绝不清除。覆盖三种清除策略。 |
| TRG-15 | 经典 CAN、短 FD、9 补至 12 字节、64 字节被拒后以 5 字节重试。 |
| TRG-16 | 拒绝空指针。复用入参缓冲区，重试使用掩码合成的 ID，下次发送恢复默认 ID。 |

[timing]: com-tx-timing.zh-CN.md
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=104
[send]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[det]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[none]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=31
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=46
[sequence]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[direct]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53
[meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[callout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=129
[fd]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=88
