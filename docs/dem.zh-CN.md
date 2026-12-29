# 主机上的 Dem 与 NvM

[English](dem.md) | 简体中文 | [ECU 配置表](bsw-configuration.zh-CN.md#配置器生成的-dem-事件表) |
[验证证据](bsw-requirements.zh-CN.md#dem-nvm)

可选的[原生 Dem](../bsw/system/Dem/src/Dem.c) 接受 Com、CanSM 和应用的标准监测上报。
共享去抖参数类的事件各自保存状态。不同调用方使用同一事件 ID 时，共同更新该事件的计数器或计时器。

## 选择绑定

默认由应用提供 Dem。启用 Classic 实现时，选择已显式信任且含下列表文件的完整 ECU。
将示例路径替换为该 ECU 的绝对路径。

```sh
ecu=/path/to/trusted/ecu
cmake -G Ninja -S . -B .build/dem -DBUILD_TESTING=OFF \
    -DAOSAR_CONFIG_DIR="$ecu" -DAOSAR_TRUSTED_CONFIG_DIR="$ecu" \
    -DAOSAR_ENABLE_DEM=ON
cmake --build .build/dem --target aosar_check_config aosar_dem
```

| ECU 输入 | 用途 |
| --- | --- |
| `include/Dem_Cfg.h`、`src/Aosar_Dem_Cfg.c` | 事件键、上报类型和参数类 |
| `include/Aosar_DemNvM_Cfg.h`、`src/Aosar_DemNvM_Cfg.c` | 可选的成对文件，描述一个永久 RAM 块及计数槽 |
| `include/Aosar_DemCycle_Cfg.h`、`src/Aosar_DemCycle_Cfg.c` | 原生运行循环、事件规则及 UDS 状态所需的成对文件 |
| `include/Aosar_DemDtc_Cfg.h`、`src/Aosar_DemDtc_Cfg.c` | 循环配置声明 DTC 时须同时提供 |

在上述命令中追加 `-DAOSAR_ENABLE_DEM_STATUS=ON` 可由 Classic 管理诊断状态。
该选项依赖原生 Dem。应用已管理状态时保持关闭。每块只能有一个状态所有者。

应用链接 `AOSAR::Host` 即可引入 `AOSAR::Dem`，存储文件齐全时还会引入 `AOSAR::NvM`。
移除重名的 Dem 和 NvM 接口头及服务实现。应用可保留已链接的生成表对象，
静态库仅补齐缺失定义。纯 Dem 样例需搭配通信 ECU，仓库[回归](../tests/integration/dem.cmake)使用主机配置。

- 事件 ID 是严格递增的非零 `uint16`，查找允许空号。类索引按算法分别从零开始。
  监测器内部去抖使用 65535，接受最终结果。启用立即写时还可上报 FDC 越阈。
  携带监测数据的事件可保留在表中，
  不能用 `Dem_SetEventStatus` 上报。
- Com 超时和 CanSM 总线关闭引用选择标准上报且由 Dem 计数或计时去抖的 BSW 事件。
  零表示未绑定。共享事件累计两条路径的上报，事件 ID 与表下标分别处理。
- 每个要求存储的事件各占一个槽，按 ID 升序排列并匹配事件下标。两个存储文件均缺省时，
  即使参数类请求持久化，主机也只保存易失计数。需要重启恢复时须提供成对文件。
  检查器拒绝文件不全或映射错误的配置。
- 共享状态块允许零个计数槽。此时省略槽表。仅管理计数时跳过块读写。
  原生状态管理仍需提供后端。
  若仍有事件请求计数持久化，检查器拒绝该配置。纯计数块至少需要一个槽。
- 原生检查器校验编译后的表值。Generic 还比对类型、容量、调度周期、布局 ID、块尺寸和
  `CANSM_DEM_SUPPORT`。
  仅目标端不同的初始化值仍须在目标端验证。开发诊断由 `AOSAR_DEM_DEV_ERROR_DETECT`
  和 `AOSAR_NVM_DEV_ERROR_DETECT` 控制，默认均关闭。ECU 头文件须保留构建设置。

## 运行顺序

串行调用 API、调度函数和读写操作。需要持久化状态或计数时，实现两个[后端函数](../bsw/memory/NvM/include/Aosar_DemNvM.h)，
启动前调用 `NvM_Init(NULL_PTR)`。仅完整读到指定长度时返回 `E_OK`。
写失败必须保留旧块。后端不得重入这两个模块，其他作业也不得占用该块。

1. 调用 `Dem_PreInit()` 清空去抖进度。易失事件可在 `Dem_Init(NULL_PTR)` 之前上报，
   请求存储的事件不得提前更新。初始化保留早期结果，先恢复计数再开放对应上报。
   可对已知事件调用 `Dem_GetMonitorStatus` 检查是否就绪。单独恢复计数不会判定监测结果。
2. 用 `Dem_SetEventStatus` 上报 PASSED、FAILED、PREPASSED 或 PREFAILED。
   最终结果立即置到对应阈值。预判结果先按配置跳转，再增减并饱和到阈值。
   C 表中关闭的跳转目标填零。故障检测计数器 FDC 的负、正区间分别缩放到 −128 和 +127，向零截断。
3. 每隔 `AOSAR_DEM_MAIN_PERIOD_US` 调用一次 `Dem_MainFunction()`，
   默认 1000 微秒，主机范围 1～100000 微秒。时间类以整数微秒配置，首次达到阈值的调度拍完成判定。
   同向上报保留进度，反向从零开始。`Dem_ResetEventDebounceStatus` 可冻结计时器或重置进度，
   保留上次已判定结果。
4. 停止上报并调用 `Dem_Shutdown()`。需要持久化时，通过 `NvM_GetErrorStatus` 核对块结果。
   写失败时冻结整块镜像，重新启动前再次调用下电接口。有效记录未变时跳过写入。
   模拟重启时重新执行 PreInit 和 Init。

## 运行循环和 DTC

启用原生状态管理后，PreInit 之后可使用 [`Aosar_Dem.h`](../bsw/system/Dem/include/Aosar_Dem.h)
中的主机入口。`Dem_RestartOperationCycle` 同时只接受一个待处理重启请求。
Init 后调用 `Dem_MainFunction` 完成重启再开始下一行程。主循环重启时连带重启已取得资格的
从属循环并清除其资格，未取得资格的从属循环保留进度。重启会重置去抖和本循环状态位。
本循环未执行测试时保留待定历史。

监测结果同步更新。[状态服务](../bsw/system/Dem/src/Dem_Status.c)先处理计时越阈与待处理上报，
再执行循环重启和清除。在此之后用 `Dem_GetEventUdsStatus` 读取结果。
初始状态为 `0x50`。每个失败循环只计一次，确认阈值为 1～255。仅允许调整的事件可修改阈值，
同拍改阈值和首次失败的先后关系会影响确认结果。配置为不可恢复时，失败后直到循环重启才接受通过。
WIR 只反映外部请求。应用须在初始化后重新请求（R26-11 Dem 第 7.7.9.2 节）。
原生状态仅在 RAM 中保留该请求，首次写和下电存储都不保存位 7。读取旧镜像时先校验原始 CRC，
再忽略历史 WIR 位，继续校验其他状态位和计数。调用方请使用符号 `DEM_E_NO_FDC_AVAILABLE` 并重新构建，
其取值已从 `2` 修正为 R26-11 的 `0x0E`。

客户端 0 在主存储区（来源 1）或用户存储区（`0x100 + 标识符`）选择 UDS 码，
按来源读取组合状态和可用位掩码。两个存储区允许同码。启用组合后，清除所选 DTC
会重置全部关联事件。选择 `0xFFFFFF` 可清除一个存储区的所有 DTC。
主函数执行后再次调用 `Dem_ClearDTC` 查询结果。完成表示已更新 RAM，下电时保存延迟变更。
主机尚未实现条目置换和快照分配。

## 整块边界

[NvM](../bsw/memory/NvM/src/NvM.c) 每次只排队一个请求。空指针选择永久 RAM。
非空指针须指向覆盖整块的静态字节数组，完成前由该作业独占。写入源数据须保持不变，
读取目标须可写。块忙时拒绝其他请求。`NvM_MainFunction()` 调用一次同步后端，
无论成功或失败均释放借用的缓冲区。[Dem 绑定](../bsw/system/Dem/src/Dem_Storage.c)
在自己的调用中推进作业并核对结果。

配置器的 DMC 格式采用小端整数。版本 1 使用十字节头部，依次记录魔数、版本、
布局 ID 和槽数。每槽四字节，保存事件 ID 和有符号计数，余量补零，块尾为 CRC-32/ISO-HDLC。
先校验整块再恢复任何值。纯计数块读失败或记录非法时，全部待存计数从零开始，下电时修复。
写失败保留冻结镜像以便重试。

仅管理计数时，固定长度的版本 2～8 在头部另外保存循环数和事件数。最少需要 18 字节加上每槽 4 字节、
每循环 2 字节、每事件 5 字节。版本扩展由状态所有者校验。计数槽非零时，须提供有效镜像并由
Dem 独占。Dem 校验外层格式、计数槽和填充，保留其他状态字节。共享镜像非法时，
先由状态所有者修复，再重试恢复计数。Dem 不解析、迁移或初始化这些状态。

原生状态可只在 RAM 中运行。持久化支持 DMC 版本 2、3，记录循环资格、事件 ID、
状态、前序失败循环数和实际阈值。版本 3 为每个立即写 DTC 增加一字节。
镜像非法时整块恢复默认值并安排修复。首次失败、确认或 FDC 越阈触发写入时，
只在上次提交镜像上更新所选 DTC。写失败则回滚镜像，避免影响其他 DTC。
下电时重新提交累计变更。更高版本仍需独立状态所有者。

## 验证证据与边界

计数模式回归分别逐位翻转 32 字节版本 1 和 72 字节版本 3 块。
调度周期为 99991 微秒时，按 3600 秒上界和少一微秒的阈值逐拍核对两个计时方向至第 36004 拍。

[状态回归](../tests/integration/dem_status.cmake)覆盖循环依赖、稀疏 ID、DTC 组合、
连续下电写失败、DET、重新计算 CRC 的错误记录和仅目标端变化的头文件。
独立 C99 应用联调配置器生成的 `dem-cycles`、`dem-state`、`dem-immediate`、
`dem-confirmed`、`dem-fdc` 和 `dem-mixed-can`。跨进程验证总线关闭首次写入时保留
上次 Com 状态，下电后两者均已保存。六份版本 2、3 镜像中，四份在事件 65535
上保留了旧 WIR。下电时只有该状态字节（`0xAF` 变为 `0x2F`）和 CRC 变化，另两份无需写入。
新事件收到外部请求后在 RAM 中为 `0xD0`，存为 `0x50`，通过配置器的状态校验。

[C99 应用](../tests/integration/dem/native/test_dem.c) 用独立固定样本核对读失败、CRC 及槽位拒绝、
有符号边界和连续两次写失败后的重试。经典 CAN 与 CAN FD 都使用三字节 Command 载荷，
验证 Com 超时和 CanSM 总线关闭上报共享与独立事件。[另一应用](../tests/integration/dem/native/test_monitor.c)
使用零计数槽共享块，无需链接读写后端，再依次移除两类参数表和存储块。事件 65535 仍能接收
最终判定，读取不到 FDC 时保留调用方的输出值。

原生和 Generic 联调使用配置器生成的 ECU 副本。从 `dem-nvm` 到 `dem-obd-separation`，
固定镜像覆盖 DMC 版本 1～8。主机探针独立核对 CRC、连续写失败、计数读回和其他状态字节保持。
`classic-dem-immediate` 变体关闭计数存储，保留共享状态块。
仅管理计数时，写回的十份版本 1～8 镜像均与参考结果逐字节一致，包括 CRC 和原有扩展。
主机直接公开 `Dem_GetFaultDetectionCounter` 供测试，SWS_Dem_00203 的 RTE 接入仍待完成。

[R26-11 Dem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf)
和 [NvM](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NVRAMManager.pdf)
还涉及多 Dcm 客户端、老化、OBD、迁移、使能条件、监测数据、FiM、多块、MemIf、
真实介质、掉电和并发。这些能力仍需开发或在目标端验证。
