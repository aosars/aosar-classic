# CanTp 安全事件

[English](cantp-security-events.md) | 简体中文 |
[CanTp](cantp.zh-CN.md) | [配置](bsw-configuration.zh-CN.md#cantp) |
[需求覆盖](bsw-requirements.zh-CN.md#cantp)

SEV-01～04 覆盖 [R26-11 十类事件][events]的配置与主机上报接口。
SEV-05～09 通过接收协议路径验证 WFT_OVRN、TIMEOUT_A、TIMEOUT_CR 和
WRONG_SN。SEV-10～12 在发送通道验证 NO_BUFFER、INVALID_FS 和 TIMEOUT_BS。
SEV-13～17 在接收侧验证 UNEXP_PDU、PADDING 和 INVALID_TATYPE。
SEV-18～20 在经典 CAN 和 CAN FD 上对照关闭和开启上报时的流控、同拍超时与队列接管，
并验证在 IdsM 回调中取消已接管通道的请求。

非法流控状态与复制失败都可能报告 `CANTP_E_COM`，只有前者符合 INVALID_FS 的触发条件。

## 事件上报

按已启用的[事件引用](bsw-configuration.zh-CN.md#cantp)从 `IdsM.h` 引入本地符号
（[BSW 00251、00258][general]）。通信前初始化 IdsM。每次事件同步调用一次
[`IdsM_ReportSecurityEvent`（91038）][idsm]。依次传入本地 ID、`NULL_PTR`、
长度 0、版本 1、次数 1 和空时间戳指针 `NULL_PTR`。不传 CAN 数据、地址或借用指针。
缓冲和过滤由 IdsM 负责。

清理会话前判定事件，更新协议状态后再调用 IdsM。保留 Det 报告、PduR 通知顺序
和[帧句柄归属](cantp-pending-tx.zh-CN.md#调度与取消)。N_Ar、N_Cr 到期时，
主函数在完成必要的接收失败通知后，上报已记录的超时。迟到结果不重复上报。
发送中止时先为队首预留通道，依次报告 Det 诊断、上报已配置的 IdsM 事件、
通知 PduR 发送失败，再调度。同拍发生的独立事件分别上报。

## 项目解释

- **WAIT**（00373）。事件表写“超过”，条款正文写“达到”。
  AOSAR 按[本地接收上限][limit]统计连续成功确认的 WAIT，CTS 确认或新接收清零。
  在[中止点][wait]（00223）先通知 PduR，再报告 Det，已绑定时最后上报一次 WFT_OVRN。
  上限为零时，空间不足直至 N_Br 到期即中止。收到 WAIT 只重启 N_Bs。
- **非预期 PDU**（00380）。AOSAR 在有效的分段接收期间，识别同一 N_AI 的
  新 SF 或 FF，要求 PCI 有效且本帧载荷完整。
  事件判定与[重启或忽略][arrival]（00124、00337）分开。
  不同地址、已拒绝且等待 OVFLW 的 FF、已到期的会话均不计入。
- **接收填充**（00381、00382）。即使路由允许 64 字节，也按实际帧长检查。
  AOSAR 对非预期短 SF 先报 PADDING，再报 UNEXP_PDU。CTS 确认后按剩余长度
  判定末尾 CF，不依赖收到的序号。若同时错序且填充不足，先通知 PduR 一次失败，
  再向 Det 依次报告序号错误、填充错误和一次 E_COM，最后向 IdsM 依次上报
  WRONG_SN 和 PADDING（00314、00346、00376）。
- **共享接收通道**（00124、00337）。即使不能启动新接收，也要按匹配的句柄诊断。
  开启填充时的短 SF（00345、00381）和功能寻址的有效 FF（00093、00383）分别向 Det
  报告一次 `CANTP_E_PADDING` 和 `CANTP_E_INVALID_TATYPE`，再向 IdsM 上报已启用且绑定的事件。
- **FC 填充**（00349、00369、00377、00378）。等待 FC 时，若地址匹配且三个 PCI 字节齐全，
  AOSAR 独立判定 FS 和[填充错误][padding]。短 FC 不触发 SF/CF 的 PADDING 事件。

## 验收契约

使用标准签名的 IdsM 主机记录器，覆盖 DET 开关两侧、经典 CAN 和 CAN FD。
除特别说明外，绑定全部十类事件，每次符合条件时上报一次，对照场景不上报。
事件名省略前缀 `SEV_CAN_ERROR_`，INVALID_TATYPE 的前缀为 `SEV_CAN_`。
在输入相同的条件下，对比关闭上报和开启上报但仅记录时的总线帧、计时器、诊断和上层结果。

- **SEV-01** 分别省略开关和显式关闭。不提供 IdsM 头文件和目标文件仍可构建链接。
  注入 SN 错误，保留 Det 报告。
- **SEV-02** 拒绝非法开关值、预处理与 C 求值不一致、同一事件重复绑定、
  启用时引用无法解析的配置。拒绝数字键、无关枚举、事件表编号、Det 常量、
  对任一短名的算术运算和超范围的本地 ID。
- **SEV-03** 开启但不配置引用，再仅按符号绑定 WRONG_SN。
  分别在独立会话注入错误 SN 和 N_Cr 超时。无引用时不上报，单项绑定时只报 WRONG_SN。
  保持 CanTp 不变，用同一符号值分别为 0 和 256 的主机头文件重建，核对 ID 未截断。
- **SEV-04** 十类事件分别绑定与事件表编号无关的不同 ID。每次核对全部六个参数。
  在新会话重复触发同一事件。
- **SEV-05** 设置 WFTmax 为 2、BS 为 1。确认一次 WAIT，再确认 CTS 并接收一帧 CF。
  新块连续第二次 WAIT 成功确认时才结束接收并上报 WFT_OVRN。另测 FD 同步确认时中止并在同通道重新接收。
  确认失败或取消后确认迟到均不上报 WFT_OVRN。
- **SEV-06** 上限为 0，空间不足直至 N_Br 到期。不发 WAIT，通知一次接收失败，
  上报一次 WFT_OVRN。上限为 1，在途恢复容量，首次成功确认时仍应通知失败并上报。
  收到对端 WAIT 不得触发 WFT_OVRN。
- **SEV-07** 分别扣留 CTS、WAIT、OVFLW 的确认。每次 N_Ar 到期上报 TIMEOUT_A。
  OVFLW 没有上层接收会话。迟到确认释放帧，不重复上报。
- **SEV-08** 分别在 CTS 确认后和块内非末尾 CF 后扣留下一帧。
  N_Cr 到期上报 TIMEOUT_CR，忽略迟到 CF。
- **SEV-09** 注入跳号、重复、乱序 CF，含块边界。每次序号不符上报 WRONG_SN。
  接受 15 到 0 的回绕。
- **SEV-10** 等待 FC 时收到匹配的 FC(OVFLW)，上报 NO_BUFFER 并通知发送失败。
  本地发送 OVFLW 不报 NO_BUFFER。
- **SEV-11** 对完整且匹配的 FC 逐一注入 FS 3～15，上报 INVALID_FS 并通知发送失败。
  截断的 FC 和复制失败不报此事件。
- **SEV-12** 分别在 FF 确认后和块边界让 N_Bs 到期。收到 WAIT 后，
  仅在重启的计时器到期时上报 TIMEOUT_BS。迟到 CTS 或 WAIT 不得消除该事件。
- **SEV-13** 分段接收时，无帧元数据的同一连接分别以有效 SF、FF 重启。
  每次上报 UNEXP_PDU，旧接收失败一次，向上层提出新接收请求。
- **SEV-14** 换用匹配的帧元数据重测。上报 UNEXP_PDU，保留原会话。
  改变源地址后不上报。两种情况下均用预期 CF 完成原接收。
- **SEV-15** 开启接收填充。短 SF 上报 PADDING，不申请上层接收。
  两种总线均验证，含允许 64 字节的 FD 路由。N_Cr 剩一拍时，同地址完整短 SF
  触发两项事件，载荷不完整或来自其他 FD 源地址时只报 PADDING。原计时按期结束。
- **SEV-16** 开启接收填充时，短末尾 CF 上报 PADDING 并通知接收失败。
  8 或 64 字节首帧后仅余 3 字节时，分别用跳号和旧序号核对 Det 和 IdsM 上报顺序。
  CTS 未确认或尚未到末帧时只诊断错序。两项均验证关闭填充时接受合法短帧，
  开启时接受正确填充的 8 字节帧。
- **SEV-17** 功能寻址接收句柄收到有效 FF 时上报 INVALID_TATYPE，不申请上层接收，
  不发 FC。合法功能寻址 SF、本地拒绝功能寻址多帧发送均不上报。
  SEV-15 和 SEV-17 在 FD 的 N_Cr 到期前一拍注入经典 CAN 异常帧，核对原截止时间。
  在经典 CAN 的 CTS 确认前后注入 FD 异常帧，核对原报文的全部 8 字节。
- **SEV-18** 开启发送填充，在独立会话等待 Normal 寻址的 FC。帧长 1～7 字节时，
  依次报告 CANTP_E_PADDING、CANTP_E_COM，通知一次发送失败。
  仅在 PCI 完整（帧长 3～7 字节）时判定状态。OVFLW 在两条诊断之间补报
  CANTP_E_FC_OVERFLOW_RECEIVED，安全事件只报 NO_BUFFER。FS 为 3～15 时只报
  INVALID_FS。CTS、WAIT 和不完整的 PCI 不触发事件。地址不符的 FC 和单独的 N_As、N_Cs 到期
  均不触发事件。合法 FD 帧不会仅因长度超过 8 字节触发事件。WFTmax 为 2 时，
  N_Br 到期允许首次 WAIT，只有 Det 诊断。其余场景也保留适用的 Det 报告。
- **SEV-19** N_Ar 或 N_Cr 与 N_Bs 同拍到期。从接收超时钩子送入同地址新 SF。
  新数据成功交付，不报 UNEXP_PDU，已映射的超时事件各上报一次。
  按通道顺序核对 Det，同通道先接收后发送。启用队列的 `sev_wide`
  只映射序号错误，两个超时均不通知 IdsM。
- **SEV-20** 开启队列和 B 的取消功能。B、C 依次排在同一通道的 A 后。
  A 的 N_Bs 到期。关闭上报和仅记录时均应通知 A 失败一次，B、C 依次成功完成。
  仅开启上报时记录一次 TIMEOUT_BS。另在开启上报时，进入 TIMEOUT_BS 记录器后
  先核对通道已预留给 B，再取消 B。A、B 各通知一次失败，B 不取数、不发帧，
  不产生额外事件。两次通知结束后 C 才启动一次。换用同步确认重测，
  核对 PTX-17 调度顺序，确认同一句柄不重入。

[events]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=47
[general]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=70
[idsm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_IntrusionDetectionSystemManager.pdf#page=63
[wait]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=30
[limit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=91
[arrival]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[padding]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42

<!-- SPDX-License-Identifier: Apache-2.0 -->
