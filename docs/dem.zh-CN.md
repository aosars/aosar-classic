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

应用链接 `AOSAR::Host` 即可引入 `AOSAR::Dem`，存储文件齐全时还会引入 `AOSAR::NvM`。
移除重名的 Dem 和 NvM 接口头及服务实现。应用可保留已链接的生成表对象，
静态库仅补齐缺失定义。纯 Dem 样例需搭配通信 ECU，仓库[回归](../tests/integration/dem.cmake)使用主机配置。

- 事件 ID 是严格递增的非零 `uint16`，查找允许空号。类索引按算法分别从零开始。
  监测器内部去抖使用 65535，只接受最终结果。携带监测数据的事件可保留在表中，
  不能用 `Dem_SetEventStatus` 上报。
- Com 超时和 CanSM 总线关闭引用选择标准上报且由 Dem 计数或计时去抖的 BSW 事件。
  零表示未绑定。共享事件累计两条路径的上报，事件 ID 与表下标分别处理。
- 每个要求存储的事件各占一个槽，按 ID 升序排列并匹配事件下标。两个存储文件均缺省时，
  即使参数类请求持久化，主机也只保存易失计数。需要重启恢复时须提供成对文件。
  检查器拒绝文件不全或映射错误的配置。
- 共享状态块允许零个计数槽。此时省略槽表，Dem 无需读写后端，不访问该块，由状态所有者负责存储。
  若仍有事件请求计数持久化，检查器拒绝该配置。纯计数块至少需要一个槽。
- 原生检查器校验编译后的表值。Generic 还比对类型、容量、调度周期、布局 ID、块尺寸和
  `CANSM_DEM_SUPPORT`。
  仅目标端不同的初始化值仍须在目标端验证。开发诊断由 `AOSAR_DEM_DEV_ERROR_DETECT`
  和 `AOSAR_NVM_DEV_ERROR_DETECT` 控制，默认均关闭。ECU 头文件须保留构建设置。

## 运行顺序

串行调用 API、调度函数和读写操作。有待存计数时，实现两个[后端函数](../bsw/memory/NvM/include/Aosar_DemNvM.h)，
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
4. 停止上报并调用 `Dem_Shutdown()`。有待存计数时，通过 `NvM_GetErrorStatus` 核对块结果。
   写失败时保持待存计数冻结，重新启动前再次调用下电接口。有效记录未变时跳过写入。
   模拟重启时重新执行 PreInit 和 Init。

## 整块边界

[NvM](../bsw/memory/NvM/src/NvM.c) 只排队一个永久 RAM 块请求，数据指针传空。
请求保持待处理，直到 `NvM_MainFunction()` 调用一次同步后端。
串行 [Dem 绑定](../bsw/system/Dem/src/Dem_Storage.c)在启动或下电期间推进一次自己的作业并核对结果。
块忙时拒绝新请求。临时 RAM、多块、MemIf 及目标端独立调度仍待实现。

配置器的 DMC 格式采用小端整数。版本 1 使用十字节头部，依次记录魔数、版本、
布局 ID 和槽数。每槽四字节，保存事件 ID 和有符号计数，余量补零，块尾为 CRC-32/ISO-HDLC。
先校验整块再恢复任何值。纯计数块读失败或记录非法时，全部待存计数从零开始，下电时修复。
写失败保留冻结镜像以便重试。

固定长度的版本 2～8 在头部另外保存循环数和事件数。最少需要 18 字节加上每槽 4 字节、
每循环 2 字节、每事件 5 字节。版本扩展由状态所有者校验。计数槽非零时，须提供有效镜像并由
Dem 独占。Dem 校验外层格式、计数槽和填充，保留其他状态字节。共享镜像非法时，
先由状态所有者修复，再重试恢复计数。Dem 不解析、迁移或初始化这些状态。

## 证据与限制

[C99 应用](../tests/integration/dem/native/test_dem.c) 用独立固定样本核对读失败、CRC 及槽位拒绝、
有符号边界和连续两次写失败后的重试。经典 CAN 与 CAN FD 都使用三字节 Command 载荷，
验证 Com 超时和 CanSM 总线关闭上报共享与独立事件。[另一应用](../tests/integration/dem/native/test_monitor.c)
使用零计数槽共享块，无需链接读写后端，再依次移除两类参数表和存储块。事件 65535 仍能接收
最终判定，读取不到 FDC 时保留调用方的输出值。

原生和 Generic 联调使用配置器生成的 ECU 副本。从 `dem-nvm` 到 `dem-obd-separation`，
固定镜像覆盖 DMC 版本 1～8。主机探针独立核对 CRC、连续写失败、计数读回和其他状态字节保持。
`classic-dem-immediate` 变体关闭计数存储，保留共享状态块。DTC 语义仍待实现。
主机直接公开 `Dem_GetFaultDetectionCounter` 供测试，SWS_Dem_00203 的 RTE 接入仍待完成。

[R26-11 Dem](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DiagnosticEventManager.pdf)
和 [NvM](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NVRAMManager.pdf)
还涉及运行循环、UDS 和 OBD 状态、DTC 存储、使能条件、携带监测数据的接口、FiM、
真实非易失介质、掉电和并发。这些能力仍需开发或在目标端验证。
