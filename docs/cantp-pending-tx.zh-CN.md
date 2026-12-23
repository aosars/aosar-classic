# CanTp 待发送队列

[English](cantp-pending-tx.md) | 简体中文 |
[CanTp](cantp.zh-CN.md) | [配置](bsw-configuration.zh-CN.md#cantp) |
[需求覆盖](bsw-requirements.zh-CN.md#cantp)

默认在发送通道忙时拒绝新请求（00123、00389）。
[AUTOSAR CP R26-11 第 7.2.3 节][queue]允许实现决定顺序。
开启排队后，每个发送通道按先进先出顺序（FIFO）处理请求。

## 受理与所有权

- 开启支持后，通道忙时将该通道上其他 N-SDU 的合法请求置为待发（00384、00387），
  立即返回 `E_OK`（00388）。通道空闲但帧槽忙时仍拒绝。仅 CanIf 邮箱忙不触发排队。
- 拒绝在途 ID（[00206][api]）。AOSAR 也拒绝重复待发 ID，即使地址不同也保留原请求。
  受理前校验长度、功能寻址单帧上限及必需地址。
- 按[地址布局](bsw-configuration.zh-CN.md#cantp)保存完整长度、解析出的 CAN ID
  和地址前缀（00385）。不得覆盖活动地址、保留调用方指针或复制载荷（00298、00299）。
  待发期间不占帧槽，不参与 FC 匹配。
- 受理时冻结 [Com 快照](com-tp.zh-CN.md#发送)，按 TRANSMIT 策略清位。
  出队不重复执行发送回调、不触发 Com Retry、不重启 MDT。
  只有具备资格的整包成功确认才能按 CONFIRMATION 清位、重载 MDT 或计入 N-Times。

## 调度与取消

通道释放时，原子地将队首移出并交给该通道（00386）。在诊断和完成钩子前预留通道。
通知原发送方后，在首个安全时机启动仍有效的请求，不递归调度，无须上层重新提交。
同步确认后等下层调用返回再继续。异步确认后在下一次主函数调用时提交，
避免同一确认句柄重入（00215）。数据帧和流控帧确认的通知返回前，
其他通道也不得复用该句柄。不同句柄互不影响。
重置 SN、BS 和 STmin。通过 `PduR_CanTpCopyTxData` 取数，retry 传空指针。
此时下层拒绝则整包失败（00343），不重新入队。

AOSAR 在获得通道后、首次取数前启动 N_Cs（[00167][copy]）。
原请求的回调返回后，直至首次取数前，每拍优先处理同一句柄上 N_Br 的最后一次容量查询。
WAIT 确认后重启的 N_Br 只有一拍时也遵循此顺序。无论先处理哪个通道，后继请求都保留通道。
若句柄可用且没有待处理的最后一次查询，N_Cs 最后一拍仍允许首次取数。
查询已取消、N_Br 尚有余量或句柄不同时无需为此推迟取数。
等待通道不消耗协议计时。等待共享帧槽与 BUSY 重试共用一份 N_Cs 预算。
后续沿用[帧计时规则](cantp.zh-CN.md#计时与诊断)。
N_As 到期后的迟到确认只释放旧帧槽（00075、00248）。

[Com 发送监控](com-tp.zh-CN.md#监控与停组)覆盖排队时间。连续 WAIT 可能无限期占用通道。
AOSAR 将待发请求纳入[取消范围][cancel]（00254～00256）。
启用 CanTpTc 时，只移除指定 ID，按其回调句柄调用一次
`PduR_CanTpTxConfirmation` 报告 `E_NOT_OK`，取消服务返回 `E_OK`。
无须取消下层帧。仅超时不能释放 Com 快照。计划关闭前先排空请求。

## 验收契约

覆盖 DET 开关两侧。[Com 回环][loop]核对快照、重试和截止时间，
[可控替身](../tests/integration/cantp/test_pending.c)核对顺序、计时和重入。
取消被拒时，结合 PTX-12 和 [TP-30](../tests/unit/Com/tptx/test_tp_tx.c)
核对请求和快照的保留。

- **PTX-01** 核对默认关闭、开关两值、非法表达式、容量不足拒绝，以及关闭或纯接收时无队列存储。
- **PTX-02** 关闭排队后复验 [test_retry][loop]。通道忙返回 `E_NOT_OK`。
  Com 重试发送 88 字节，保留原截止时间。
- **PTX-03** A 等待 FC 时受理 B，返回 `E_OK`。通道释放前 B 不取数、不发帧、无确认。
  释放后 B 无须重新提交即可启动。
- **PTX-04** 按 ID 降序提交同通道全部不同请求，逐一核对 FIFO 顺序，随后复用所有行。
- **PTX-05** 用 WAIT 阻塞一个通道。另一通道使用独立帧完成发送，原通道接收不受影响。
- **PTX-06** 更换地址后重复提交活动和待发 ID。返回 `E_NOT_OK`，顺序不变，
  每个已受理 ID 只有一次结束通知。
- **PTX-07** 通道忙时直接调用 `CanTp_Transmit`。拒绝零长度、超长和地址超过 255 的请求。
  DET 关闭和开启时均拒绝功能寻址多帧并报告 `CANTP_E_INVALID_TATYPE`（0x49/0x90，00093）。
  缺少必需元数据时，开启 DET 在独立主机进程中核对 `CANTP_E_PARAM_POINTER`
  （0x49/0x03）和进程终止，关闭 DET 则拒绝且不报开发错误。
  凡拒绝后能返回的调用，均须返回 `E_NOT_OK` 并保留队列。
- **PTX-08** FD 占用通道时主动触发 Mixed 29。释放前将 64 字节尾部改为 80 字节。
  仍发原始 8 + 64 字节。[发送回调](com-callouts.zh-CN.md#发送)共两次，
  主动发送入口和提交 PduR 前各一次，出队和分段不追加调用。核对 MDT 和 CONFIRMATION 清位。
  在通道 1 让 Normal Fixed 排队，核对 TRANSMIT 清位。交换顺序让 12 字节定长 SDU 排队，
  N-Times 应累计三次成功，出队不计数。
- **PTX-09** 对每种通用寻址布局复用调用方元数据缓冲区。
  核对保存的 ID、前缀和反向 FC 地址，忽略无关 FC。
- **PTX-10** 交替发送经典 CAN 和 CAN FD。分别在 7/8 和 62/63 字节核对 SF/FF，
  有地址前缀时各减一。核对 DLC、填充，容量足够时验证 4095/4096 字节 FF 边界。
- **PTX-11** 同通道配置四个发送 ID，分别取消队首、队中、队尾和唯一待发项。
  活动发送和剩余顺序不变，通过与请求 ID 不同的回调句柄收到一次失败通知。
- **PTX-12** 禁止取消时返回 `E_NOT_OK`，保留请求且不通知。另测成功取消后在空闲时重复取消，
  返回 `E_NOT_OK`，报告 `CANTP_E_OPER_NOT_SUPPORTED`，无第二次确认。
- **PTX-13** A 成功、失败或取消后，B 均只启动一次。让 LSduR 拒绝 B，
  验证 B 失败后启动 C，不触发 Com Retry。
- **PTX-14** FD 持续等待 FC，Mixed 29 在 Com 第六拍超时，取消成功只移除 Mixed 29。
  另测第四拍后释放 FD，确认 Mixed 29 的 FF 后不发 FC，Com 仍应在第六拍超时。
  未取消则保持快照至结束。
  另测 B 在 A 后排队时停止并重启发送组，在释放 A 前提交新请求 C。
  清理旧会话时，B 首次取数返回 `BUFREQ_E_NOT_OK`，不得发帧。
  B 只收到一次 `E_NOT_OK` 确认（00087），随后启动 C（00386）。
  复用 B 的 ID，在总线上核对新载荷。
- **PTX-15** 等待通道超过 N_Cs，获得通道时才开始完整的 N_Cs 计时。
  分别核对 N_As 和 N_Bs 边界。同拍取消不能覆盖已锁定的超时。
- **PTX-16** 跨通道共享帧，并与接收侧 FC 竞争。通道空闲但帧槽忙时拒绝新请求。
  另测 B 出队时 N_Cs 为三拍。第一拍帧槽仍忙，第二拍获得帧槽，首次取数返回
  `BUFREQ_E_BUSY`。第三拍不得重试，须各报告一次 `CANTP_E_CANTPNCS_TIMEOUT_OCCURRED`
  和 `CANTP_E_TX_COM`，向 B 确认一次 `E_NOT_OK` 并启动 C。
  两种总线均交换通道顺序验证 B 的 BUSY 取数到期时，接收同拍需用同一句柄发 CTS 或 WAIT。
  确认 FC 后，在 C 唯一的 N_Cs 拍内发送 C。若发送 WAIT，先恢复容量再完成接收。
  另测 WAIT 确认后立即恢复容量，重启的 N_Br 只有一拍。优先发送 CTS。
  若 N_Cs 有三拍，确认 CTS 后发送 C。若只有一拍，C 不取数且只失败一次，接收仍须完成。
  另测不确认 CTS，C 未取数即超时。改用不同句柄或 N_Br 多一拍时，C 应立即提交。
  在 B 的结果回调中先取消 C 再取消接收，D 应在两层回调均返回后当拍提交。
  另测 N_As 到期后的迟到确认不得结束新会话。
- **PTX-17** B 等待时从 A 的钩子提交 C，B 仍优先。另测钩子内取消 B，仅 C 可以启动。
  同步确认时验证无递归、无重复通知、无提前扣拍。
  同一句柄从异步确认切到同步确认。在数据帧确认或流控帧失败通知中，
  取消另一通道的在途发送。后继请求复用同一句柄时须等到下一拍，
  使用不同句柄时可同步确认。两种通知都在回调返回前核对这两种句柄的结果。
  N_Cs 为一拍时，下一拍允许取数一次，BUSY 不重试。
- **PTX-18** 预置待发请求，关闭和有效重初始化均清队且不通知 PduR。核对重复初始化的 DET。
  关闭 DET 时无效重初始化保留原顺序。复位后不发送旧请求。
- **PTX-19** 两种总线上均关闭在途和待发 ID 的 CanTpTc。在 FF、等待 FC、CF、
  STmin、出队及等待 SF 确认期间拒绝取消和重复请求。第三个 ID 启用 Tc，
  等前一请求发出后再取消第三个请求。
  核对取数次数、先进先出顺序和每个请求唯一的结果。在 N_Cs、N_As、N_Bs 到期前
  一拍重复验证拒绝。FF 确认前的 CTS、WAIT 和 OVFLW 均无效。在 N_As 最后一拍
  再注入 WAIT，核对 FF 仍按原期限超时。
- **PTX-20** 两种总线均在 A 的 SF 取数期间提交 B（00212）。在确认前取消 A，
  从 A 的结果回调提交 C 并取消刚出队的 B（00246）。两次取消期间都不得为 B 取数。
  A 的迟到确认释放帧槽后由 C 发送。核对 A、B 各失败一次，C 成功一次。
  PTX-17 另在回调内核对仅不同帧句柄可同步确认（00215）。

[queue]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=26
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=52
[copy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[cancel]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=54
[loop]: ../tests/integration/cantp/stack/test_stack.c

<!-- SPDX-License-Identifier: Apache-2.0 -->
