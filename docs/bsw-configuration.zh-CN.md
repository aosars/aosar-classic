# BSW 配置与 CMake 集成

[English](bsw-configuration.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[接收配置](../config/README.zh-CN.md) | [路线图](roadmap.zh-CN.md)

用 `AOSAR_CONFIG_DIR` 选择与[主机配置](../config/host/)布局一致的 ECU 目录，无需改动模块源码及其构建文件。
串行主机程序链接 `AOSAR::Host`，关闭 `BUILD_TESTING` 后仍可使用。
交叉编译 Det 时通过 `AOSAR_DET_PLATFORM_DIR` 提供 `Det_Platform.h`，由集成工程绑定 SchM。
启用发送时，集成工程还需向 CanIf 提供 MCAL 的 `Can.h`，并链接实现 `Can_Write` 的驱动。

## 配置归属

| 归属 | 内容 |
| --- | --- |
| BSW 模块 | 公共 API、配置类型、表声明及模块私有的运行状态 |
| ECU 工程 | `ComStack_Types.h`、模块开关、容量、符号句柄与只读配置表 |
| 平台适配 | Det 终止与递归保护、SchM 独占区绑定 |
| 测试工程 | 模拟设备、调用跟踪、故障注入与非法配置 |

主机在 `config/host/` 手写编译前配置。用 `<Module>_Cfg.h` 提供参数与符号，
用 `<Module>_Cfg.c` 定义只读表。模块仅向配置编译和集成方开放表布局。
编译时核对表项数与实际数组长度。Com 分别计算 I-PDU 数和信号数。

四个通信模块沿用 `Init(NULL_PTR)`。[`LSduR_PBConfigType`][lsdur] 和
[`PduR_PBConfigType`][pdur] 保持不透明。若需在模块不重新编译的情况下替换配置，
再评估 Link-Time（`*_Lcfg.c`）。Post-Build 可支持启动选择或独立加载，
通过初始化指针绑定 `*_PBcfg.c` 中的配置。参数值和实例数量能否变化须分别核对。
参见 R26-11 [BSW General §5.1][files]、[§10][variants] 和 [ECUC §2.3.4.3.2][ecuc]。

## 模块边界与校验

- 按[被调用方的句柄][canif]分派。每个 CanIf 过滤项显式指定 LSduR 输入句柄，独立于过滤表下标。
  LSduR 和 PduR 通过目标符号解析路由，避免读取下游私有表。调用方使用
  [配置符号][symbols]，例如 `ComConf_ComSignal_StatusByte`。
- 主机构建时[检查所选表](../config/check_config.c)的过滤键、路由和信号布局。
  启动时核对设备资源，各模块检查本地配置。运行时检查状态、句柄和实际长度。
- CMake 为模块和调用方显式设置 `AOSAR_<MODULE>_DEV_ERROR_DETECT` 对应的开关。
  未指定时默认关闭，仍须[报告运行时错误][errors]。

## CMake 目标

每个构建目录选择一个 ECU。模块编译时使用该 ECU 的头文件，每个最终程序只链接一套匹配的配置。

| 目标 | 类型 | 职责 |
| --- | --- | --- |
| `AOSAR::ConfigHeaders` | `INTERFACE` | 提供所选配置头，不依赖模块实现 |
| `aosar_host_config` | `OBJECT` | 编译手写或生成的配置表 |
| `AOSAR::Host` | `INTERFACE` | 汇集模块、平台绑定，显式传递配置对象 |

通信模块通过 `aosar_comm_headers` 引用其他模块的接口，由最终程序链接各模块实现，避免静态库依赖跟随回调方向。
保留可替换的 `AOSAR::SchM` 绑定。
非法配置测试单独绑定替代表，避免引入正常配置。对象传递规则见 [CMake 3.25][objects]。

[files]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=16
[variants]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=85
[ecuc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=52
[lsdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=34
[pdur]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=72
[canif]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=31
[symbols]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_ECUConfiguration.pdf#page=143
[errors]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=62
[objects]: https://cmake.org/cmake/help/v3.25/command/target_link_libraries.html#linking-object-libraries
