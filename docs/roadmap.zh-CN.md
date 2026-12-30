# Classic 路线图与验收条件

[English](roadmap.md) | 简体中文 |
[项目路线图](https://github.com/aosars/aosar/blob/main/ROADMAP.zh-CN.md) |
[架构设计](architecture.zh-CN.md) | [ECU 配置](../config/README.zh-CN.md)

目标是完整支持 AUTOSAR Classic Platform。各里程碑验证特定配置，版本号不承诺发布日期或兼容性。

## 模块覆盖范围

[P0 模块开发矩阵](classic-modules.zh-CN.md)覆盖 R26-11 全部 101 个模块家族、
10 个库和 4 类特殊文件，另列项目扩展。
[需求覆盖矩阵](bsw-requirements.zh-CN.md)跟踪选定条款与测试证据。
[CanSM](cansm.zh-CN.md) 和[网络管理](network-management.zh-CN.md)分别定义验收条件。

主机已通过 Com、PduR、LSduR 和 CanIf 验证 IF 路由。
[缓存式 TP](com-tp.zh-CN.md) 在 PduR 和 LSduR 之间接入 CanTp。
SchM 提供独占区绑定，Det 分发错误钩子，CAN 驱动由主机模拟。MCU 时序和并发执行仍需目标环境验证。

## 开发优先级

P1 先明确 Classic [ECU 契约](bsw-configuration.zh-CN.md#com-配置表契约)。
运行库与 C 配置检查可与 [ARXML 生成](#配置自动化)独立推进。
保留经典 CAN 和 CAN FD 回归。CanTp 网络描述导入和通道数推导分别验收。

P2～P3 补齐路由、取消、错误诊断和调度。P4～P6 贯通诊断与模式服务、存储、OS、RTE 和硬件。
板卡具备条件即可启动目标绑定。P7 覆盖其余设备服务、库、监督与保护。
P8～P9 扩展 CAN XL、LIN、FlexRay、J1939、以太网和面向服务的通信。
逐模块依赖、主机检查、MCU 测试和配置任务见[矩阵](classic-modules.csv)。
各优先级可以并行，下列版本里程碑分别验收具体集成路径。

### 接下来与配置器联调的接口

配置器生成的 `classic-can-networks` 和 `can-grouped` 配置已直接使用
[原生 CanIf 和 CanSM](bsw-configuration.zh-CN.md#canif-控制器归属)，全局发送 HTH 依次为 3、2、2、3。
[原生 ComM](comm.zh-CN.md) 在这两套配置、`classic-comm`、`nm-channels` 和 `can-sparse` 的独立副本上
验证了直接用户请求与实际模式。分网按句柄 3、7 独立恢复，同网按物理句柄 7 汇总需求。
主机回归覆盖共享总线启动被拒、唤醒请求重叠、准备休眠期间撤销重启和最后一拍恢复。
物理总线关停后仍须等待新的 Full 指示。
`classic-comm-pnc` 只取直接用户时已通过，完整配置仍使用应用适配层。

[原生 Dem 和 NvM](dem.zh-CN.md) 已覆盖标准上报、计数和时间去抖、运行循环、
UDS 状态以及 DTC 选择、清除和老化。[事件存储条目](dem.zh-CN.md#事件存储条目)
已支持各存储区独立容量、溢出保持及三种置换策略。普通指示灯分别累计点亮和恢复进度。
重启时由灯计数恢复自动 WIR，外部请求须重新声明。串行应用可管理 DMC 版本 2～5，
计数槽可选。DMC 版本 9 可恢复竞争条目、先后顺序及溢出。
首次立即写入只更新新入槽的 DTC 和必要的槽位信息。关机时提交其余运行状态。
仅管理计数时可保留至版本 22 的其他状态。NvM 支持永久和临时 RAM 排队，
Dem 支持[显式初始化独占块](dem.zh-CN.md#显式初始化存储块)、查询异步结果和下电写失败后重试冻结数据。
ComM 已验证延迟控制器停止指示和六项公共版本字段。

1. DMC 版本 10 在有序条目中增加[发生次数](dem.zh-CN.md#发生次数)。
   主机已验证直接生成的版本 10 表和布局 ID（包括原 8 套预览样例）以及版本 9 兼容性。
   [诊断快照](dem.zh-CN.md#诊断快照)支持每个 DTC 保留 1～255 条计算编号记录，
   或使用 0x01～0xFE 配置编号。正式生成覆盖版本 11～18，支持 FDC 阈值和每次失败采集。
   正式 RAM 及版本 19、20 非易失预存表已通过重启验证。直接生成的 RAM 和版本 21、22
   外部扩展记录已通过经典 CAN 和 CAN FD 验证。客户端 0 可按 DTC 读取扩展数据。
   已支持按状态和严重度筛选 UDS DTC、枚举主存储区冻结帧、按 DTC 读取冻结帧
   及跨调用锁定存储记录。
   下一步接入 Dcm 分次读取。
   区分初始化和历史迁移。接管后续块格式前，
   对照配置器镜像验证 OBD MIL、永久码、OBD 分离和迁移。绑定 MemIf 后在目标端测试掉电。
2. 将 ComM 扩展至 PNC 间接用户、通信抑制及逐通道调度。继续核对标准驱动编号和只接收成员的定时恢复。
   控制器中断、并发用户请求和实物恢复留待 MCU 验证。

## v0.1 主机接收与配置解耦

[默认配置](../config/host/)在 Windows 和 Linux 上通过 [RX-01 至 RX-08](rx-contract.zh-CN.md)。
[host-three 配置](../config/host-three/)共用一个 HRH，过滤表下标与 LSduR 输入句柄不同。
[集成验收](../tests/integration/test_config_rx.c)逐条检查初值、最短合法帧和信号隔离。

切换 [ECU 配置](bsw-configuration.zh-CN.md)无需改动模块源码和构建文件。
关闭 `BUILD_TESTING` 后，C99 调用方仍可链接 C11 主机库。

## v0.2 信号与发送

- `host-three` 已通过[多信号接收](../config/README.zh-CN.md#多信号接收)验收。
  [集成测试](../tests/integration/test_config_rx.c)将 `0x777` 的 `A5 3C 7E`
  解包为 `0x5`、`0x3CA`、`0x7E`。单独发送 `36` 时 CanIf 拒收，直接传给
  `Com_RxIndication` 时仅首个信号在下一接收周期更新为 `0x6`。
- `host-three` 用短 FD 帧和 64 字节 FD 帧验证与同 ID 经典帧的信号隔离，以及末两字节解包。
  扩展 ID 验证同一 HRH 上的精确、掩码和范围过滤。
- [布局测试](../tests/unit/Com/test_com_layout.c)读取 `12 34`，
  从位 0 按小端读取为 `0x3412`，从位 7 按大端读取为 `0x1234`。
  重排信号引用不影响按句柄读取，RX-01 至 RX-08 回归通过。
- 两套主机配置在 Windows 和 Linux 上共同通过 [TX-01 至 TX-10](tx-contract.zh-CN.md#验收条件)，
  覆盖经典 CAN、64 字节 CAN FD、异步确认、[Com 发送超时监控][dm]和模拟 Bus-off 后的停机与恢复。
  通过 LSduR 取消 IF 发送仍待实现。CanTp 已支持取消发送和接收。
- 主机已通过 [SM-01 至 SM-18](cansm.zh-CN.md#验收契约)，包括 Bus-off 自动恢复、
  唤醒验证、PN 关闭、发送超时异常恢复、ECU 被动模式和波特率切换。

## Com 后续计划

`host-three` 已通过 [GRP-01 至 GRP-19 和 DM-01 至 DM-17](com-groups.zh-CN.md#验收契约)，
覆盖多组共享、接收超时监控和更新位。
[接收契约](rx-contract.zh-CN.md)覆盖立即与延迟接收混用。
8、16、32、64 位有符号和无符号信号均支持无效化和 8 种[接收过滤算法](rx-contract.zh-CN.md#信号过滤)，
覆盖无效值处理和超时恢复。经典 CAN 和 CAN FD 的单比特 `BOOLEAN` 信号支持六种适用算法。
`FLOAT32` 和 `FLOAT64` 保留 IEEE 754 位模式，与 `UINT8_N`、`UINT8_DYN` 共享三种过滤算法。
动态信号长度由实际 I-PDU 长度决定，直接接收时包含 CAN FD 填充。信号组支持影子缓冲区和整组序列化字节数组的原子访问。
[发送更新位](tx-contract.zh-CN.md#发送更新位)已在 Com 边界验证三种清除时机。
主机用 Dem 桩观测收发超时监控上报。经典 CAN 和 CAN FD 上还用原生 Dem 验证
Com 发送超时和 CanSM 总线关闭共用一个事件。

[发送时序](com-tx-timing.zh-CN.md#验收契约)覆盖经典 CAN 与 CAN FD 的 MDT、N-Times 和 Retry。
RET-01 至 RET-13 及 INT-01 至 INT-05 补充 TX-01 至 TX-10 基线。

[主动发送](com-explicit-send.zh-CN.md#验收契约)已通过 TRG-01 至 TRG-16，
包括 `host-three` 通过元数据选择 CAN ID。

[元数据契约](com-metadata.zh-CN.md#验收契约)已通过 META-01～29，
覆盖接收影子快照、延迟发布和 CAN FD 回环。分组重启验证 NORMAL 和缓存式 TP
路由上的临时值、持久值与默认值。

[I-PDU Callout](com-callouts.zh-CN.md#验收契约) 已覆盖主机收发、直接取数及联合验收
（CAL-01～24）。

[跨模块取数](com-trigger-transmit.zh-CN.md#验收契约)已贯通 CanIf、LSduR、PduR 和 Com，
覆盖经典 CAN 与 CAN FD 混合路由（PULL-01～24）。

[缓冲式 TP](com-tp.zh-CN.md#验收契约)已通过替身验证单播配置和 Com–PduR 收发
（TP-01～32）。[CanTp](cantp.zh-CN.md#验收契约) 经 LSduR 和 CanIf 路由经典 CAN
和 CAN FD 帧，支持 29 位 ID。单帧、多帧、流控和 STmin 已有双向主机测试。
[Com 回环](../tests/integration/cantp/stack/test_stack.c)和可控替身已联合通过
TP-33～36 验收。
Large Data Path 和 TP 网关另行推进。

TP-37 用可控替身验证异常帧和共享接收通道。
TP-38 检查满块边界和连续 WAIT 上限。
TP-39 检查停机更新参数和嵌套接收。
TP-40 检查序号回绕、诊断码取值及无需重新初始化的恢复。
TP-41 检查公共配置接口边界和各通道的 N_Bs 到期时刻。
TP-42 检查任务周期一致性，以及六类超时和 STmin 的周期取整。
TP-43 检查 32 位 FF_DL、路由长度及 OVFLW 确认超时后的恢复。
TP-44 检查计时预算边界、无效配置拒绝和回绕前后的序号异常。
PTX-01～20 通过可控替身和 Com 回环验证经典 CAN 与 CAN FD 上的
可选 [CanTp 待发送队列](cantp-pending-tx.zh-CN.md)。

SEV-01～04 覆盖 [CanTp 安全事件](cantp-security-events.zh-CN.md)的可选绑定
和主机 IdsM 记录器。SEV-05～09 覆盖 WAIT 上限、N_Ar、N_Cr 和错误序号。
SEV-10～12 覆盖对端溢出、非法流控状态和 N_Bs 到期。
SEV-13～17 覆盖非预期起始帧、接收填充和功能寻址 FF 拒绝。
SEV-18～20 覆盖流控事件筛选、同拍超时和队列接管后的取消。
完整 IdsM 处理另行推进。

[CanTp 寻址契约](cantp-addressing.zh-CN.md#验收契约)已静态校验地址来源和 PF
（ADR-01～06），已支持动态 ID 固定连接双向收发（ADR-07～09）。
通用寻址和会话匹配（ADR-10～15）已在 CanTp 边界通过双总线验证。
共享路由、项顺序、队列隔离、帧长边界和 Com 回环（ADR-16～20）已通过主机验收。
通道推导和初始化共用帧容量、总线类型、ID 位宽和静态地址对校验（ADR-21～22）。
ADR-23 检查稀疏 N-SDU ID、PduR 回调和 LSduR 帧句柄。
ADR-24 检查 Extended 和 Mixed 11 发送方共享 FC 时的选路。
ADR-25 在配置和初始化阶段检查 FD 预编译开关。
ADR-26 检查共享发送 FC 的地址前缀，并将回复回送到两条发送连接。
ADR-27 检查数据与 FC 共享接收句柄且 PCI 偏移不同的选路。
ADR-28 检查 PduR 和 CanTp 的稀疏 N-SDU ID，覆盖上限 65535。
ADR-29 在替换活动配置前拒绝重复的路由句柄。
ADR-30 检查 16 位帧句柄及 IF、NM 和 TP 的共享容量。
ADR-31 检查确认句柄独立编号时的数据帧和 FC 路由。
ADR-32 检查独立收发帧表和 CTS 确认失败后的恢复。
ADR-33 在全部支持的帧容量下检查分块缓冲区授权和 WAIT。
ADR-34 检查连续 WAIT、迟到确认和收发帧容量不对称的配置。
ADR-35 验证收到 WAIT 时重启 N_Bs，以及收发容量均小于 64 字节的 FD 配置。
ADR-36 验证连续 WAIT 后的完整 N_Bs、非整周期到期和对端预算余量。
ADR-37 验证双方超时后的 WAIT 迟到确认、逐路由抖动预算，以及 12 和
32 字节 FD 收发容量互换时的配置校验。
ADR-38 将确认再推迟 14 拍，检查额外拷贝、各路由预算不同的配置，以及
20 和 24 字节 FD 收发容量互换时的校验。
ADR-39 逐拍检查延迟确认，验证确认前的 FC 句柄竞争、确认后的立即复用、
每条接收路由的两种计时拆分，以及 CanIf 输出长度与 FD 收发容量均不匹配
时的拒绝路径。
ADR-40 检查 STmin 后的 CF 取数重试、N_Cs、N_As 和 N_Cr 独立到期、
迟到确认及各发送路由的对端计时预算。
ADR-41 检查所有 STmin 字节值，覆盖本地拒绝保留编码、发送端回退到
127 毫秒以及下一条 N-SDU 恢复正常间隔。
ADR-42 验证延迟 CTS 会缩短剩余间隔，发送端取数遇忙时仍享有完整的
N_Cs 预算。
ADR-43 区分 CTS 确认与交付，检查 CTS 丢失和最后一次重试提交 CF2 的时限，
并在交叉构建中逐条校验发送路由的对端预算。
ADR-44 检查 N_Bs 到期前后交付 CTS、双方超时后的迟到确认，以及
100 微秒周期下每条发送路由的预算边界。
ADR-45 检查 N_Cr 和 N_Bs 同拍到期时交付 CTS，并在 Ninja 增量构建中
分别跟踪配置、CanTp 和 PduR 使用的 ECU 输入，覆盖时间戳回退。
ADR-46 在同一通道上用不同收发 ID 检查取消和 BS 访问，并在同一交叉构建目录中
分别调整收发 ID 上限。
ADR-47 用六组 ID 验证取消和重新接收，并检查八组收发容量配置恢复后
链接的配置表内容。
ADR-48 覆盖连续两个满块、等待末帧时拒绝取消，以及在缩小的范围内修正 ID
后恢复构建。
ADR-49 检查最后一个 CTS 的确认时点、满载和单字节末帧，以及缩容后
拒绝已占用的 ID。
ADR-50 区分第三个 CTS 和最后一帧 CF 的超时，并检查跨首尾位图分组
边界的 ID 修正。
ADR-51 检查到期前一拍的行为、超时后的 BS 沿用和跨组稀疏 ID 查重。
ADR-52 检查 CF5 重启 N_Cr、接收结束后的 CTS 确认结果和末组缩容后的回调 ID。
ADR-53 检查 N_Cr 续时后的超时边界、迟到确认后立即复用及乱序高位 ID 查重。
ADR-54 补充非末帧 CF6 超时、最长 255 拍的 CTS 确认延迟及位图跨字、跨组查重。
ADR-55 检查 36 组 CF 间隔、剩两帧时取消、两个地址的首次复用及另外两处位图边界。
ADR-56 增加 CF7 超时恢复、两个地址复用后再次取消、固定 BS 回环、
OVFLW 失败确认及两组 ID 排列。
ADR-57 检查两个地址分别在超时当拍恢复、固定 BS 下再次取消、OVFLW 待确认期间
N_Ar 和 N_Br 独立到期，以及两组升序 ID 对。
ADR-58 覆盖 CTS 延迟 0 至 255 拍、CF7 超时当拍首次复用后再次取消、
124 个逐拍核对轮询的 OVFLW 用例及另外两对升序 ID。
ADR-59 核对上层回调入口的 N_Br、四组预算下 0 至 255 拍的全部有序
OVFLW 时刻组合和两对倒序 ID。
ADR-60 核对连续满块和末帧，将 OVFLW 遍历扩展到八组预算，并补测
两处稀疏 ID 边界。
ADR-61 将回调检查延伸至 CF15，补齐 OVFLW 的 16 组拍数配对，
并以升序复测两处 ID 边界。
ADR-62 检查 10～160 字节的每种 FD 报文长度、计时区间两端和另外两对
倒序 ID。
ADR-63 交换本地 N_Br 预算，交叉配对计时上下端点，并以升序复测两处
ID 边界。
ADR-64 在两种预算顺序下覆盖两种 FD 等待拍数，验证交叉端点各内移
一微秒的计时行为和另外两处 ID 边界。Linux 发布作业只运行一次
共用的交叉构建。
ADR-65 在每个 CF 前检查 N_Cr，FD 交替等待一拍和两拍。两路计时
均取下端内侧或均取上端内侧，并倒序复测 ADR-64 的绑定。
ADR-66 检查中间没有主函数调用的 FD 连续帧，互换两个接收计时器的
500 和 501 µs 偏移，并在另一处分组边界和字边界复测倒序 ID。
ADR-67 在每种 FD 间隔下分别改变经典 CAN 的两次等待，计时偏移同为
中点或均过中点 1 µs 时选取边界拍注入新 FF，并在两种链接表的副本中
分别检查收发各四个重复 ID。
ADR-68 区分 CF 到达前剩余的 1 µs 和 999 µs，检查下一拍到期，并在
单侧 ID 范围变动后核对 PduR 发送确认路径和接收元数据标志。
ADR-69 覆盖经典 CAN 与 FD 重叠接收、相差 1 µs 的 N_Cr 预算及 PduR
路由的全部两两互换。Linux 上使用两个构建目录，供 CTest 并行验证增量构建。

ADR-70 验证交错接收直到完成，覆盖一路超时、另一路成功的情况。
八种 PduR 循环移位检查 ID 唯一但目标错位的情形。大规模计时遍历保持不变。

ADR-71 跟踪两路接收中的迟到末帧和第二次超时，并在两种总线上检查
无反向 FC 的计时策略。PduR 全排列独立于默认 CI 作业。
ADR-72 覆盖超时当拍复用、重复末帧和重叠接收期间的错误预算拒绝。
沿用原有帧测试核对发送确认，不增加 CI 全量遍历次数。
ADR-73 增加错拍 CF1、新 SF 前后迟到的 CF 和分段发送确认失败。
恢复 ID 范围后复用原读回检查器，保留两份 ECU 对象检查。
ADR-74 覆盖各有效 CF1 间隔下的两种 CF2 顺序、共同等待期间逐拍拒绝
错误配置，以及发送确认失败后新 SF 的独立载荷。
ADR-75 将截止时刻检查扩展到 CF1 相隔三拍和四拍、拒绝换表后两路 N_Cr
同拍到期，并检查失败帧与新 SF 各自按所在路由启动 N_As。
ADR-76 在一路超时后让另一路等到最后有效拍再完成，检查两路接收期间的
发送预算拒绝，并在两种总线上独立改变两次确认的延迟。
ADR-77 覆盖两路到期顺序与接收顺序相反的情况，检查拒绝含抖动的错误发送
预算后已修改的 BS 和 STmin 保持不变，以及 SF 超时并收到迟到确认后立即
复用句柄。

## 配置自动化

Classic 使用手写 C 配置表构建。独立工具 [AOSAR Configurator][configurator]
正在开发中，目标是校验 ARXML 中的 ECU 配置，并从 Com 开始生成 C 配置表。

[configurator]: https://github.com/aosars/aosar-configurator/blob/main/README.zh-CN.md

1. **Classic P1 主机证据**　[外部 ECU 回归](../tests/integration/ecu.cmake)拒绝未声明信任的目录，
   对受信 ECU 核对类型限定符、PDU 和重试结构布局及 Com 表边界。
   兼容的纯接收配置运行 RX-01～08。
   拒绝错误配置后，用 64 字节 CAN FD 帧验证恢复。Linux 交叉检查使用主机 ABI。
   构建和 `Com_Init` 均拒绝大于 255 的发送填充值。
   [经典 CAN 与 FD 测试](../tests/acceptance/test_com_pull.c)及
   [缓存式 TP 测试](../tests/unit/Com/tptx/test_tp_tx.c)
   核对初始化后的信号值、未使用位和更新位。
   构建与 Com 按信号及信号组的拍数推导每个 I-PDU 的常规超时。
   [TX-08](../tests/acceptance/test_com_timeout.c)核对最短有效周期和重启后的首次间隔。
   [GRP-09～18](com-groups.zh-CN.md#验收契约)验证独立计时、所属组切换、最后一次停组错误及总线关闭后恢复。
   [发送成功通知](com-tx-timing.zh-CN.md#发送成功通知)覆盖信号和信号组，
   含 N+1 次确认和 TP 同步完成（`SWS_Com_00883`、`SWS_Com_91016`）。
   NT-11 和 RET-06 核对周期帧延迟确认及切换模式后的重试。
   外部 ECU 测试拒绝旧周期字段、回调数量不一致、索引越界及错位绑定。
   C99 调用方核对四个服务返回码及 CAN FD 成功通知。
   [NT-12～19 和 RET-07～16](com-tx-timing.zh-CN.md#传输属性)覆盖五种传输属性
   （`ECUC_Com_00232`）、动态长度、成员选择、钩子内单次请求、首次截止时间和同值写入。
   GRP-19 验证重启后的独立拉取。
   [DIAG-01～07](host-runtime.zh-CN.md#com-诊断)覆盖四个开发错误码（`SWS_Com_91014`）、
   DET 开关配对检查、在途确认及非法 TP 重试状态。DIAG-04 核对超时通知前的两次跳过报告
   及按原计划恢复发送。
   DIAG-06、07 通过独立 IF 对端验证 `COM_E_IPDU_LOST`。
   [保留缓冲区配置](bsw-configuration.zh-CN.md#保留-if-缓冲区)覆盖发送对齐、独立取数、
   同步确认前后停组、共享接收超时、超长数据、成功通知时序、复制失败及串行释放。
   复制期间发生超时或重启监控时，核对共享计时器上首次间隔为零与非零的字段、
   更新位独立计时及各自的 Dem 上报。
   编译验证保留开关组合，初始化时拒绝非法槽位。
   两种运行时错误和 TP 排除约束已有主机证据
   （`SWS_Com_91015`、`SWS_Com_CONSTR_00960`）。经典 CAN 和 CAN FD 保持禁用。
   接入支持保留的下层路由后，再在目标板上验证 DMA、缓存一致性与中断。
   [外部 TP 路由](bsw-configuration.zh-CN.md#可选的-normal-路由)覆盖纯 TP 和 NORMAL
   仅发、双向、仅收。原生与 Generic 构建分别核对 Com、CanIf 总数并拒绝映射错误。
   主机验证无 NORMAL 接收时的拒绝行为，并在两种总线上核对反向 FC、载荷及确认时机。
   TP 接收、发送、确认分别映射并验证零号槽。逐张修复确认表，每次均先验证恢复再改下一张。
   元数据开关默认关闭（`ECUC_Com_10004`，H）。原生与 Generic 构建均拒绝残留的非零槽数，
   并单独验证仅目标编译器可见的错误。
   主机已核对取消支持默认开启（`ECUC_Com_10000`，H）以及串行回环中收发重叠时的
   [TP 超时取消](com-tp.zh-CN.md#监控与停组)。测试覆盖接收监控开关及发送监控期间
   每次成功确认的 Dem 上报（`SWS_Com_00909`，H），包括同步回调重写和分组重启。
   主机已核对[六类普通通知与信号组成员关系](bsw-requirements.zh-CN.md)，
   覆盖 16 位末槽、缩容后恢复和后续成员检出无效值时的组通知。
   编译验证收发任一方向用满 65535 组时的全影子、全数组和混合访问，并拒绝收发合计 65536 组。
   外部 ECU 可选择[钩子与用户声明头文件](bsw-configuration.zh-CN.md#i-pdu-callout)
   （`ECUC_Com_10001`、`ECUC_Com_10032`，H）。分别核对绑定表和实现与 ECU 原型的一致性。
   省略两个选择宏时逐一单开七项绑定。检查 TX_ERR 的直接链接、
   应用缺失函数或整表，以及七张表依次置空末槽时的初始化拒绝。
   大数据路径回调与构建后分组仍待补齐（`ECUC_Com_10034`、`ECUC_Com_00345`、`ECUC_Com_00520`）。
   Com 已在取最小值前核对信号绑定和首次、后续超时。声明收发周期后按方向校验 3600 秒上限。
   TP-16 验证共享与独立计时器。完整信号引用、原始秒值和变体仍待验证
   （`ECUC_Com_00344`、`ECUC_Com_00183`、`ECUC_Com_00263`），Com 仍有 12 项部分完成。
   主机在 DET 关闭和开启时均直接验证初始化对发送源范围和唯一性的检查，
   2 个 NORMAL 行与 5 个 TP 行的 21 种位置组合各核对全部 823543 种映射。
   16 组时间基准及 612 组拍数覆盖 3600 秒边界和省略周期的情况。
   TP-30/31 覆盖两路均关闭、仅开启一路或两路均开启取消时迟到的 CTS、CF 确认、重叠的发送期限
   和独立的 Dem 上报。两路 CanTp 都支持取消时也核对 Com 的选择。待下层路径和 Com 调用条件明确后，
   再生成 NORMAL 和 Com 接收取消配置（`ECUC_Com_00709`）。
   [META-29](com-metadata.zh-CN.md#验收契约)在初始化时及 Com、PduR、CanTp 链路上核对 TP 默认值。
   全局元数据项引用及转换前的值仍需 ARXML 证据（`ECUC_Com_10023`、`ECUC_Com_10024`）。
   构建与 `Com_Init` 按本项监控条件及可选的 ID 表核对
   [Dem 事件绑定](bsw-configuration.zh-CN.md#com-超时事件)。
   [查表测试](../tests/unit/Com/test_events.c)用单项表、稀疏表和满表遍历全部 16 位 ID。
   拒绝末项越界的满表。DM-13 至 DM-17 验证电池和 FD 组周期性到期、独立刷新、监控组切换、
   上报 Dem 前的替换、上报被拒及重启。外部构建核对 Dem 接口，
   在收发侧分别缩容恢复及切换 Retry 后读回全部六处绑定。
   若提供[生成表](bsw-configuration.zh-CN.md#配置器生成的-dem-事件表)，
   检查 Com 子集的 BSW 归属、标准上报和引用的计数或时间去抖类，保留无关事件。
   核对开关求值一致性，跟踪同一 ECU 目录中的头文件和事件表。
   检查阈值和步长类型、共享事件及仅目标端配置错误后的恢复。
   事件表、计数类表和时间类表均验证至 65535 项。
   `ECUC_Com_10047` 保留 P，仍待完整 ECU 引用和目标证据。主机已核对生成的事件及参数类映射。
   目标编译时比对原生检查器使用的收发时间基准、元数据容量和 Dem 设置。
   即使容量相同，也须核对事件计数宏是否定义和生成的事件 ID。
   覆盖 65535 个符号的末项及恢复为带类型 ID 后的检查。
   本地生成的 ECU 样例覆盖精确换算、接收 3600 秒边界和共享事件，后续扩展到实际 ECU 变体。
2. **独立配置器**　从 R26-11 ARXML 中选定 ECU，生成 `ComStack_Types.h`、
   `Com_Cfg.h` 和 `Com_Cfg.c`，转换前拒绝超出 `uint16` 的 ID、超出 `uint32` 的长度
   和超出 0～255 的 `ComTxIPduUnusedAreasDefault`。
   校验超时参数的秒数和发送首次间隔的一致性，按选定的收发时间基准精确换算为整数拍。
   缩窄 ID 前将 `COM_E_TIMEOUT` 解析到所选 ECU 的 Dem 事件。
   选择采用 `STANDARD_REPORTING` 且由 Dem 按计数或时间去抖的 BSW 事件。
   按 ECU 生成升序去重的可用 ID 子集，
   保留信号和组之间的共享引用。按引用顺序生成传输属性和完整的
   成员选择，解析回调类型、函数名和信号组引用，汇总前逐一核对钩子文件名，
   将句柄绑定至信号或信号组首引用，清零未使用的字段，
   保留真实的零计数，分别推导数据、反向 FC 和确认句柄。
   根据全局 PDU 解析元数据项，转换前校验 64 位无符号默认值
   （`ECUC_Com_10023` 和 `ECUC_Com_10024` 保留 P）。
3. **待联合验收**　通过 CFG-01～04 和 RX-01～09，包括无序输入重排后输出一致、错误时禁止复用旧产物。
   使用 ARXML 生成物在启用 CanTp 的四种 NORMAL 组合下验证 Classic 全新构建和增量构建。

## 后续里程碑

- **v0.3 目标集成**　选定一个 AOSAR EVB 板卡版本及配套的 OS、工具链和驱动。
  在不连接 Linux 主机或调制解调器的情况下验证独立启动。验证双路经典 CAN 收发，以及载荷为
  64 字节的 CAN FD 帧收发。检查发送确认、Bus-off 恢复、ABI、资源占用、ISR 与任务竞争、
  队列压力和时延。
- **v0.4 诊断**　接入 Dcm，复用 CanTp 验证选定 UDS 服务的单帧、多帧、流控、超时、异常序号与否定响应。
- **v0.5 存储**　贯通 NvM、MemIf、Fee 和目标存储接口，验证重启读回、中断写入、损坏恢复和磨损假设。
- **v0.6 状态管理**　由 EcuM、BswM、ComM 和 CanSM 接管启动、模式、关闭、复位和失败恢复，逐项核对状态转换。
- **v0.7 网络管理**　在 CanNm 和直接 OSEK NM 主机验收基础上，
  验证多节点互操作、协调休眠和部分网络功能。
- **v0.8 RTE**　用示例应用验证端口与任务绑定、信号读写、调用顺序和错误传播。
- **v0.9 工具集成**　Rust GUI 支持编辑、校验、预览和生成。同一 ECU 在 GUI 和 CLI 中的诊断规则、
  错误对象一致，输出文件逐字节相同。
- **v1.0 发布**　独立复现构建和测试，发布支持矩阵、偏差、限制与迁移指南，完成许可及兼容性评审。

## 选型条件

AOSAR-EVB-01 Lite（HPM6P81）正在设计，Pro（S32K344）处于规划阶段。两款主板均未完成实机验证。
按驱动能力、时序、资源和许可选择首个验证目标。两款板计划共用可移植 BSW 和验收用例。
各自的板级集成工程负责启动代码、链接脚本、时钟及中断配置、SchM 绑定、驱动和 ECU 配置。

板级调试可复用现有 RTOS，AUTOSAR OS 的服务和时序须单独验证。存储接口参照 R26-11 的
[Fee](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_FlashEEPROMEmulation.pdf)、
[MemAcc](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryAccess.pdf)、
[Mem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_MemoryDriver.pdf)。
旧版 Fls 单独评估适配差异。

[dm]: tx-contract.zh-CN.md#发送超时监控
