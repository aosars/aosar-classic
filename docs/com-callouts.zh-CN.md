# Com I-PDU Callout

[English](com-callouts.md) | 简体中文 |
[配置设计](bsw-configuration.zh-CN.md#i-pdu-callout) | [路线图](roadmap.zh-CN.md)

主机已支持经典 CAN 和 CAN FD 的 NORMAL I-PDU 收发及按需取数回调。
[缓冲式 TP](com-tp.zh-CN.md) 针对完整 SDU 执行收发回调，分段复制不触发回调。
条款编号取自 [AUTOSAR CP R26-11 COM][rx]。主机约定说明各条款在串行调度中的交互。

## 回调契约

两种同步回调均返回 `boolean`，首参为 Com 本地 `PduIdType` 句柄。函数名由配置指定。

| 路径 | 第二个参数 | 返回 FALSE 时 |
| --- | --- | --- |
| [接收 00700][rx]，0x2A | `const PduInfoType *` | 结束本帧接收处理 |
| [发送 00346][tx]，0x29 | `PduInfoType *` | 否决入队或提交 |
| [按需取数 00766、00395][pull] | 同发送 | 忽略返回值 |

在 SchM 独占区外执行。[00381][tx] 仅允许在 Callout 内调用
`Com_SendSignal`、`Com_SendSignalGroup`、`Com_TriggerIPDUSend` 和
`Com_TriggerIPDUSendWithMetaData`。集成方负责排除循环触发链，遵守调用方的执行上下文限制。

主机仅在回调期间借用缓冲区。接收字节及所有元数据只读。
发送和按需取数只允许修改本次输出副本有效长度内的字节，保持指针和长度不变。
修改不回写信号、影子缓冲区，也不带入下次重试。

## 接收

按[图 7.3][model]检查服务参数和必需元数据，忽略[已停止的 I-PDU（00934）][stopped]，
[重置（00715）][reset]已启用的 [I-PDU 级接收监控（00290）][rxdt]。
在 `Com_RxIndication` 内用 [PduR 提供的完整帧（00816）][tx]调用一次，
包括填充字节及路由提供的实际邮箱 ID。[立即和延迟接收（00300、00301）][rxmode]共用此步骤。

否决后共享计时器保持重置。跳过更新位、无效值处理、过滤、信号级监控刷新、
通知及 Dem PREPASSED 上报。保留已发布和待发布的数据、ID 以及待派发的确认通知。
放行后即使全部字段均未通过，也[保存或暂存 ID（00888）][meta]。
[组影子快照](com-metadata.zh-CN.md)保持到下次刷新。延迟发布时不再执行 Callout。

## 发送

[两个主动发送服务（00492）][explicit]通过校验后，在入队前同步调用配置的发送回调，
即使 MDT 正在计时。传入独立副本，带临时 ID 的请求使用该 ID，普通请求用已提交的 ID。
主机在否决时返回 `E_NOT_OK`，保留先前请求。仅受理成功的请求决定临时覆盖值。
入队前否决不消耗调度机会。固定路由忽略传入的 ID。

调度时[每拍每个 I-PDU 最多合并提交一次（00478）][once]。MDT 允许后，
每次准备提交 PduR 前对[已打包的网络序字节（00221）][order]执行同一发送回调，
[重试也适用（00719）][pull]。主机将入队和提交分开调用。仅提交前的修改送往 PduR，
加工结果不累积，回调次数不计作发送次数。

- 超时通知前冻结主动请求的临时覆盖值，到期重试合入通知触发的新事件。
  首次发送和[重试（00773）][retry]均在自身回调前一起读取最新提交的载荷、长度和
  [持久 ID（00887）][meta]，已选定的临时 ID 仍优先。
- 回调新排队的请求留到后续拍，已提交的数据对本拍稍后采样的报文可见。
  模式切换或序列替换后复核来源，移除已撤销的来源，保留独立主动请求及重试。
  旧事件及其合并周期帧的确认不得计入新序列。回调后仍有效的纯 MIXED
  周期帧的确认可计入回调触发的新序列。
- 提交前否决只消耗本次发送机会及其临时覆盖值。保留后续请求、持久 ID、更新位和旧帧在途状态。
  不调用 PduR，不报 DET，不产生新的 MDT、重试或确认。
- 放行后先登记提交状态再路由，同步确认只计一次。沿用[发送时序](com-tx-timing.zh-CN.md)
  和[更新位规则（00062、00577）][bits]。PduR 同步拒绝时，关闭 Retry 则启动适用的
  [MDT（00698、00828）][mdt]，开启则[下一拍重试（00773～00775）][retry]，不延长监控期限。

主机将提交前否决计为一次调度机会，维持[周期相位（00776）][cycle]和[重复间隔（00305）][sequence]。
只有符合条件的成功确认才计入 N+1。重试被否决后结束该重试，独立的周期和重复计划继续。

[普通发送监控（00878）][dm]从提交 PduR 开始，同步拒绝也计时。
单次否决不启动普通监控，也不取消已有监控。保留触发服务启动的 N-Times 监控和
组启动时建立的纯 NONE 监控。即使持续否决，[到期（00304）][timeout]仍通知一次并结束序列。

## TriggerTransmit

对已启动 I-PDU 的每次有效调用，仅在独立快照上执行配置的按需取数 Callout。
[容量不足（00869）][copy]仍执行回调，返回 `E_NOT_OK`，保留描述符、输出缓冲区和更新位。
已停止时跳过回调。成功时复制加工后的报文，回填长度并按 [00578][bits] 处理更新位。
主机带元数据时向回调提供已提交的 ID。保持调用方元数据、MDT、待发请求和临时 ID 不变。
[同步回拉](com-trigger-transmit.zh-CN.md)使用发送回调加工的字节和提交时采样的持久 ID。

## 验收契约

CAL-01～24 覆盖主机。CAL-02 的[外部 C99 应用](../tests/consumer)分别编译
[绑定表](../tests/consumer/bindings.c)和函数实现。两者均与 Com 读取同一组 ECU 声明，
分别拒绝接收描述符缺少 `const` 的原型。公共头文件不得引入这些私有声明。
接收回调写信号，发送回调在提交时修改已打包的 FD 页。任一方向的回调表项为空时，
初始化后 Com 仍不可用，读取不改写调用方的字节。
CAL-20～21 在 MDT 期间分别以 63 和 64 字节容量读取 FdPageTx。
CAL-22 在取数回调内提交已暂存的信号组。

两套主机先验证无回调基线。区分 Com 和路由句柄，核对调用次数、
PduR 提交、发布数据、通知和时序。元数据使用 `host-three`。

- CAL-08 混合有无更新位的信号，在共享期限前否决来帧。
  CAL-14 使用 MDT 配置。MDT 空闲时让 FdPageTx 在 DIRECT 和 PERIODIC 间切换，
  每次到期发送前回调一次。用 Command 验证 MIXED 和 NONE。
- CAL-16、17、23 开启 Retry。CAL-17 用非零 MDT、NONE 模式的 Command，设持久 A。
  MDT 内依次受理普通请求和临时 B，入队前分别看到 A 和 B，合并提交时仅看到一次 B。
  另测第二次入队前否决返回 `E_NOT_OK`，到期提交 A。
  两次均受理后停掉最后一个组，则只有两次入队前回调。检查加工结果只生效一次。
- CAL-19 否决时保留旧硬件帧待确认。CAL-23 先让首字节为 0x11 的 64 字节 FdPageTx 提交被拒绝。
  重试拍内先执行 Command 提交前回调，用 `Com_SendSignal` 将 PENDING 的 FdPageSeqTx
  写为 0x83，再否决 Command。关闭 Retry 时在 FdPageTx 首次发送拍执行相同写入。
  另测在 Command 提交前回调中各触发一次自身及 FdPageTx。
  测试中每个服务嵌套调用一次回调，入队前回调不再触发。
  量产配置不得绑定该测试函数，实际 ECU 需按 MISRA C:2025 R17.2 核查回调图中的间接递归。

| 编号 | 预期结果 |
| --- | --- |
| CAL-01 | 未配置时保持原有收发与按需取数行为。 |
| CAL-02 | 拒绝签名或方向不匹配的配置。两个发送字段可同时赋值。 |
| CAL-03 | 非法调用和已停止的 I-PDU 跳过回调。覆盖 DET 开关两侧。 |
| CAL-04 | 接收回调获得本地句柄及超过 CanIf 最小长度的完整帧。 |
| CAL-05 | 立即接收放行 A、否决 B，读到 A，RxAck 一次。 |
| CAL-06 | 延迟接收暂存 A 后否决 B，仅发布 A 及其 ID 一次。 |
| CAL-07 | 否决跳过更新位、RxInvalid 和 ONE_EVERY_N 计数。 |
| CAL-08 | 否决重置共享监控，带更新位的信号仍可超时。 |
| CAL-09 | 仅放行帧更新 ID，包括全部字段被过滤的帧。 |
| CAL-10 | 否决保留组数据、影子快照、数组数据及各自 ID。 |
| CAL-11 | 修改已打包字节，下次未经修改的发送仍用原始数据。 |
| CAL-12 | 否决保留更新位，不提交也不新增待确认帧。 |
| CAL-13 | Retry 开关两侧 MDT 仅阻塞提交前回调，否决不启动 MDT。 |
| CAL-14 | MIXED 周期与事件重合只调用一次，NONE 允许主动发送。 |
| CAL-15 | N=2，第二次机会否决，第四次机会累计三次成功确认。 |
| CAL-16 | 下层拒绝后更新数据，重试使用新值，否决后不再重试。 |
| CAL-17 | 提交前否决 B 后普通发送使用 A。下层拒绝 B 后重试仍用 B。 |
| CAL-18 | 持续否决使受监控的 N-Times 超时一次，后续不再重复。 |
| CAL-19 | 同步确认和否决后旧帧的成功确认各计一次，Bus-off 失败不计也不重试。 |
| CAL-20 | MDT 内取数回调返回 FALSE 仍交付修改，不调用普通发送回调。 |
| CAL-21 | 容量不足仍调用一次，不复制也不清更新位。 |
| CAL-22 | 在独占区外分别调用四个允许的服务。 |
| CAL-23 | 本拍首次发送或重试首字节为 0x83。新触发请求留到后续拍提交。 |
| CAL-24 | 双向覆盖经典 CAN、短 FD、9→12 和 64 字节。 |

CAL-24 复用 [META-24](com-metadata.zh-CN.md#验收契约)。
发送可见 9 字节，接收含填充共 12 字节，扣除一字节前缀后动态部分为 11 字节。
四字节 ID 不计入 `SduLength`。

[TP 接收（00720、00839）][pull]在成功接收完成时执行回调，否决时执行配置的无效值处理。
[Large Data Path（CONSTR_00941）][large]禁止两项回调配置。64 字节 FD 帧仍可使用 NORMAL。

<!-- SPDX-License-Identifier: Apache-2.0 -->

[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=128
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=129
[pull]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=130
[model]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=77
[rxmode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[reset]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=49
[rxdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=48
[meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[bits]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=70
[order]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=25
[once]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=35
[explicit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=105
[mdt]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=47
[sequence]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=37
[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[cycle]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=39
[dm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[timeout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=109
[large]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=205
[stopped]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=110
