# AOSAR Classic 架构设计

[English](architecture.md) | 简体中文 | [项目说明](../README.zh-CN.md) |
[配置设计](../config/README.zh-CN.md) | [Classic 路线图](roadmap.zh-CN.md)

AOSAR Classic 以完整实现
[AUTOSAR Classic Platform](https://www.autosar.org/standards/classic-platform/)
为目标，以 R26-11 为基线。应用软件组件通过 RTE 相互通信并访问 BSW。
平台范围包括服务、AUTOSAR OS、ECU 抽象层、MCAL 和复杂驱动。

当前主机测试直接调用 BSW。集成工程选择 ECU 配置、驱动和执行环境。
完成目标绑定后，主机和 MCU 可共用可移植模块。项目未声明 AUTOSAR 合规或功能安全认证。

## 通信路径与模块边界

主机同步接收路径为 **模拟 CAN 驱动 → CanIf → LSduR → PduR → Com**。
各 I-PDU 的信号按配置在收帧时或下一接收周期生效。

| 边界 | 职责 |
| --- | --- |
| 驱动与绑定 | 提供控制器、硬件对象、帧格式和实际字节数 |
| CanIf | 检查通道状态和帧长度，按控制器、HRH 和 CAN ID 过滤 |
| LSduR | 将本层接收句柄映射到 PduR 输入 |
| PduR | 将路由输入映射到 Com I-PDU |
| Com | 提取完整信号，保存并提供信号快照 |

各层独立编号。保留 LSduR 可单独验证链路映射。若采用
[LSduR §7.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=25)
的零开销优化，须先确认全部路由为编译前配置，并验证映射、回调和错误行为等价。相关条款仍为草案。

[接收契约](rx-contract.zh-CN.md)定义帧过滤、数据寿命和拒绝行为。

### Com 分组控制

Com 按[组成员关系](com-groups.zh-CN.md)管理 I-PDU 的活动状态。接收超时计时独立于控制器状态。
主机先代行组控制，后续由 BswM 接管。CanSM 通过 CanIf 控制网络，控制器模式改变本身不触发 Com 组启停。

### CAN 发送

Com 管理 I-PDU 数据、调度和超时监控。PduR 和 LSduR 双向转换句柄，不缓存载荷。
CanIf 选择控制器、HTH 和 CAN ID，跟踪待确认请求。驱动持有已接受的帧，直到发送完成或控制器停止。
[发送契约](tx-contract.zh-CN.md)定义各层复用数据和句柄的时机。

[Com 调度器](com-tx-timing.zh-CN.md)切换模式时保留最小发送间隔计时。
N-Times 统计成功确认，含同步确认。开启 Retry 后，下层同步拒绝的请求在下一拍重试，
不改变重复周期或延长监控期限。
[主动发送](com-explicit-send.zh-CN.md)复用同一调度器，保留每次提交的请求来源直至确认。
PduR 和 LSduR 原样传递描述符，CanIf 先合成 CAN ID，再校验帧长。

Com 按 I-PDU 一起提交[持久发送元数据](com-metadata.zh-CN.md)和载荷。
CanIf 对发送 ID 应用掩码，为动态接收路由提供实际邮箱 ID。
Com 按立即或延迟处理方式发布 ID，并在刷新影子组时同步保存快照。
两级路由只透传描述符，不保留指针。

[接收 Callout](com-callouts.zh-CN.md) 在共享监控重置后、数据和 ID 发布或暂存前执行，
调用时已退出 Com 独占区。发送回调也在独占区外执行，主动请求入队前和每次
提交 PduR 前分别调用，仅后者的修改传给 PduR。
按需取数对私有快照执行独立回调，不改变调度和临时 ID 选择。

[跨模块取数](com-trigger-transmit.zh-CN.md)。邮箱空闲时，驱动经 CanIf、LSduR
和 PduR 同步回拉提交快照。CanIf 保持提交时选定的 ID。取数本身不产生确认，
仍按 CanIf 模式处理确认。

[缓冲式 TP](com-tp.zh-CN.md) 由 Com 隔离各接收会话、已发布值和待发布值。
每个在途发送 SDU 独占一份快照。PduR 在 Com 与 [CanTp](cantp.zh-CN.md) 间映射
五个 TP 回调，不另存 SDU。LSduR 在 CanTp 和 CanIf 间路由数据帧和流控帧。
CanTp 双向处理 SF、FF、CF 和 FC。正常运行期间，PduR 为每个已受理的
SDU 向 Com 转发一次整包结束结果。[CanTp 寻址](cantp-addressing.zh-CN.md)对动态 ID
固定连接使用配置地址，对通用连接使用 N-SDU 地址项。Com 按 N-SDU 布局核对配置项顺序。
CAN_ID_32 仅用于 CanTp、LSduR 和 CanIf 之间。
可选的 [CanTp 队列](cantp-pending-tx.zh-CN.md)按待发 N-SDU 保存长度和地址。
排队期间仍由 Com 持有冻结的载荷。
CanTp 可直接向 IdsM 上报[安全事件](cantp-security-events.zh-CN.md)，
主机用记录器独立于 Det 验证该接口。

### 网络管理

[网络管理](network-management.zh-CN.md)使用独立的 LSduR 路由。
Nm 按通道选择 CanNm 或直接 OSEK NM。[CanSM](cansm.zh-CN.md) 管理通信模式切换、请求重试和 Bus-off 恢复。
可选的 [ComM](comm.zh-CN.md) 协调直接用户、Nm 请求与 CanSM 模式。CanSM 通过 CanIf 控制各 CAN 网络，
向 ComM 和 BswM 通知模式，按配置向 Dem 报告 Bus-off。EcuM 发起唤醒验证，SchM 调度状态机。

## C 语言与接口兼容性

[BSW General §7.1.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35)
中的 `SWS_BSW_00234` 约束外部接口，`SWS_BSW_00115` 涉及 MISRA C:2025。
Classic 采用 C11 实现，模块间和应用接口兼容严格 C99，生成代码遵循相同边界。
按模块记录 MISRA 检查范围、工具配置和偏差。

各模块共用一套[公共基础类型](foundation-types.zh-CN.md)。平台绑定隔离编译器扩展、
段属性及厂商头文件。主机用默认段，目标用 MemMap、链接映射和启动测试核对代码、只读数据、
初始化数据和清零区。具体限制见 [C 编码规范](c-coding-standard.zh-CN.md)。

## 配置与构建

模块定义配置类型并管理可变状态，ECU 工程提供只读配置实例和平台绑定。
[BSW 配置与 CMake 集成](bsw-configuration.zh-CN.md)说明解耦方案，
[接收配置](../config/README.zh-CN.md)给出双路由样例。

### CMake 构建职责

- [顶层](../CMakeLists.txt)引入 BSW。仅独立的主机构建接入[测试](../tests/CMakeLists.txt)、夹具与插桩。
  关闭 `BUILD_TESTING` 仍可构建库。
- [BSW](../bsw/CMakeLists.txt)显式选择模块。各模块声明源码、公共头和直接依赖。
  公共头的依赖对外传递，私有头、告警和 C11 要求留在模块内部。
- 集成时组合所需[模块库](../bsw/README.zh-CN.md)，主机完整链路链接 `AOSAR::Host`。
  `AOSAR::Types` 传递 C99 最低要求。静态库的私有依赖仍可能参与最终链接。

## 执行与平台边界

- **BSW 与 SchM**　模块声明回调上下文、重入约束和共享对象。SchM 将命名独占区绑定到平台机制。
  [主机执行机制](host-runtime.zh-CN.md)说明串行调度、诊断和生命周期。
- **OS 与调度**　OS 提供任务、中断、事件、时间和同步原语。集成方确定主函数顺序、周期、优先级、
  抖动与预算。停机先关闭事件源，待在途调用结束后释放状态。
- **MCU**　按 [CAN Driver](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf)
  核对 MCAL 或 SDK 的硬件对象、DLC、回调、缓冲区寿命和确认语义。
  标明无法映射的行为。ISR 禁止阻塞，须证明处理时间有界，或复制到有界队列并规定顺序、溢出和延迟上限。
- **板卡与 ECU**　板级工程负责时钟、引脚、中断连接、收发器、启动和链接。
  ECU 工程负责通信矩阵、路由与任务配置。更换 MCU 后重新验证[适配器](../adapters/README.zh-CN.md)和资源预算。

## 分层测试

[模块测试](../tests/unit/)在回调边界观察行为，[集成测试](../tests/integration/)链接真实下游模块。
[主机验收](../tests/acceptance/)从模拟驱动逐跳观察交付和信号读取。
主机结果只能证明所测配置的功能。总线行为、并发和时序需要[目标验证](roadmap.zh-CN.md)。
