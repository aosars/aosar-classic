# CanSM 状态机与 Bus-off 恢复

[English](cansm.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[配置](bsw-configuration.zh-CN.md#cansm-网络配置设计) | [路线图](roadmap.zh-CN.md)

本文按 AUTOSAR CP R26-11 [CanSM 图 7.1 至 7.10][bsm] 定义目标行为。
主机[状态机](../bsw/communication/CanSM/src/CanSM_State.c)支持 No、Silent、Full
切换、唤醒验证、控制器请求重试和 Bus-off 自动恢复。处理故障的周期记为第 0 周期，
本次 Full 故障计入 L2 阈值判断。

默认由[主机应用](../tests/consumer/receiver.c)调度 CanSM，并提供
`ComM_CanSM_ModeIndication` 和 `BswM_CanSM_CurrentState`。
启用[原生 ComM](comm.zh-CN.md) 时仅保留 BswM 回调。
[收发夹具](../tests/support/host_comm.c)直接控制 CanIf，不调度 CanSM。

## 执行与接口

每个 CAN 网络运行一台状态机。分别保存最新受理请求、当前通信模式、状态与子状态、
各控制器实态和故障时刻。通过 CanIf 查询 PDU 模式。下文 No、Silent、Full 表示
ComM 的三种通信模式。控制器停止本身不能判定 Bus-off 或网络模式。

- [模式请求][api] `CanSM_RequestComMode` 返回 `E_OK` 仅表示受理。
  初始化前及首次进入 `NOCOM` 前拒绝请求。`CanSM_GetCurrentComMode`
  初始化前返回 `E_NOT_OK`，初始化后查询当前模式。拒绝请求不覆盖已受理请求。
- [主函数][main] `CanSM_MainFunction` 执行状态机动作。回调记录事件及实态。
  主机先登记等待条件再调用下层，外部调用不持锁。同步和异步指示均有效。
  仅请求尚未到达目标的控制器，全部到位后才推进。
- 控制器、收发器及唤醒标志操作被拒或等不到指示时，按对应子状态重试。
  超过配置上限时用 `Det_ReportRuntimeError` 报
  [`CANSM_E_MODE_REQUEST_TIMEOUT`][error]，不把超时当作成功。
  未初始化、空指针及非法句柄按接口报告开发错误。

## 网络状态转换

- 上电处于 `NOT_INITIALIZED`。`CanSM_Init` 触发 `PRE_NOCOM` → `NOCOM`。
  仅所有网络均处于 `NOCOM` 时允许 `CanSM_DeInit` 返回未初始化态。
- `NOCOM` 收到 Full 请求后进入 [`PRE_FULLCOM`][start]。
  收发器转正常，控制器依次停止、启动，再进入 `FULLCOM`。未配置收发器时跳过其操作。
- Full 与 `SILENTCOM` 可按请求互转。两者及 `SILENTCOM_BOR` 收到 No 请求均进入
  `PRE_NOCOM`。关闭完成后进入 `NOCOM`。切换波特率时另走 `CHANGE_BAUDRATE`。
- [唤醒验证][wake]时，EcuM 从 `NOCOM` 或 `PRE_NOCOM` 调用
  `CanSM_StartWakeupSource` 进入 `WUVALIDATION`。若配置了收发器，先切到正常模式。
  所有控制器停止并重启后，以 `CANIF_TX_OFFLINE` 模式接收。
  验证期间发生 Bus-off 或收到迟到的休眠指示时，仅重启受影响的控制器。
  退出休眠须先经过 `STOPPED`，验证期间保持禁发。
  Full 请求转 `PRE_FULLCOM` 并重新执行停止、启动流程。
  `CanSM_StopWakeupSource` 转回 `PRE_NOCOM`，不重复通知 BswM。
  仅有待完成的 No 请求时才向 ComM 通知 No。
- [普通关闭][sleep]依次停止控制器、令其休眠，再将收发器从正常切到待机。
  若收发器启用[部分网络（PN）][down]，先清唤醒标志、停止控制器、将收发器设为正常再待机，
  最后请求控制器休眠。休眠成功后检查标志并退出。休眠指示超时则检查标志后从清除步骤重试。

核查 MISRA C:2025 R1.3 和 D4.1 时，前提是从初始化到关闭期间网络配置不变。
只有配置了收发器的网络才执行收发器正常或待机步骤。唤醒标志操作仅限 PN 网络，
包括休眠超时后的重试。[双网络测试](../tests/unit/CanSM/test_wait.c)在同一构建中
同时运行无收发器网络和 PN 网络。

[模式通知][mode]按下表从左到右执行。`CanIf_SetPduMode` 作用于同网全部控制器。
休眠请求切到 `CANIF_OFFLINE`，停止请求切到 `CANIF_TX_OFFLINE`。

| 转换 | 动作顺序 |
| --- | --- |
| 正常进入 Full | PDU 在线 → ComM Full → BswM Full |
| Full 转 Silent | BswM Silent → `CANIF_TX_OFFLINE` → ComM Silent |
| 进入关闭准备 | BswM No |
| 到达 No | 保存 No，仅已有明确 No 请求时通知 ComM |
| 故障后恢复发送 | PDU 在线 → BswM Full → ComM Full |

主机上，模式查询失败后必须重新确认停止。关闭或回滚时若禁发失败，下一拍重试，
不推迟控制器停止请求。相关控制器全部禁发或停止后，才允许重新进入 Full。

## Bus-off 恢复

[驱动][driver]停止故障控制器、撤销待发帧并禁止硬件自行恢复。
停止后，驱动调用 `CanIf_ControllerBusOff` 触发[发送隔离][pdu]和[停止清理][stop]。
CanIf 置 `CANIF_TX_OFFLINE`，清发送缓存和该控制器的确认轮询记录，
每个未决请求只回报一次 `E_NOT_OK`。即使已禁止发送也要转发
`CanSM_ControllerBusOff`。CanSM 记录控制器已停止，普通模式指示不能替代故障事件。

1. **检测**　[`FULLCOM`][full] 从 `BUS_OFF_CHECK` 开始。
   此状态或 `NO_BUS_OFF` 发生[故障][event]时，依次通知 BswM Bus-off、
   ComM Silent，按配置向 Dem 报 `PREFAILED`，并停止同网其余控制器。
2. **重启**　`RESTART_CC` 请求启动。已受理但指示未齐时进入 `RESTART_CC_WAIT`，
   超时重试。全部确认启动后进入 `TX_OFF`，仍禁止发送。
3. **等待**　从最近一次 Bus-off 起算[延时][delay]。自上次通过恢复检查以来，
   连续恢复重试次数低于切换阈值用 L1，达到或超过用 L2（`SWS_CanSM_00514`、`SWS_CanSM_00515`）。
   [延时回调][override]启用时按主函数周期计（`SWS_CanSM_00637`）。
   `CANSM_BUSOFF_CONFIGURED`（255）回退到 L1/L2。主机切到 Silent 或 No 后仍保留剩余等待时间。
4. **恢复发送**　全部启动且延时已满才执行 `E_TX_ON`，按表通知并重新进入
   `BUS_OFF_CHECK`。此时保留连续重试计数。
5. **确认恢复**　[`G_BUS_OFF_PASSIVE`][pass] 通过才进入 `NO_BUS_OFF`，
   清连续重试计数，并按配置向 Dem 报 `PASSED`。计时方式从 `E_TX_ON` 起等待
   `CanSMBorTimeTxEnsured`，主机首次进入 Full 时以首次开放发送为起点。
   [轮询方式][poll]要求每个控制器自启动后由 `CanIf_GetTxConfirmationState`
   返回 `CANIF_TX_RX_NOTIFICATION`。无发送时可持续等待。检查期间再次故障则重新恢复。

[Silent 下故障][silent]进入 `SILENTCOM_BOR`，按配置报 `PREFAILED`。
控制器重启确认后返回 Silent，保持禁发，不等待 L1/L2，也不自动切到 Full。

主机主动切到 Silent 前，配置的钩子会阻止该网络所有运行中的控制器再发送，
包括邮箱已空的控制器，但仍允许确认。全部邮箱清空后，串行任务保持停发并通知 BswM，
防止同步回调插入随后收不到确认的新帧。全部发送门关闭后才解除限制并通知 ComM。
改回 Full 会撤销等待，其他网络不受影响。[NM](network-management.zh-CN.md) 仍能收到在途确认。
停止请求立即执行。若被拒绝，主机仍允许在途帧确认并阻止新发送。
恢复不重放旧帧，不改变 [Com 截止时间](tx-contract.zh-CN.md)，
不自动重开 [RX-07](rx-contract.zh-CN.md) 的主机输入。

## 可选路径

- **PN**　收发器 PN 可用时通知 `CanNm_ConfirmPnAvailability`，控制器通知仍为草案。
  在 `NO_BUS_OFF` 收到 [`CanSM_TxTimeoutException`][timeout] 时停止、重启控制器，
  恢复 `CANIF_ONLINE` 后处理待执行的 Silent 请求，无需等待丢失的发送确认。
  若 ECU 被动，在下一次发送前重新应用被动模式。
  此过程与 `Nm_TxTimeoutException` 和 Com 超时分别处理。
- **[ECU 被动模式][passive]**　`CanSM_SetEcuPassive` 只在 `CANIF_ONLINE` 和
  `CANIF_TX_OFFLINE_ACTIVE` 间切换，以 CanIf 实际模式为准，保留待重试的禁发请求。
  主机初始为主动模式。被动时进入 Full 或恢复发送
  均使用模拟发送，仍可接收。启用确认轮询时，模拟确认不能结束 `BUS_OFF_CHECK`。
  缺少真实发送确认时，待处理的波特率切换可能一直等待。
- **[波特率][baud]**　`CanSM_SetBaudrate` 要求 Full，从 `NO_BUS_OFF` 进入切换。
  分开保存最新待处理的配置 ID 和本次切换的目标。通知 BswM 后逐个调用 `CanIf_SetBaudrate`。
  任一失败则全部停止、通知 ComM No 并重试。主机按模式请求间隔重试，所有控制器接受
  同一配置后才启动。No 可中断配置重试。重启开始后，收到全部启动指示才处理 No（图 7.10）。
  指示缺失时保持禁发并重试启动。配置 ID 无效时须关闭并重新初始化协议栈。

## 验收契约

[原生网络测试](../tests/integration/networks/test_networks.c)使用物理 ID 0 和 9。
分属句柄 3 和 7 两个网络时，控制器 9 发生 Bus-off 后，控制器 0 仍可运行，故障网络在四拍后恢复。
同属句柄 7 时，另一控制器一起停止，三拍后共同恢复。
轮询模式下须全部成员都有硬件发送成功记录才执行待处理的波特率切换。
另测错拍确认和撤销切到 Silent 的请求。

主机已通过 SM-01 至 SM-18。[驱动集成验收](../tests/acceptance/test_cansm.c)
覆盖经典 CAN、CAN FD 和两种 NM。[模拟测试](../tests/unit/CanSM/test_wait.c)
用两个网络、三个控制器和 Dem 测试替身验证时序、通知顺序及隔离。
SM-15 模拟 CanIf 收发器服务，检查发往 CanNm 的通知，并从 CanSM 接口注入发送超时异常。

| 编号 | 场景与通过条件 |
| --- | --- |
| SM-01 | 初始化期间拒绝模式请求，无主动 No 通知，全部 No 后方可反初始化 |
| SM-02 | No 到 Full，全部启动确认后才开放发送并按表通知 |
| SM-03 | Full 与 Silent 往返，Silent 可接收、禁止发送 |
| SM-04 | Full、Silent 分别请求 No，按关闭顺序休眠并通知 |
| SM-05 | 处理同步、延迟和重复指示，仅部分控制器确认时不推进 |
| SM-06 | 拒绝与漏指示分别重试，超限报运行时错误，非法参数不改状态 |
| SM-07 | Full 故障时逐笔失败一次，通知有序，重启后旧帧不重发 |
| SM-08 | 检查阈值前 L1、达到阈值饱和后 L2、检查期再故障仍用 L2，仅成功后清计数 |
| SM-09 | 延时与启动先后互换，计时到界或全部轮询通过才判恢复 |
| SM-10 | Silent 故障后仍禁发，恢复中可请求 No |
| SM-11 | 回调返回 0、非零周期及 255，验证即时、延时及回退 |
| SM-12 | 同网全部联动，另一网络的发送、计时和诊断不受影响 |
| SM-13 | 两种 NM 均在发送中切换或故障，恢复后可再发，旧确认不串用 |
| SM-14 | 两个唤醒入口分别验证继续启动与停止验证 |
| SM-15 | PN 休眠成功和超时分支均检查标志，发送异常单独恢复 |
| SM-16 | 被动切换不放开禁发通道，模拟发送不占硬件邮箱 |
| SM-17 | 在线改速、停机重试，部分失败时禁止重启 |
| SM-18 | 拒绝请求不覆盖前次请求，迟到指示不复活已关闭网络 |

[bsm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=19
[main]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=20
[mode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=23
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=63
[wake]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=26
[down]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=29
[sleep]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=36
[silent]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=41
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=43
[full]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=46
[event]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=48
[delay]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=49
[override]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=78
[pass]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=47
[timeout]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=51
[baud]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=54
[error]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=58
[passive]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=59
[driver]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=35
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[pdu]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=57
[poll]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=100
