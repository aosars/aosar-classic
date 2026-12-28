# Com 持久发送元数据与接收元数据

[English](com-metadata.md) | 简体中文 |
[配置](bsw-configuration.zh-CN.md#元数据) | [路线图](roadmap.zh-CN.md)

普通 I-PDU 的[临时发送 ID](com-explicit-send.zh-CN.md#验收契约)已通过 TRG-16。
META-01 至 META-29 覆盖配置、诊断、持久发送和[接收](../tests/acceptance/test_com_rx_timeout.c)，
包括组快照和 CAN FD 回环。使用[缓存式 TP](com-tp.zh-CN.md) 时，
Com 保存 N-SDU 地址元组，CanTp 由此生成帧 ID 和反向流控（FC）地址。

## 接口

[AUTOSAR CP R26-11 COM §8.3.3.9～16][api] 在 `Com.h` 定义八个可重入服务，
返回 `uint8`。接收同步，发送异步。新接口在对应信号或组接口的参数末尾追加
`uint8 *MetaDataPtr`（接收）或 `const uint8 *MetaDataPtr`（发送）。
保留现有 C99 接口签名。

| 服务 | ID | SWS_Com |
| --- | --- | --- |
| Com_ReceiveSignalWithMetaData | 0x49 | 91005 |
| Com_ReceiveDynSignalWithMetaData | 0x4A | 91006 |
| Com_ReceiveSignalGroupWithMetaData | 0x4B | 91007 |
| Com_ReceiveSignalGroupArrayWithMetaData | 0x4C | 91008 |
| Com_SendSignalWithMetaData | 0x4D | 91009 |
| Com_SendDynSignalWithMetaData | 0x4E | 91010 |
| Com_SendSignalGroupWithMetaData | 0x4F | 91011 |
| Com_SendSignalGroupArrayWithMetaData | 0x50 | 91012 |

调用方存储仅借用至返回。元数据指针须非空，按配置长度提供可读或可写空间，输出区互不重叠。
修改状态前校验句柄、访问方式和指针。开启 DET 时按实际服务 ID 报错，关闭后仍拒绝非法调用。
成功返回 `E_OK`。发送成功表示已接受更新，不保证总线交付。

固定路由无元数据槽时，主机拒绝上述八个服务，不改变状态和任何输出（含 `Length`）。
开启 DET 时报告 `COM_E_PARAM` 并终止，关闭时返回 `COM_SERVICE_NOT_AVAILABLE`。
`Com_TriggerIPDUSendWithMetaData` 在固定路由上仍忽略非空元数据。

动态发送使用 `uint32 Length`，超长返回 `E_NOT_OK`，数据和元数据均不更新。
动态接收使用 `uint32 *Length`，容量不足时仅回填所需长度，返回 `E_NOT_OK`，停组时也一样。
`COM_BUSY` 留给 TP 缓冲区锁定场景。本阶段不含 [Large Data Path][large]。

## 发送

按 [§7.8、SWS_Com_00887][meta]，同一 I-PDU 共享最近一次用户提供的元数据。
初始采用配置默认值。有效的信号或整组提交在 `TxIPdu` 内同时更新载荷和持久元数据。
普通单信号写入和单信号无效化保留元数据。元数据变化本身不触发发送或改变 TMS。
持久值仅保存在 RAM。

- 普通主动请求使用提交时采样的持久 ID。只有 `Com_TriggerIPDUSendWithMetaData`
  提供本次发送及其重试的临时值。MDT 等待期间，最后受理的主动请求决定使用当前值还是临时值。
- 按[主机时序契约](com-tx-timing.zh-CN.md)，在超时通知前冻结本拍主动请求和临时覆盖值。
  通知后，首次发送和[重试][retry]均在各自提交前于 `TxIPdu` 内同时读取载荷、长度和持久 ID。
  临时覆盖值仍优先。回调中的新主动请求留到后续拍。
- 合并发送仅当次使用临时值，后续独立的 N-Times 重复发送使用当前值。
  切换模式保留主动请求。接受、最终拒绝、取消或超时使对应临时值失效。
  确认和 Bus-off 保留持久值。重试本身不延长监控期限，也不增加重复发送次数。

## 接收

[CanIf][canrx] 在过滤和长度检查通过后提供邮箱实际收到的编码 ID。
LSduR 和 PduR 同步借用描述符，Com 返回前复制元数据。
缺少必需项时拒绝整帧，不改数据、通知或计时器。

[接收回调](com-callouts.zh-CN.md)否决整帧时，已发布和待发布的 ID 均保持不变。
通过后按 [SWS_Com_00888][meta] 逐 I-PDU 保存元数据。
主机在通知前于 `RxSignal` 内按[立即或延迟接收](rx-contract.zh-CN.md)发布元数据和数据。
延迟接收单独暂存最新有效帧的 ID，下一接收拍才发布，即使所有信号均被过滤。

一次读取同时取得信号和已发布 ID。更新位清零、字段不完整或过滤未通过时，
保留的旧值可能与同一 I-PDU 最近收到的 CAN ID 一同返回。无效值处理遵循相同规则。
接收超时可以替换数据，保留最近的 ID。

## 信号组与生命周期

主机按以下约定将[影子缓冲区][shadow]和[数组访问][array]规则扩展到元数据。

- 组成员写入先暂存到影子缓冲区。普通整组发送同时提交数据和暂存的元数据，再清除暂存选择。
  成员多次提供元数据时取最后一次，整组调用显式提供的元数据优先。
  [整组无效化][invalidate]按普通整组发送提交。若所有成员均未配置无效值，保留暂存 ID。
- 两种整组接收调用均原子刷新影子数据和 ID，成员读取沿用该快照直到下次刷新。
  数组组一次传递含空隙的整段字节及独立元数据，无影子缓冲区，禁止单独访问成员。
- 按 [SWS_Com_00893][init]，初始化或以 `Initialize=TRUE` 激活时恢复接收默认值。
  主机此时也重置发送元数据和影子缓冲区。保留式重启沿用已提交值和影子值。
  增加所属活动组不改变已活动的 I-PDU。
- [最后一个所属组停止](com-groups.zh-CN.md)时取消请求、丢弃未发布接收数据。
  停组期间忽略来帧，读取返回保留值或初值，有效写入仅更新缓冲区。
  读写均返回 `COM_SERVICE_NOT_AVAILABLE`，主动触发返回 `E_NOT_OK`。

## 验收契约

[主动发送测试](../tests/acceptance/test_com_trigger.c)覆盖共享 ID、重复发送和回调快照。
[MDT 测试](../tests/acceptance/test_com_mdt.c)覆盖延迟选择、恢复和两种组访问方式。

持久值 A、C 和临时值 B 均区别于默认 ID。核对 PduR 提交、驱动帧、诊断和回调读取结果。
涉及 Retry 的场景覆盖开关两侧。META-24 发送含一字节前缀的 9 字节载荷，
FD 填充后接收动态部分为 11 字节。四字节元数据不计入 `SduLength`。

| 用例 | 预期 |
| --- | --- |
| META-01 | 关闭功能后裁掉接口和存储，固定 ID 仍可用。 |
| META-02 | 仅收、仅发及双向配置通过，未使用方向可为零。 |
| META-03 | 拒绝槽位、默认项、类型、顺序及开关不一致。 |
| META-04 | 收发均拒绝未初始化、非法句柄、空指针和无元数据槽的调用。 |
| META-05 | 首次持久写入替换默认值，返回后立即复用输入。 |
| META-06 | 普通单信号写入和单信号无效化保留最近的持久 ID。 |
| META-07 | 两个信号共享 ID，最后一次有效写入生效。 |
| META-08 | 持久值 A 上临时发送 B，下一次普通触发仍发 A。 |
| META-09 | MDT 内替换 B，或由普通触发撤销临时选择。 |
| META-10 | B 与 MIXED 合并只计一次，后续重复使用 A。 |
| META-11 | 通知更新后首次发送和重试用 C，有临时覆盖时用 B。 |
| META-12 | 切到 NONE、超时、同步确认及 Bus-off 后均保留 A。 |
| META-13 | 周期发送看不到未提交的组数据和 ID。 |
| META-14 | 普通整组发送和整组无效化均将暂存的 C 转为持久值，清除暂存。 |
| META-15 | 新帧到达后，刷新前影子数据和 ID 不变。 |
| META-16 | 数组组收发保留空隙，拒绝影子和成员访问。 |
| META-17 | 首帧前四种接收接口均读到默认值。 |
| META-18 | 首个立即回调可读同帧后续字段和 ID，返回后可复用输入。 |
| META-19 | 延迟接收两帧，回调前发布最后一个 ID。 |
| META-20 | 短帧、更新位、无效值和过滤不阻止有效帧更新 ID。 |
| META-21 | 超时、共享组停止和保留式重启均保留 ID，初始化时复位。 |
| META-22 | 掩码及范围过滤交付实际 11 位和 29 位 ID。 |
| META-23 | 经典 CAN、短 FD 和 64 字节 FD 均保留格式位。 |
| META-24 | FD 9 补到 12 字节，容量不足仅改长度，哨兵不变。 |
| META-25 | 停组取消排队的临时覆盖，重启后保留 FD ID 和数据字节，或恢复经典 CAN 默认值。 |
| META-26 | 在两种总线上核对 TP 临时覆盖、重启后的持久地址及默认值。 |
| META-27 | 拒绝 TP 类型和顺序错误、缺失默认值及无法编码的发送地址。 |
| META-28 | 增量构建验证开关默认值、零槽位和接口选择。 |
| META-29 | 在两种总线上区分两个 TP 槽，保留完整接收初值，初始化时拒绝大于 255 的发送地址。 |

- META-04 开启 DET 核对服务 ID，关闭时核对输出不变。
- META-11 在首次发送或重试前，由另一 I-PDU 的超时通知将持久 A 更新为 C。
  分别核对 9→5 和 64→5 字节，发送回调和 PduR 均看到新载荷及所选 ID，短帧保留 FD 标志。
  临时 B 仅覆盖当次请求及其重试，后续普通请求用 C。关闭 Retry 时拒绝后不重试。
- META-14 还需验证整组显式 ID 优先且清除暂存的 C。未配置无效值时拒绝整组无效化，保留暂存的 C。
- [META-25](../tests/acceptance/test_com_trigger.c) 以两种 Retry 设置验证 Command。
  保留式重启后的普通触发使用 `0x40000252` 和字节 `0xA3`。再次排队覆盖后停组，
  停组期间拒绝触发。初始化重启后的第一拍空闲，下次普通触发恢复 `0x421` 和 `0x7E`。
- [META-26](../tests/integration/cantp/stack/test_stack.c) 覆盖 Normal Fixed（四字节）
  和 Mixed 29（五字节）。派发前复用临时缓冲区，依次核对首帧、反向 FC、最后一个连续帧、
  发送确认和接收结果。停组后仍可读到最近的地址。保留式重启时接收端保留该地址，
  发送端使用持久地址元组。另测单次覆盖后直接普通发送，并分别只对一个方向做初始化重启。
  每次均核对另一方向的值保持不变。
- [META-27](../tests/integration/cantp/cross.cmake) 在 Linux Generic 构建中验证原生表检查器。
  [META-28](../tests/integration/tp_routes.cmake) 保持内嵌原生检查器为零槽，仅在 Generic
  目标端把接收或发送槽数改为非零。分别使用常量、仅预处理为非零和仅 C 求值为非零的表达式。
  每组错误须连续两次被拒绝。恢复头文件并保留旧时间戳后，比对六个配置对象。
  接口开启、槽数为零且 DET 关闭时，[固定 ID 测试](../tests/integration/routes/test_routes.c)
  在四种 NORMAL 方向组合下验证信号元数据访问被拒且调用方数据与地址不变。
  传空指针触发时不发帧，传非空临时地址时保持固定 ID。
  数组接口关闭时，Linux 检查原生静态库中的六个信号与信号组服务及元数据主动发送接口。
  普通主动发送接口始终可用。
- [META-29](../tests/integration/cantp/stack/test_stack.c) 分别为 Normal Fixed 和
  Mixed 29 配置不同的默认值。收帧前读取本地 16 位地址对 `0x0111/0x0222` 或
  `0x11/0x22` 加扩展字节 `0x43`。发送组初始化重启后的首次普通发送使用
  `255/0` 或 `1/2` 加扩展字节 `3`。核对反向 FC 及回环后另一接收槽的值。
  在一路写入持久地址并临时覆盖一次。两组均不重启，先触发另一路使用自己的默认值，
  再触发原路使用持久地址。核对每次反向 FC 和两路接收地址，并在经典 CAN 与 CAN FD
  之间交换路由角色。
  [直接初始化用例](../tests/integration/cantp/CMakeLists.txt)分别置位发送源地址和目标地址的高字节。
  开启 DET 时上报 `COM_E_INIT_FAILED`，关闭时 Com 保持未初始化，读取不改变输出。
  [Generic 构建](../tests/integration/cantp/cross.cmake)每次只修改一个接收或发送槽。
  分别删除默认值、互换地址项、用 `CAN_ID_32` 替换 Normal Fixed 地址对或移除
  Mixed 29 地址扩展。每次回退时间戳的修改都要连续拒绝两次。逐次修复后，比对原生检查器、
  通道推导工具和 Generic 配置对象各自的原始哈希。
  [位宽检查](../tests/unit/Com/tptx/test_tp_tx.c)在长度 0～5 下分别遍历两个位置的全部
  16 位取值。有元数据时只接受长度为 1、2、4、5 的合法布局，仅发送的 16 位地址项限值为 255。

[retry]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=38
[invalidate]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=104
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=97
[large]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=62
[meta]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=67
[init]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=68
[shadow]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=54
[array]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=56
[canrx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=47
