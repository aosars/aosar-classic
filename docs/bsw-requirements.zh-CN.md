# BSW 需求覆盖矩阵

[English](bsw-requirements.md) | 简体中文 | [路线图](roadmap.zh-CN.md)

[可筛选矩阵](bsw-requirements.csv) · AUTOSAR CP R26-11 ·
[网络管理](network-management.zh-CN.md)

各模块均为部分实现。[接收](rx-contract.zh-CN.md)和[发送](tx-contract.zh-CN.md)契约
验证了 `host` 和 `host-three` 两套预编译配置下的串行行为。两者都使用单控制器，接收经典 CAN，
默认以标准 ID 发送经典 CAN 和 CAN FD。`host-three` 还接收 CAN FD 并验证扩展 ID 收发。
CAN 驱动为模拟实现，尚无 MCU、OS 或并发环境的验证结论。

## 矩阵读法

1235 个独立条目涵盖 232 个服务、回调和调度接口定义，以及选取的行为、类型、约束、
ECUC 配置与 BSW 通用要求。接口定义包含配置变体和用户回调。138 个主机绑定按定义去重，
多个实例只计一次。这些数量不能换算为合规率。未列出的条款仍待评审。

| 模块 | 条目 | 接口定义 | 主机绑定 | H | P | D | G | V | N |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Com | 360 | 58 | 45 | 310 | 24 | 0 | 23 | 0 | 3 |
| PduR | 85 | 16 | 11 | 50 | 2 | 0 | 30 | 0 | 3 |
| CanTp | 257 | 10 | 10 | 212 | 39 | 1 | 3 | 0 | 2 |
| LSduR | 93 | 8 | 5 | 34 | 23 | 0 | 33 | 0 | 3 |
| CanIf | 157 | 72 | 16 | 81 | 13 | 0 | 57 | 1 | 5 |
| Det | 36 | 6 | 6 | 17 | 7 | 0 | 7 | 3 | 2 |
| SchM | 39 | 18 | 2 | 10 | 3 | 0 | 23 | 3 | 0 |
| CanSM | 68 | 17 | 17 | 55 | 11 | 0 | 0 | 2 | 0 |
| Nm | 17 | 14 | 14 | 4 | 13 | 0 | 0 | 0 | 0 |
| CanNm | 30 | 13 | 12 | 25 | 4 | 0 | 1 | 0 | 0 |
| OsekNm | 3 | 0 | 0 | 3 | 0 | 0 | 0 | 0 | 0 |
| 跨模块 | 90 | 0 | 0 | 54 | 28 | 0 | 6 | 2 | 0 |
| 合计 | 1235 | 232 | 138 | 855 | 167 | 1 | 183 | 11 | 18 |

核查 MISRA C:2025 D3.1 时，按条目查组、实现和测试，反向按源码路径筛选，
对照契约确认具体行为。变更评审还应覆盖辅助函数和被裁剪的路径。
组内路径不能证明每个分支都已追踪。OsekNm 的三项为项目要求。

CSV 逐条标注状态和条款或项目要求链接，并按需列出接口、主机符号和 ECUC 名称。
下表按主题汇总，每组链接一条代表性条款，单项状态可能不同。
`GroupSources` 和 `GroupTests` 为组内相关的仓库路径。测试也可能只验证限制或拒绝行为，
不能证明组内每条要求均已满足。空白表示未记录对应关系。

| 状态 | 含义 |
| --- | --- |
| H | 在限定配置内有主机证据支持该行为 |
| P | 部分实现，或仅支持固定配置 |
| D | 现有接口或行为与规范存在可观察差异 |
| G | 尚缺此能力，是否必需取决于适用条件 |
| V | 缺少要求场景下的验证证据 |
| N | 当前配置关闭或规范明确不适用，不计为覆盖 |

Windows 和 Linux 的调试、Det、`host-three`、发布测试及外部 C99 调用方均已通过。
结合 [ECU 配置校验][cfg]解读这些结果。构建通过无法证明配置表覆盖全部标准变体。

## Com

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| C01 | P | [SWS_Com_00432][C01] | 生命周期 |
| C02 | H | [SWS_Com_00194][C02] | 公共状态查询 |
| C03 | H | [SWS_Com_CONSTR_00102][C03] | 信号布局 |
| C04 | P | [SWS_Com_00007][C04] | 信号类型与转换 |
| C05 | H | [SWS_Com_00123][C05] | 立即接收与读取 |
| C06 | H | [SWS_Com_00398][C06] | 延迟接收与接收监控 |
| C07 | P | [SWS_Com_00197][C07] | 直接发送信号 |
| C08 | H | [SWS_Com_00399][C08] | 发送调度与快照 |
| C09 | P | [SWS_Com_00445][C09] | 超时配置 |
| C10 | H | [SWS_Com_00333][C10] | 发送监控与迟到确认 |
| C11 | P | [SWS_Com_00708][C11] | 取消发送与 Dem |
| C12 | P | [SWS_Com_00784][C12] | 模式、重试与主动发送 |
| C13 | P | [SWS_Com_00627][C13] | 信号组与动态信号 |
| C14 | P | [SWS_Com_91005][C14] | 元数据与零拷贝 |
| C15 | P | [SWS_Com_00203][C15] | 过滤、有效性与更新位 |
| C16 | P | [SWS_Com_00001][C16] | 传输协议与按需取数 |
| C17 | G | [SWS_Com_00400][C17] | 信号网关与大数据路径 |
| C18 | P | [SWS_Com_91016][C18] | 其他通知与调用点 |
| C19 | P | [SWS_Com_91014][C19] | 服务错误与诊断 |
| C20 | H | [SWS_Com_91001][C20] | I-PDU 组 |
| C21 | P | [ECUC_Com_00761][C21] | 缓冲式 TP 会话 |

DM-01 把 C10（`SWS_Com_00333`）与 C06 的接收计时关联起来。
GRP-06 检查 C20（`SWS_Com_00334`）中停组后的缓冲写入。

[Com][com] 初始化未分组的 I-PDU 和各信号，未使用位固定填零。C02 独立于分组功能。
`Com_GetStatus` 通过 `Com_StatusType` 公开生命周期状态。
测试覆盖初始化前、初始化失败、成功和反初始化后。

[布局测试][layout]覆盖单比特布尔值、8、16、32、64 位有符号和无符号整数、大小端和字段重叠。
C05 只更新完整收到的字段。CanIf 拒收的短帧无法触发 Com 的这条分支。
C04 覆盖 IEEE 754 字节序转换，以及浮点和字节数组信号的原始字节复制。
C15 对这两类信号仅允许三种与值无关的过滤算法。
C13 覆盖普通 I-PDU 的动态信号和信号组的影子缓冲区和数组两种访问方式。
主机验证整组原子复制、接收过滤和[发送模式选择](../tests/acceptance/test_com_tx_modes.c)。
TP 信号组传输和目标平台并发访问仍待验证。

C07、C12 和 C13 覆盖普通 I-PDU 的 [MDT、N-Times 和 Retry](com-tx-timing.zh-CN.md#验收契约)，
含重复发送与更新位的互斥约束。
[主动发送](com-explicit-send.zh-CN.md#验收契约)覆盖 TRG-01 至 TRG-16。
C12 和 C14 通过 P04、L11 将临时 CAN_ID_32 传到 I11。
[META-01～24](com-metadata.zh-CN.md#验收契约)覆盖配置、诊断及八个元数据服务，
包括组快照与 CAN FD 回环。Large Data Path 仍待实现。

C18 的 [I-PDU Callout（CAL-01～24）](com-callouts.zh-CN.md#验收契约)
覆盖收发和直接取数。CAL-22 验证四个允许的服务（00381）。
CAL-24 在同一次 CAN FD 回环核对发送 9 字节与接收 12 字节。
接收关联 C05、C06、C14、C15，发送关联 C07、C08、C10、C12～15，按需取数关联 C16。
TP-12 验证 C16 的 TP 否决。C17 的 Large Data Path 互斥约束另行验收。
CAL-17 区分主动服务回调（00492）与提交前回调（00719）。
CAL-23 核对首次提交（主机约定）和重试（00773）前的跨 I-PDU 写入。

[发送路径][comtx]每次调度为每个 I-PDU 最多取一次提交快照。
`Com_SendSignal` 返回 `E_OK` 只表示接受信号更新。另有主动发送模式时，切入 `NONE` 即关闭监控。
无重复发送时，旧请求迟到的成功确认可能结束同一 I-PDU 的新计时，即使新请求已被下层拒绝。
[超时测试][timeout]覆盖该歧义、下层拒绝和回调顺序。配置表直接给出首次和后续间隔，
不同发送信号超时值的最小值推导尚未实现。发送侧 Dem 上报仍关闭。

[GRP-01 至 GRP-08](com-groups.zh-CN.md#验收契约)覆盖多组共享和停组行为。
[DM-01 至 DM-12](../tests/acceptance/test_com_rx_timeout.c)
覆盖接收超时监控、接收更新位和 Dem 测试替身。同一测试集还验证立即和延迟接收通知。
`Com_InvalidateSignal` 和[接收无效值处理](rx-contract.zh-CN.md)覆盖独立信号和信号组。
任一成员[过滤](rx-contract.zh-CN.md#信号过滤)未通过时丢弃整组。
[发送更新位](tx-contract.zh-CN.md#发送更新位)已验证三种清除时机。
`Com_TriggerTransmit` 已在 Com 边界直接验证。
[跨模块取数（PULL-01～24）](com-trigger-transmit.zh-CN.md#验收契约)覆盖 P09、L07、I12
和 B17。主机验证单分区的混合路由，结合 C08、C10、C12～16 和 C18
核对[提交与回拉](../tests/acceptance/test_com_pull.c)。

[META-11](../tests/acceptance/test_com_trigger.c) 验证超时通知更新动态长度
（C13 `SWS_Com_00832`）和持久 ID（C14 `SWS_Com_00887`）后的直发行为，
覆盖有无临时 ID 两种情况。PULL-19 另验证同步回拉及回调内提交信号组。

[TP 验收](com-tp.zh-CN.md#验收契约)核对 B18 类型、单播绑定和存储。
独立 ECU 分别验证 DET 开关两侧的 PduR [接收](../tests/unit/Com/test_com_tp.c)和
[发送](../tests/unit/Com/tptx/test_tp_tx.c)。TP 停组错误通知仅覆盖触发型信号（00479）。

- TP-01～04 关联 B18、B19、C13、C21 和 P08，TP-03 核对定长配置（CONSTR_00754）。
- TP-05～16 关联 C05～06、C13～16、C18 和 C21。TP-10 核对 00574、00575、00794，
  TP-14 核对 00301、00882、00883。
- TP-17～32 关联 C07～16、C18、C20～21 和 P08～09。TP-30、31 用替身验证
  C11 的 00708 和 P09 的 00710、00722、00700。TP-30 注入拒绝。
  TP-31 核对在途取消（T01，00274、00243、00255、00256）。

## PduR

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| P01 | H | [SWS_PduR_00334][P01] | 预编译启动与路由门控 |
| P02 | H | [SWS_PduR_00362][P02] | 直接接收 |
| P03 | H | [SWS_PduR_00406][P03] | 单播与确认 |
| P04 | P | [SWS_PduR_00766][P04] | 路由表与句柄域 |
| P05 | P | [SWS_PduR_00824][P05] | Det 上报 |
| P06 | G | [SWS_PduR_00615][P06] | 路由组 |
| P07 | G | [SWS_PduR_00164][P07] | 汇聚、分发与网关 |
| P08 | P | [SWS_PduR_00507][P08] | 传输协议会话 |
| P09 | P | [SWS_PduR_00369][P09] | 按需取数、取消与释放 |
| P10 | G | [SWS_PduR_00341][P10] | 配置标识与分区 |
| P11 | N | [SWS_PduR_00287][P11] | 零开销路由 |
| P12 | H | [SWS_PduR_00762][P12] | 头文件版本标识 |

[PduR][pdur] 校验静态路径后才允许路由。直接接收保留长度和载荷。
[发送测试][pt]区分下层即时返回和异步确认，确认句柄单独映射。
P05 在路由调用中用调用方模块 ID 作为 Det 实例号，主机初始化路径固定传零。

P12 各头文件通过 `Aosar_Version.h` 提供软件和规范版本。
预编译表不支持切换配置。路由组、网关队列和多播确认汇总待实现。
当前关闭零开销路由。

先验证请求在途时禁用、重新启用路由组的行为，再扩展多目的路由。
TP 单播直接转发五个回调，不另存 SDU。P08 仍缺多播重试处理（00871）。

## CanTp

[R26-11 规范][T01]正文定义了 191 个 CanTp SWS 和 66 个 ECUC 编号，
含第 8.3 节的十个接口。每个定义只计一次，排除附录 A 的不适用映射和附录 B 的变更历史。
统计范围不涵盖 ISO 15765-2 和 BSW 通用规范的全部要求。

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| T01 | H/P/G | [SWS_CanTp_00208][T01] | 接口与生命周期 |
| T02 | H/P | [SWS_CanTp_00079][T02] | 接收与流控 |
| T03 | H | [SWS_CanTp_00086][T03] | 发送与通道 |
| T04 | H/P | [SWS_CanTp_00351][T04] | 帧布局与寻址 |
| T05 | H/P | [SWS_CanTp_00164][T05] | 协议计时 |
| T06 | H/P/D/N | [SWS_CanTp_00352][T06] | 诊断 |
| T07 | H | [SWS_CanTp_00372][T07] | IdsM 安全事件 |
| T08 | P/G/N | [SWS_CanTp_00147][T08] | 配置模型与工具 |

[生命周期测试](../tests/unit/CanTp/test_lifecycle.c)直接设置计时状态。
[帧测试](../tests/integration/cantp/test_frames.c)验证双层路由、多帧收发、BS 变更、
WAIT、取消和超时。TP-36 核对启动 N_As 前，剩余 STmin 和取数忙共用 N_Cs。
另核对双总线 OVFLW 隔离、N_Br 和 N_Ar（00122）。N_Br 最后一拍，CTS 和 WAIT
可复用已到期的 BUSY 取数预约（00224、00341）。无反向 FC 的物理路由也提交合法 FF
（00079），但不启动 N_Br（00166，P）。上层拒绝 FF 时未授予缓冲区，
OVFLW 确认超时会报告 N_Ar，不再通知上层（00311，P）。
两种总线的同地址新 FF 均可在迟到确认后继续并完成。
[无反向 FC 或配额耗尽](cantp.zh-CN.md#接收)会导致部分回复
无法发送，00318 记为 P。
[待发测试](../tests/integration/cantp/test_pending.c)核对同步确认、延迟确认、嵌套拒收及
下层拒绝（00342）时的共享句柄配额。OVFLW 同步确认后，另一通道可发送 CTS
或首次取数（00248）。
[单向测试](../tests/unit/CanTp/test_endpoints.c)覆盖单帧超出
上层容量、最长 4096 字节的 FD 收发、同步确认和 STmin。
DET 开关两侧均拒绝已裁剪方向的 N-SDU、非法计时参数及缺少反向 FC 的物理多帧接收
（ECUC 00259）。关闭 DET 时，拒绝重新初始化后仍保留原路由。
[交叉构建](../tests/integration/cantp/cross.cmake)在 Linux x86-64 上检查五路双控制器 ECU，
拒绝为零的 N_Cs、关闭 FD 支持的 FD 路由和 9 字节 FD 容量。
接受修正后的配置，并在 Com 纯接收时保留五路反向 FC（00147）。
目标专用变体仍需验证。
[编译检查](../tests/integration/cantp/CMakeLists.txt)覆盖 PduR 和 LSduR 的 TP 路由，
含反向 FC。若 `#if` 中计数为负，或预处理和 C 编译选用的方向不一致，构建失败。
无表时检查两个参数接口开关和两个阶段的 LSduR TP 帧零计数。
[路由测试](../tests/support/cantp_service.h)核对链接、关闭状态调用和无效句柄
（00031、00293）。DET 开关两侧均检查空闲取消（00254、00260）。
[TP-39](cantp.zh-CN.md#tp-39-停机换表与嵌套接收)验证关闭时更新构建后参数（00169）
及不同句柄的嵌套接收指示（00214）。[可控替身](../tests/integration/cantp/test_pending.c)
在 PTX-20 核对不同 ID 的嵌套发送、取消（00212、00246），在 PTX-17 核对嵌套发送确认
（00215）。H 仅覆盖串行主机同步调用，变体加载和中断并发仍待验证。
TP-36 核对 [BS 和 STmin 动态调整](cantp.zh-CN.md#接收参数)（00091）
及地址变更后的参数取值（00338）。只读构建在关闭修改接口后核对非零默认值。

[Com 回环](../tests/integration/cantp/stack/test_stack.c)和可控替身联合覆盖
[TP-33～36](cantp.zh-CN.md#验收契约)。原生配置检查器校验同一套
[ECU 表](../tests/integration/cantp/stack/ecu.c)。
TP-33 覆盖 T02～03，TP-34、35 覆盖 T04，
TP-36 联合验证 T01～06、B19、P08～09 和 L02～04。
TP-36 用 `test_frames.c` 核对本地 WAIT 确认与中止
（00223、00341、00364、00373、ECUC_CanTp_00245/00251）。
Com 回环注入对端 WAIT 验证 N_Bs。TP-36 还核对
共享路由（00248、00094）及同通道和跨通道的接收超时钩子
（00311、00313、00362、00366、00124）。另核对在途发送取消成功
（00243、00255、00256）及到期时拒绝取消并保留超时诊断
（00229、00361、00363、00365）。
Com 回环还验证 C21 会话、C15 更新位（00062、00577）
和 I18 单帧同步确认（00072）。

[ADR-01～06](cantp-addressing.zh-CN.md#验收契约)由
[test_config](../tests/unit/CanTp/test_config.c)静态检查能力、地址容器、范围和 PF。
ADR-16 检查共享键和 [CanIf 过滤选择](../tests/integration/cantp/test_frames.c)。
经典 CAN 和 CAN FD 均按两种表项顺序检查前缀重叠和 Extended FC 目标地址不同的情况
（00094、00328）。ADR-21 检查通道推导、原生校验与
[初始化](../tests/unit/CanTp/test_lifecycle.c)时的容量和 FDF（00147、ECUC 00305）。
[ADR-25](cantp-addressing.zh-CN.md#验收契约)检查默认开启的 FD 开关，拒绝超出
编译能力的表，并在交叉构建中验证单独修改头文件的效果（ECUC 00305）。
配置工具尚未校验完整 ECUC 模型，00147 保留为 P。
ADR-22 结合 ADR-01～20 验证收发五种寻址格式和两种通信类型
（ECUC 00281/00262、00250/00270），核对 N_TA、N_SA 和 N_AE 容器的必填条件及
字节范围（00139/00255、00253/00254、00284/00285）。通道推导和初始化也检查
ID 位宽、静态地址对和 CAN_ID_32 能力。原生检查器另查主机 PF 规则。
[TP-35 回环](cantp.zh-CN.md#tp-35-填充)验证填充值、短帧填充开关和 FD 长度取整
（00059、ECUC 00298/00249/00269）。验证限于手写主机表及停机换表，
不含变体加载和生成、ECUC 默认值处理或 PduLength 导入（00354）。
ADR-07～09 覆盖动态 ID 固定连接（ECUC 00302）。
[Com 回环](../tests/integration/cantp/stack/test_stack.c)在两种总线上检查两种格式，
包括错址和反向流控。`cantp_specific_layout` 校验经典 CAN 的 Mixed 29 和 CAN FD 的
Normal Fixed 与通用连接共存的配置。[受控对端](../tests/integration/cantp/test_pending.c)
检查这两种组合的排队发送和反向 OVFLW。原有组合还检查超时期限和 Normal Fixed 共享句柄。

[ADR-10～15](../tests/integration/cantp/test_generic.c) 在 PduR 和 LSduR 边界验证
两种总线上的四种通用寻址格式（ECUC 00303、SWS 00330～00337、00124），核对平台字节序、
反向 FC、错址时 N_Cr 和 N_Bs 期限不变，以及有无帧元数据时的重启行为。
ADR-16～20 检查共享句柄选路、元数据顺序（B19）、排队后取消或 N_Bs 到期再换址、
单帧上限和 FD 短帧接收。两套 Com 回环在两种总线上分别核对两种 29 位格式的收发结束次数。

[ADR-23](cantp-addressing.zh-CN.md#验收契约)独立校验三类句柄范围。
对 00035，每个 Tx 行的 SF、FF 和 CF
共用一个数据帧句柄，每个 Rx 行至多选择一个反向 FC 帧句柄。
帧测试通过重排后的 LSduR 槽验证两条路径。ADR-28 验证 16 位 N-SDU ID 的上限，
拒绝指向空位的 PduR 发送路由。两种总线均在五路 Com 配置中使用 ID 65535。

ADR-29 在通道推导、原生校验和初始化时分别拒绝同方向内重复的 N-SDU ID、
PduR 回调和 LSduR 端点。[生命周期测试](../tests/unit/CanTp/test_lifecycle.c)
验证接收侧句柄重复时原配置和发送期限保持不变。
[排队对端](../tests/integration/cantp/test_pending.c)在两种总线收发活动期间
检查发送侧的重复句柄。符号 ID 生成、Pdu 引用解析和完整 ECUC 一致性检查仍待补齐，
因此 ECUC 00301、00268、00241、00261 和 SWS 00147 保留为 P。

[TP-38](cantp.zh-CN.md#tp-38-块大小与连续-wait)在两种总线上覆盖 BS（ECUC 00276）
和 WFTmax（00251）。单向替身对 CF 计数到第 255 帧，帧测试检查连续
65535 个 WAIT 的上限及 CTS 清零。STmin（00252）仍为部分覆盖，当前表使用
总线编码，尚未转换以秒为单位的 ECUC 值。

[TP-37](cantp.zh-CN.md#tp-37-通道归属与异常帧)验证异常帧和共享接收通道归属
（00057、00288），结合通用寻址和 PTX-19 核对队列关闭及开启时的重复 ID
（00206、00287）。无效配置替换在 DET 钩子执行时仍保留原活动发送期限。
[TP-40](cantp.zh-CN.md#tp-40-序号回绕与恢复)验证初始化失败、序号错误和 N_Cr 超时后
模块保持原有 OFF 或 ON 状态（00008），并核对全部 16 个运行时错误码（00352）。
4 位序号只能支持本地缺帧和乱序分类（00367～00368，P）。

[ADR-24](cantp-addressing.zh-CN.md#验收契约)验证 Extended 和 Mixed 11 共享的接收 FC
选路。交叉构建拒绝有歧义的 Standard 数据和 FC 句柄。ADR-26 在原生校验和仅接收的
交叉构建中检查发送 FC 前缀，[回环对端](../tests/integration/cantp/test_pending.c)
在两种总线上区分共享回复（00094）。ADR-27 按两种表项顺序检查 Standard、Extended
和 Mixed 11 以不同 PCI 偏移共享接收句柄。结合共享发送确认，主机已覆盖可唯一选路的
N-PDU 复用（00328）。原生检查器在本机构建和交叉构建中均拒绝地址与 PCI 范围重叠。
ADR-29 还检查备用帧端点。[ADR-30](cantp-addressing.zh-CN.md#验收契约)通过受控对端
验证本地 ID 65535 的数据帧和 FC 收发，以及双向 PduR 回调 ID 65535，
并在共享句柄容量上限编译 CanIf、LSduR 和 ECU 检查器。

[ADR-31](cantp-addressing.zh-CN.md#验收契约)在两种总线上错开帧、路由和确认句柄，
检查数据与 FC 的四类绑定（ECUC 00256、00259、00271、00274）。原生检查器拒绝
接收、发送和确认错路，包含返回方向仅有 FC 的配置。该证据限于手写表。
符号 ID 生成（00258、00273、00286、00287）、N-PDU 和 N-SDU 引用解析
（00257、00260、00272、00275 及 00241、00261）和完整工具校验（SWS 00147）
仍未覆盖。

[ADR-32](cantp-addressing.zh-CN.md#验收契约)将这四类绑定的收发帧独立编号，
检查 FD 容量（00354）、反向 FC 选路和确认句柄边界（00215），包括 OVFLW
路径（00318）。两种总线上，CTS 在 N_Ar 到期前后收到失败确认均不改变发送端
原有的 N_Bs 截止时间（00311、00315、00316、00362、00363）。测试使用手写帧长
和微秒计时。EcuC 帧长推导、秒值转换（ECUC 00277、00264）及拒绝 FF 时的
既有例外仍待处理。

[ADR-33](cantp-addressing.zh-CN.md#验收契约)检查独立的收发容量并拒绝未同步的
CanIf 发送配置（00147、00354 及 ECUC 00256、00257、00274、00275）。
全部帧长均验证 RX_DL 与上层交付（00350、00116）。TX_DL 为 8 时，两种
总线的末帧均保持 5 字节。更大的 FD 档位验证从 9 字节取整到 12 字节，
上层不接收三个填充字节（00351、00116）。BS 为 2 时，按有效载荷空间检查
零长轮询、WAIT 和 CTS（00082、00222、00224、00278、00325、00341）。
两次 WAIT 和两次 CTS 均保持 BS、STmin 和反向地址（00067、00332）。
缓冲区不足时，每次 N_Br 超时均上报运行时错误（00364）。

[ADR-34](cantp-addressing.zh-CN.md#验收契约)补测接收 12 字节、发送 64 字节
时的 CanIf 一致性（00147、00354 及上述四项 ECUC 绑定）。分开验证 N_Br
轮询与 N_Ar 等待确认的时限（00166、00222、00341、ECUC 00245、00277）。
第二次 WAIT 未及时确认时接收失败（00311、00362）。迟到确认不改变从首次
收到 WAIT 起算的 N_Bs，发送在原期限失败（00315、00316、00363、ECUC
00264）。测试使用编码后的 STmin（ECUC 00252）和微秒计时。无反向 FC
及拒绝 FF 的例外、ECUC 生成及秒值转换、完整 ISO 覆盖（00033）仍待补齐。

[ADR-35](cantp-addressing.zh-CN.md#验收契约)在 WAIT 本地确认和对端收到
WAIT 之间执行一次 N_Br 轮询（00222、00341、ECUC 00245）。下一次 WAIT
超时后，迟到确认无论成功或失败，接收失败指示都只有一次（00311、00362、
ECUC 00277）。N_Bs 从对端收到 WAIT 起算。六拍和十拍两种期限下，发送失败
回调和诊断均不得提前（00315、00316、00363、ECUC 00264）。交叉构建检查
接收 16 字节、发送 48 字节时的 CanIf 一致性（00147、00354）。

[ADR-36](cantp-addressing.zh-CN.md#验收契约)检查收到一次或两次 WAIT 后
没有 CTS 时的完整 N_Bs，涵盖非整周期（00315、00316、00363、ECUC 00264）。
接收端继续轮询并发送 WAIT，直至下一次 WAIT 未获确认（00222、00341、00364）。
N_Ar 超时后，无论迟到确认成功或失败，接收端都只指示一次失败（00311、
00362、ECUC 00277）。交叉构建验证接收 48 字节、发送 16 字节的配置，
并检查对端时限相差一微秒的边界（00147、00354、ECUC 00245、00264）。
仍使用手写帧长和微秒计时。

[ADR-37](cantp-addressing.zh-CN.md#验收契约)验证双方超时后补交 WAIT 确认时，
收发双方仍各只通知一次失败，原有诊断不变（00311、00315、00316、00362、
00363）。交叉构建在有、无抖动时逐条检查接收路由的对端预算（ECUC 00245、
00277、00264），并互换 12 和 32 字节的 FD 收发容量（00147、00354）。
六项仍为部分覆盖，尚涉及未取得上层缓冲区时的 OVFLW 处理、ECUC 时间转换
以及配置工具校验，包括从 EcuC 推导帧长。

[ADR-38](cantp-addressing.zh-CN.md#验收契约)在 N_Bs 超时后再延迟 14 拍，
检查有无额外的缓冲区申请、数据拷贝、重复回调和诊断（00311、00315、
00316、00362、00363、ECUC 00264）。交叉构建检查本地计时参数不同的路由、
对端预算等值拒绝（ECUC 00245、00277），以及 20 和 24 字节 FD 收发容量
互换的两种配置（00147、00354）。六项部分覆盖的限制与 ADR-37 相同。

[ADR-39](cantp-addressing.zh-CN.md#验收契约)逐拍检查 WAIT 延迟确认期间
的状态，以及成功或失败确认后的立即复用（00311、00315、00316、00362、
00363、ECUC 00264）。在迟到确认前送入第二个 FF，验证成功和失败确认
均能释放 FC 句柄，让等待中的 CTS 发出（00215）。该用例在同一通道上
串行执行。五条接收路由各自验证两种计时拆分，另检查 1296 个
对端时限边界（ECUC 00245、00277），并拒绝与 FD 收发容量均不匹配的
CanIf 输出（00147、00354）。这六项部分覆盖补充了主机证据，ECU 配置表
仍由手工编写。

[ADR-40](cantp-addressing.zh-CN.md#验收契约)验证 STmin 占用部分 N_Cs，
上层返回 BUSY 后重试仍能提交最后一个 CF（00089、00167、00184、
ECUC 00252、00265）。N_Cs 或 N_As 到期仅通知一次发送失败（00280、
00310）。CF1 重启 N_Cr，到期后独立通知接收失败（00312、00313）。
检查三类超时诊断（00361、00365、00366、ECUC 00263、00279），
并验证迟到确认前拒绝复用数据帧句柄（00075）。
五条发送路由和 1296 次发送预算边界检查补充配置一致性证据（00147）。
五项仍为部分覆盖，尚需 ECUC 转换和配置工具校验。主机拍数无法证明
目标机的实际时序。

[ADR-41](cantp-addressing.zh-CN.md#验收契约)检查 STmin 修改、接收期间
的参数锁定、读回和跨地址复用（00091、00303、00304、00323、00338）。
两个 CTS 都保持配置参数（00067）。以 100 微秒周期验证 CF 时序和发送
完成通知（00164、00300、00090）。0x7F 与 0x80 对照、N_Cs 最后一拍及
本地 N_Cr 限值（含超过 32 位的乘积）补充了 00033、00147 和
ECUC 00240、00252、00265、00279 的证据。以上六项仍为部分覆盖，
尚需补齐其他 ISO 行为、ECUC 时间转换和配置工具验证。

[ADR-42](cantp-addressing.zh-CN.md#验收契约)延迟第二个 CTS，检查两次
发出的流控参数保持一致（00067）。验证剩余 STmin、发送取数忙时逐拍
重试且无接收轮询或收发游标推进，以及发送成功通知（00164、00300、
00167、00184、00090），并检查 N_Cs 和 N_Cr 独立到期后的失败通知与
诊断（00280、00312、00313、00365、00366）。
保留值回退和本地、对端预算的独立校验补充了 00033、00147 和 ECUC
00240、00252、00263、00265、00279 的主机证据。这七项仍为部分覆盖。
测试采用手写微秒值和串行调度，未验证 ECUC 导入或目标机实际时序。

[ADR-43](cantp-addressing.zh-CN.md#验收契约)分开验证 CTS 确认和交付
（00067、00164、00300、00312），检查最后一次取数重试和成功恢复
（00089、00090、00167、00184）、N_Cs 和 N_Cr 超时（00280、00313、
00365、00366），以及重新起计的 N_As、句柄保留与迟到确认（00075、
00310、00361）。丢失第二个 CTS 时，检查 CF1 之后的 N_Ar 和 N_Bs
（00311、00315、00316、00362、00363、ECUC 00277、00264）。
剩余间隔和逐路由交叉构建为 ADR-42 的七项部分覆盖需求补充证据。
这七项及 00311、ECUC 00277、00264 仍为部分覆盖。未取得上层缓冲区时
的 OVFLW 例外仍适用，完整 ISO 验证、ECUC 转换和目标机时序验证仍待完成。

[ADR-44](cantp-addressing.zh-CN.md#验收契约)检查最后一拍有效的 CTS，
以及 N_Bs 到期后接收仍在进行时忽略迟到的 CTS（00057、00067、00312、
00313、00315、00316、00363、00366）。交付时 N_Bs 余一拍，复查 CF
取数重试、超时、迟到确认和恢复（00075、00089、00090、00164、00167、
00184、00280、00300、00310、00361、00365）。单独检查未确认 CTS 引发
的 N_Ar 超时和双方失败后的迟到确认（00311、00362）。这些用例和逐路由
交叉构建为 ADR-43 的十项部分覆盖需求补充证据，覆盖等级不变。

[ADR-45](cantp-addressing.zh-CN.md#验收契约) 检查到期当拍在收发两次失败
通知之间同步交付 CTS（00057、00312、00313、00315、00316、00363、00366）。
时间戳回退后复查通道推导（00289）、读取开关和 FD 支持（ECUC 00300、00305）。
原生库仅在启用时导出读取服务。先构建 CanTp 仍应拒绝两种错误输入，校验后再
构建 PduR 则检查发送 ID 为 4 和 65535 时的路由。以上用例和串行计时检查
为 00033、00147 以及 ECUC 00240、00264、00265、00268、00279 补充证据。
七项仍为部分覆盖，尚需更完整的 ISO 验证、配置工具和目标机计时证据。

[ADR-46](cantp-addressing.zh-CN.md#验收契约)在同一通道上错开收发 ID。
两种取消顺序验证各方向独立终止及失败通知（00255、00256、00263），
接收结束后立即解除参数锁定（00303、00304）。交叉构建按各自上限校验
收发 ID，并验证单侧错误修正后可恢复。手写配置表为 00147 和 ECUC
00301、00268 补充证据。三项仍为部分覆盖，待配置工具验证自动编号、
引用解析和一致性检查。

[ADR-47](cantp-addressing.zh-CN.md#验收契约)用六组收发 ID 验证两种取消
顺序（00255、00256、00263），检查取消和重新接收前后的 BS 写入、读取及
锁定（00302、00323、00303、00304）。下一次接收声明 BS 为 3，恰好收到
三帧 CF 后再次授权（00278、ECUC 00276）。八组容量的连续拒绝和恢复后
两种链接对象的读回检查为 00147、ECUC 00301 和 00268 补充证据。
上述三项配置工具相关需求仍为部分覆盖。

[ADR-48](cantp-addressing.zh-CN.md#验收契约)检查连续两个满块的 BS 和 STmin
保持不变，以及报文恰好在块末结束时不再授权（00067、00278、ECUC 00276）。
区分等待最后一帧之前和期间的取消结果（00263、00262），验证 BS 修改、
锁定和读回（00302–00304、00323）。第二组 Mixed 29 地址验证元数据、
反向 FC 和参数沿用（00331、00332、00338）。保持缩容、只修正 ID 的测试为
00147、ECUC 00301 和 00268 补充证据。手写配置表仍仅部分覆盖这三项。

[ADR-49](cantp-addressing.zh-CN.md#验收契约)对比最后一个 CTS 确认前后
的取消结果（00261–00263、00312），并在迟到确认后读回 BS
（00302–00304、00323）。换用第二组通用地址后，两次 CTS 均通告更新后的
BS 2，且在 CF2 后续发（00338）。独立数据标记可检出误复制 PCI 的情况。
CF6、CF7 和单字节尾段用例检查授权和数据交付
（00067、00224、00269、00278、00332、ECUC 00276）。新增五组容量为
00147、ECUC 00301 和 00268 补充证据。主机已检查范围和唯一性，配置工具
校验、ID 自动分配和符号名生成仍待验证。

[ADR-50](cantp-addressing.zh-CN.md#验收契约)检查 CF6、CF7 的单字节末帧、
反向授权和取消后的 BS 沿用（00067、00224、00261–00263、00269、00278、
00302–00304、00323、00332、ECUC 00276）。通过第三个 CTS 区分 N_Ar 和
N_Cr（00311–00313、00362、00366）。RX_COM 按运行时错误上报，保留
00229 的偏差。未获上层缓冲区的 OVFLW 例外使 00311 仍为部分覆盖。
ECUC 00277 和 00279 仍缺秒值转换。拒绝已占用 ID 和跨位图分组修正 ID
为 00147、ECUC 00301 和 00268 补充证据，仍待配置工具和符号生成验证。

[ADR-51](cantp-addressing.zh-CN.md#验收契约)检查相应期限到期前一拍的取消
和末帧交付（00261–00263、00269、00312），以及 BS 锁定和换地址沿用
（00302–00304、00323、00338），包括反向授权和分块边界（00067、00224、
00278、00332、ECUC 00276）。两种 CF7 长度都验证超时恢复（00311–00313、
00362、00366、ECUC 00277、00279），保留 00229 的偏差。已占用稀疏 ID 的
查重及完整读回为 00147、ECUC 00301 和 00268 补充证据。六项部分覆盖
需求仍受 ADR-50 所述限制。

[ADR-52](cantp-addressing.zh-CN.md#验收契约)在 ADR-51 基础上错开 CF
到达时刻（00262、00269、00312），检查取消或超时后 CTS 成功和失败确认
（00084、00215、00261、00263、00311–00313、00362、00366、ECUC 00277、
00279）、BS 锁定、复用及反向授权（00067、00224、00278、00302–00304、
00323、00332、00338、ECUC 00276）。保留 00229 的偏差。末组位图查重
和回调 ID 读回补强 00147、ECUC 00301 和 00268。六项部分覆盖需求仍缺
未获上层缓冲区时的 OVFLW、秒值转换或配置工具输出的证据。

[ADR-53](cantp-addressing.zh-CN.md#验收契约)检查 CF5 续时、末帧 CF6 交付
或超时及诊断顺序（00262、00269、00312–00313、00366、ECUC 00279），
以及取消和 N_Ar 超时后迟到的 CTS 确认（00084、00215、00261、00263、
00311、00362、ECUC 00277）。立即复用时核对 BS、地址及下一块的边界
（00067、00224、00278、00302–00304、00323、00332、00338、ECUC 00276）。
保留 00229 的偏差。乱序高位 ID 补强 00147、ECUC 00301 和 00268。
六项部分覆盖需求的限制见 ADR-52。

[ADR-54](cantp-addressing.zh-CN.md#验收契约)将 ADR-53 的追踪扩展到
非末帧 CF6 缺失、CF5 到达前的全部有效间隔，以及延迟 2、7、255 拍的
两种 CTS 确认结果。00311 和 ECUC 00277/00279 新增的主机证据覆盖 CTS
及整数计时设置。未取得上层缓冲区时的 OVFLW 和 ECUC 秒值转换仍待验证。
跨字和跨组的降序 ID 补强 00147 和 ECUC 00301/00268，工具生成 ID 和
配置校验仍为部分覆盖。保留 00229 的偏差。

[ADR-55](cantp-addressing.zh-CN.md#验收契约)检查两段独立 CF 间隔和剩两帧
时的取消（00261–00263、00312–00313、00366、ECUC 00279）。旧 CTS 迟到
确认后，两个地址均执行 ADR-54 的 BS 和交付检查，包括 N_Ar 到期后的复用
（00215、00311、00338、00362、ECUC 00277）。独立标记用于核对复用后
各 CF 交付的是本次数据（00269）。新增两组降序 ID 补强
00147 和 ECUC 00301/00268。六项部分覆盖需求及 00229 的偏差沿用
ADR-54 所述限制。

[ADR-56](cantp-addressing.zh-CN.md#验收契约)检查 CF7 超时（00262、
00312–00313、00366、ECUC 00279）、两个地址复用后再次取消（00261–00263、
00338）和固定 BS（ECUC 00276、00299、00300）。OVFLW 在 N_Ar 到期
前后的失败确认补强 00311、00318、00362、00370 和 ECUC 00277。保留
00229 的偏差。未获得缓冲区时的通知策略、缺少 FC 路由及队列饱和仍限制覆盖。
新增 ID 排列补强 00147 和 ECUC 00301/00268。七项部分覆盖需求的主机
证据仍不覆盖 ECUC 秒值转换和配置工具生成。

[ADR-57](cantp-addressing.zh-CN.md#验收契约)检查 CF7 超时当拍两个地址
分别首次复用（00312–00313、00366、ECUC 00279），以及固定 BS 1
时的再次取消（00261–00263、00338）。OVFLW 用例区分旧 N_Ar 和新 FF
的 N_Br，包括两者同拍到期（00166、00311、00318、00362、00364、
00370、ECUC 00245/00277）。回环测试可观察到期时刻，无法据此确定计时器
与上层调用的先后。新增的 ID 排列补强 00147 和 ECUC 00301/00268。
九项部分覆盖需求仍受无反向 FC、未取得缓冲区、队列容量、ECUC 秒值
转换及配置工具的限制。保留 00229 诊断偏差。

[ADR-58](cantp-addressing.zh-CN.md#验收契约)补强 CTS 确认和 CF7 超时
当拍首次复用（00215、00261–00263、00312–00313、00338、00366、
ECUC 00279）。[回环](../tests/integration/cantp/stack/test_stack.c)
核对 OVFLW 占用句柄时的 N_Br 轮询（00222），区分两个到期时刻
（00166、00311、00318、00362、00364、00370、ECUC 00245/00277）。
新增两对 ID 补强 00147 和 ECUC 00301/00268。九项部分覆盖需求和
00229 偏差沿用 ADR-57 的限制。轮询记录只观察 Com 调用，不读取
私有计时器。新 FF 在第 2 拍到达时，另核对 CTS 确认前后各一拍均未
增加轮询（00222、00312）。

[ADR-59](cantp-addressing.zh-CN.md#验收契约)在[上层回调入口](../tests/integration/cantp/test_frames.c)
检查 N_Br 和 N_Cr（00166、00312、ECUC 00279）。[OVFLW 回环](cantp.zh-CN.md)
区分两个到期时刻、逐拍轮询及诊断顺序（00222、00311、00318、00362、
00364、00370、ECUC 00245/00277）。倒序 ID 补强 00147 和 ECUC 00301/00268。
无反向 FC 的物理路由仍在未启动 N_Br 时向上层提交 FF，00166 保留 P。
其余八项部分覆盖需求与 00229 偏差沿用 ADR-58 的限制。

[ADR-60](cantp-addressing.zh-CN.md#验收契约)区分 CF4 结束第二个满块后
仍有数据和整条消息结束两种情况（00166、00312、ECUC 00279）。
[八组预算](cantp.zh-CN.md)覆盖 OVFLW 到期、轮询与恢复（00222、
00311、00318、00362、00364、00370、ECUC 00245/00277）。新增两对
倒序 ID 补强 00147 和 ECUC 00301/00268。ECUC 生成、时间换算、
有限回复容量及无反向 FC 的路由仍有限制。未取得上层缓冲区时，OVFLW
超时仍无上层通知。九项保留 P，00229 保留偏差。
[失败回归](../tests/integration/cantp/stack/check_sweep.cmake)仅验证
主机测试夹具的清理与输出隔离。

[ADR-61](cantp-addressing.zh-CN.md#验收契约)将[回调入口检查](../tests/integration/cantp/test_frames.c)
延伸至 CF15（00166、00312、ECUC 00279）。[回环](cantp.zh-CN.md)覆盖
1～4 拍的全部 16 种配对，检查轮询、OVFLW 确认、诊断及恢复（00222、
00311、00318、00362、00364、00370、ECUC 00245/00277）。
[升序 ID](bsw-configuration.zh-CN.md)补强 00147 和 ECUC 00301/00268。
九项保留 P，00229 保留偏差，限制同上。

[ADR-62](cantp-addressing.zh-CN.md#验收契约)逐帧检查至 CF16 的
[复制入口计时](../tests/integration/cantp/test_frames.c)（00166、00312、
ECUC 00279）。[两组 OVFLW 端点](cantp.zh-CN.md)补强 00222、00311、
00318、00362、00364、00370 和 ECUC 00245/00277。
[两对倒序 ID](bsw-configuration.zh-CN.md)补强 00147 和 ECUC 00301/00268。
九项保留 P，00229 保留偏差，限制同上。

[ADR-63](cantp-addressing.zh-CN.md#验收契约)在[回调测试](../tests/integration/cantp/test_frames.c)
中交换两路本地 N_Br（00166、00312、ECUC 00279）。
[计时端点交叉配对](cantp.zh-CN.md)补强 00222、00311、00318、00362、
00364、00370 和 ECUC 00245/00277。[升序稀疏 ID](bsw-configuration.zh-CN.md)
补强 00147 和 ECUC 00301/00268。九项保留 P，00229 保留偏差，限制不变。

[ADR-64](cantp-addressing.zh-CN.md#验收契约)在两种 N_Br 顺序下对每种
FD 长度验证两种等待拍数（00166、00312、ECUC 00279）。
[端点内侧计时](cantp.zh-CN.md)验证轮询、超时顺序和恢复（00222、
00311、00318、00362、00364、00370、ECUC 00245/00277）。
[另外两处位图边界](bsw-configuration.zh-CN.md)补强 00147 和 ECUC
00301/00268。九项保留 P，00229 保留偏差。

[ADR-65](cantp-addressing.zh-CN.md#验收契约)检查 CF 到达前的 N_Cr
余量和上层回调入口的计时值，覆盖 FD 交替等待（00166、00312、
ECUC 00279）。[两路计时同时靠近下限或上限](cantp.zh-CN.md)补强轮询、超时和
恢复检查（00222、00311、00318、00362、00364、00370、ECUC
00245/00277）。[倒序 ID 配对](bsw-configuration.zh-CN.md)补强
00147 和 ECUC 00301/00268。九项保留 P，00229 保留偏差。

[ADR-66](cantp-addressing.zh-CN.md#验收契约)检查 FD 零拍间隔下
CF 到达前的完整 N_Cr 和回调入口的计时值（00166、00312、ECUC
00279）。[周期中点配对](cantp.zh-CN.md)补强 OVFLW 轮询、超时诊断及
恢复（00222、00311、00318、00362、00364、00370、ECUC 00245/00277）。
[另两组稀疏 ID](bsw-configuration.zh-CN.md)验证拒绝与修复
（00147、ECUC 00301/00268）。九项保留 P，00229 保留偏差。

[ADR-67](cantp-addressing.zh-CN.md#验收契约)独立改变经典 CAN 和
FD 的等待拍数，核对 N_Cr 余量和回调入口的计时状态（00166、00312、
ECUC 00279）。[相同计时偏移](cantp.zh-CN.md)覆盖 OVFLW 轮询、诊断和
恢复（00222、00311、00318、00362、00364、00370、ECUC 00245/00277）。
[升序稀疏 ID](bsw-configuration.zh-CN.md)覆盖拒绝、修复和 PduR
接收目标读回（00147、ECUC 00301/00268）。反向 FC 可用性、上层缓冲区
归属、回复资源和 ECUC 工具仍限制验证范围。九项保留 P，00229 保留偏差。

[ADR-68](cantp-addressing.zh-CN.md#验收契约)在交付前、重装时及
到期时核对[两路独立的接收计时](cantp.zh-CN.md)（00166、00312、
00313、00366、ECUC 00245/00279）。核对 PduR 失败通知先于 Det 上报，
且迟到 CF 不改变已收载荷。[稀疏 ID 修复和 PduR 读回](bsw-configuration.zh-CN.md)
区分旧目标对象复用与新的映射错误，覆盖配置检查、N-SDU ID 和
PDU 引用的主机绑定（00147、ECUC 00301/00268、
00241/00261），并核对接收目标、单播发送确认及接收元数据要求
（PduR 00673、00301、00828）。单个标志不足以证明 ECUC 元数据类型
相容。八项 CanTp 保留 P。自动分配 ID、引用解析、秒值转换及无反向
FC 的路由仍在本次证据范围外。00229 保留偏差。

[ADR-69](cantp-addressing.zh-CN.md#验收契约)补强上述条目的证据。
在[经典 CAN 与 FD 接收重叠](cantp.zh-CN.md)时，核对两路 N_Br 启动和
各自的 N_Cr 到期时刻。迟到 CF 不得改变另一路的截止时间。
[两组构建](bsw-configuration.zh-CN.md)保留稀疏 ID 恢复用例，
倒序复测 ADR-68 的两对 ID，
分别验证两张 PduR 表各十种两两互换，并逐项翻转五个接收标志。
验证范围限于串行主机和手写配置表。八项 P 和 00229 的偏差保持不变。

[ADR-70](cantp-addressing.zh-CN.md#验收契约)让经典 CAN 和 FD 各用
[独立的 Com 缓冲区](cantp.zh-CN.md)。验证经典 CAN 块边界的 N_Br、
FD 块内的 N_Cr 和各自的接收结果，包括一路超时后另一路正常完成。
循环移位 [PduR 映射](bsw-configuration.zh-CN.md)后五个 ID 仍唯一，
但目标已错位。这些用例补强同一组主机证据。ECUC 引用、自动分配 ID
和以秒为单位的参数转换仍需配置工具支持。评级不变。

[ADR-71](cantp-addressing.zh-CN.md#验收契约)验证经典 CAN 和 FD 重叠接收时的
[迟到 CF1 和 CF2](cantp.zh-CN.md)（00057、00166、00312、00313、00366
及 ECUC 00245/00279）。同时检查物理单帧路由的 FF 上层请求和失败通知前
释放通道（00079、00081、00084、00318 及 ECUC 00259）。无反向 FC 时，
即使保留非零配置，主机也不启动 N_Br，且无法发送 OVFLW。核对 N_Cr 超时
时的 [IdsM 事件](cantp-security-events.zh-CN.md)（00375），以及本地拒收 FF
和恢复 SF 时无误报（00377、00383）。00166 和 00318 保留 P，00229 保留
既有偏差。

[ADR-72](cantp-addressing.zh-CN.md#验收契约)增加经典 CAN 和 Mixed 29 的
[超时当拍复用与重复 CF2](cantp.zh-CN.md)（00057、00079、00084、00330、
00331 和 ECUC 00256）。核对计时启动、失败通知和后续上报（00166、00312、
00313、00366、00375 及 00229 既有偏差）。释放后收到 CF 不得误报序号错误
（00367、00368、00376）。这些反例无法区分活动会话中的丢帧和迟到。

逐行核对 STmin 和对端计时预算（00147 及 ECUC 00245/00252/00277/00279），
每次拒绝后读回两路 N-SDU 的 BS 和 STmin（00323）。检查 SF 发送确认失败后
释放句柄，新 SF 必须等待自身的确认（00076、00090、00215、00355 及 ECUC 00286）。
这十项 P 均保留。无反向 FC 的例外仍在，主机也未验证 ECUC 导入和符号句柄生成。

[ADR-73](cantp-addressing.zh-CN.md#验收契约)在 ADR-72 基础上覆盖新 SF
前后迟到的 CF、错拍到达的 CF1 和两种 N_Cr 预算顺序。拒绝换表须保留两路
BS、STmin 和原有截止时刻。发送侧在 N_As 到期前分别检查 FF、CF1、CF2
确认失败（00076、00215、00355 及 ECUC 00263/00286），随后核对一次
SF 成功通知（00090）。包括主机上的 2 ms N_As 在内，本组 11 项 P 仍保留。
ECUC 计时换算和目标调度尚未验证。

[ADR-74](cantp-addressing.zh-CN.md#验收契约)在复用路由的新 SF 前后核对实际
注入帧数，区分被忽略的 CF 的三种补交顺序（00057）。将 ADR-73 扩展到两路仍
有效的全部 CF1 间隔，以及首次超时前共同等待 CF2 的每一拍。上述 11 项 P 增加了
[主机计时证据](cantp.zh-CN.md)。发送侧追踪上层为各段提供的载荷
（00086、00298）、单次上层失败确认（00205）以及新 SF 的 CopyTxData
重试指针为空（00272）。保留 00229 既有偏差。

[ADR-75](cantp-addressing.zh-CN.md#验收契约)在两路 CF1 最多相隔四拍和
N_Cr 同拍到期时检查通道独立性（00122、00312、00313、00366、00375）。
经典 CAN 满块时在复制回调内检查 N_Br（00166）。在[共同等待的 317 个时点](cantp.zh-CN.md)
拒绝错误预算，两路截止时刻、BS 和 STmin 须保持不变（00323、00147、
ECUC 00245/00252/00277/00279）。
迟到 CF2 不得引起额外通知或序号错误（00057、00084、00367/00368、00376）。
交换 N_As 后，逐句柄检查失败确认和新 SF 成功确认（00355、00205、00090、
ECUC 00263/00286）。本组十项 P 均保留。主机无法验证 ECUC 换算和目标调度。
00166 的无反向 FC 例外、序号错误分类歧义及 00229 既有偏差仍在。

[ADR-76](cantp-addressing.zh-CN.md#验收契约)增加 34 组最后有效拍完成场景。
迟到 CF2 不得改变另一路的 N_Cr 或载荷。重复两路末帧不得新增通知或诊断
（00057、00084、00122、00312、00313、00366–00368、00375、00376）。
在 149 个同拍到期时点，[逐行检查发送预算](cantp.zh-CN.md)，覆盖零值及
N_Cs、N_As 分别取整（00147、ECUC 00265/00263）。每次拒绝都须保留原接收
参数和截止时刻。78 组延迟组合逐句柄验证失败确认及新 SF 成功确认
（00205、00355、00090、ECUC 00286）。本批补强 ADR-75 涉及的十项 P 和
ECUC 00265 的主机证据，十一项均保留 P，00229 既有偏差仍在。

[按需全排列](bsw-configuration.zh-CN.md)扩展 ADR-70 的绑定检查，涉及
00147、ECUC 00301/00268 和 00241/00261，以及 PduR 00673、00301 和
00828。全排列只重排 Com ID，接收元数据标志固定。默认组逐一翻转标志。
元数据类型兼容性仍需配置工具验证。本次涉及的十项 CanTp P 均维持原评级。

[TP-41](cantp.zh-CN.md#tp-41-公共配置接口与通道计时)检查公共配置类型（00340）、
通道和实现类型的私有边界（00285、00296）以及按表配置的通道计时（00286）。
调用方无需查看配置字段即可传递配置。N_Bs 测试使用微秒，仍未覆盖 ECUC 秒值转换
（ECUC 00264）。

[TP-42](cantp.zh-CN.md#tp-42-任务周期与超时取整)用模拟计时器驱动串行任务，
在两种总线上检查六类超时和 STmin（00164、00300）。声明任务周期后，
原生校验、交叉构建和初始化均检查配置表的周期是否一致。ECUC 00240 和各计时参数
仍缺少秒值转换，保留为 P。目标机调度和抖动尚未实测。

[TP-43](cantp.zh-CN.md#tp-43-扩展首帧长度)在两种总线上检查 32 位 FF_DL、
BS 为零时的 N_Br 到期处理和待确认 OVFLW 的生命周期。ISO 覆盖与 ECUC 帧长推导
仍不完整（00033、00354）。无反向 FC、回复资源不足和未取得上层缓冲区的例外
仍存在（00166、00318、00311）。C 表对收发完整长度的检查部分覆盖 00147
和 ECUC 00241、00261。Pdu 引用解析与 ECUC 时间单位转换（00245、00277）仍待实现。

[TP-44](cantp.zh-CN.md#tp-44-计时预算与序号异常)检查宽位计时运算、STmin 和
活动配置替换前的拒绝路径（00147，ECUC 00240、00245、00252、00263～00265、
00277、00279）。拒绝换表后，已获得上层缓冲区的接收保留原 N_Ar 和 N_Cr
（00311、00313）。OVFLW 未获上层缓冲区的例外仍存在。主机校验 C 表和线码，
ECUC 输入转换仍待实现。回绕前后遍历
全部错误序号能验证诊断分类边界，仍不能确定实际原因（00367～00368，P）。

[PTX-01～20](cantp-pending-tx.zh-CN.md#验收契约)覆盖 T01、T03
和 ECUC_CanTp_00330 的两种配置。关闭时，`test_retry` 验证忙通道拒绝
（00123、00389）。开启时，可控替身和 Com 回环验证排队、地址保留、
出队和取消（00384～00388、00254～00256）。
PTX-16 还按两种通道顺序核对同一句柄的竞争，覆盖 CTS、WAIT 后的 N_Br
最后一次查询和 N_Cs 到期（T02、T05、T06）。
PTX-19 和 PduR 取消测试覆盖每条 Tx N-SDU 的两种 CanTpTc 静态配置
（00242、ECUC 00282）。证据限于手写预编译表，当前范围不含 ECUC 生成。

### 验证边界

- 串行测试未覆盖中断回调（00235～00236）。
- 超时中止的[诊断](cantp.zh-CN.md#计时与诊断)按 00352 表报告运行时错误，
  与 00229 的开发错误措辞有差异，记为 D。
- 帧测试向 `CanTp_Transmit`（00321）和 `CanTp_RxIndication`（00322）
  传入空 `PduInfoPtr`。
  开启 DET 时核对服务 ID 和指针错误，关闭时验证拒绝后同一路由仍可收发。
- [SEV-01～04](cantp-security-events.zh-CN.md#验收契约)核对十类事件绑定和
  IdsM 的六个参数。SEV-05～09 在经典 CAN 和 CAN FD 上验证本地 WAIT 上限、
  N_Ar 和 N_Cr 到期及错误序号。SEV-10～12 验证对端溢出、保留流控状态及
  首帧和块边界后的 N_Bs 到期。SEV-13～17 验证同地址新帧、SF 和末尾 CF 填充
  及功能寻址 FF 拒绝。共享接收通道测试核对 Det 先于可选的 IdsM 上报
  （00345、00093、00381、00383），且不改变 CTS 和 N_Cr。
  两种总线均验证非预期短 SF 和错序短末尾 CF 的组合诊断（00376、00380～00382），
  每次中止只通知一次接收失败。
  SEV-18～20 核对流控事件筛选、跨通道同拍超时及
  [队列测试](../tests/integration/cantp/test_pending.c)中的接管和取消。
  第 7.4.3 节未定义生产错误（00291，N）。
- [配置测试](../tests/unit/CanTp/test_config.c)校验跨通道共享接收帧（00248）
  和功能寻址仅允许单帧的限制（00092）。[主机工具](../config/derive_cantp.c)
  从收发路由推导通道数（00289），Com 回环在两种总线上检查编入的值。
  [交叉构建](../tests/integration/cantp/cross.cmake)在单独修改头文件或另一份
  ECU 配置源文件中的路由后，验证目标文件已更新，并拒绝编号空洞、容量越界和手填通道数。
  导入网络描述（00146）和生成收发句柄符号（ECUC 00301/00268）仍待实现。
  可加载配置的通道上限（ECUC 00304，N）不适用于当前构建。

## LSduR

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| L01 | H | [CP_SWS_LSduR_91006][L01] | 单状态机与启动 |
| L02 | H | [CP_SWS_LSduR_91011][L02] | 接收透传 |
| L03 | H | [CP_SWS_LSduR_91009][L03] | 直接发送与结果回传 |
| L04 | P | [CP_SWS_LSduR_00006][L04] | 路径映射与生成 |
| L05 | P | [CP_SWS_LSduR_00004][L05] | 调用方标识与错误 |
| L06 | G | [CP_SWS_LSduR_00010][L06] | 汇聚与多播 |
| L07 | P | [CP_SWS_LSduR_91020][L07] | 取消、按需取数与释放 |
| L08 | G | [CP_SWS_LSduR_91008][L08] | 配置标识与分区 |
| L09 | N | [CP_SWS_LSduR_00024][L09] | 零开销路由 |
| L10 | H | [CP_SWS_LSduR_00003][L10] | 头文件版本标识 |
| L11 | P | [CP_SWS_LSduR_00009][L11] | 元数据与 CDD 校验 |
| L12 | P | [CP_SWS_LSduR_00001][L12] | 模块接口配置 |

L08 的测试使用空配置指针。仅有不透明类型无法证明支持构建后配置。

R26-11 的 [LSduR 规范][lspec]仍将关键路由要求标为草案。
[LSduR][lsdur] 分离 CanIf、PduR 和 CanTp 入口，双向转换句柄，透传载荷且不检查长度。
[集成测试][lp]验证接收链路。发送成功和失败沿配置的确认路径回传，无需另建待确认队列。

L10 与 P12 共用版本定义。配置指针使用不透明类型，尚无构建后配置更新能力。
当前路径限定单目的和固定对端。主机校验收发路径的端到端元数据兼容性，尚缺 CDD 命名适配。
当前关闭零开销路由。传输协议会话归入 PduR 评审。

多目的发送应验证部分接受、确认归属以及最后一次下层确认后的单次上报。
按需取数路径启用前须校验收发双方位于同一分区。

## CanIf

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| I01 | H | [SWS_CANIF_00001][I01] | 初始化与通道门控 |
| I02 | P | [SWS_CANIF_00008][I02] | PDU 模式与控制器状态 |
| I03 | H | [SWS_CANIF_00006][I03] | 标准 ID 与 HRH 过滤 |
| I04 | H | [SWS_CANIF_00026][I04] | 最小长度与实际接收长度 |
| I05 | H | [ECUC_CanIf_00598][I05] | 掩码、范围与扩展 ID |
| I06 | H | [SWS_CANIF_00005][I06] | 直接写入与发送长度 |
| I07 | H | [SWS_CANIF_00007][I07] | 确认与停机清理 |
| I08 | H | [SWS_CANIF_00003][I08] | 模式请求、查询与总线关闭 |
| I09 | P | [SWS_CANIF_91006][I09] | 静态配置与错误处理 |
| I10 | N | [SWS_CANIF_00063][I10] | 缓冲与截断 |
| I11 | P | [SWS_CANIF_00194][I11] | 读回、轮询与动态 ID |
| I12 | P | [SWS_CANIF_00883][I12] | 按需取数、零拷贝与 CAN XL |
| I13 | G | [SWS_CANIF_00287][I13] | 收发器、唤醒与部分网络 |
| I14 | G | [SWS_CANIF_91001][I14] | 错误状态与计数 |
| I15 | G | [SWS_CANIF_91005][I15] | 总线镜像与时间戳 |
| I16 | G | [SWS_CanIf_91019][I16] | CANsec 控制与通知 |
| I17 | H | [SWS_CANIF_00711][I17] | 模式通知转发 |
| I18 | H | [SWS_CANIF_00072][I18] | 模拟发送 |
| I19 | H | [SWS_CANIF_00867][I19] | 波特率切换 |

I08 的 Det 用例 `pdu-ctrl-id` 核对 `CanIf_GetPduMode` 拒绝非法控制器。
I19 尚缺波特率切换时控制器非法的用例，拒绝非法波特率 ID 不能覆盖该条件。

[CanIf][canif] 按 HRH 过滤 11 位和 29 位 ID。[单元测试][iu]覆盖未命中和长度校验。
[集成测试](../tests/integration/test_config_rx.c)验证精确、掩码和范围规则重叠时的选择、短 FD 帧和 64 字节载荷。
I05 的证据限于主机软件过滤，未覆盖硬件过滤。
[I11 接收](../tests/acceptance/test_com_rx_timeout.c)验证实际 ID 和格式位经 L11、P04 传至 C14。

[发送路径][caniftx]检查帧格式长度和配置长度后调用 `Can_Write`，关闭缓冲和截断。
每个句柄最多有一个待确认请求，邮箱忙不会产生新确认。最短 1 字节为主机限制。
被动模式下 CanIf 直接同步确认，不调用驱动。

[主机][host]通过 CanIf 请求和查询控制器模式。I08 和 I17 分别向 CanSM 转发
[`CanIf_ControllerBusOff`][bus] 和[`CanIf_ControllerModeIndication`][mode]。
I07 在停止时逐笔报告一次失败。I11 支持查询本次启动后的发送确认，
也支持从元数据提取标准帧和扩展帧的完整或部分发送 ID。
主机已验证[自动恢复](cansm.zh-CN.md)。

## Det

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| D01 | H | [SWS_Det_00008][D01] | 初始化与启动 |
| D02 | H | [SWS_Det_00024][D02] | 初始化前报告 |
| D03 | H | [SWS_Det_00009][D03] | 开发错误终止 |
| D04 | H | [SWS_Det_01001][D04] | 运行时返回值与参数 |
| D05 | P | [SWS_Det_00181][D05] | 钩子顺序与分派 |
| D06 | V | [SWS_Det_00039][D06] | 递归与并发上报 |
| D07 | G | [SWS_Det_00202][D07] | 服务端口与 RTE 绑定 |
| D08 | N | [SWS_Det_00015][D08] | 钩子后可选处理 |
| D09 | G | [ECUC_Det_00007][D09] | ECUC 模块实例 |
| D10 | P | [SWS_Det_00037][D10] | 类型与配置 |

[Det][det] 提供四个服务，[主机钩子][hooks]绑定两类回调。初始化安装回调列表，
启动时无延后工作。初始化前，开发错误仍终止执行，运行时报告直接返回且不分派。
[终止测试][stop]覆盖两种嵌套上报。运行时钩子内的开发错误仍终止进程，
开发错误钩子内的运行时上报返回 `E_OK`。
退出方式由主机平台决定，未启用钩子后的可选处理。

按 MISRA C:2025 R17.2 核查，两类主机钩子均止于不调用 Det 的 `record`。
[记录器测试][du]检查顺序和溢出，分别绑定两个方向的嵌套上报。
线程局部标志阻止再次分派，无法阻止钩子调用自身的报告服务。
每套最终绑定均须排除直接和间接调用环。并发上报和 ISR 抢占仍待验证。
上报期间不得更换列表。虽然六个接口定义均有主机绑定，仍缺 ECUC 实例选择和 RTE 端口。

## SchM

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| S01 | H | [SWS_Rte_07502][S01] | Com 头文件命名与归属 |
| S02 | H | [SWS_Rte_07506][S02] | 生成头文件契约 |
| S03 | P | [SWS_Rte_07250][S03] | 配置的独占区 |
| S04 | H | [SWS_Rte_07252][S04] | 嵌套与配对 |
| S05 | V | [SWS_Rte_07578][S05] | OS 启动、任务和中断 |
| S06 | G | [SWS_Rte_91170][S06] | 调度器生命周期 |
| S07 | G | [SWS_Rte_08733][S07] | 服务调用与数据交换 |
| S08 | G | [SWS_Rte_07255][S08] | 模式与确认 |
| S09 | G | [SWS_Rte_07263][S09] | 事件与激活 |
| S10 | G | [SWS_Rte_07093][S10] | 标定与实例数据 |

依据 [RTE 的 BSW 调度器要求][rte]评审。[SchM_Com.h][schm] 声明两个独占区、
`Com_MainFunctionRx_Host` 和 `Com_MainFunctionTx_Host`。手写接口包含 `SchM_Com_Type.h`，
并为 C++ 调用方提供 `extern "C"`。C++ 链接在 C 工作流之外单独验证。

[配对测试][su]识别同一区域重入、无匹配退出及释放顺序错误。
按 MISRA C:2025 D4.13 核查，Com 在提前返回及调用 PduR、Dem 或通知回调前
释放对应独占区。[短缓冲区测试](../tests/acceptance/test_com_groups.c)
在重试前检查收发两侧的进入和释放。
[串行绑定][serial]没有实际加锁。配对正确不能证明互斥。允许并发前须明确各区调用者和
OS 保护机制，验证任务与 ISR 抢占及启动期间的调用。调度器生命周期和事件激活仍需 OS、
RTE 集成。

## CanSM, Nm, CanNm, OsekNm

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| M01 | P | [SWS_CanSM_00023][M01] | 初始化与拆除 · SM-01 |
| M02 | P | [SWS_CanSM_00062][M02] | 模式切换 · SM-02–04、18 |
| M03 | H | [SWS_CanSM_00396][M03] | 指示与重试 · SM-05–06 |
| M04 | H | [SWS_CanSM_00064][M04] | Bus-off 恢复 · SM-07–13 |
| M05 | V | [SWS_CanSM_00609][M05] | 唤醒验证 · SM-14 |
| M06 | P | [SWS_CanSM_00399][M06] | 部分网络与发送超时 · SM-15 |
| M07 | H | [SWS_CanSM_00644][M07] | 被动模式 · SM-16 |
| M08 | H | [SWS_CanSM_00561][M08] | 波特率 · SM-17 |
| N01 | P | [SWS_Nm_00030][N01] | 通道选择与请求 |
| N02 | P | [SWS_Nm_00037][N02] | 节点与报文服务 |
| N03 | P | [SWS_Nm_00154][N03] | 模式与超时回调 |
| K01 | P | [SWS_CanNm_00208][K01] | 启动与网络状态 |
| K02 | H | [SWS_CanNm_00219][K02] | 节点检测和数据 |
| K03 | P | [SWS_CanNm_00231][K03] | 接收与确认 |
| O01 | H | [AOSAR_OsekNm_01][O01] | 双节点直接环 |

参见 [CanSM](cansm.zh-CN.md) 和[网络管理](network-management.zh-CN.md)。
SM-08 的计数达到阈值后饱和，再次故障仍应使用 L2。
M05 的两个唤醒等待超时仍需单独验证。M08 在切换波特率收到最后一个启动指示后，
核对最新的 NoCom 请求。
M06 仅模拟 CanNm 的 PN 回调，K03 的真实服务仍缺失。
N01 在 `host-three` 的 Body 和 Legacy 通道分别选择 CanNm 和 OsekNm。

K02 分别在正常运行和待休眠状态检查对端重复请求位。
O01 验证本地重启前收到对端 Alive 即可重新入环。

## 跨模块要求

| 组 | 状态 | 代表条款 | 评审范围 |
| --- | --- | --- | --- |
| B01 | H | [SWS_BSW_00234][B01] | C99 接口绑定 |
| B02 | V | [SWS_BSW_00115][B02] | MISRA C 合规 |
| B03 | P | [SWS_BSW_00050][B03] | 初始化与拆除 |
| B04 | P | [SWS_BSW_00255][B04] | 错误检测与上报 |
| B05 | H | [SWS_BSW_00133][B05] | 主函数调用约束 |
| B06 | P | [SWS_BSW_00024][B06] | 头文件与标准类型 |
| B07 | H | [SWS_BSW_00006][B07] | 内存映射头文件 |
| B08 | P | [SWS_BSW_00123][B08] | 编译开关 |
| B09 | G | [SWS_BSW_00116][B09] | 配置变体与工具 |
| B10 | P | [SWS_BSW_00038][B10] | 独占区描述 |
| B11 | P | [SWS_BSW_00059][B11] | 版本标识 |
| B12 | P | [SWS_BSW_00066][B12] | Dem 上报 |
| B13 | H | [SWS_Platform_00027][B13] | 平台类型 |
| B14 | H | [SWS_Std_00005][B14] | 标准类型 |
| B15 | P | [SWS_Can_00039][B15] | CAN 类型与模式 |
| B16 | H | [SWS_COMTYPE_00011][B16] | PDU 描述符 |
| B17 | H | [SWS_Can_00504][B17] | CAN 驱动取数 |
| B18 | H | [SWS_COMTYPE_00012][B18] | TP 缓冲区类型 |
| B19 | P | [ECUC_EcuC_00076][B19] | TP 元数据布局 |

TP-02 和 ADR-17 按 CanTp 地址布局核对 Com 项类型与顺序，CAN_ID_32 仅用于帧路径。
B19 为部分实现。主机按类型确定每项宽度，仅支持列出的布局。

[BSW General][general] 用于跨模块检查。B01 的[外部调用方][ex]提供了所用接口的
编译和链接证据。编译器告警和 [clang-tidy](../.clang-tidy) 仅覆盖部分 MISRA C:2025 要求。
B02 关联[主机缓冲区检查](../bsw/README.zh-CN.md)与调用方，仍需逐项检查规则、
人工评审并记录偏差。B06 还需审查布尔运算。
B10 已有注释和配对测试，尚无正式的 BSW 模块独占区描述。

[主机生命周期控制器][host]串行执行初始化和关闭，路由表在进程内保持在线。
测试中更换 Det 钩子不能证明 ECU 允许重复初始化。替换主机控制器前须明确初始化责任，
验证启动失败及请求在途时的拆除行为。

B07 覆盖模块映射头和主机段标记检查。作用域与头文件包含偏差见
[BSW 设计](../bsw/README.zh-CN.md)。目标平台的段放置和启动行为须单独验证。

B08 显式比较 `COM_TX_IPDU_COUNT` 等宏的取值。主机构建覆盖零项和正数。
工具生成的变体仍待验证。

B09 分别评估预编译表替换、工具配置、链接时和构建后变体。现有校验依赖手写表，
尚未验证仅交付目标文件和头文件时的重新配置。

## 建议顺序

1. 在多任务或硬件验收前关闭 D06、S05 的验证缺口。每次引入配置变体时重审相关 N 项，
   记录适用条件、板卡和测试结果，并继续补录未评审的规范条款。

[lspec]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf
[rte]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=825
[general]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf
[mode]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[bus]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[cfg]: ../config/check_config.c
[com]: ../bsw/communication/Com/src/Com.c
[layout]: ../tests/unit/Com/test_com_layout.c
[comtx]: ../bsw/communication/Com/src/Com_Tx.c
[timeout]: ../tests/acceptance/test_com_timeout.c
[pdur]: ../bsw/communication/PduR/src/PduR.c
[pt]: ../tests/integration/test_pdur_can_tx.c
[lsdur]: ../bsw/communication/LSduR/src/LSduR.c
[lp]: ../tests/integration/test_lsdur_pdur_com.c
[canif]: ../bsw/communication/CanIf/src/CanIf.c
[iu]: ../tests/unit/CanIf/test_canif.c
[caniftx]: ../bsw/communication/CanIf/src/CanIf_Tx.c
[host]: ../tests/support/host_comm.c
[det]: ../bsw/system/Det/src/Det.c
[hooks]: ../tests/support/host_det.c
[stop]: ../tests/check_stop.cmake
[du]: ../tests/unit/Det/test_det.c
[schm]: ../bsw/system/SchM/include/SchM_Com.h
[su]: ../tests/unit/SchM/test_schm.c
[serial]: ../adapters/host/host_schm.c
[ex]: ../tests/consumer/receiver.c
[C01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=87
[C02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=91
[C03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=202
[C04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=24
[C05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=110
[C06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[C07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=91
[C08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[C09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=51
[C10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=48
[C11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=52
[C12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=106
[C13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=92
[C14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=97
[C15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=103
[C16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=108
[C17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=117
[C18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=120
[C19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
[C20]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=88
[C21]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=161
[T01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=50
[T02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=27
[T03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[T04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=42
[T05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=57
[T06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=45
[T07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=47
[T08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=73
[B19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=194
[B18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=17
[P01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=74
[P02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=79
[P03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=77
[P04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=30
[P05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=28
[P06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=75
[P07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=34
[P08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=83
[P09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=81
[P10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=74
[P11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=57
[P12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=25
[L01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=36
[L02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=40
[L03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=37
[L04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=20
[L05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=18
[L06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=21
[L07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=38
[L08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=37
[L09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=25
[L10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=15
[L11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=20
[L12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=14
[I01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=78
[I02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=89
[I03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=112
[I04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=61
[I05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=197
[I06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=82
[I07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=111
[I08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=79
[I09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=74
[I10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=41
[I11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=86
[I12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=110
[I13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=92
[I14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=81
[I15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=105
[I16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=124
[I17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51
[I18]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=58
[I19]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=102
[D01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=18
[D02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=14
[D03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=19
[D04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=20
[D05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=21
[D06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=15
[D07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=23
[D08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=15
[D09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=31
[D10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=11
[S01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=827
[S02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=829
[S03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=845
[S04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=846
[S05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=846
[S06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=877
[S07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=848
[S08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=856
[S09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=864
[S10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=867
[B01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[B02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[B03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=78
[B04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=59
[B05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=41
[B06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=26
[B07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=21
[B08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=38
[B09]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=36
[M01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=62
[M02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=63
[M03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=70
[M04]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=69
[M05]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=65
[M06]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=71
[M07]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=68
[M08]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANStateManager.pdf#page=67
[N01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=62
[N02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=71
[N03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=77
[K01]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=52
[K02]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=59
[K03]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=69
[O01]: network-management.zh-CN.md#oseknm
[B11]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=92
[B12]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=64
[B13]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PlatformTypes.pdf#page=18
[B14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_StandardTypes.pdf#page=14
[B15]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=56
[B16]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CommunicationStackTypes.pdf#page=16
[B17]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=87
[B10]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=42
