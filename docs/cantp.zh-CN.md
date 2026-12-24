# CanTp 分段收发与流控

[English](cantp.md) | 简体中文 |
[寻址](cantp-addressing.zh-CN.md) | [配置](bsw-configuration.zh-CN.md#cantp) |
[需求覆盖](bsw-requirements.zh-CN.md#cantp)

[CanTp 接口](../bsw/communication/CanTp/include/CanTp.h) 对照 AUTOSAR CP R26-11。
配置传输层路由后，[Com TP](com-tp.zh-CN.md) 经 PduR 接入经典 CAN 或 CAN FD。
[CanTp][sws] 遵循 ISO 15765-2，规范明确排除的要求除外（00033）。

## 生命周期

启用 CanTp 后，即使没有传输表也保留五个路由入口。单向配置裁掉缺失方向的
N-SDU 状态机，保留两个帧回调用于反向流控（00076、00078）。
先检查初始化状态，再检查句柄。开发错误在开启 DET 时终止主机，关闭时拒绝调用且
不改变状态。取消有效但空闲的 N-SDU 始终上报 `CANTP_E_OPER_NOT_SUPPORTED`
并返回 `E_NOT_OK`（00254、00260）。

主机所有调用在同一任务串行执行。允许重入的接口可按不同 ID 同步嵌套，
不支持并发任务或直接从 ISR 调用。`CanTp_Init` 接收已校验的配置。
再次初始化前须排空下层确认并关闭模块（SWS_BSW_00231）。
关闭时静默释放配置（00030、00202）。关闭期间主函数直接返回。
开启后每次按 `PeriodUs` 独立递减活动通道的收发计时，最小为零（00122）。

[ADR-29](cantp-addressing.zh-CN.md#验收契约)在任何连接复位前检查路由句柄重复。
关闭 DET 时，拒绝换表后保留活动配置、参数、计时器和队列。
用有效配置重复初始化时，先清空全部连接并回到空闲（00111、00273）。
关闭 DET 时正常返回，开启时上报后终止主机。CanTp 00293 未分配重复初始化错误值，
由 AOSAR 依据 SWS_BSW_00264 和 SWS_BSW_00073 补充。

| 开发错误 | 值 | 触发条件 |
| --- | --- | --- |
| `CANTP_E_INIT_FAILED` | 0x04 | 配置无效，优先检查 |
| `CANTP_E_ALREADY_INITIALIZED` | 0x21 | 有效配置重复初始化，复位后报告 |
| `CANTP_E_UNINIT` | 0x20 | 关闭状态下调用路由入口或关闭服务 |
| `CANTP_E_INVALID_TX_ID` | 0x30 | 发送 N-SDU 或确认句柄无效 |
| `CANTP_E_INVALID_RX_ID` | 0x40 | 接收 N-SDU 或指示句柄无效 |

[生命周期测试](../tests/unit/CanTp/test_lifecycle.c)直接设置计时状态。
[帧测试](../tests/integration/cantp/test_frames.c)接入 Com 替身、两层路由、CanIf 与主机邮箱。
取数 BUSY 时在 N_Cs 到期前每拍重试一次，提交时启动 N_As。完成回调中新建的请求
从下一拍开始计时。计划下线前须排空已提交帧。

## 接收参数

`CanTp_ChangeParameter` 和 `CanTp_ReadParameter` 使用本地 Rx N-SDU ID。
`CanTp_CancelReceive` 也使用该 ID。[ADR-28 回环](cantp-addressing.zh-CN.md#验收契约)
用 ID 65535 选中第 5 条路由。关闭 DET 时，误传回调索引 4 不得中止接收。
ADR-46 将同一路由的接收 ID 改为 65534，发送 ID 保持 65535。仅 65534
可访问该路由的 BS。即使发送仍在等待下一个 CTS，取消接收也会解除参数锁定。
取消发送时，正在接收的 N-SDU 仍保持锁定。
[ADR-47](cantp-addressing.zh-CN.md#验收契约) 验证下一次接收的 CTS 字段
和实际分块边界均采用更新后的 BS。
若最后一帧 CF 恰好结束一个块，接收完成后无需再发 CTS。最后一帧的 N_Cr
启动后，取消请求必须被拒绝，BS 保持锁定直至接收结束（ADR-48）。
若授权最后一帧的 CTS 仍待确认，则可以取消接收。迟到的确认不得覆盖
取消后设置的 BS，也不得重新启动接收。同一 N-SDU 的下一条通用连接
按更新后的 BS 授权和分块（ADR-49）。

按 ECUC_CanTp_00299 和 00300 独立启用参数修改和读取。读取开关采用 00300，
尽管 §8.3.7 正文重复了修改开关。仅开放读取时返回配置值。
启用修改时每条接收路由各保存一对参数。未绑定路由的独立构建以
`CANTP_CHANNEL_CAPACITY` 限制接收表行数。

BS 为 0～255。STmin 使用线上编码 0x00～0x7F 或 0xF1～0xF9，
沿用[静态配置](bsw-configuration.zh-CN.md#cantp)的 N_Cr 限制。
接收期间可读，修改同一 N-SDU 立即返回 `E_NOT_OK`，不报 DET。
同地址有效首帧（FF）重启时，旧会话通知 PduR 和 Det 期间也不能修改该行。
新值用于该行后续所有地址的接收，重新初始化恢复默认值。
错误请求保留参数和输出，开启 DET 时报告开发错误并停止。

## 路由与所有权

- PduR 将一个 N-SDU 路由到一个上层模块。转发[五个 TP 回调][com]时使用被调方句柄，
  透传长度、容量和结果。Com 持有接收缓冲区和发送快照，路由层和 CanTp 不再缓存整包。
  单帧也走 TP 回调，禁止逐帧调用 Com_TriggerTransmit。
- [LSduR][ls] 在 CanTp 和 CanIf 之间路由数据帧与反向流控帧（FC）。
  `LSduR_CanTpTransmit` 返回 CanIf 的结果。`CanTp_RxIndication` 和
  `CanTp_TxConfirmation` 逐帧处理。外调前预留帧，返回后复核归属。
  同步确认不得重复推进状态或递归发完剩余帧。
  取数中取消并重提同一 ID 时，待旧取数返回后再为新请求取数，队列开关两侧均适用（00256）。
- 每通道独立维护收发状态。拒绝重复提交在途 N-SDU。
  发送通道忙时默认拒绝新请求（00123、00389）。
  启用[待发送队列](cantp-pending-tx.zh-CN.md)后，其他 N-SDU 按 FIFO
  顺序发送（00384～00388）。
  共享发送 N-PDU 按确认串行复用，N_As 超时后也要等原确认（00075、00248）。
  迟到确认只释放旧帧。关停前排空会话，Shutdown 关闭连接且不通知 Com（00200、00202）。

## 接收

RX_DL 取首帧实际 CAN 数据长度，最小为 8。复制前检查寻址、协议控制信息（PCI）、
长度和填充。[StartOfReception][rx] 提供单帧或首帧（SF/FF）的载荷预览及地址。
合法单帧即使超过上层缓冲区容量也交由上层判断（00079、00353）。
未配置反向 FC 的物理路由只能完成单帧，但仍向上层提交合法 FF（00079）。
NOT_OK 时直接结束。OVFL 时报告 `CANTP_E_COM`，不通知上层结束。
OK 时用 E_NOT_OK 释放一次上层授权并报告同一错误。均不复制首段或等待 FC。
单帧路由无需配置 N_Br 和 N_Ar，也不启动 N_Br。
受理后每段载荷仅通过 CopyRxData 复制一次，排除地址、PCI 和填充。

- NOT_OK 时不发 FC。OVFL 时仅对有 FC 路由的 FF 回复 OVFLW。两种拒绝均不启动上层会话。
  已受理却容不下首段时，以失败结束。
- 容得下下一块才发 FC(CTS)。一次接收内保持 BS 和 STmin 一致。
  BS 只计连续帧（CF），零表示放行全部剩余 CF。复制前检查序号，仅在还有数据时继续流控。
  地址不符则忽略。序号错误立即中止，包括提前到达的短末帧。序号正确但 DLC 不符不能刷新 N_Cr。
- 每次受理的接收只结束一次。复制失败、序号错误、FC 发送失败或最终超时均返回 E_NOT_OK。
  先通知 PduR 再报告终止错误，诊断钩子可设置下次参数。
  仅完整接收成功才刷新 Com 共享接收监控。沿用[无效处理、延迟发布和更新位规则](com-tp.zh-CN.md#接收)。

## 发送

固定连接只读取长度，通用连接还从元数据复制地址（00299）。
每个 SF、FF、CF 均通过 [CopyTxData][tx] 取数，
重传指针为空。BUSY 在 N_Cs 内重试。复制出错、受理后下层拒绝、帧确认失败、溢出或
非法流控状态均终止发送并报告失败。只在等待 FC 时处理反向路由和地址均匹配的帧。

- 每次 CTS 更新 BS 和 STmin，BS 为零放行全部剩余 CF。WAIT 只重启 N_Bs，
  忽略其中的 BS 和 STmin。WFTmax 限制接收端发出的 WAIT。
- 首个 CF 可在 CTS 到达后立即发送。后续间隔从上一 CF 确认时算起，计入跨块和
  WAIT 等待时间。收到保留的 STmin 编码后，本次 SDU 余下间隔均按 127 ms 处理。
- 串行主机在调度拍边界交付确认，间隔向上取整到整拍。异步移植须度量实际时间或
  排除首个不完整周期。确认回调中不递归发送后续 CF。
- 收到 CTS 或块内上一 CF 确认时启动 N_Cs（ISO 15765-2:2024 表 22）。
  剩余间隔、等待共享帧句柄和取数共用该期限。最后一拍仅在满足 STmin 时允许首次尝试，
  首次取数中仍可取消该帧。间隔未满、句柄或取数仍忙则当拍失败，到期不再重试。
  取数忙不消耗序号或块额度。

仅 SF 或最后一个 CF 成功才完成整包。中间确认不得清除 Com 更新位、重载 MDT 或抵扣
N-Times。Com Retry 只处理请求被立即拒绝的情况。WAIT 和 BUSY 期间保持
[快照和原截止时间][dm]。取消成功产生一次失败确认，允许同步返回。
每条 Tx N-SDU 静态配置 CanTpTc（00242、ECUC 00282）。启用时取消在途传输（00243）。
关闭时，取消在途或待发请求返回 E_NOT_OK，保留原期限、数据及队列位置，不产生确认。
对空闲句柄请求取消返回 E_NOT_OK（00254）。
SF 接收中或末 CF 已启动 N_Cr 时拒绝取消接收。取消成功则失败指示一次（00262、00263）。

## 计时与诊断

`CanTp_MainFunction` 处理六类期限和 STmin（00164）。协议计时与 Com 监控独立验证。

| 计时器 | 启动或重启 | 到期 |
| --- | --- | --- |
| N_As | 提交 SF、FF 或 CF | 发送失败，保留帧句柄 |
| N_Ar | 提交 FC | 活动接收失败 |
| N_Bs | FF 或非末块确认、收到 WAIT | 发送失败 |
| N_Br | FF、非末块结束或未达上限的 WAIT 确认 | WAIT 或中止 |
| N_Cs | 开始发送 SDU、收到 CTS 或块内 CF 确认 | 仍受阻则发送失败 |
| N_Cr | CTS 确认或块内收到非末 CF | 接收失败 |

调度拍将 N_Bs 或 N_Cr 减至零后，即使同步钩子送入 FC 或 CF 也应分别忽略。
N_As 到期后迟到的数据帧确认、N_Ar 到期后迟到的 CTS 或 WAIT 确认只释放帧句柄。
CanTp 仍需上报 OVFLW 发送成功（00370）。N_Ar 或 N_Cr 到期后拒绝取消接收。
N_As、N_Bs 或 N_Cs 到期后，取消发送返回 `E_NOT_OK`，由主函数保留超时诊断
并仅通知一次发送失败。等待 STmin 时，N_Cs 尚未到期则允许取消。
无帧元数据的同地址重启（00124）先以失败结束旧接收，再申请新接收。
已受理的接收在上报 N_Ar 或 N_Cr 前先通知 PduR，使超时钩子能复用 Com 缓冲区。
OVFLW 没有上层授权（SWS_Com_00818）。其 N_Ar 到期报告计时错误和 RX_COM，
即使同地址的新 FF 已取得缓冲区，也不通知 PduR。
主函数只报告一次旧超时，不影响新接收（00311、00313、00362、00366）。
在 ADR-50 夹具中，第三个 CTS 发出一拍后收到确认，此时启动完整的七拍
N_Cr。等待确认的一拍仅计入两拍的 N_Ar。
ADR-51 验证 N_Cr 启动六拍后仍能接收满载或仅带一个数据字节的末帧。
两种超时后都可为下一次接收修改 BS。N_Ar 超时后迟到的 CTS 确认不得覆盖新值。
ADR-52 让 CF4 与 CF5 相隔一拍，验证 N_Cr 重新起算。取消接收或 N_Ar 超时后，
旧 CTS 的成功或失败确认返回且控制器在线时，下一次接收即可复用该句柄，
无需再等一拍。
ADR-53 验证 CF5 后到期前一拍和到期当拍的行为。BS 为 3 时从 CF5 起算，
BS 为 1 时从下一次 CTS 确认起算，均在第七拍超时。旧 CTS 确认延迟一拍或十拍时，
在确认返回且控制器在线的同一拍注入下一条 FF。
ADR-54 覆盖 CF5 到达前一至六拍的全部间隔。无论还差一帧还是两帧，
未收到 CF6 时的超时边界相同。用例将旧 CTS 确认最多推迟 255 拍，
句柄仍须等到确认返回才能释放。
ADR-55 独立改变两段 CF 间隔。N_Cr 第六拍还差两帧时可取消，仅差一帧
时须拒绝取消。旧 CTS 迟到确认后，原地址和第二地址的首次接收均须采用
更新后的 BS。
ADR-56 在全部 36 组间隔下验证 CF6 后的 N_Cr 超时，并在经典 CAN 和
12 字节 CAN FD 上检查 OVFLW。旧 N_Ar 第一拍收到同地址新 FF，同拍
总线关闭只报告 CANTP_E_COM。第二拍到期后，失败确认不得追加错误，
仅成功确认追加 CANTP_E_FC_OVERFLOW_TRANSMITTED。三种情况下新接收
均只完成一次，交付自身载荷。

ADR-57 在经典 CAN 和 12 字节 CAN FD 上复用同一 OVFLW 路由。
从被拒绝的 FF 起算，当拍模拟总线关闭，或在第 12 拍（旧 N_Ar
到期十拍后）先收到新 FF，再返回旧发送的成功或失败确认。待确认写入
仍占用邮箱。若新 FF 在第零拍或第一拍到达且旧发送一直未确认，两拍的
N_Br 分别在第二拍或第三拍到期。先报 N_Ar 再报 N_Br，两者各跟一次
RX_COM。只有新 FF 取得了上层缓冲区，PduR 只收到一次失败通知。旧确认
返回后，当拍用不同的首字节重试，核对仅交付一次。

有反向 FC 的路由在 FF 或非末块结束时，调用上层前启动 [N_Br][br]（00166）。
每拍用零长度和空数据指针查询容量。
足够即发 CTS。到期仍不足时报告 N_Br 超时（00364）。WFTmax 为零时不发 WAIT，
以 E_NOT_OK 中止并报告 CANTP_E_RX_COM。否则发送 WAIT，在途时只监控 N_Ar（00311）。
AOSAR 按成功确认计数。未达上限才重启 N_Br（00341）。达到上限立即以 E_NOT_OK
结束接收并报告 CANTP_E_COM（00223、00229），即使在途时容量恢复也不再查询。
同一段的 BUSY 重试不延长 N_Cs。

[CanTpNbr][nbr] 是 N_Br 与 N_Ar 的合计预算。计入调度抖动后应满足
N_Br + N_Ar < 0.9 × N_Bs 和 N_Cs + N_As < 0.9 × N_Cr。

CTS 等待共享句柄期间，已受理的接收仍逐拍查询容量。最后一拍若该句柄的 BUSY 取数
也已到 N_Cs 期限，释放其预约，保留发送失败通知。先处理较早的 OVFLW，再发 CTS
或 WAIT。已提交的帧仍须等待确认。N_Br 到期时句柄仍忙则中止。
[出队的请求](cantp-pending-tx.zh-CN.md#调度与取消)在首次取数前为每次 N_Br 的最后一次查询
让出同一句柄，包括 WAIT 确认后重启的 N_Br。让行不重启 N_Cs。
上报超时后，发送 WAIT 前重新检查会话归属。提交时启动 N_Ar。
溢出时立即释放接收。每条待发 OVFLW 保留原 FF 的地址、BS、STmin 和 N_Br
截止时间（00318）。同句柄按拒收顺序回复，优先于新数据、CTS 和 WAIT。
不同句柄竞争同一邮箱时仍按通道顺序处理。
两拍之间再次拒收时，若句柄已释放，可先提交最早的回复并复用其位置。
判定 N_Br 超时前，在发送调度后复查受阻回复。
共享句柄的通道按同一队列排序，各有独立[配额](bsw-configuration.zh-CN.md#cantp)
（00122、00248）。本通道配额已满时，若另一通道最早的回复同步确认并释放句柄，
继续按 FIFO 顺序提交，直到腾出位置。下层拒绝、仍在等待确认或回调为该句柄
新增待发回复时停止。保留旧回复的期限，对无法入队的新回复报告
`CANTP_E_COM`。关闭时清空队列。缺少 FC 路由或待发位置时，主机无法保证
00318 要求的回复。
提交后 N_Ar 和迟到确认仅归该帧所有。

仅凭四位序号无法完全区分丢帧和乱序。诊断按模 16 的前向差值分类，1～7 记为丢帧，
8～15 记为乱序（含重复帧）。两种情况均中止接收（00314）。

[00352 错误表和 00361～00370][errors] 规定的运行时报告在关闭开发错误检查后仍保留。
00229 对超时中止的分类措辞与表格不一致，项目按表将 RX_COM 和 TX_COM 作为运行时错误。
其他协议错误导致中止时报告 CANTP_E_COM（00229）。分别核对诊断和单次结束通知。
独立的 IdsM 上报规则见[安全事件](cantp-security-events.zh-CN.md)。

## 验收契约

使用模拟 CAN 双向验证，覆盖 DET 开关两侧。检查总线字节、回调顺序和次数、诊断、
拒绝时输出不变及后续恢复。默认物理通信、普通寻址，帧数不计 FC。主机结果不证明 MCU 时序。

[回环测试](../tests/integration/cantp/stack/test_stack.c)将已确认的数据帧和 FC
经 CanIf 回送，两端均使用 Com、PduR、CanTp 和 LSduR。主机用总线字节数表示 DLC。
[单向测试](../tests/unit/CanTp/test_endpoints.c)核对进入 CanIf 前的长度。
可控替身注入 BUSY、容量变化和取消拒绝。参考主机运行 `cantp_stack` 和 `cantp_layout`。

### TP-33 经典 CAN

- 7、8、13、14 字节分别使用 SF、6+2、6+7、6+7+1。验证 12 字节定长数组和
  CF 序号从 15 回绕到 0。功能寻址只允许 SF，拒绝多帧请求及 FF，报告 INVALID_TATYPE。
- 验证两种缓冲区拒绝及首段容量不足。接收中收到无帧元数据且 N_AI 相同的新 SF/FF，
  先失败结束旧会话再重启。N_AI 不同或新帧带元数据时忽略（[00124、00337][restart]）。
  TP-07 单独验证 Com 层重复申请。

### TP-34 CAN FD

TX_DL 为 64 时，用 7、8 字节验证两种 SF 编码。62、63、64、125、126、520 字节
分别用 1、2、2、2、3、9 帧。两字节 PCI 的 FF 承载 62 字节，满 CF 承载 63 字节。
覆盖 TX_DL 取 8、12、16、20、24、32、48、64，帧内地址字节及足够容量下的
[4095、4096 字节 FF 头切换][pci]。复制前拒绝非法 PCI 及长度不符的非末 CF。

### TP-35 填充

TX_DL 为 64 时发送 72 字节。末 CF 含 PCI、十字节数据和一个配置的非零填充字节。
**进入 CanIf 前**检查长度 12，总线检查 DLC 9，Com 只收到 72 字节。关闭可选填充也要
覆盖各 FD 长度的[向上取整][pad]。开启填充时，短 SF、末 CF 和 FC 应补至八字节，
收到不足八字节的对应帧时报告 PADDING。短 SF 不开会话，短末 CF 立即失败结束接收，
等待中的短 FC 立即失败结束发送，均只结束一次（00345、00346、00349）。

在 LSduR 边界分别回环经典 CAN 的 Normal Fixed 和 CAN FD 的 Mixed 29。
分别验证短帧填充关闭和开启。开启时依次将 `PaddingByte` 设为 0x00 和 0xFF，逐字节核对 SF、
FC 和末 CF 的填充区（00059、ECUC 00298）。FD 帧实际使用十字节时，无论开关
如何均补至十二字节。回送前改写填充区，再核对载荷、地址和结束结果（00116）。

### TP-36 流控与恢复

- 用稀疏 ID 核对只读配置的非零默认值、非法输入及复位。
  同地址重启时，拒绝旧会话失败通知和诊断钩子改写该行，允许修改同通道其他行。
  经典 CAN 验证 BS 为零时的容量门槛，通用 FD 连接换地址后逐块核对 FC。
- 覆盖 CTS、WAIT、OVFLW、非法及非预期 FC，BS 取 0、1、2、255，含末帧恰好结束一块。
  用可控时钟从前一 CF 完成起测 STmin，覆盖 0、1、127 ms 和 100、900 µs。
  注入 CF 丢失、重复及乱序。下一次 CTS 确认前收到重复 CF 必须失败。
  验证 CTS 等待期间撤销容量、超时钩子取消接收，以及 OVFLW 待确认时接收新源地址的帧。
  两种总线均在 OVFLW 待提交期间交付新 SF，并修改 BS 和 STmin。核对原回复地址和参数、
  优先于跨通道新数据和 CTS 发送，以及到期后不为已拒绝的 FF 通知上层。
  分别在第二次拒收前后释放句柄，核对两条回复顺序，覆盖两个不同的混合 29 位地址。
  验证独立到期、N_Cs 与 N_Br 同拍到期及关闭清理。
  两种总线均让 BUSY 取数的 N_Cs 与 N_Br 同拍到期。当拍通知一次发送失败，
  发出 CTS 或 WAIT。WAIT 后恢复容量。确认 FC 前不得复用句柄，接收只成功结束一次。
  FD 排满八条后拒绝第九条，经典 CAN 独立发送。末条 FD 回复排队九拍后，
  N_Ar 仍计满十拍。到期及迟到确认均不通知上层。共享句柄释放一个通道的位置时，
  另一通道的配额不增加。核对 N_Br 最后一拍同步确认并发完余下回复。
  两种总线均将本通道两条回复排在另一通道的一条或两条回复之后。同步确认至
  本通道腾出一个位置，核对 BS 顺序和留给下一拍的两条回复。再分别验证
  延迟确认、下层拒绝和嵌套拒收的诊断。
  两种总线均在同地址新 FF 接收期间让旧 OVFLW 超时。迟到确认后，在 N_Br
  最后一拍发送 CTS，仅新 SDU 完成接收。迟到的失败确认只释放句柄，
  不重复报错，也不报告发送成功。
  前一通道释放句柄后，若 OVFLW 同步确认，后一通道仍可在同拍发送 CTS。
  同步确认期间新增的拒收，若无后续来帧，应等到下一拍再回复。
  让通道 0 的经典 CAN CTS 和通道 1 的 FD OVFLW 通过不同句柄竞争同一邮箱。
  应收完 8 字节，OVFLW 仅报告一次下层拒绝，后续不报 N_Ar 超时。
  按通道逆序拒收，两个取数占位同时释放时仍由通道 0 先发。共用同一句柄时，
  通道 1 的 OVFLW 同步确认后，通道 0 在最后一拍仍可发送 CTS 或为出队请求首次取数。
- STmin 为零时对比块内与 CTS 后的 N_Cs。两种总线均让 STmin 占三拍中的两拍，
  取数返回 BUSY，第三拍不得重试。核对 WAIT 后的共享句柄争用。N_Cs 先于 STmin
  到期时应拒绝取消。最后一拍提交后独立启动 N_As。通过同拍 N_Br 超时钩子分别注入
  WAIT、CTS 和末 CF 确认。迟到确认后同拍尝试取消，保留 N_Bs 和 N_As 到期结果。
- 在 N_As、N_Bs、N_Cs 到期时从 N_Cr 钩子取消发送。钩子内应无发送确认，
  返回后核对一次发送失败和两条发送诊断。到期前允许取消，包括等待 STmin 期间。
- STmin 为零、N_Cs 仅一拍时，在 CF2 首次取数中通过 PduR 取消。经典 CAN
  和 CAN FD 均应仅通知一次失败且不发出 CF2。
  改为三拍，在该次取数内重提同一 ID。新 SF 首次取数返回 BUSY，
  重试时只发送新数据并成功确认一次。
- 通过 N_Bs 钩子在 N_Ar 到期时交付 CTS 确认，或在 N_Cr 到期时送入末 CF。
  验证只失败一次、不复制迟到数据，复用同一路由并分别提前一拍交付可成功。
  OVFLW 与 CF 同拍超时时，拒绝取消，接受新 SF 并保留两项超时诊断。
- 在经典 CAN 和 CAN FD 上，从接收通道自身的 N_Ar、N_Cr 超时钩子送入同地址 SF。
  核对 Com 仅交付一次、读回新字节，并检查两项诊断和迟到的 CTS 确认。
- 分别验证六个计时器到期前和到期时的行为。用替身模拟 BUSY 后恢复或超时、
  够收 FF 却不够收下一块。核对 WFTmax 为 0、1、2、65535 时的查询和 WAIT 次数。
  确认前不得发 CTS。未达上限时从确认起算下一次 WAIT，达到上限立即失败，
  不再查询或重复报告 N_Br 超时。
  让 LSduR 拒绝发送 FC。N_As 到期后验证帧句柄直到旧确认到达才可复用。
- 覆盖全部[地址布局](bsw-configuration.zh-CN.md#cantp)。Normal Fixed 和 Mixed 29
  使用不同的 A、B 地址，数据 A → B，FC B → A。地址不符的 CF 或 FC 不得推进会话。
  双向逐字节核对元数据，Mixed 29 第五字节取非零值。拒绝截短布局及超出帧编码范围的地址。
- 交错使用共享发送帧的通道。同一接收帧句柄允许不同的 Extended 地址。
  拒绝有歧义的 FC 映射，以及无元数据的 Normal 接收帧跨通道共享。
- 接入 CanTp 后重验 TP-23～29、TP-31、32，覆盖同步确认、停组重启和 Bus-off。
  TP-30 在路由边界注入取消拒绝，验证 Com 仍锁定快照。真实 CanTp 路由启用取消且会话
  在途时应收到一次失败确认。核对空闲取消、接收取消边界和 Shutdown 静默清理。
  经典 CAN 和 CAN FD 各用 11 位及 29 位 ID 复验 SF 和 FF。

### TP-37 通道归属与异常帧

在经典 CAN 和 CAN FD 上用可控替身验证[表 1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=43)（00057）。

- 忽略未知 PCI 类型、无活动接收时的 CF 和未等待授权时的 FC。发送端等待 FC 时依次
  接收 SF 和 FF。在 N_Bs 和 N_Cr 各自到期前注入未知类型，核对两者仍按原期限到期，
  每个方向只报告一次失败，随后能成功接收 SF。
- 接收中检查 CF 序号。同一 N_AI 的有效 SF 或 FF 不带元数据时，先报告原接收失败，
  再开始新接收。带元数据时忽略新起始帧（00124、00337）。
- 两条物理路由轮流占用同一接收通道。释放前，另一条路由不能复制数据、取代原接收
  或取得上层缓冲区（00288）。交换角色后，在 N_Cr 最后一拍注入原路由的帧，
  核对新接收仍按原期限超时。Mixed 29 时序测试复用 PF `0xCD`。
  协议栈回环和配置校验另行验证物理寻址的 PF `0xCE`。
- 同一发送 ID 已占用时，即使换址也拒绝重复请求（00206、00287）。收发 ID 空间
  相互独立。取消遭拒后，原 FD 单帧仍应收到一次成功确认。

### TP-38 块大小与连续 WAIT

- BS 为零时，一次 CTS 放行全部剩余 CF。BS 为 255 时，跨多次序号回绕计数。
  经典 CAN 的 FF 携带 6 字节，加上 255 帧各 7 字节的 CF，共 1791 字节。
  FD 帧长为 64 字节且 FF 使用扩展长度时，58 加上 255 乘以 63，共 16123 字节。
  两种情况恰好满块都无需再发 CTS。多一字节时，第 255 个 CF 后须立即发出
  第二个 CTS，收完后仅通知一次成功（00278）。
- 两种总线均连续同步确认 65535 个 WAIT，仅在最后一次确认时通知一次失败。
  WFTmax 只在本地使用，CTS 确认后清零连续计数（00223、00341）。
  Mixed 29 在 RX_DL 为 12、BS 为 2 时，首块需要 20 字节可用空间，
  尾块只需剩余的 1 字节。逐帧核对 WAIT 和 CTS 中的 BS、STmin（00067）。

### TP-39 停机换表与嵌套接收

[可控替身](../tests/integration/cantp/test_pending.c)覆盖两种总线，含 8 字节 FD 首帧。

- 排空确认后关闭模块，按 A、B、A 的顺序选表（00169）。保持 ID、帧格式和容量不变。
  每次核对 CTS 并收完整包。即使上次动态修改过 BS，BS 和 STmin 也要依次恢复为
  表中的 0/0、3/0xF3、0/0。
- 在帧 5 的 CTS 确认前，嵌套指示帧 4 的 FF（00214）。其 OVFLW 须等待共享槽释放。
  核对一次溢出发送报告和原接收的一次成功通知。

TP-39 和 PTX-17/20 由串行测试替身按不同 ID 注入有界重入。量产配置不得绑定这些钩子，
各 ECU 的回调图仍须按 MISRA C:2025 R17.2 单独核查间接递归。尚未验证 ISR 抢占。

### TP-40 序号回绕与恢复

[生命周期测试](../tests/unit/CanTp/test_lifecycle.c)逐项核对表 00352 的 16 个运行时错误码。
关闭 DET 时，初始化失败后模块保持关闭，运行中拒绝换表后模块保持开启（00008）。

[帧测试](../tests/integration/cantp/test_frames.c)在经典 CAN 和 Mixed 29 CAN FD 上
依次发送 CF1 至 CF15，再遍历回绕处的全部序号。期望序号为 0 时，1～7 报缺帧
（0xD7），8～15 报乱序（0xDA）。每次错误只结束一次接收，随后 Det 依次报告
序号错误和 COM。迟到的 CF0 不会写入数据或再次通知完成。无需重新初始化，
新接收在第 3 个 1 ms 周期超时，再下一次接收以 CF0 正常结束，验证模块仍处于开启状态。
仅凭首次错误序号无法区分丢帧和延迟到达，00367 和 00368 保留为部分覆盖。

### TP-41 公共配置接口与通道计时

两套内置主机 ECU 均未提供 CanTp 配置表。[调用方](../tests/unit/CanTp/public.c)
沿用各自的公共头文件搜索路径和编译宏，另定义 `AOSAR_CANTP_TABLES` 模拟带表 ECU。
仅包含 `CanTp.h` 即可将 `&CanTp_Config` 传给 `CanTp_Init`，且搜索路径中应找不到
两个私有头文件。分别尝试求不透明结构的大小、使用通道类型和访问运行状态，均应
编译失败。语法检查使用 C99（MSVC 使用 C11），覆盖公共头文件边界
（00285、00296、00340）。ECU 集成仍需表布局，未验证链接器符号隔离。

[测试对端](../tests/integration/cantp/test_pending.c)在经典 CAN 和 8 字节 CAN FD 上
按 N-SDU ID 61 和 5 发起两次分段发送，两个 FF 确认后均等待 FC。主周期为 1 ms 时，
2500 和 6000 µs 的 N_Bs 分别在第 3 和第 6 个周期到期。停机后只交换这两个时限，
核对超时顺序反转、每个发送方只收到一次失败确认及到期时的两条 Det 报告。
调用方无需传入通道编号或超时参数（00286）。

### TP-42 任务周期与超时取整

TP-41 对端用 250 µs 步长模拟自由运行计时器，仅在每个 1 ms 任务周期边界调用
`CanTp_MainFunction`，并在两次调用之间检查两个通道（00164、00300）。
关闭 DET 时，在 2 ms 处尝试换入 500 µs 的表，两个截止时刻均保持不变。
两种总线均在等待 CTS 确认和等待 CF 时各拒绝一次换表。接收只成功完成一次，
回读 BS 为 7、STmin 为 `0xF2`，原 N_Bs 在 6 ms 到期时才启动排队请求。
开启 DET 时，周期不匹配优先于重复初始化检查，
报告 `CANTP_E_INIT_FAILED`。

周期为 700 µs 时，[帧测试](../tests/integration/cantp/test_frames.c)覆盖经典 CAN
和 Mixed 29 CAN FD。2 ms 的 N_Br 和 N_Ar 各占 3 拍，包括发送 WAIT 后未收到确认。
让 N_Ar 或 N_Cr 与 N_Bs 同时到期，检查收发两侧的失败通知。N_Bs、N_Ar 和 N_Cr
在 1 ms 周期下分别为 4、2、3 拍，在 700 µs 周期下分别为 6、3、5 拍。
STmin 为 2 ms 时，第 3 拍才允许复制下一个 CF。首次返回 BUSY 后，若第 4 拍重试成功，
则重新开始为期 3 拍的 N_As。若仍忙，第 5 拍 N_Cs 到期，直接失败，不再复制。

[预算测试](../tests/unit/CanTp/test_config.c)将 1401 和 2799 µs 分别向上取整，
合计 7 拍。每段再计 700 µs 抖动，总时长为 6300 µs。收发两侧均拒绝恰好达到对端
7000 µs 时限 90% 的配置，对端时限增至 7001 µs 时允许通过。以上为逻辑时间，
目标任务延迟和时钟精度仍需实测。

### TP-43 扩展首帧长度

在经典 CAN 和 CAN FD 上，[受控对端](../tests/unit/CanTp/test_limits.c)用固定向量
逐字节核对 FF_DL 为 `0x81234567` 和 `0xFFFFFFFF` 的 6 字节首帧头。
对 8 和 12 字节帧，复制前须调用一次 StartOfReception，传入完整总长和最初的
2 和 6 字节载荷。BS 为零时，首帧复制后只提供剩余长度低 16 位对应的容量。
两次 N_Br 轮询均使用零长度和空数据指针。第一拍还差 1 字节，继续等待。
第二拍到期时容量恰好足够，发送 CTS。核对首个 CF 后，收发各取消一次。对端按需生成字节，
测试验证长度字段，未传完整的数 GiB 报文。

[全栈测试](../tests/integration/cantp/stack/test_stack.c)检查忽略使用扩展编码的
4095，并由 Com 拒收 `0x01000008`。1 ms 后在同一句柄开始合法接收。
到 2 ms 时，原 OVFLW 的 N_Ar 超时。依次检查超时和接收通信错误报告，
再检查迟到确认触发的溢出报告。被拒首帧未取得上层缓冲区，只有新接收
获得一次终止通知。核对 CTS 和全部重组字节，再等一个 N_Cr 确认没有重复通知。

### TP-44 计时预算与序号异常

在经典 CAN 和 CAN FD 上，[配置测试](../tests/unit/CanTp/test_config.c)以
4,000,000,001 µs 为对端时限，允许 3,600,000,000 µs 的预算。将任一方向的对端
时限减少 1 µs，恰好达到 90% 时拒绝。保留原时限，每段只加 1 µs 抖动也已超预算。
分别检查双倍抖动和 N_Br、N_Ar、N_Cs、N_As 向上取整超出 32 位的情况，
超预算配置均须被拒绝。这里验证算术边界。
[交叉构建](../tests/integration/cantp/cross.cmake)在推导通道数时，还会拒绝
达到 90% 的接收预算和等于 `UINT32_MAX` µs 的 N_Cs。

BS 为 1 时，STmin 取 `0xF9`（900 µs），恰好达到 1000 µs 的 N_Cr 的 90%。
检查从最多一个 CF 到可能需要两个 CF 的边界，Standard 为 13/14 字节，
Mixed 11 为 11/12 字节，64 字节 FD 数据槽也适用。N_Cr 增至 1001 µs 后，
Standard 的 14 字节和 Mixed 11 的 12 字节均可通过。

[队列测试](../tests/integration/cantp/test_pending.c)在等待 CTS 确认时尝试换入
接收预算为 9 ms 的表，在等待 CF 时尝试计入两次 650 µs 抖动，将发送预算增至
6.3 ms。每次只有一侧恰好达到 90%。关闭 DET 时，保留接收参数，完成接收，
排队发送仍在原 N_Bs 到期的 6 ms 处启动。开启 DET 时，两种无效表均须先报告
`CANTP_E_INIT_FAILED` 并停止，优先于重复初始化诊断。

关闭 DET 时，在 N_Ar 和 N_Cr 到期前一拍分别重试上述无效换表。两者仍在原定的
3 ms 和 7 ms 到期，各向上层通知一次失败，再依次报告计时器超时和
`CANTP_E_RX_COM`。绑定 IdsM 时核对对应事件。迟到的 CTS 确认只能释放帧。

[帧测试](../tests/integration/cantp/test_frames.c)在期望 SN 为 15 且距 N_Cr 到期
还剩一拍时，逐一注入 15 种错误序号。回绕后期望 SN 为 0 时再测一轮。
期望 15 时，收到 6 和 7 分别代表向前相差 7 和 8，按本地规则报告丢帧和乱序。
核对先通知上层一次失败，再报告 Det。正确 CF 迟到后不得再复制数据或追加超时报告。

[sws]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=22
[com]: com-tp.zh-CN.md#路由与所有权
[ls]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=24
[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=27
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[dm]: com-tp.zh-CN.md#监控与停组
[nbr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=89
[br]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=30
[errors]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=45
[restart]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[pci]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=28
[pad]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42

<!-- SPDX-License-Identifier: Apache-2.0 -->
