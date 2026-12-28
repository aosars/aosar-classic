# ComM 用户与 CAN 通道

[English](comm.md) | 简体中文 | [CanSM](cansm.zh-CN.md) |
[Nm](network-management.zh-CN.md) | [需求矩阵](bsw-requirements.zh-CN.md#comm)

[ComM](../bsw/communication/ComM/include/ComM.h) 在串行 CAN 环境中仲裁直接关联通道的用户请求。
依据 [R26-11 ComM 规范][sws]，主机支持范围如下。例如，诊断用户可以请求两个网络，
另一用户可以单独维持动力网络通信。

## 构建与接口归属

ECU 提供 [ComM_Cfg.h][cfg] 和 [ComM_Cfg.c][table] 后可设置
`AOSAR_ENABLE_COMM=ON`。应用链接的 `AOSAR::Host` 会包含 `AOSAR::ComM`。
此时应移除应用自带的 ComM 实现和 `ComM_CanSM_ModeIndication` 定义，保留 BswM 回调。
默认值为 OFF，此时仍由应用实现模式指示。通过构建目标引用公共头 `ComM.h`，
原先位于 `adapters/host/include` 的文件已移至 BSW 模块。

```sh
cmake -S . -B .build/comm -G Ninja -DAOSAR_ENABLE_COMM=ON
cmake --build .build/comm --target aosar_comm aosar_check_config
```

默认 ECU 提供一个 LIGHT 通道。备用配置 `host-three` 需先提供 ComM 表再开启此选项。
外部配置遵循 [ECU 信任与校验规则](../config/README.zh-CN.md)。
设置 `AOSAR_COMM_DEV_ERROR_DETECT=ON` 可上报开发错误。
关闭上报时仍拒绝非法请求，保留既有请求，查询失败时不改写输出。

## 请求、指示与查询

1. 初始化下层，在首次 CanSM 指示前调用 `ComM_Init`。可传 `NULL_PTR`，
   也可传通道和用户两个可选回调。ComM 复制回调。所有请求与模式初始为 No，不触发通知。
   FULL 通道将 `&Aosar_ComMNmCallbacks` 传给 `Nm_Init`，并在调度前初始化相应 BusNm。
2. 通过 [ComM_BswM.h][bswm] 中的 `ComM_CommunicationAllowed` 逐逻辑通道授予启动许可。
   默认不允许启动。撤销许可会阻止待启动通道，已活动的通道继续运行。
3. `ComM_RequestComMode` 替换该用户上一次 No 或 Full 请求。
   `ComM_GetRequestedComMode` 立即返回最新请求。每个关联通道只要有一个 Full 请求就取 Full。
   每个配置周期按**物理 CanSM 句柄**各调用一次 [Aosar_ComMMainFunction][main]，
   再运行 CanSM 和到期的 BusNm 调度函数。下层拒绝命令后，只要需求仍有效，后续周期就会重试。
4. CanSM 异步指示实际模式。通道变化时触发通道回调。用户收到的变化通知和
   `ComM_GetCurrentComMode` 向 CanSM 查询的结果都取其关联通道中的最低模式。
   Bus-off 可使实际模式降到 Silent，同时用户请求仍为 Full。各入口串行执行，回调内可请求和查询。
5. 撤销最后一个请求并完成关停后调用 `ComM_DeInit`。待启动、活动模式和未释放的请求会阻止反初始化。

| 通道 | 启动 | 最后一个请求撤销后 |
| --- | --- | --- |
| LIGHT | 请求受理后启动最短 Full 计时 | 最短时长结束后再等待 LIGHT 超时。在此等待期重新请求会重新启动最短时长。 |
| FULL | 实际进入 Full 后调用 共享总线为 Silent 时，若 CanSM 拒绝 Full，休眠中的 LIGHT 通道保持 No，最短计时器不启动，
同网其他通道保留 Silent。ComM 重试前会重新检查启动许可和请求。

被动唤醒与用户请求同时到达时，ComM 先调用 `Nm_PassiveStartUp`，再调用
`Nm_NetworkRequest`。每次进入 Ready Sleep 均须成功调用一次 `Nm_NetworkRelease`，
包括从 Silent 收到 Network Mode 后重新进入的情况。重复指示不会增加释放次数。
若释放前已收到总线休眠指示，ComM 请求 No，分别重试未成功的 Nm 释放和 CanSM 请求。
撤销启动许可不会中断这些重试。

准备休眠期间，直接用户可以请求 Full。CanSM 受理并确认 Full 后，ComM 在模式回调返回时
再次核对请求。即使只剩最后一拍，仍有效的请求也会在下一次 CanNm 调度前交给 Nm。
若在 Nm 受理重启前撤销请求，ComM 在下一次调度时恢复 Silent 并保留接收能力。
已提交的总线休眠仍优先执行。

CanSM 受理物理总线的 No 请求后，保留的用户请求须重新申请 Full，并等到本次启动对应的
Full 指示才能启动 Nm。指示可在调用中同步到达，也可稍后到达。即使 CanSM 跳过中间的
No 指示，缓存的 Full 和本次调用前重复到达的 Full 均无效。若同网其他通道一直维持总线
Full，物理总线未关停，原指示继续有效。

## 直接关联配置表

- 用户 ID 在 0～65534 内严格递增，保留 65535。单通道形式将 ID 内嵌于
  `Aosar_ComMChannel.Users`。两种构建均在转换前检查实际表项的字段类型。
  通道句柄使用 `NetworkHandleType`，两个计时字段使用 `uint32`。
  10 ms 周期下，25 ms 和 15 ms 分别向上取整到三拍和两拍。
  周期以微秒表达式 `1000u * 10u` 给出时，原生和 Generic 构建同样要求三拍和两拍，
  拒绝 241 拍和 141 拍的错误配置。
  LIGHT 最短时长为 1 ms 至 65 s，超时大于 0 且不超过 255 s。
- [索引表形式][example]使用唯一的 8 位通道句柄，最多 256 个通道。每个通道通过
  `Aosar_ComMMembers` 中的连续区间选择 1～255 个递增的**用户表槽号**。
  各区间不重叠且覆盖整张成员表。每个用户至少关联一个通道。
  LIGHT 通道共用最短时长，FULL 行的两个计时字段均为零。
- 每个 CanSM 句柄均须有对应通道。分网时各用自己的句柄。只有一个 CanSM 网络时，
  `AOSAR_COMM_BUS_HANDLE` 可将多个逻辑通道映射到该网络。句柄在转换前须处于 0～255。
  数量可使用 C 枚举常量。主机按最高目标请求总线，每个逻辑通道的指示取自身目标与实际总线模式的较低者。
  同网其他通道仍可保持 No。
- [检查器](../config/check_config.c)为每个 FULL 通道匹配一个 Nm 网络，并核对收发控制器归属。
  Nm 使用 8 字节经典 CAN 帧，可与经典 CAN 和 CAN FD 应用帧共存。
  Generic 构建还会与主机检查器对照表结构选择、数量、周期和适用的单通道参数。
  主机和目标端的表内容须一致。

[运行时测试][tests]覆盖分网与同网、回调、计时和恢复。[对端测试][peers]覆盖拒绝与重试。
Nm 受理启动后，即使网络模式指示迟到或用户提前释放请求，也须由 Nm 控制休眠。
[外部构建][external]验证 C99 应用、头源版本一致性、字段类型、缺失的 Nm 绑定、非法成员区间及恢复。
即使收发都走同一个有效控制器，若其归属网络错误，构建仍会拒绝该 Nm 路由。
即使 CanSM 包含 ComM 配置以共享通道编号，也可在同一构建目录切回应用实现。
原生 ComM 拒绝 PNC 和通信抑制布局，
此类配置继续使用应用适配层。按通道命名的调度入口、Dcm 请求、抑制状态持久化、
RTE 和 BswM 集成、并发执行及 MCU 时序仍待验证。

[sws]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COMManager.pdf
[cfg]: ../config/host/include/ComM_Cfg.h
[table]: ../config/host/src/ComM_Cfg.c
[bswm]: ../bsw/communication/ComM/include/ComM_BswM.h
[main]: ../bsw/system/SchM/include/SchM_ComM.h
[example]: ../tests/integration/comm/ComM_Cfg.c
[tests]: ../tests/integration/comm/test_comm.c
[peers]: ../tests/integration/comm/test_peers.c
[external]: ../tests/integration/comm.cmake
