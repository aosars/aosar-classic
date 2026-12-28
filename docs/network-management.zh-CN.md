# CAN 网络管理

[English](network-management.md) | 简体中文 | [架构设计](architecture.zh-CN.md)

[CanSM](cansm.zh-CN.md) 负责 CAN 网络模式与 Bus-off 恢复设计。
[Nm][nm] 按网络句柄分派请求。每个[通道][bus]选择一个 BusNm。
CanNm 使用标准绑定，直接 OSEK NM 通过通用接口扩展。
启用[原生 ComM](comm.zh-CN.md) 时，用 `&Aosar_ComMNmCallbacks` 初始化 Nm，
将网络启动和模式变化转交 ComM。默认仍由应用观察回调。

## ECU 配置

默认配置不启用 NM。`host-three` 中，应用报文与两个逻辑网络共用一个模拟控制器和一个邮箱。

| 通道 | 句柄 | BusNm | 发送 | 接收 |
| --- | ---: | --- | --- | --- |
| Body | 3 | CanNm | `0x511` | `0x512` |
| Legacy | 7 | OsekNm | `0x621` | `0x622` |

1. 通过[编译开关][switches] `NM_BUSNM_CANNM_ENABLED` 和
   `NM_BUSNM_OSEKNM_ENABLED` 启用所需实现。
2. [通道表][config]中，`NM_BUSNM_CANNM` 使用 `Timing.Can`，
   `NM_BUSNM_GENERICNM` 使用 `Timing.Osek`。定时参数以主函数调用次数计。
3. LSduR 路由与通道协议一致，CanIf 过滤项与发送 PDU 对应同一网络。
   表下标用作本地 PDU 句柄。[构建校验][check]拒绝路由不一致、句柄重复和非法定时参数。

NM 使用 8 字节经典 CAN 帧。LSduR 在 CanIf 和 BusNm 之间直接转发数据和确认，
不经过 PduR 和 Com。

## 串行执行

[主机准备](host-runtime.zh-CN.md)完成后调用 `Nm_Init`，再按配置调用
`CanNm_Init`、`OsekNm_Init`。启动控制器并设置 `CANIF_ONLINE`。
周期调用已启用协议的 `CanNm_MainFunction`、`OsekNm_MainFunction`。
被动模式下同步确认发送。复位前需异步完成待发硬件请求，或停止控制器并派发失败确认。
尚无独立的确认丢失监控。

`Nm_NetworkRequest` 请求保持唤醒，`Nm_NetworkRelease` 允许休眠，
`Nm_GetState` 查询通道状态。总线休眠时收到报文会上报网络启动，
上层决定何时调用 `Nm_PassiveStartUp`。

CanNm 的重复报文时长必须为发送周期的正整数倍。
`Nm_RepeatMessageRequest` 仅在正常运行或就绪休眠时设置本机请求位。
`Nm_GetPduData` 读取最近接收的 8 字节，`Nm_GetNodeIdentifier` 读取其源节点，
`Nm_GetLocalNodeIdentifier` 读取本机标识。这四个服务对 OsekNm 返回 `E_NOT_OK`。
失败确认调用 `Nm_TxTimeoutException`，不重置网络超时计时器。

## 主机验收

运行 `cmake --workflow --preset host-three` 验证[协议行为][test]，
运行 `cmake --workflow --preset host-debug-det` 验证[模式指示][mode]。

- [CanNm][can] 用字节 0 和 1 发送节点标识和控制位向量。
  验证重复报文、正常运行、释放、超时上报、准备休眠与唤醒。部分网络功能待实现。
- [直接 OSEK NM][osek] 使用固定双节点环。字节 0 为目标地址，字节 1 为操作码，
  字节 2 至 7 携带环数据。验证 Alive、Ring、休眠指示与应答、令牌丢失、
  LimpHome（`NM_STATE_OFFLINE`）及重新入网。对端撤销休眠后，旧确认不能触发休眠。
  首帧 LimpHome 等待 TError，休眠指示确认后再观察 TMax。动态成员管理和间接 NM 待实现。
- 验证状态隔离、非法句柄、邮箱竞争和失败确认后的重试。硬件时序和外部节点互操作需单独验收。

### OsekNm

以下项目要求仅适用于 Legacy 通道。

- `AOSAR_OsekNm_01` 交换 Alive 和 Ring 帧，双方同意后才休眠。对端否决时取消待决转换。
- `AOSAR_OsekNm_02` 丢失令牌后进入 LimpHome，对端恢复后重新入环。
- `AOSAR_OsekNm_03` 争用邮箱时保持通道隔离，[Bus-off 恢复](../tests/acceptance/test_cansm.c)后继续通信。

[nm]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=15
[bus]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_NetworkManagementInterface.pdf#page=122
[can]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANNetworkManagement.pdf#page=21
[osek]: https://ptacts.uspto.gov/ptacts/public-informations/petitions/1479915/download-documents?artifactId=RcekDlI5iU4rHkeXxrmFCXmc0hIxR2SaItLj5Gw2Cwnue1hw0BhuDGE#page=29
[config]: ../config/host-three/src/Nm_Cfg.c
[switches]: ../config/host-three/include/Nm_Cfg.h
[check]: ../config/check_config.c
[test]: ../tests/integration/test_nm.c
[mode]: ../tests/integration/test_canif_com.c
