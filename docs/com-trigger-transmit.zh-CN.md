# Com_TriggerTransmit 跨模块取数路由

[English](com-trigger-transmit.md) | 简体中文 |
[配置](bsw-configuration.zh-CN.md#跨模块取数) |
[回调](com-callouts.zh-CN.md#triggertransmit)

本设计适用于串行主机上同分区、单目的的 NORMAL I-PDU，覆盖经典 CAN 和 CAN FD。
[主机验收](../tests/acceptance/test_com_pull.c)使用单邮箱，关闭 CanIf 软件缓存。
TP、Large Data Path、多播及驱动延迟取数另行设计。

## 请求、取数与确认

1. Com 通过 `PduR_ComTransmit`、`LSduR_PduRTransmit` 和
   [`CanIf_Transmit`（00318、00882）][request]提交请求。
   取数路由传递有效描述符，SDU 指针为空，保留逻辑长度及选定的元数据。
   非空 SDU 始终直发，即使句柄支持取数。CanIf 在调用 `Can_Write` 前解析并校验 ID、格式、长度和模式。
2. HTH 忙时返回 `CAN_BUSY`，跳过取数。启用取数的空闲 HTH 先预留邮箱，
   在 `Can_Write` 内[同步取数（00503～00506）][write]。
   此时 CanIf 可能尚未登记待确认请求。
3. 按 [CanIf 模式](tx-contract.zh-CN.md)跟踪受理的硬件写入。在线完成时确认一次，
   TX_OFFLINE 下旧帧完成时静默释放句柄。[TX_OFFLINE_ACTIVE（00072）][passive]
   同步确认，跳过写入和取数，保留旧硬件请求。

| 取数调用顺序 | 下次调用所用句柄 |
| --- | --- |
| [CanIf_TriggerTransmit][canif] | 将 swPduHandle 转为 LSduR 目的句柄 |
| [LSduR_CanIfTriggerTransmit][lsdur] | PduR 目的句柄，排除 BusNm |
| [PduR_LSduRTriggerTransmit][pdur] | Com 本地发送 I-PDU |
| [Com_TriggerTransmit][com] | 复制到驱动缓冲区 |

四个接口的服务 ID 均为 `0x41`，返回 `Std_ReturnType`。同一 PDU 串行调用，不同 ID 可重入。
复用确认路径的句柄映射，透传同一个可写 `PduInfoType` 和返回值，不缓存或保留指针
（[PduR 00430、00661][pr]、[LSduR 00022、00023 草案][lr]）。
访问前检查初始化、句柄、路由是否允许取数及指针有效性。关闭 DET 仍拒绝非法调用。
启用时由发现错误的模块上报，两级路由用调用方模块 ID 作为实例号。

驱动用 `SduLength` 提供邮箱全部可写容量，成功时获得实际复制字节数。
缩窄或填充前复核容量、PDU 上限和最终格式。主机允许经典 CAN 1～8 字节、FD 1～64 字节。
仅驱动执行 [FD 填充（00502）][padding]。取数失败后不再使用描述符，释放预留邮箱并返回
`E_NOT_OK`。取数失败或邮箱忙均拒绝本次提交，不产生确认。

## 与 Com 的交互

以下快照策略限于主机同步取数。

- 主动发送入队前和提交前执行[普通发送回调][hooks]。丢弃入队前的修改，提交前否决则不进入路由。
  同一次提交内回拉时，从当前批次复制发送回调加工后的报文和长度。
  仅在该 I-PDU 的 `PduR_ComTransmit` 调用期间关联快照，失败返回时也解除关联。
  该路径的正向描述符不携带载荷字节。
- 超时通知前冻结主动请求及其临时 ID。通知后，每次提交时先在独占区内一起采样
  最新载荷、[长度和持久 ID（00832、00887）][latest]，再执行发送回调和路由。
  首次提交和重试均适用。
  即使请求使用临时 ID，取数回调仍看到对应的已提交 ID。仅 CanIf 在正向路径应用一次掩码。
  取数时不重选总线 ID，不写调用方元数据。独立取数读取当前已提交的数据和 ID，即使临时请求已排队。
- 在 SchM 独占区外对私有副本执行一次[取数回调（00766、00395）][pull]，忽略 FALSE。
  容量不足仍执行回调，保留输出、描述符和更新位。停组后已停止的 I-PDU 跳过回调。
  按配置清除[实时更新位](tx-contract.zh-CN.md#发送更新位)，后续总线失败不撤销成功取数。
- 取数独立于发送模式和 MDT，沿用外层提交的 [MDT、Retry 和超时规则](com-tx-timing.zh-CN.md)。
  重试保留仍适用的临时覆盖值。Callout 新排队的请求留到后续拍，
  已写入的数据对本拍稍后采样的报文可见。
- 取数回调后复核确认归属。模式切换或新事件替换可能终止正在提交的旧事件，
  旧确认不得抵扣新序列。纯 MIXED 周期帧仅在原模式内保留计数资格。
  Callout 仅能调用[四个允许的服务](com-callouts.zh-CN.md#回调契约)，排除递归链及不可重入服务的重入。

## 验收契约

`host` 保留直接发送基线，`host-three` 混合两种路由。
核对回调次数、ID、长度、邮箱内容、待发请求和确认。

- PULL-01 另在 `host-three` 上关闭全部取数开关。保留 Command 直发和 MDT 测试，
  仅跳过已裁剪取数接口的诊断用例。
- PULL-06 另测在仅支持直发的 HTH 上向 `Can_Write` 传入空 `sdu`。
  开启驱动 DET 时[报告 CAN_E_PARAM_POINTER，若报告返回则返回 E_NOT_OK][padding]。
- PULL-07 使用经典 CAN 测试变体，将 Command 全路径配置为 8 字节，NM 保持直发。
  PULL-07、09 分别在 `CanIf_Transmit` 用有效 ID 注入 9、65 字节，预期返回 `E_NOT_OK`，
  关闭 DET 检查仍[报告 CANIF_E_DATA_LENGTH_MISMATCH（00893）][limit]。
  不调用驱动，不取数，不产生确认。
- PULL-07、09 另以 5 字节申请，让桩返回经典 CAN 9 字节或 FD 257 字节。
  申请和取数后均在缩窄前检查[长度（00218）][write]。开启驱动 DET 时，
  超长报告 `CAN_E_PARAM_DATA_LENGTH`。关闭时拒绝写入，邮箱可复用。
  主机仍拒绝零长度且不报告长度错误。
- PULL-24 在纯接收配置开启驱动 DET，调用 `Can_Write`。
  初始化前报告 `CAN_E_UNINIT`，初始化后报告 `CAN_E_PARAM_HANDLE`。
- PULL-11 从 `CanIf_TriggerTransmit` 注入短缓冲区，PULL-13 从
  `PduR_ComTransmit` 请求已停止的 I-PDU，均保留合法硬件配置。
- PULL-19 选定无临时覆盖的 FdStreamTx 首次发送后，在提交前由另一 I-PDU 的超时通知调用
  `Com_SendDynSignalWithMetaData`，将数据从 8 字节改为 4 字节并更新 ID。
  本次即发送含前缀的 5 字节和新 ID，不能出现旧报文从 9 字节填充到 12 字节的帧。
  另在 MDT 变体为 FdData 启用取数回调，在其中调用 `Com_SendSignalGroup`
  提交暂存的 FdRecordTx 组及 ID，仅下次发送可见。

| 编号 | 预期结果 |
| --- | --- |
| PULL-01 | 关闭支持时裁剪 CanIf 取数接口，直接发送仍通过。 |
| PULL-02 | 同一 HTH 混合直接发送和取数发送，仅后者回拉。 |
| PULL-03 | 拒绝能力未开启、HTH 容量不足或元数据不匹配的配置。 |
| PULL-04 | 打乱各层句柄后仍回到原 Com PDU。 |
| PULL-05 | 拒绝跨分区路由和错误反向映射。 |
| PULL-06 | 拒绝未初始化、非法 ID 或空缓冲区，开启 DET 时报告。 |
| PULL-07 | 经典 CAN 取数 8 字节成功且仅确认一次，拒绝 9 字节。 |
| PULL-08 | 64 字节邮箱传入容量 64，返回长度 5，保留 FD 标志。 |
| PULL-09 | 64 字节完整复制，65 字节拒绝写入。 |
| PULL-10 | 从 64 字节逐字节缩短到 1 字节，每次核对载荷与 DLC 补零。 |
| PULL-11 | 63 字节容量取 64 字节，回调一次，不复制、不清位。 |
| PULL-12 | 邮箱忙时保留旧帧，不取数、不新增确认。 |
| PULL-13 | I-PDU 已停止时逐层返回失败，邮箱仍空闲。 |
| PULL-14 | 发送回调否决后无驱动调用、取数或新重试。 |
| PULL-15 | 发送改 11→22，取数改 22→33，发送 33，保留 11，均为十六进制。 |
| PULL-16 | 取数返回 FALSE 仍交付修改，槽位为零则交付提交快照。 |
| PULL-17 | 按配置仅在提交受理、取数或成功确认时清位。 |
| PULL-18 | 取数看到持久 A，总线用掩码处理临时 B，下一次恢复。 |
| PULL-19 | 提交前的更新本次生效，取数回调内的更新下次生效。 |
| PULL-20 | MDT 内独立取数保留待发请求和下个周期时刻。 |
| PULL-21 | 取数时替换事件，旧帧成功后新序列仍需 N+1 次确认。 |
| PULL-22 | 下一拍用新数据重试，原期限到期后结束重试。 |
| PULL-23 | 核对步骤 3，停止或 Bus-off 对每个待确认帧仅报一次失败。 |
| PULL-24 | 隔离 NM，验证纯接收构建和外部 C99 调用方链接。 |

页数据重启后检查首拍无意外提交。每种长度均验证保留载荷重启后动态尾部不变、更新位清零，
逐次核对调用方多余空间和容量外一个哨兵字节。带初始化重启时恢复初值。
共享 FD 路由还核对另一组仍激活时的已提交值，
以及最后一组停止并带初始化重启后的影子缓冲区。

[latest]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[limit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=84
[request]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=83
[write]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=87
[passive]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[canif]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=110
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=41
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=81
[com]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[pr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=40
[lr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=24
[padding]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=88
[hooks]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=130

<!-- SPDX-License-Identifier: Apache-2.0 -->
