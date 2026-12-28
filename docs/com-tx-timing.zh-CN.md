# Com 发送时序与验收契约

[English](com-tx-timing.md) | 简体中文 |
[配置设计](bsw-configuration.zh-CN.md#发送时序) |
[主机基线](tx-contract.zh-CN.md)

AUTOSAR CP R26-11 · 经典 CAN 和 CAN FD 的普通 I-PDU。
TX-01 至 TX-10 保留零最小发送间隔（MDT）、零重复、关闭 Retry 的基线。
[MDT-01](../tests/acceptance/test_com_groups.c)验证零间隔基线。
[MDT-02 至 MDT-08](../tests/acceptance/test_com_mdt.c)覆盖两种周期设置。
[NT-01～06 和 NT-08～19][nt]验证重复发送与监控，含 MDT-06。[NT-07][exclude]检查更新位。
[RET-01](../tests/unit/Com/test_com.c)验证关闭 Retry 时的拒绝行为。
[RET-02 至 RET-16 和 INT-01 至 INT-05][ret]开启 Retry。

[ret]: ../tests/acceptance/test_com_retry.c
[nt]: ../tests/acceptance/test_com_n_times.c
[exclude]: ../tests/acceptance/test_com_tx_modes.c

## 每个 I-PDU 独立调度

区分事件、周期、重复和重试请求。先处理监控到期，再合并可发送请求，
每个 I-PDU 每拍最多调用一次 `PduR_ComTransmit`。
在 `TxIPdu` 独占区内同时冻结数据和实际长度，在区外执行回调和路由。
超时通知可通过停止 I-PDU 撤销请求，也可触发新事件合入到期重试。
通知结束后，首次发送和重试均在各自的[发送回调](com-callouts.zh-CN.md#发送)前取最新快照。
[SWS_Com_00478][once]

调用 PduR 前建立重复序列和监控状态。`CANIF_TX_OFFLINE_ACTIVE` 下
[CanIf 可同步确认][inline]，处理返回值时保留已完成的确认结果。
Bus-off 导致的异步失败确认不计成功，也不触发 Retry。

### 最小发送间隔

两种模式共用一个 MDT，切换模式保留计时。[首个组启动][start]时重置 MDT，
再启动其他所属组不影响计时。受阻请求保留待发。
[Com_TriggerTransmit][pull] 取数不受 MDT 限制，也不改变计时。
[主动发送][explicit]遵守 MDT，且不启动重复序列。

| 适用 MDT 的提交 | Retry 关闭 | Retry 开启 |
| --- | --- | --- |
| PduR 接受 | 启动 MDT | 启动 MDT |
| PduR 拒绝 | 启动 MDT | 保持 MDT |

成功确认仅重载仍在运行的 MDT。关闭周期 MDT 后，周期发送、`MIXED` 的周期部分和重复发送
均不启动或重载 MDT。首次事件发送仍适用。[MDT 规则][mdt] · [提交与确认][reload]

串行主机按 I-PDU 记录唯一待确认硬件帧能否重载 MDT。
新请求被拒绝或同步确认时，保留原帧的重载资格。

[首次周期提交尝试][cycle]即开始周期计时，即使下层拒绝。后续周期发送被推迟时保留原相位。
例如周期为 10 拍，第 10 拍推迟到第 12 拍发送，下次仍在第 20 拍到期。[附录 B.5][phase]

### 传输属性

DIRECT 或 MIXED 下，信号或信号组在提交时应用[配置的属性](bsw-configuration.zh-CN.md#发送传输属性)。
比较基准为**上次本地提交值**，启动时为配置初值。标量按存储的位模式比较，包括浮点数。
数组比较实际长度和内容，动态长度取 CAN FD 补齐前的值。仅 CAN ID 变化不算信号变化。
下层拒绝发送也不回滚已提交值。[SWS_Com_00734、SWS_Com_00768][changes]

影子组在整组提交时比较，忽略中间写入，按配置选择参与比较的成员。
数组组复制整个字节区间，含填充位，但只比较成员位。失效写入遵循相同规则。
同值写入仍更新过滤条件和更新位。模式切换也可以独立触发发送。
[SWS_Com_00742、SWS_Com_00743、SWS_Com_00770][group-changes]

两种单次发送属性均结束未完成的重复序列，即使 N 大于零也只需自身成功一次。
钩子再次发起发送时，保留已采样的单次发送、独立确认和 MDT，新请求等后续拍调度。
单次发送仍遵守 Retry。按变化触发时，只要模式不变，同值写入就保留已有重复发送节拍。
[SWS_Com_00767][changes]、[SWS_Com_00769][group-changes]

[changes]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=31
[group-changes]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=32

### 重复发送与失败重试

- `DIRECT` 或 `MIXED` 的重复型事件配置正重复次数 N 时，需累计 N+1 次成功确认。
  计数器须能表示 256。每次事件或重复提交尝试后重新计算间隔。
  新事件替换旧序列及其已冻结的重复请求。被替换事件的迟到确认不计入新序列。
  模式不变时，`PENDING` 写入只更新数据。[SWS_Com_00279][repeat]、[SWS_Com_00305][repeat]
- 周期与重复发送重合时，成功确认只计一次。`MIXED` 下，事件替换后，在途纯周期帧仍可计入新序列。
  合并帧归属于它所服务的事件。
  仅凭 I-PDU 句柄无法区分数据版本。[SWS_Com_00494][retry]
- 开启 Retry 后，若提交同步返回非 `E_OK`，下一拍使用最新提交的数据和长度重试。
  连续重试保留原请求的 MDT 适用性、重复周期和监控截止时间。
  新事件取消旧序列的剩余重复发送。即使随后切换模式取消新事件，已有重试仍然保留。
  关闭 Retry 后，重复序列仍按原间隔继续。
  [SWS_Com_00773][retry]、[SWS_Com_00774][retry]

## 发送成功通知

每次发送成功，Com 在 TxIPdu 独占区外逐一调用已配置的
[`COM_TX_ACK` 函数](bsw-configuration.zh-CN.md#发送成功回调)，
包括该 I-PDU 内未改写的信号和信号组
（[SWS_Com_00883][ack]、[SWS_Com_91016][ack-api]）。
串行主机采用即时发送处理，不维护延迟发送回调队列。

- 每次单次发送或周期发送成功各通知一次。独立调用 `Com_TriggerTransmit` 成功只交付数据，
  收到后续 `E_OK` 确认才通知。独立取数前须等同一句柄的旧结果返回，
  包括停组再启动后仍待确认的硬件帧。
  [保留缓冲区对端](bsw-configuration.zh-CN.md#保留-if-缓冲区)会拒绝冲突的取数。
  取数成功后，已排队的直接发送须等本次结果返回。
- 独立显式发送可在 N-Times 期间单独成功。MIXED 纯周期帧计入活动事件时，
  只在集齐 N+1 次成功确认时通知。若事件已完成、超时或因模式切换而结束，
  纯周期帧确认成功仍单独通知。与旧事件合并的帧不会另行通知。
- 仅重试时保留原请求的通知资格。切入 `NONE` 后仍可重试，
  未完成的事件或重复帧不会因此按单次发送报成功。
- 旧硬件帧待确认时，新发送可能同步确认。Com 在 TxIPdu 内处理结果，
  待 PduR 返回 `E_OK`，完成 MDT 和更新位处理后立即通知，保留回调中的新写入。
  异步结果在确认调用内直接通知。拒绝、失败和最后一次停组均不产生成功通知。
  重启不会恢复已停组帧的通知资格。

[ack]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53
[ack-api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=120

## 超时监控与状态切换

普通[发送监控][dm]从首次提交开始，下层立即拒绝也计时。即使 N 大于零，两种单次发送
属性也遵循此规则。钩子在提交前否决不能启动计时。首次窗口为一拍时，先发送再于下一拍
检查到期。重试不延长运行中的监控。
受监控的 N-Times 事件从发起发送的服务完成时起计，包括整组提交。仅写影子缓冲区不计时。
`DIRECT` 且 N 大于零时，新事件（含单次请求）会重置已运行的计时器，
包括由显式发送启动的计时器。
收到最后一次所需的成功确认才结束序列监控。
[第 7.2.6.2.1 节][ntdm]、[SWS_Com_00308][direct]、[SWS_Com_00739][direct]

受监控的 N-Times 传输只向用户发送一次最终成功通知。监控运行期间**每次**
成功确认都向 Dem 为各绑定事件上报 `PREPASSED`，包括同步确认和中间确认
（`SWS_Com_00909`）。[重试测试](../tests/acceptance/test_com_retry.c)核对
FD 组的一拍超时、Command 回调顺序和恢复。[TP 测试](../tests/unit/Com/tptx/test_tp_tx.c)
区分请求替换前后共四次受监控的成功确认和一次最终成功通知。
若到 T9 仅收到三次所需确认中的两次，T10 上报一次 `PREFAILED`。
T12 迟到的成功或失败确认只释放旧报文，不再上报或通知用户。下一事件仍需三次成功。

Com 在确认时检查监控状态。同步成功时等 PduR 接受请求且 Com 处理完 MDT 和更新位后
再发布结果。即使没有用户成功回调表，Dem 也可能同步调用 BSW 监控回调
（`SWS_Dem_01280`、`SWS_Dem_01282`）。

以下为主机对交叉场景的处理约定。

- `MIXED` 监控至最后一次所需的成功确认。新事件替换序列时保留当前截止时间，
  重置条款明确限定 `DIRECT`。[第 7.2.3.4 节][repeat]
- 模式切换清除旧模式的待发请求，保留主动请求和重试。`NONE` 不自主发起发送。
  切入 `NONE` 时关闭监控，持续被拒的重试可能无限延续。
  [最后一个组停止][stop]时取消 Com 请求和计时。驱动已接受的帧仍待完成，停止期间忽略确认。
- 监控到期时终止重复序列、解除 MDT 并通知一次。开启 Retry 时，先使此前所有待发请求失效，
  再处理新请求。关闭 Retry 时，立即提交仍独立有效的 MDT 延迟请求。
  过期的重复请求不得恢复。新的提交可启动新监控。
  [SWS_Com_00392][retry]、[SWS_Com_00775][retry]、[SWS_Com_00812][reload]

## 验收契约

每拍调用一次 `Com_MainFunctionTx_Host`，记录提交时刻、返回值、确认和超时回调。
默认关闭 Retry 并为序列留足监控时间，另有约定的用例除外。
复用[主机路由](../config/host-three/src/Com_Cfg.c)。
FD 重复发送使用独立的无更新位配置。

| 编号 | 预期结果 |
| --- | --- |
| MDT-01 | 零间隔保持基线行为。 |
| MDT-02 | 受阻期间多次触发，放行时合并发送最新数据。 |
| MDT-03 | MDT 为 3，第 0 拍发送、1 拍确认、2 拍请求，4 拍再发。 |
| MDT-04 | MDT 已到期，迟到的成功确认不重启计时。 |
| MDT-05 | 第 10 拍推迟至第 12 拍，保留第 20 拍的周期。 |
| MDT-06 | 仅开启周期 MDT 时，周期和重复发送才启动或重载 MDT。 |
| MDT-07 | 模式切换和按需取数均不缩短或重启 MDT。 |
| MDT-08 | 发送监控超时释放延迟请求，停组再启动不恢复旧请求。 |
| NT-01 | 无故障时 N 为 0、1、2、255 分别成功 1、2、3、256 次。 |
| NT-02 | N 为 2 时，第三次成功确认才结束序列。 |
| NT-03 | 新事件重置 DIRECT 监控，保留 MIXED 的截止时间。 |
| NT-04 | MIXED 同拍重合只提交一次，成功后只计一次。 |
| NT-05 | 同步拒绝和失败确认均不消耗成功次数。 |
| NT-06 | 超时后终止重复发送，每个绑定通知一次。 |
| NT-07 | 任一模式配置重复发送时，拒绝带更新位的 I-PDU。 |
| NT-08 | 一次或两次同步成功后再确认迟到的 MIXED 周期帧并停组。仅后者集齐三次成功确认。 |
| NT-09 | 保持第一帧 FD 待确认。关闭周期 MDT 时 T8 集齐三次同步成功，开启时 T10 先超时，阻止第三次成功。仅后者停组报错。旧帧在停组前后返回均不增加成功通知。 |
| NT-10 | T2 确认独立显式请求。MIXED 事件仍需 T1、T3、T5 三次成功后才发出自己的通知。 |
| NT-11 | T1、T2、T4 成功后保留 T5 纯周期帧，分别在切入 NONE、T8 超时或 T6 同步集齐确认后再确认该帧。成功各增加一次通知，迟到失败不通知。 |
| NT-12 | 写入初值只发 MIXED 周期帧。重写同值保留 T2、T4、T5 的确认计数。 |
| NT-13 | 单次请求替换 T1 合并事件，旧确认不计入。再次写入同值仍发送一帧。 |
| NT-14 | 迟到的单次成功只通知自身，新事件仍需三次成功。 |
| NT-15 | FD 尾长从 0 增至 63 字节再减至 0，每个非空长度下再单独修改末字节。核对两次发送的前缀、载荷与补齐、同值重写、拒绝 64 字节及失效写入。 |
| NT-16 | 仅改被排除的首成员照常提交，不触发。选中的标签或模式变化启动 N+1。 |
| NT-17 | 填充变化照常复制，不触发或重启 NT-01。定长数组成员变化启动重复发送。 |
| NT-18 | 定长数组变化用单次发送替换重复序列。浮点正负零按存储位模式比较。 |
| NT-19 | 保留重启沿用停组期间写入的值，初始化重启恢复比较初值。 |
| RET-01 | 关闭 Retry 后，下层拒绝不增加发送尝试。 |
| RET-02 | 拒绝时不启动 MDT，下一拍重试，直至接受。 |
| RET-03 | 长度从 64 变为 9 再变为 5，最终接受的请求携带 5 字节。 |
| RET-04 | 第 1、2 拍重试，第 5、10 拍的重复计划不变。 |
| RET-05 | 重试不延长监控，到期清除待发请求。 |
| RET-06 | 切入 NONE 后保留已有重试，最后一个组停止时取消。纯周期帧重试成功仍通知，已结束的事件或重复帧重试成功不通知。 |
| RET-07 | 组单次请求遭拒后跨模式重试。N=2 时再次同值提交也只发送一次。 |
| RET-08 | N=1 时数组组变化只发送一次，仅改填充或再次失效均不发送。 |
| RET-09 | 同值动态写入仍设置更新位，首次显式发送后清除。 |
| RET-10 | 钩子用单次发送替换 MIXED 合并的重复序列。核对硬件和同步确认。旧帧仅在另含独立显式请求时通知成功。 |
| RET-11 | 钩子再次单发。首帧与周期重合或独立发送时，新旧载荷均分别确认一次。 |
| RET-12 | 钩子否决单次请求及截至 T13 的周期帧，无提交、无超时，随后同值重发成功。 |
| RET-13 | 首次窗口为一拍。T1 拒绝 FD 数组组发送，T2 取消重试，值再次变化后恢复。 |
| RET-14 | FD 单次发送在 T1 遭拒，DIRECT 监控于 T18 到期。已有监控时，在 T4 写入单次请求，截止时间改为 T21。两种情况均接受下次提交。 |
| RET-15 | T4 替换经典 CAN 的 MIXED 事件。两个受监控信号仍在 T12 超时，当拍不再提交 Command。 |
| RET-16 | 替换后发生总线关闭，旧 MIXED 帧失败。恢复后在 T4 确认新载荷的单次发送。关闭周期 MDT 时，随后两个周期帧在 T7 和 T9 到达，开启时在 T7 和 T10 到达。每帧只通知一次。 |
| INT-01 | MDT 放行时合并重复和周期请求，若被拒绝则下一拍重试。 |
| INT-02 | 同步成功确认结束重试。若 Dem 在 T1 重启 VehicleTx，新 FD 组在 T2 发出，不继承旧 MDT。 |
| INT-03 | MIXED 迟到的周期成功确认可计入新序列。 |
| INT-04 | 邮箱竞争可触发 Retry，Bus-off 失败确认不触发。 |
| INT-05 | 核对经典 CAN、短 FD、9 字节补至 12 字节及 64 字节帧。 |

[once]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=35
[inline]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[explicit]: com-explicit-send.zh-CN.md
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=46
[reload]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=47
[cycle]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=39
[phase]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=218
[repeat]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[ntdm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[direct]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=53
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=43
