# Com TP 分段收发

[English](com-tp.md) | 简体中文 |
[配置](bsw-configuration.zh-CN.md#缓冲式-tp) |
[需求覆盖](bsw-requirements.zh-CN.md#com)

依据 AUTOSAR CP R26-11。Com 经 PduR 与 CanTp 双向传递 SDU。
[CanTp](cantp.zh-CN.md) 负责帧处理。
缓冲式 TP I-PDU 即使只需单帧（SF），也走
[TP 回调][api]。TP 和 NORMAL 共用 `PduR_ComTransmit`，仅 NORMAL 支持
[按需取数](com-trigger-transmit.zh-CN.md)。

## 路由与所有权

同分区 1:1 路由由 PduR 转换为被调方句柄，直接转发缓冲区、长度、结果和重传信息。
[接收][rx]与[发送][tx]使用以下回调。

| CanTp 调用 | PduR 调用 | Com 服务 ID |
| --- | --- | --- |
| PduR_CanTpStartOfReception | Com_StartOfReception | 0x46 |
| PduR_CanTpCopyRxData | Com_CopyRxData | 0x44 |
| PduR_CanTpRxIndication | Com_TpRxIndication | 0x45 |
| PduR_CanTpCopyTxData | Com_CopyTxData | 0x43 |
| PduR_CanTpTxConfirmation | Com_TpTxConfirmation | 0x48 |

Com 按活动 TP I-PDU 管理会话，指针仅在调用期间借用。SchM 保护状态，外部服务及
[回调](com-callouts.zh-CN.md)在独占区外执行，返回时复核会话归属。
关闭 DET 仍拒绝非法句柄、方向、状态和缺失的必需指针。
使用[通信栈类型][types] `BufReq_ReturnType`、`TpDataStateType` 和
[`RetryInfoType`][retry]。SDU 字节数用 `PduLengthType` 表示。

## 接收

1. [开始接收][start]时预留缓冲区，总长零表示未知。成功返回全部容量。超长返回
   `BUFREQ_E_OVFL`，停用或占用返回 `BUFREQ_E_NOT_OK`。拒绝时保留输出和已有会话，
   不等待结束回调。仅当首批数据和元数据均缺省时允许 `info` 为空。
2. 开始时保存地址。[SF 或首帧（FF）][first]仅供预览，有效载荷由
   `Com_CopyRxData` 写入一次。逐段检查剩余容量和已知总长的剩余字节，再复制并返回剩余容量。
   零字节请求只查询容量。复制失败返回 `BUFREQ_E_NOT_OK`，不写入数据或推进游标。
3. 主机将实收长度与已知总长不符按接收失败处理。成功指示时重置共享接收监控（00715），
   执行一次接收回调，DEFERRED 也一样。[已收齐的短报文][short]仍处理完整信号，跳过残缺组。
   完整字段缺少更新位时按置位处理。计算动态长度前先检查起始偏移，超过实收长度则跳过尾部，
   等于实收长度则接收空数组。
4. 失败指示跳过回调。失败或[回调否决][hook]均对**全部**信号和组执行配置的无效动作
   （00838、00839）。NOTIFY 保留旧值，REPLACE 按初始值处理。两者均丢弃本次会话元数据。
   更新位未置或过滤不通过时保留旧值（00882）。独立监控只随对应更新刷新。
   分段复制不刷新计时器，不改变已发布值或组影子缓冲。
5. 立即发布或沿用[延迟接收](rx-contract.zh-CN.md)规则。逐信号或组保存最近通过的值和长度，
   与重组缓冲隔离。保留每次配置的通知，在通知前按 I-PDU 发布[最近通过的元数据](com-metadata.zh-CN.md)。

## 发送

- 沿用[主动发送](com-explicit-send.zh-CN.md)和[发送时序](com-tx-timing.zh-CN.md)。
  每次提交前一起采样最新数据、逻辑长度和持久或默认元数据，应用已保存的临时覆盖。
  PduR 调用 `CanTp_Transmit` 前冻结发送回调的结果。受理时保留快照，兼顾同步完成。
  立即拒绝则释放预留快照。只有这种拒绝可触发 Com Retry，下一拍重新采样。
- 受理后保持数据、更新位和地址不变，直至[最终结果][large]（00662）。后续写入留给下次发送。
  跳过重叠的调度请求并报告 `COM_E_SKIPPED_TRANSMISSION`（00863）。模式切换保留在途传输。
  锁定期间保存两个[主动服务][explicit]受理的请求，释放后仍遵守 MDT（00867、00868）。
  沿用主机合并规则，最后受理的主动请求决定是否覆盖元数据，返回前复制覆盖值。
- [CopyTxData][copy] 按请求长度完整复制。数据不足返回 `BUFREQ_E_BUSY`，不部分写入或推进游标。
  成功返回剩余逻辑字节数。收发复制长度为零时均允许空数据指针，发送还需处理重传状态。
  `TP_DATACONF` 确认此前复制的数据，`TP_CONFPENDING` 保留这些数据，
  `TP_DATARETRY` 从当前游标回退 `TxTpDataCnt` 字节。减法前拒绝越过未确认范围的回退。
  [CanTp][segment] 传入空 retry，在 N_Cs 内重试 BUSY。逐段取数不再执行 Com 的 I-PDU Callout。
  会话或回退无效时返回 `BUFREQ_E_NOT_OK`，不复制数据。
  未定义的 `TpDataState` 属于参数错误（`SWS_Com_00693`、`SWS_COMTYPE_00027`、
  `SWS_Com_91014`）。开启 DET 时，在进入 TxIPdu 前报告 `COM_E_PARAM`。
  关闭 DET 时，返回 `BUFREQ_E_NOT_OK`，游标和调用方存储不变。
- TRANSMIT 在受理时清实时更新位，CONFIRMATION 在 TP 成功完成时清位。
  仅符合资格的整包成功确认能重载未到期的 MDT，或计入所属序列的 N+1 次确认。
  失败确认不触发 Com Retry。

## 监控与停组

沿用[发送监控规则](com-tx-timing.zh-CN.md)，包括立即拒绝和 N-Times。
复制和重试不延长期限。到期通知一次，开启 Retry 时使待发请求失效。
按配置通过 `PduR_ComCancelTransmit` [请求取消][dm]。[PduR][route] 将目的句柄传给
`CanTp_CancelTransmit` 并原样返回结果。路由禁用时直接返回 `E_NOT_OK`，不调用 CanTp。
Com 忽略取消返回值，继续处理超时。
[取消成功][cancel]可能同步回送失败确认。仅超时不能释放在途快照。
关闭 Retry 时，同步释放后在当拍提交被 MDT 推迟的请求（00812），
在超时回调发起新请求前锁定原请求的临时地址。

[Mixed 29 回环](../tests/integration/cantp/stack/test_stack.c)将接收尾部映射到事件
`0x31`，发送标志映射到 `0x62`。组包期间接收侧每三拍超时，独立的发送监控
在等待 FC 时满六拍请求取消。两侧超时均不发布残缺数据。CanTp 单独报告 N_Cr 超时。
下一帧 SF 成功后收发各上报一次 `PREPASSED`。关闭接收监控后，两种总线的分段传输
仍可交付，只上报发送成功。Com 不请求取消接收。

[路由回环](../tests/integration/routes/test_routes.c)仅推进 Com 发送主函数。
经典 CAN 的 10 字节报文首次期限为 3 拍，后续为 2 拍。FD 的 69 字节报文分别为
2 拍和 3 拍。两路先验证到期后才交付 CTS，再用另一笔传输验证到期前一拍交付 CTS、
到期后确认 CF。即使没有用户超时回调，每次到期也只向本路事件上报一次 `PREFAILED`。
开启取消后，迟到的 CTS 不能启动 CF，已提交的 CF 迟到确认也不触发成功通知。
关闭取消时，传输仍能完成并通知成功。两种情况下迟到结果均不上报 `PREPASSED`。
随即复用原路由，核对下一次成功的载荷、通知句柄和 `PREPASSED`。
载荷为 1 字节的 SF 期限为 1 拍，不请求取消。到期时向 `0x604` 上报一次
`PREFAILED`，迟到确认仍触发成功通知，不重复上报 Dem。

TP-30/31 还在两个独立通道上交错发送分段报文。
[外部 ECU](../tests/integration/tp_routes.cmake)每次仅关闭一路 Com 发送取消。
先保持两路 CanTp 的 `Tc` 开启，让多余的请求实际取消传输。再仅关闭对应对端的 `Tc` 复测。
收发各有两条 NORMAL 路由且关闭 DET、纯 TP 且开启 DET 时均轮换两路，逐路核对成功通知与 Dem。
FD 比经典 CAN 早一拍提交时，
两路后续期限同拍到期，`0x430` 和 `0x431` 必须各上报一次 `PREFAILED`，顺序不限。
交换启动顺序后仅让经典 CAN 超时。交付该路迟到的 CTS，再让 FD 在自己的最后有效拍
完成，仅 FD 上报 `PREPASSED`。随后复用两路并核对各自的载荷。

TP-21 和 TP-26～29 核对完整传输的[成功通知](com-tx-timing.zh-CN.md#发送成功通知)。
跳过周期和分段复制均不通知。TP-27 核对首次拒绝和重试受理后通知数均为零，
两次成功确认后分别为一、二。两种成功通知重发场景均在回调内核对旧 TP 会话已释放。
STREAM 的同步成功通知或 Dem 同步监控回调在 Transmit 清位后写入新标志。
Retry 开启和关闭时都检查第 56 位。若 Dem 先重启分组，新报文在下一拍发出，
不继承旧的三拍 MDT。
MARKED 异步回调在 Confirmation 清位后写入。下一帧均保留更新位。
空闲会话收到重复结果时无动作。

最后一个所属组停止时立即停止收发和监控，丢弃未完成接收，取消待发请求，按配置通知发送错误。
N-Times 中间成功仅释放本次快照，累计 N+1 次成功才确认用户请求（00479、00305）。
TP-32 验证两次异步确认后，末次分别同步或异步确认成功。
失败结果释放会话，用户触发仍待确认。若后续发送尚未成功确认该数据，最后停组时须通知。
NORMAL 和 TP 共用[停组通知](com-groups.zh-CN.md#尚未确认的发送触发)的触发规则。
停止期间拒绝复制并忽略结束指示。回调仅携带句柄，重启后须等下层旧会话清理完毕才能复用路由。

## 验收契约

[Com 接收测试](../tests/unit/Com/test_com_tp.c)通过 TP 替身验证 TP-05～16。
[发送测试](../tests/unit/Com/tptx/test_tp_tx.c)覆盖 TP-17～32 及 DIAG-04、05。
覆盖 DET 开关两侧，核对错误报告、返回值、拒绝时输出不变及后续恢复。

DIAG-05 仅在主机测试中将 3 转换为 `TpDataStateType`。此处对 MISRA C:2025 建议级
R10.5 作局部偏离，用于注入三种合法状态之外的取值，无需改变公开枚举或生产代码。
合法状态集合变化时须复核该测试。

帧长用例采用物理通信和普通寻址。TP-29 将固定信号的更新位置于首段之后。
共享 72 字节 I-PDU 时，先重读 65 个待确认字节，再回退 9 字节并复制最后 16 字节。
保留载荷重启前后均核对信号、填充及末尾更新位。
TP-30 的首次期限为 6 拍，在第 5 拍后确认。下次请求由 `PENDING` 动态尾部决定 4 拍的期限。
固定信号负责触发发送并绑定回调，周期为 9 拍。通知和取消均不得提前。
取消被拒后读回已提交的数据，再等 4 拍，确认通知和取消都未重复。
常规周期均为零或省略时，即使首次间隔为正，也拒绝启用超时取消。

- TP-01 在无 TP 配置下验证两套 CAN 主机和 C99 调用方。
  TP-04 打乱对端、PduR 和 Com 句柄，核对五个回调，包括零长度查询、溢出和失败结果。
- TP-02 核对[单播绑定](../config/tp_routes.h)和收发地址长度，拒绝缺失或反向错误的流控路径、
  共享回调、未引用的非空绑定、三字节、超长及绑定不匹配的配置。
  延迟发布、信号组读取、发送回调和重试都须保留 Mixed 29 的第五字节。
- TP-03 核对[存储和位布局](../tests/unit/Com/test_com_layout.c)，
  验证经典 CAN TP 接受 12 字节定长 UINT8_N。
- TP-10、11 使用 4 字节前缀和最大 512 字节的动态尾部。声明并收齐 2 字节时，
  偏移 0 的单字节信号仍有效，偏移 3 的更新位按置位处理，跳过动态尾部。
  声明 4 字节却只复制 2 字节则会话失败。
- TP-14 另让 A、B 在同一接收拍前均完成且通过接收回调。B 清位、过滤拒绝或 NOTIFY 时，
  发布 A 的待处理字段和 B 的元数据。LEFT 为 255 或 RIGHT 为 254 时，
  均通过 LEFT 的槽 1 和句柄 65535 派发一次延迟的组无效通知。STATE 使用槽 0。
  两次更新均通过时派发两次成功通知，都读到 B 的值和元数据。
  每次成功指示仅执行一次接收回调，发布时不重复执行。后续无效处理不得重发旧成功通知。
- TP-16 由 LEVEL 决定共享监控首次 3 拍，STREAM 决定后续 4 拍。STATE 的首次 2 拍和
  后续 3 拍均更短，都不参与共享最小值计算。信号组首次 5 拍、后续 3 拍。
  逐拍检查 8 拍，暂停监控 4 拍后重复相同时序。重复使能保留剩余拍数，暂停后再使能重装首次值。
- TP-30、31 打乱句柄，核对取消目标、两种返回值和最终确认的原 Com 句柄。另测禁用路由、
  两种 Retry 配置、回程句柄互换和必需地址缺失。STREAM 超时须传递句柄 42，
  开启 Retry 的夹具使用槽 0，关闭时使用槽 65535。满表中任何较低槽被调用均判为失败。
  在测试副本中仅清空末槽函数，绑定检查须接受前 65535 项并拒绝整张表。
  联合 TP-26、32，在每次成功后分别停组。

| 编号 | 预期结果 |
| --- | --- |
| TP-01 | 两套 ECU 关闭 TP，保留 NORMAL、NM 和 C99 调用方行为。 |
| TP-02 | 拒绝缺少流控路径、方向错误和元数据不一致的配置。 |
| TP-03 | 拒绝存储重叠、容量溢出和非法更新位配置。 |
| TP-04 | 打乱句柄后核对五个回调的映射和结果透传。 |
| TP-05 | 申请零或最大长度均返回全部容量。 |
| TP-06 | 超过上限一字节保留输出，随后合法申请成功。 |
| TP-07 | Com 拒绝重复申请，保留原会话和地址。 |
| TP-08 | SF 和 FF 预览的字节在重组结果中只出现一次。 |
| TP-09 | 零长度查询保留位置，超量复制失败且不部分写入。 |
| TP-10 | 短报文保留完整字段，总长不符则拒绝。 |
| TP-11 | 空动态尾部与最大动态尾部均按实际长度往返。 |
| TP-12 | 失败和否决均验证 NOTIFY 和 REPLACE，仅否决路径执行回调。 |
| TP-13 | IMMEDIATE 完成时将数据和保存的地址一起发布一次。 |
| TP-14 | DEFERRED 接收 B 时保留待处理的 A，逐次统计通过的更新。 |
| TP-15 | 更新位未置时保留独立计时，过滤拒绝时保留旧值和组影子。 |
| TP-16 | 核对共享与独立接收监控。成功结束时刷新共享计时器，随后回调否决也不撤销刷新。 |
| TP-17 | FF 后写入新值不影响后续分段数据和在途地址。 |
| TP-18 | 等长取数成功，BUSY 保留目标和位置。 |
| TP-19 | 零长度查询并确认此前数据，不前移游标。 |
| TP-20 | 准确重取未确认字节，拒绝回退到已确认区。 |
| TP-21 | 周期重叠报告一次跳过，不开启第二个会话。 |
| TP-22 | NONE 下锁定的主动请求也等待解锁和 MDT 到期。 |
| TP-23 | 复用调用方缓冲区，临时 B 仍有效，下一次恢复持久 A。 |
| TP-24 | 入口和提交前均执行回调，否决阻止下层提交。 |
| TP-25 | 仅合格的整包成功确认重载运行中的 MDT。 |
| TP-26 | 写入初值或重复写入同值不改变 TP 调度。切换模式后仅累计新事件的 N+1 次整包成功。 |
| TP-27 | 立即拒绝后用新长度和数据重试，保留原截止时间。 |
| TP-28 | 同步完成只计一次，后续异步失败不触发重试。 |
| TP-29 | 核对两种实时清位时机，后续分段保留原更新位。 |
| TP-30 | 到期通知一次，取消被拒时快照保持锁定。 |
| TP-31 | 取消成功，同步失败确认只释放一次，不重试。 |
| TP-32 | 复制期间停组、重启并清理旧会话，旧结果不改变新状态。零次重复时，已采样的发送仅通知一次成功，停组只对钩子中的新写入报错。 |
| DIAG-04 | T7 周期发送和重复发送各遇到在途传输，在第三个 I-PDU 的超时通知前报告两次跳过。原有两份快照仍可读，T8 恢复周期发送，T9 确认事件，T10 不提前重复，T11 确认后完成事件。 |
| DIAG-05 | Retry 开关两种配置下，经 PduR 注入重试状态 3。开启 DET 时核对零字节查询触发终止，关闭时核对未确认窗口保持。 |

TP-33～36 见 [CanTp 验收](cantp.zh-CN.md#验收契约)。
带地址的用例须按 [ECUC 布局](bsw-configuration.zh-CN.md#cantp)复验。

[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=69
[short]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[route]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=55
[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=36
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=41
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=113
[first]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=27
[hook]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=130
[explicit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[large]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=59
[copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=115
[segment]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[cancel]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=54
[types]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=17
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=18

<!-- SPDX-License-Identifier: Apache-2.0 -->
