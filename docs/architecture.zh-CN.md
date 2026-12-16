# AOSAR Classic 架构设计

[English](architecture.md) | [项目说明](../README.zh-CN.md) |
[配置设计](../config/README.zh-CN.md) | [Classic 路线图](roadmap.zh-CN.md)

Classic 的可移植 BSW 通过模块接口和只读配置连接。集成工程选择 ECU、驱动和执行环境，
让同一套模块可用于主机测试和 MCU。设计参考
[AUTOSAR CP R26-11](https://www.autosar.org/standards/classic-platform/)，
项目未声明 AUTOSAR 合规或功能安全认证。

## 通信路径与模块边界

主机同步接收路径为 **模拟 CAN 驱动 → CanIf → LSduR → PduR → Com → 信号使用方**。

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

### CAN 发送规划

Com 管理 I-PDU 数据和调度。信号更新、接受请求和发送确认是三个独立事件。直接发送时，
[PduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=38)
和 [LSduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=22)
只转换句柄，不缓存载荷。确认路径单独映射句柄。

- CanIf 选择控制器、HTH 和 CAN ID。首阶段关闭软件发送缓冲。
  [Can_Write](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANDriver.pdf#page=86)
  返回 `CAN_BUSY` 时，CanIf 返回 `E_NOT_OK`。驱动接受请求时复制载荷，保存 `swPduHandle`。
- CanIf 按控制器跟踪待确认请求。进入
  [STOPPED](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=51)
  时逐项通知发送失败。复用句柄或拆除前先清理驱动旧事件。Com 超时不能证明发送已经取消。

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
