# CanTp 寻址与动态 CAN ID

[English](cantp-addressing.md) | 简体中文 |
[CanTp](cantp.zh-CN.md) | [配置](bsw-configuration.zh-CN.md#cantp) |
[需求覆盖](bsw-requirements.zh-CN.md#cantp)

## 地址来源

AUTOSAR CP R26-11 的[通用连接][model]可不指定通信端点，寻址格式和物理或功能寻址类型保持固定。
[ECUC_CanTp_00302、00303][flags] 分别定义两项能力。
`DynId` 允许帧携带元数据。`GenericConnections` 依赖 `DynId`，允许 N-SDU 携带元数据。
两项能力默认关闭。每条连接用 `Generic` 选择地址来源，每帧用 `CanId32` 选择是否传递 ID。

| Normal Fixed / Mixed 29 | N-SDU 地址 | 数据帧和反向 FC 的 ID |
| --- | --- | --- |
| 固定连接、静态 ID | 配置给出 | 固定，无元数据 |
| 固定连接、动态 ID | 配置给出 | CAN_ID_32 |
| 通用连接 | 发送取元数据，接收取帧 | CAN_ID_32 |

即使两项能力都开启，固定连接的 N-SDU 仍不带元数据。
固定连接用动态 ID 时，发送编码配置地址对，接收在上交载荷或处理 FC 前核对两个地址字节。
通道推导、[原生检查器](../config/check_cantp.c)和 `CanTp_Init` 共用 ID 位宽、
静态地址和元数据检查。每个帧槽仅去掉 IDE 和 FDF 标志后校验 11 位或 29 位上限，
保留位（bit 29）必须为零。原生检查器还校验 PF 并拒绝有歧义的路由。
Normal 保持静态。通用 Extended 和 Mixed 11 使用载荷前缀，帧不带元数据。

生成配置表前按 [ECUC 容器规则][params]检查地址。
两种 29 位格式开启 `DynId` 时，接收必配 N_TA，发送必配 N_SA。
关闭通用连接支持时，接收还需 N_SA，发送还需 N_TA。
Extended 必配 N_TA，物理寻址还需 N_SA。两种 Mixed 均需 N_AE。
保留显式零值。固定连接须能确定完整地址，通用连接的动态项以本次传输值为准。

## 帧映射

主机采用下列 [29 位映射][pf]。PDU 格式（PF）与优先级、IDE、FDF 分开校验。
功能寻址仅允许 SF，不配置 FC。物理寻址的 FC 与数据帧使用相同寻址格式和总线类型。

| 格式 | 物理 PF | 功能 PF | PCI 前 |
| --- | --- | --- | --- |
| Normal Fixed | 0xDA | 0xDB | — |
| Mixed 29 | 0xCE | 0xCD | N_AE |

CAN ID 的位 15～8 为 N_TA，位 7～0 为 N_SA。
Mixed 29 取 SA 0x12、TA 0x34、AE 0x56 时，数据帧用 `0x18CE3412`，
FC 用 `0x18CE1234`，首字节均为 0x56。示例 ID 不含 Can_IdType 标志。
保留配置的 ID 高位和标志。[CanIf 发送掩码][mask]置位处取配置 ID，可变地址位清零。
接收过滤器仅可对路由已固定的地址位收窄匹配范围。
确保所有配置对端均可到达，剩余固定位由 CanTp 核对。

[接收][rx]按帧句柄、PCI 位置、帧用途和固定地址字段选定连接。
保存 SF/FF 地址，仅在 StartOfReception 传递通用地址项。
[发送][tx]在受理时冻结地址，排队期间仍保留。CF 核对首帧地址，FC 核对反向地址，N_AE 保持不变。
配置时拒绝有歧义的路由。即使共享句柄，同一 N-SDU 也不能并行建立多个会话。

## 验收契约

以下为验收目标。复用 [Com 回环][loop]和[可控替身](../tests/integration/cantp/test_frames.c)。
协议用例覆盖经典 CAN、CAN FD 和 DET 开关两侧。
[通用连接对端](../tests/integration/cantp/test_generic.c)在 ADR-10～15
分别核对 N-SDU 和帧元数据，在 ADR-19 核对 FD 短帧。
[排队对端](../tests/integration/cantp/test_pending.c)在 ADR-18 检查换址。
两套 Com 回环在 ADR-20 统计 PduR 向 Com 转交的结束结果。

- **ADR-01** 接受全关、仅开 DynId 和全开。全开时允许固定连接与通用连接共存。
- **ADR-02** 拒绝未开 DynId 就启用通用连接、使用未启用的能力、通用 Normal 及数据帧与 FC
  元数据配置不一致。通用 Normal Fixed、Mixed 29 的数据帧和 FC 均需 CAN_ID_32。
- **ADR-03** 逐项省略必配地址，配置应被拒绝。改为显式零值后应通过。
- **ADR-04** 接受 255，拒绝静态字段及发送默认值中的 256。
  运行时 SA 或 TA 超过 255 时，在入队或发帧前拒绝。
- **ADR-05** Normal Fixed 接受物理 DA 和功能 DB。拒绝错误 PF、标准帧 ID、
  功能寻址多帧路由及功能寻址 FC。功能寻址收到 FF 或请求分段发送时上报 CANTP_E_INVALID_TATYPE。
- **ADR-06** Mixed 29 按物理 CE、功能 CD 重复 ADR-05。核对反向 PF，独立改变优先级。
- **ADR-07** 两种动态 ID 固定连接均不带上层元数据发送。核对 SF、FF 和每个 CF 的配置源、目标地址，
  Mixed 29 还须核对配置的 AE 前缀。
- **ADR-08** 动态 ID 固定连接仅接收地址对和所需前缀匹配的帧。上交 N-SDU 时不带元数据。
- **ADR-09** 核对动态 ID 固定连接双向 FC。交换 SA、TA，有 AE 时保留它，拒绝不一致的反向绑定。
- **ADR-10** 通用 Normal Fixed 回环分别核对平台字节序的两个 16 位地址项和四字节帧 ID。
- **ADR-11** 通用 Mixed 29 重复回环。非零第五字节应出现在包括 FC 在内的每帧 PCI 前。
  帧 ID 仍只用四字节。
- **ADR-12** 在两次通用连接传输间改变发送元数据，核对 SF、FF、CF 前缀及 StartOfReception
  收到的地址项。Extended 使用 TA（平台字节序的 TARGET_ADDRESS_16），FC 返回数据源。
  Mixed 11 数据帧和 FC 均用 AE（ADDRESS_EXTENSION_8）。两种帧格式均不使用 CAN_ID_32。
- **ADR-13** 逐次只改 CF 适用的 SA、TA 或 AE 之一。序号和 N_Cr 不变，后续正确 CF 可接收，
  否则按原期限超时。
- **ADR-14** 对 FC 重复错址检查。错址 CTS、WAIT、OVFLW 均不得推进或终止发送，也不得延长 N_Bs。
- **ADR-15** [接收中][busy]且尚未超时时注入合法 SF/FF。无帧元数据且同地址时，
  先失败结束旧接收再重启。忽略其他地址及所有带帧元数据的新起始帧，保持原期限，固定连接也适用。
- **ADR-16** 两条 Normal Fixed 固定连接共享动态接收句柄，TA 均为 0x34，SA 为 0x12 和 0x56。
  接受固定 TA、开放 SA 的软件过滤掩码。两个源各命中一条路由，忽略第三个源。
  拒绝排除任一对端的掩码、重叠匹配条件以及与 PCI 冲突的地址。
  Extended 和 Mixed 的 [FC][fc] 句柄和前缀须唯一确定 N-SDU。两条 Mixed 29 发送路由的
  FC 句柄和 AE 均相同时，即使地址对不同也要拒绝。
  两种总线均将通用连接分别放在固定连接之前和之后。若数据帧或 Mixed FC 的通配前缀
  与固定连接重叠则拒绝。Extended FC 的数据源地址不同时允许共享。
  显式地址包括 0x00 和 0xFF。
- **ADR-17** 配置时拒绝任一段路由的元数据项缺失、截短、类型或顺序错误。
  区分四字节地址对和 CAN_ID_32。
- **ADR-18** 分别将通用 Normal Fixed 和 Mixed 29 请求入队。受理后只覆写调用方的元数据，
  [载荷][payload]冻结至确认。出队时核对原地址。启用发送取消，分别验证等待 FC 时取消和 N_Bs 到期，
  应收到一次 E_NOT_OK 确认。再经同一路由更换 TA。新 FF 确认后忽略旧反向地址对的 CTS，
  接受新地址对的 CTS。Extended 仅改变数据帧 TA 时无法区分这两种回复。
- **ADR-19** 两种总线均测 TX_DL 8，FD 另测 64。Normal Fixed / Mixed 29 的 SF 上限分别为
  7 / 6 和 62 / 61。支持物理多帧时再加一字节应发 FF。另在 64 字节 FD 路由接收
  CAN_DL 为 8、SF_DL 为 7 / 6 的单帧。再以 8 字节 FF 起始，核对后续 CF 按 RX_DL 8
  处理。分别检查 IDE 和 FDF。
- **ADR-20** 两种 29 位格式在两种总线上经 Com、PduR、CanTp、LSduR、CanIf 回环。
  核对线上 ID、反向 FC、载荷、地址交付和每次受理后唯一的结束结果。
- **ADR-21** 双向检查[帧容量](bsw-configuration.zh-CN.md#cantp)，包括备用槽。
  拒绝关闭 FD 支持时的 8 字节 FD 帧、非法容量和 FDF 不一致的配置。
  允许 64 字节 FD 数据帧配 8 字节 FD 流控帧。替换配置无效时，
  开启 DET 应报告 `CANTP_E_INIT_FAILED`，关闭 DET 应保留原配置和活动传输的期限。
- **ADR-22** 两种总线均双向检查数据和反向 FC。Mixed 11 使用标准 ID，
  Normal Fixed 和 Mixed 29 使用扩展 ID。静态地址对须与每个已填地址字节一致，
  包括显式零值。即使省略地址容器，FC 也须反转实际地址对。允许优先级不同。
  不匹配的替换配置须在改变活动会话前被拒绝。物理和功能寻址的 PF 由原生检查器另行校验。

- **ADR-23** 配置四个本地 N-SDU 槽和两个回调，允许 ID 3 使用回调 1。
  收发两侧分别拒绝 ID 4、回调 2 和 LSduR 槽 2。拒绝错误配置替换时，
  保留活动发送和排队请求。原生投影检查拒绝同向 N-SDU ID 重复绑定，
  即使两行使用不同帧句柄。收发两个方向可复用同一编号。
- **ADR-24** 两条发送连接跨通道共享数据帧和接收 FC 句柄，两种总线均验证。
  两种表项顺序下，Mixed 11 的 N_AE 仅与 Extended 数据目标相同时允许，
  与数据源相同时拒绝。运行时使用三个不同地址，忽略发给数据目标的 CTS，
  先放行 Mixed，再放行 Extended。逐字节核对各自的末帧 CF（经典 CAN 5 字节、
  FD 4 字节）及确认。
- **ADR-25** [预编译关闭 FD](../tests/unit/CanTp/test_classic.c) 时接受经典 CAN 表。
  无论是否含 8 字节 FD 槽，均拒绝声明启用 FD 的表。关闭 DET 时，拒绝换表后
  保持原 BS。[交叉构建](../tests/integration/cantp/cross.cmake)只改 ECU 头文件，
  关闭再恢复 FD，同一张混合表应先在通道推导时被拒绝，再成功构建。
- **ADR-26** 两条接收连接使用不同数据句柄时也要检查反向 FC 前缀。允许彼此不同的
  Extended 源地址或 Mixed 地址扩展，两种表项顺序下均拒绝冲突，包括通用 Mixed 通配
  和不同 CAN ID 地址对使用相同 Mixed 29 扩展。允许分用不同 FC 句柄或均无反向 FC。
  仅接收的交叉构建也须检出前缀冲突。两种总线均按两种顺序回送 Mixed 11 和
  Extended 的 OVFLW，分别核对共享的 LSduR 句柄和确认槽。复用输入缓冲区后，
  排队的回复仍须保留原前缀。每次只结束匹配的发送，均无上层接收通知。
- **ADR-27** 经典 CAN 和 8 字节 CAN FD 均在同一接收句柄上复用 Standard 数据与 FC、
  Mixed 11 数据和 Extended FC（00328）。两种带地址的用途都用 `0x40`，
  由下一字节区分 SF、FF、CF 和 FC。两种接收表顺序下，缺失 PCI 均不得调用上层
  或写入下层。核对复制的字节、两次授权和最终确认。将 Standard FC 移至另一句柄后，
  允许 Extended 目标地址 `0x30`，并确认 CTS 发往源地址 `0x40`。
  [原生检查器](../config/check_cantp.c)按[各用途的范围](bsw-configuration.zh-CN.md)
  检查 `0x2F`、`0x30`、`0x3F`、`0x40` 和通配地址。仅接收的交叉构建只把
  Mixed 11 的 N_AE 从 `0x40` 改成 `0x2F`，须拒绝配置。
- **ADR-28** 在 [Com 回环](../tests/integration/cantp/stack/test_stack.c)中，
  Mixed 29 收发均使用 ID 65535，回调和帧索引仍为 4。经典 CAN 和 64 字节 CAN FD
  均验证分段传输、BS 读写和取消接收。关闭 DET 时，使用 ID 4 或 65534 取消
  不得影响活动接收。另在 FD 上验证取消发送。两个方向均须能编译 65536 个槽位的
  配置，拒绝负数和超限值。[交叉构建](../tests/integration/cantp/cross.cmake)
  分别把单侧数量减至 65535，通道推导须失败。恢复数量后，拒绝指向空位的 PduR 发送路由。
  [PduR 测试](../tests/unit/Com/tptx/test_pdur_ids.c)验证互异目标
  0、31、32、65534 和 65535 可以共存。将 65534 改为 65535 后，开启 DET 时须报告
  `PDUR_E_INIT_FAILED`，关闭 DET 时连有效的 IF 路由也不得转发。
- **ADR-29** 分方向检查 N-SDU ID、PduR 回调和 LSduR 帧端点重复，涵盖备用帧、
  跨 1023/1024 的乱序 ID 和重复的 65535。允许收发复用同一数值，多条连接可引用
  同一数据或 FC 帧索引。交叉构建分别向收发两侧单独注入三类重复，六种情况
  都须在通道推导时失败。
  在经典 CAN 和 CAN FD 上，分别在等待 CTS 确认和 CF 时尝试换入无效表。
  关闭 DET 时接收须正常完成，BS 和 STmin 保持不变，原 N_Bs 按时到期，
  后继排队请求只确认一次。开启 DET 时须先于重复初始化检查报告
  `CANTP_E_INIT_FAILED`。此时两种总线均保持发送活动。FD 还同时保持接收活动，
  端点重复时等待 CTS 确认，发送方 ID 或回调重复时等待 CF。
- **ADR-30** 在[受控回环](../tests/unit/CanTp/test_limits.c)中，分别在经典 CAN
  和 CAN FD 上交换数据帧与 FC 的本地 ID 65534、65535。两端均使用 PduR 回调
  65535。忽略误用 LSduR 低位源句柄的指示和确认。校验时拒绝 `FcSlot` 为
  65537 的配置。关闭 DET 时，在 CTS 等待确认期间尝试换入这份配置。核对原始
  载荷，收发各完成一次。分别编译各本地路由数，接受 65536，拒绝 65537。
  另行检查面向 CanIf 的两张表，各预留两个 IF 句柄时允许 65534 个 TP 槽位，
  拒绝 65535 个。用相同的两个 IF 句柄和 65534 个 TP 槽位编译 CanIf、LSduR
  和原生检查器。`host-three` 预留两个 NM 句柄及接收十个、发送四个 IF 句柄，
  接收允许 65524 个 TP 槽位，发送允许 65530 个，各多一个均拒绝。
  这些编译检查不链接或运行满容量 ECU 表。
- **ADR-31** 在[五路 ECU](../tests/integration/cantp/stack/ecu.c) 中，错开每个
  CanTp 发送帧的本地编号、LSduR 槽位、CanIf 发送行和确认槽位，后三者均按 TP 段内
  偏移计。在经典 CAN 和 CAN FD 上检查总线 ID、载荷和反向 CTS。确认 CTS 或
  中间数据帧时收发均保持活动。末帧写确认只完成一次发送，末帧回环只完成一次
  接收，均须在预期的 Com 句柄上返回 `E_OK`。
  [交叉构建](../tests/integration/cantp/cross.cmake)保持 CanTp 表有效，要求原生
  检查器指出出错方向。分别交换接收目标、等容量发送目标或确认目标。另行检查
  接收 ID 或最小长度错误、FD 发送容量不足、拉取式发送、掩码固定地址位及确认
  误入 IF 区间。仅发送反向 FC 时再次交换确认目标。
  [帧测试](../tests/integration/cantp/test_frames.c)还单独改错接收槽位并保持 FD
  过滤器不变，再单独改错发送 CAN ID 并保持确认路径不变。
- **ADR-32** 独立配置收发帧表。经典 CAN、FD 和定长路由的接收索引依次为
  2、0、1，发送索引依次为 0、1、2。每条路由按接收索引接收数据和对端 FC，
  按发送索引发送数据和反向 FC。分别在开启和关闭排队时验证
  [回环](../tests/integration/cantp/stack/test_stack.c)，包括 TP-43 的迟到 OVFLW 确认。
  CTS 待确认时，忽略与入站 FF 同号的空闲发送句柄上的确认。关闭 DET 时还须
  忽略 5 和 65535。两种总线均分别在第 1 拍和第 2 拍 N_Ar 到期后触发总线关闭。
  前者报告发送失败，后者仅报告超时和接收通信错误。接收只通知一次失败，
  发送仍等到第 10 拍原 N_Bs 到期才通知一次失败。不得发布部分载荷，随后须能
  成功重做分段传输。交叉构建按方向分别拒绝反向 FC 总线类型不符和无效 FD 长度。
  另行拒绝越界的路由目标。两条 IF 和五条 TP 路由时拒绝确认 ID 7 和 65535，
  仅有五个 FC 发送端点时拒绝确认 ID 5。
- **ADR-33** Normal Fixed 和 Mixed 29 均覆盖经典 CAN 的 8 字节及 CAN FD 的
  8、12、16、20、24、32、48、64 字节 TX_DL。FD 接收上限保持 64 字节，
  反向 FC 容量保持 8 字节。核对收发容量映射、最大单帧以及多一字节时的分段。
  在[通用寻址回环](../tests/integration/cantp/test_generic.c)中，FF 后发送两帧
  满长 CF 和一帧短尾 CF。BS 为 2，初始缓冲区比首块需求少一字节，在 N_Br
  第二次轮询时恰好够用。第二帧 CF 后，尾块缓冲区持续少一字节，直至连续
  两次超时。每次 WAIT 均在两拍后确认，待确认期间不轮询。第二次确认后的
  第二次轮询才恰好提供尾块空间。共检查八次轮询、四次回复，每次回复均
  核对反向地址、BS 为 2、STmin 为 1 ms。TX_DL 为 8 时，5 字节末帧不补齐。
  FD 的 TX_DL 大于 8 时，修改 12 字节末帧的三个填充字节，验证上层只收到
  有效载荷。
  [交叉构建](../tests/integration/cantp/cross.cmake)先单独将 CanTp 的 FD 发送
  容量改为 12 字节，须拒绝仍为 64 字节的 CanIf 发送配置。保持接收上限为
  64 字节，将 CanIf 发送容量同步为 12 字节后应通过。
- **ADR-34** 同样的 18 组用例采用 1 ms 任务周期，5 ms 合计预算中 N_Br 占
  两拍，N_Ar 占三拍。在成功传输前，先让 FF 后的缓冲区少一字节。首次 WAIT
  两拍后确认，再过一拍，完成下一轮 N_Br 的首次轮询后才送达发送端。
  第二次 WAIT 保持待确认直至 N_Ar 超时。接收端应只指示一次失败并停止轮询。
  随后补交迟到的 E_OK 确认，帧不送达发送端。N_Bs 为 10 ms 时，发送端
  应在收到首次 WAIT 后第十拍因超时只确认一次失败。逐次检查超时的
  运行时错误和服务 ID。无需重新初始化，在同一路由继续验证 ADR-33。
  同一交叉构建中，接收容量为 12 字节、发送和 CanIf 输出均为 64 字节时
  应通过。单独缩短 CanIf 输出以匹配接收容量时应拒绝。
- **ADR-35** 将 N_Bs 缩短到 6 ms，丢失的 WAIT 迟到确认改为 E_NOT_OK，
  重复 ADR-34 和 ADR-33。两种迟到结果均不得改变接收失败次数。逐拍检查
  直至 N_Bs 到期，超时报告和发送回调均不得提前。成功重试时，CTS 在首次
  WAIT 后六拍、第二次 WAIT 后两拍送达。采用较短预算时，只有第二次 WAIT
  重新启动 N_Bs，发送端才能接受 CTS。
  在交叉构建中，分别配置 FD 接收容量为 16 字节、发送容量为 48 字节。
  CanIf 输出为 48 字节时应通过，改为 16 字节时应拒绝。
- **ADR-36** 在 ADR-33 的每条路由上，送达一次或两次 WAIT，随后丢失下一次
  WAIT。每次送达都比本地确认晚一拍。在没有 CTS 的情况下，从发送端最后
  收到的 WAIT 起核对完整的 N_Bs。任务周期为 1 ms 时，6000、6001、9999、
  10000 微秒应分别在第 6、7、10、10 拍到期。发送回调和诊断均不得提前。
  每种情况分两次传输，在 N_Ar 超时后分别给丢失的 WAIT 补交 E_OK 和
  E_NOT_OK，每次传输均只指示一次接收失败。
  交叉构建还验证接收 48 字节、发送 16 字节时，CanIf 输出为 16 字节应通过，
  改为 48 字节应拒绝。本地接收预算为 4000 微秒时，对端 N_Bs 为 4444 微秒
  应拒绝，4445 微秒应通过。
- **ADR-37** 重复 ADR-36 的场景，将未确认的 WAIT 保留到 N_Ar 和 N_Bs
  均已超时。分别补交成功和失败确认，再运行一拍。两种结果都不得引发额外的
  回调、诊断、缓冲区轮询或发帧。两个确认时点在经典 CAN 和 CAN FD 上
  共覆盖 576 种组合。交叉构建每次只缩短五条接收路由中一条的对端 N_Bs。
  无抖动时，每条路由都应拒绝 4444 微秒。每个计时器计入 1 微秒抖动时，
  都应拒绝 4446 微秒。两组时限分别增加 1 微秒后均应通过。交换 12 和
  32 字节的 FD 收发容量后再测一次，CanIf 输出始终应与发送容量一致。
- **ADR-38** 在 N_Bs 超时后再等 14 拍，补交 WAIT 成功或失败确认，再运行
  一拍。三个确认时点共 864 种组合，N_Ar 超时后均不得再次申请缓冲区或
  调用 CopyRxData、CopyTxData。原有失败通知和诊断保持不变。交叉构建
  逐条验证接收预算恰好达到对端时限的 90% 时应拒绝。末条路由使用不同的
  计时参数，分别向上取整后核对该路由的对端时限。互换 20 和 24 字节的
  FD 收发容量，两种配置的 CanIf 输出都应匹配发送侧。
- **ADR-39** 在等待的 14 拍中逐拍检查。原 WAIT 应保持待确认状态，不得
  新增缓冲区申请、拷贝、结束回调或诊断。保留 ADR-38 确认后观察一拍的
  用例，另加 288 种组合。迟到确认无论成功或失败，立即复用原地址和两个
  句柄，在下一拍前完成新传输的 FF、CTS 和末个 CF。再加 288 种组合，
  在确认旧 WAIT 前送入新 FF。新接收应取得缓冲区，但在旧 WAIT 占用
  FC 句柄期间不得发送 CTS。无论确认成功或失败，下一拍应轮询一次并
  发送 CTS，随后完成新传输，共计 1440 种组合。五条接收路由各自检查
  五拍预算的两种拆分。两种总线都按本地计时区间和抖动的组合
  检查相邻的两个对端时限。20 和 24 字节的 FD 收发容量互换时，还要拒绝
  与两侧都不匹配的 16 字节 CanIf 输出。
- **ADR-40** 在 Normal Fixed 和 Mixed 29 下，分别用经典 CAN 帧长和
  CAN FD 的八种帧长验证 CF2 的四种结果，共 72 次。任务周期为 1 毫秒，
  在 CTS 后一拍确认并交付 CF1，从此时起计拍。STmin 占用 3001 微秒
  N_Cs 中的两拍。读取 STmin 前核对 CTS 帧长。第 2 拍请求一个字节，
  返回 BUSY 时不改写数据或可用字节数。第 3 拍重试，若仍忙则 N_Cs
  在第 4 拍到期。每次成功提交 CF2 都核对帧长和末字节，并重新
  起算 1001 微秒的 N_As。第 4 拍确认并核对末字节，或暂扣确认直至
  第 5 拍 N_As 到期。未收到 CF2 时，接收端独立计时的 6667 微秒
  N_Cr 在第 7 拍到期。按顺序核对各超时和通信错误。CF2 仍待确认时，
  第 5、6、7 拍均应拒绝复用同一数据帧句柄的新请求。双方超时后，
  迟到的成功和失败确认都应释放帧供立即复用，不得重复取数、通知或报错。
- **ADR-41** 在 Normal Fixed 和 Mixed 29 下，分别用经典 CAN 和 CAN FD
  的八种帧长遍历 STmin 的 256 个字节值。任务周期为 100 微秒，BS 为 1。
  两次发出的 CTS 都应携带本地设置。接收过程中拒绝修改，读回值保持不变。
  CF1 可立即发出，将其确认推迟一拍，从确认时刻起算间隔。CF2 不得提前
  取数或提交，间隔为零时应在第二个 CTS 到达时立即提交。
  从确认 CF1 到收到第二个 CTS，只允许接收侧复制 CF1。在同一地址下
  对比第一个 CTS 携带 0x7F 和 0x80 的情况。两者最初都对应 127 毫秒，
  只有第一个 CTS 携带 0x7F 时，第二个 CTS 的 0xF3 才能把间隔缩短到
  300 微秒。
  对每个保留值，本地保持 0xF3，只改写交给发送端的第一个 CTS。
  第二个 CTS 不得缩短 127 毫秒的回退间隔，CF2 应在 N_Cs 的最后一拍
  （第 1270 拍）发出。不再修改参数，在同一路由上换用另一个地址发送
  下一条 N-SDU，验证 CF2 间隔恢复为 300 微秒。
- **ADR-42** 保持 100 微秒周期和 BS 为 1，将 N_Cs 放宽到 130 毫秒。
  沿用上述两种寻址格式和九种总线与帧长组合，在 CF1 确认后延迟第二个
  CTS 的确认和交付。第一个 CTS 为 0x7F、第二个为 0xF3 时，分别延迟
  1、3、4 拍，CF2 还需等待 2、0、0 拍。第一个 CTS 改为 0x80 时，
  延迟一拍后，127 毫秒的回退间隔还剩 1269 拍。
  以下从第二个 CTS 起计拍。若末字节已就绪，第 1269 拍应提交 CF2。
  若末字节尚未就绪，第 1269 至 1299 拍每拍应有一次发送取数返回 BUSY。
  逐拍确认无接收轮询，收发游标均未推进，防止接收回调掩盖发送重试缺失。
  第 1300 拍数据就绪时，N_Cs 应到期，不再取数。第 1500 拍 N_Cr 到期。
  核对收发失败通知及诊断后，在同一路由上换地址发送，确认间隔恢复为
  300 微秒。
- **ADR-43** 分开验证第二个 CTS 的发送确认和交付。先在确认后立即交付。
  延迟两拍确认，更新后的 300 微秒间隔余一拍。首个 CTS 含保留值时，
  延迟 19 拍确认，回退间隔余 1251 拍。
  第 20 拍仍未确认第二个 CTS 时，N_Ar 应到期。此后分别返回成功
  和失败确认，均不交付 CTS，N_Bs 均应在 CF1 确认后第 100 拍到期。
  再于 CF1 确认后一拍确认第二个 CTS，过两拍才交付发送端。以下从交付
  起计拍，回退间隔余 1267 拍，N_Cr 在第 1498 拍到期。末字节若在
  第 1300 拍才就绪，连续 33 次 BUSY 后 N_Cs 到期。若在第 1299 拍
  就绪，连续 32 次 BUSY 后提交 CF2。再过 19 拍确认应成功，延至
  第 20 拍仍未确认则 N_As 到期。此时保持句柄占用，直至 N_Cr 到期后
  收到迟到确认。确认成功或失败均不得重复通知上层。检查下一次传输恢复。
  两种寻址均覆盖经典 CAN 和全部 CAN FD 帧长。
- **ADR-44** 保持 100 微秒周期，两种寻址均遍历九种总线与帧长组合。
  从 CF1 确认起计拍，第 1 拍确认第二个 CTS，第 99 拍结束时交付，
  此时距 N_Bs 到期还差一拍。从交付起，保留值回退间隔余 1171 拍，
  N_Cr 余 1402 拍。连续 128 次 BUSY 后在第 1299 拍提供末字节。
  再过 19 拍确认 CF2 应成功。若到第 20 拍仍未确认，检查 N_As 到期，
  并在 N_Cr 到期后分别返回成功和失败确认。连续 129 次 BUSY 时，
  第 1300 拍 N_Cs 到期，不再取数。换地址验证恢复。
  另一次在 CF1 确认后的第 100 拍结束时交付同一 CTS。发送端已因
  N_Bs 超时失败，应忽略该帧。期间不得复制数据，1401 拍后 N_Cr 到期。
  最后既不确认也不交付第二个 CTS，检查第 20 拍 N_Ar 到期和第 100 拍
  N_Bs 到期。再逐拍检查 14 拍，第 114 拍分别返回成功和失败确认，
  均不得新增通知、诊断或数据复制。随后立即复用路由。
- **ADR-45** 任务周期 100 微秒，第 1 拍确认第二个 CTS。N_Cr 为 9801 微秒，
  向上取整为 99 拍，与 N_Bs 同在第 100 拍到期。在串行主机的接收失败回调中、
  发送失败通知前交付该 CTS。收发应各失败一次，各有两条诊断，不再复制数据
  或发送 CF。换地址后立即成功传输。两种寻址均覆盖经典 CAN 和八种 FD 帧长。
  在[增量构建](bsw-configuration.zh-CN.md)中回拨 ECU 输入文件时间戳。
  先构建 CanTp，再回拨原生摘要文件的时间戳。混合帧表关闭 FD 和过大的
  N_Cs 各连续拒绝两次。拒绝错误帧绑定。改用另一合法值和单独修改 PduR
  中的通道均须改变目标对象。Linux 下用 `nm` 检查原生库的读取开关依次为
  开、关、开时，仅在开启时定义 `CanTp_ReadParameter`。先构建配置表，
  回拨摘要文件时间戳，再构建 PduR。将最后一个发送 ID 从 4 改到 65535。
  每轮核对链接的目标 ID，初始化 PduR，通过公共接收回调将 IF 帧交给 Com。
- **ADR-46** 在 [Com 回环](../tests/integration/cantp/stack/test_stack.c)中，
  Mixed 29 的接收 ID 改为 65534，发送 ID 保持 65535。两侧都用通道 0 和
  回调 4。在经典 CAN 和 64 字节 CAN FD 上发送 201 字节。关闭 DET 时，
  取消与参数访问均须拒绝误用的反向 ID，读取失败时保留输出值。接收期间
  BS 保持为 1。确认 CF1 后先取消发送，接收侧仍应允许下一块。反过来，
  确认第二个 CTS 后先取消接收，应可立即修改 BS。交付该 CTS，一拍后发出
  CF2。再取消另一侧，收发各失败一次，随后十拍内无多余帧和通知。
  [交叉构建](../tests/integration/cantp/cross.cmake)采用 5/5、65536/5、
  5/65536、65535/65536 和 65536/65536 五组收发容量。各方向最后一个 ID
  分配给第五条路由。回拨头文件时间戳，每次仅将一个方向的容量减一，
  通道推导必须拒绝，恢复后在同一目录重新构建成功。

[model]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_SystemTemplate.pdf#page=702
[flags]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=77
[params]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=104
[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=28
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[busy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[mask]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=32
[pf]: https://can-isotp.readthedocs.io/en/latest/isotp/addressing.html
[fc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=39
[payload]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=52
[loop]: ../tests/integration/cantp/stack/test_stack.c

<!-- SPDX-License-Identifier: Apache-2.0 -->
