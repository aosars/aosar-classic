# Det、SchM 与主机执行机制

[English](host-runtime.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[接收契约](rx-contract.zh-CN.md) | [路线图](roadmap.zh-CN.md)

[主机控制器](../tests/support/host_comm.c)在同一任务中串行执行。只有 `host_rx_inject` 能向 CanIf
交付帧，解码不分派。外部 ECU 路由测试单独启动其他控制器，所有控制器共用测试夹具的接收入口，
一同停止和恢复注入。收发调度通过 `host_comm_tick` 执行。超时回调可调用 `Com_SendSignal`。
控制器拒绝嵌套调度、注入和生命周期操作，并保持原状态。

`host_rx_read` 用 `uint64` 保存整数或 IEEE 754 位模式，拒绝读取时保留输出。
定长和变长数组分别用 `Com_ReceiveSignal`、`Com_ReceiveDynSignal` 读取。

影子缓冲区成员读取 `Com_ReceiveSignalGroup` 保存的快照。
序列化组使用 `Com_ReceiveSignalGroupArray`。`host_rx_read` 拒绝单独读取其成员并保留输出。

## 主机状态

| 状态 | 注入 | 读取 |
| --- | --- | --- |
| 未初始化 | 拒绝 | 拒绝，保留输出 |
| 待启动 | 拒绝 | 初值 |
| 运行中 | 同步交付给 Com | 最近生效值 |
| 已停收 | 拒绝 | 最近生效值 |

1. **准备**　关闭输入，准备记录器和独占区，调用 `Det_Init` 与 `Det_Start`。
   申请设备前核对控制器、HRH 和所有已配置的 Com 回调。
   资源不匹配或缺少回调时返回 `HOST_COMM_BAD_CONFIG`，
   设备占用返回 `HOST_COMM_DRIVER_BUSY`。两者均解除钩子、保持设备原状并允许重试，保留观察记录。
2. **初始化**　按 PduR → LSduR → CanSM → Com → Can → CanIf 初始化。
   启用[网络管理](network-management.zh-CN.md)时，在开放输入前完成对应初始化。
   标准初始化服务返回 `void`，开发错误终止后没有回滚路径。进入待启动后，
   确认控制器已启动且 PDU 模式允许接收才开放输入。
3. **停收与恢复**　主动停收只关闭输入。即使已停收，驱动仍经 `CanIf_ControllerBusOff` 上报故障。
   `host_comm_recover_controller` 恢复 `CAN_CS_STARTED` 并设置 `CANIF_TX_OFFLINE`，
   仅由 `host_rx_resume` 重新开放输入。
   该模式允许接收，因此输入开关独立于 PDU 模式（[CanIf §7.19.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=56)，
   `SWS_CANIF_00864`、`SWS_CANIF_00866`、`SWS_CANIF_00489`）。
4. **拆除**　关闭输入，停止控制器，等待回调结束，依次调用 `CanIf_DeInit`、`Can_DeInit` 和 `Com_DeInit`，
   释放设备并解除 Det 钩子（[SWS_BSW_00231][deinit]）。
   PduR 和 LSduR 没有反初始化服务，进程内复用只读路由，完整复位需新进程。

## Det 报告契约

[Det §8.2–8.3](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=17)
在 `Det.h` 中定义四个同步服务。`Det_ConfigType` 为实现定义的结构体。两个报告接口依次接收 `ModuleId`（`uint16`）和
`InstanceId`、`ApiId`、`ErrorId`（均为 `uint8`）。

| 服务 | ID | 条款 |
| --- | --- | --- |
| `Det_Init` | `0x00` | `SWS_Det_00008` |
| `Det_Start` | `0x02` | `SWS_Det_00010` |
| `Det_ReportError` | `0x01` | `SWS_Det_00009` |
| `Det_ReportRuntimeError` | `0x04` | `SWS_Det_01001` |

`Det_Init` 和 `Det_Start` 不可重入。两个报告服务可重入。开发错误不返回，
运行时报告返回的 `E_OK` 仅表示报告已处理。

**初始化前。** 开发错误报告停止执行，运行时错误报告立即返回 `E_OK`。
两者均不调用钩子、不写记录、不再上报其他错误（[Det §7.3][defaulterrortracer-p14]，
`SWS_Det_00208`、`SWS_Det_00024`）。

**初始化后。** 按配置顺序立即调用该错误类别的全部钩子，原样传递参数。可选的实现专有处理放在所有钩子之后。防止错误处理递归调用
Det。开发错误报告随后必须停止执行。钩子应简短，避免阻塞式 I/O，并考虑 ISR
调用场景（[Det §7.2–7.4][defaulterrortracer-p14]，`SWS_Det_00035`、`SWS_Det_00014`、
`SWS_Det_00018`、`SWS_Det_00015`、`SWS_Det_00039`、`SWS_Det_00026`）。

**检测开关。** 各报告模块分别管理
`DevErrorDetect`，默认关闭。开发错误用例显式开启，适用时先检查未初始化状态。
关闭开发错误检测后，主机仍保护内存访问并拒绝非法输入。运行时错误报告保持有效。RX-04
单独保持 CanIf
长度检查开启（[BSW General §7.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=59)，`SWS_BSW_00255`、`SWS_BSW_00042`、
`SWS_BSW_00045`、`SWS_BSW_00222`）。

### 主机实现

[`AOSAR::Det`](../bsw/system/Det/src/Det.c) 在 `Det_Init`
中复制[配置结构体](../bsw/system/Det/include/Det.h)。报告期间两个钩子数组须保持有效且不可修改。空配置指针表示不配置钩子。
并发调用前须完成初始化，钩子须可重入。[主机绑定](../adapters/host/Det_Platform.h)
按线程跟踪递归调用。钩子内的嵌套运行时报告跳过钩子分派并返回 `E_OK`。
开发错误即使在钩子内触发，[主机终止函数](../adapters/host/host_det_stop.c)
也会调用 `_Exit(70)`。线程存储与终止机制见[主机偏差](../bsw/README.zh-CN.md#主机与构建偏差)
（MISRA C:2025 D1.2、R21.8）。
MCU 终止策略和 ISR 处理留待目标适配。

### 报告与观察

[主机记录器](../tests/support/host_det.h)按到达顺序保存类别和四个参数，满后保留已有记录并标记溢出。
重置前检查溢出和独占区状态。[终止检查](../tests/check_stop.cmake)隔离每次调用，
核对报告和退出码 70，排除崩溃和超时。

下表采用[模块编号][ids]。[LSduR][ls] 和 [PduR][pr] 的路由服务以调用方模块 ID 为实例号。
下表中 CanIf 错误码 61、62、70、90 和 Com 错误码 `0x05` 为运行时错误，
其余为开发错误。无 `0x` 前缀的值为十进制。

| 出错入口 | ModuleId | InstanceId | ApiId | ErrorId |
| --- | --- | --- | --- | --- |
| CanIf / RX-04 | 60 | 0 | `0x14` | 61 |
| `CanIf_Transmit` | 60 | 0 | `0x49` | 20、30、50、62、70、90 |
| `Can_Write` | 80 | 0 | `0x06` | 1、2、3、5 |
| `CanIf_TriggerTransmit` | 60 | 0 | `0x41` | 20、30、50 |
| `CanIf_TxConfirmation` | 60 | 0 | `0x13` | 13、30 |
| `CanIf_Init` | 60 | 0 | `0x01` | 80 |
| `CanIf_RxIndication` | 60 | 0 | `0x14` | 10、12、15、20、30 |
| `LSduR_Init` | 132 | 0 | `0x01` | `0x00`、`0x01` |
| `LSduR_PduRTransmit` | 132 | 51 | `0x49` | `0x01`、`0x02`、`0x03` |
| `LSduR_CanIfTriggerTransmit` | 132 | 60 | `0x41` | `0x01`、`0x02`、`0x03` |
| `LSduR_CanIfTxConfirmation` | 132 | 60 | `0x40` | `0x01`、`0x02` |
| `LSduR_CanIfRxIndication` | 132 | 60 | `0x42` | `0x01`、`0x02`、`0x03` |
| `PduR_Init` | 51 | 0 | `0xF0` | `0x00`、`0x01` |
| `PduR_ComTransmit` | 51 | 50 | `0x49` | `0x01`、`0x02`、`0x09` |
| `PduR_LSduRTriggerTransmit` | 51 | 132 | `0x41` | `0x01`、`0x02`、`0x09` |
| `PduR_LSduRTxConfirmation` | 51 | 132 | `0x40` | `0x01`、`0x02` |
| `PduR_LSduRRxIndication` | 51 | 132 | `0x42` | `0x01`、`0x02`、`0x09` |
| `Com_Init` | 50 | 0 | `0x01` | `0x04` |
| `Com_DeInit` | 50 | 0 | `0x02` | `0x02` |
| `Com_IpduGroupStart`、`Com_IpduGroupStop` | 50 | 0 | `0x03`、`0x04` | `0x01`、`0x02` |
| `Com_DisableReceptionDM` | 50 | 0 | `0x05` | `0x01`、`0x02` |
| `Com_EnableReceptionDM` | 50 | 0 | `0x06` | `0x01`、`0x02` |
| `Com_RxIndication` | 50 | 0 | `0x42` | `0x01`、`0x02`、`0x03` |
| `Com_SendSignal` | 50 | 0 | `0x0A` | `0x01`、`0x02`、`0x03` |
| `Com_InvalidateSignal` | 50 | 0 | `0x10` | `0x01`、`0x02` |
| `Com_TriggerTransmit` | 50 | 0 | `0x41` | `0x01`、`0x02`、`0x03` |
| `Com_TxConfirmation` | 50 | 0 | `0x40` | `0x01`、`0x02` |
| `Com_ReceiveSignal` | 50 | 0 | `0x0B` | `0x01`、`0x02`、`0x03` |
| `Com_SendSignalGroup`、`Com_ReceiveSignalGroup` | 50 | 0 | `0x0D`、`0x0E` | `0x01`、`0x02` |
| `Com_InvalidateSignalGroup` | 50 | 0 | `0x1B` | `0x01`、`0x02` |
| `Com_SendDynSignal`、`Com_ReceiveDynSignal` | 50 | 0 | `0x21`、`0x22` | `0x01`～`0x03` |
| `Com_SendSignalGroupArray`、`Com_ReceiveSignalGroupArray` | 50 | 0 | `0x23`、`0x24` | `0x01`～`0x03` |
| `Com_SwitchIpduTxMode` | 50 | 0 | `0x27` | `0x01`、`0x02` |
| `Com_TriggerIPDUSend` | 50 | 0 | `0x17` | `0x01`、`0x02` |
| `Com_TriggerIPDUSendWithMetaData` | 50 | 0 | `0x28` | `0x01`～`0x03` |
| [收发元数据](com-metadata.zh-CN.md) | 50 | 0 | `0x49`～`0x50` | `0x01`～`0x03` |
| `Com_CopyTxData`、`Com_CopyRxData`、`Com_StartOfReception` | 50 | 0 | `0x43`、`0x44`、`0x46` | `0x01`～`0x03` |
| `Com_TpRxIndication`、`Com_TpTxConfirmation` | 50 | 0 | `0x45`、`0x48` | `0x01`、`0x02` |
| `Com_MainFunctionTx_Host` | 50 | 0 | `0x19` | `0x05` |

### Com 诊断

- **DIAG-01** 验证[预编译配置的生命周期](../tests/unit/Com/test_com.c)。
  不支持的配置指针使 Com 保持未初始化。关闭 DET 时，合法重启恢复初值。
  初始化前和反初始化后均可查询状态、调用收发主函数。
- **DIAG-02** 在 DET 开关两种配置下执行相同的九个
  [非法服务调用](../tests/acceptance/test_com_trigger.c)。
  开启时核对服务号、错误码和终止行为，关闭时核对拒绝结果、调用方输出不变且未进入 SchM。
  定长和动态信号须使用对应接口，动态信号长度为零时仍需提供数据指针。
- **DIAG-03** 在经典 CAN 和 CAN FD 上检查 `Com_TxConfirmation`。
  两种总线均在邮箱有待确认帧时注入错误。关闭 DET 时，除 `E_OK` 和 `E_NOT_OK` 外的
  254 个结果值均不进入 SchM，也不触发通知。真实确认到达后仅通知一次。
  开启 DET 时，经典 CAN 注入 `0x02`，FD 注入 `0xFF`，均在进入 SchM 前报告 `COM_E_PARAM`。
- **DIAG-04** 在 DET 开关两种配置下，核对每个被跳过的 TP I-PDU 各报告一次运行时错误。
  [TP 测试](com-tp.zh-CN.md#验收契约)验证两次报告均先于超时回调。该顺序属于串行主机契约。
- **DIAG-05** 在[TP 发送](../tests/unit/Com/tptx/test_tp_tx.c)期间经 PduR 注入未定义的
  `TpDataState`。Retry 开关两种配置下，开启 DET 时零字节查询均报告服务号 `0x43`、
  错误码 `0x01`。关闭 DET 时，零字节查询和单字节取数均在进入 SchM 前失败，输出、
  剩余量及未确认字节保持不变，随后可以正常重取。
- **DIAG-06** 在 DET 与 Retry 四种组合下使用[串行 IF 对端](../tests/unit/Com/retained/test_copy.c)。
  模块 50、实例 0 在 SchM 临界区外报告 `COM_E_IPDU_LOST`（`0x06`）。
  确认前停止最后一个所属组，每个已接受的保留式发送 I-PDU 报告一次（服务号 `0x04`）。
  提交期间停组时，下层返回后才判断是否报告。请求被拒、已有成功或失败确认、
  仍有活动所属组均不报丢失。
  先同步确认成功再停组时保留成功通知，旧调用返回不得清除新更新位或恢复旧 MDT。
  独立取数成功后须等本次确认。停组和同步确认无论先后，PduR 返回前均拒绝竞争取数。
  迟到或重复结果不能确认新排队的镜像。
  经典 CAN 和 CAN FD 分组测试核对借用载荷不会误报丢失。
- **DIAG-07** 仅在指示期间使用描述符，交错接收 8 和 64 字节的
  [保留缓冲区路由](bsw-configuration.zh-CN.md#保留-if-缓冲区)。
  指示时刷新共享计时器并调用钩子，64 字节布局下钩子仍看到完整的 65 字节来帧。
  接收完整的定长字段，跳过超长动态尾部。钩子否决时直接归还源缓冲区。
  完成复制不得再次续时。64 字节路由以四拍为周期，分别在第 3、4、8 拍完成复制。
  到期时，回调先读到替代值 `0xD5`，Dem 再收到事件 65535 的 PREFAILED。
  迟到完成保留该值且不报 PREPASSED。第二字节在更新位置位且数据获接受时启动两拍独立计时，
  末字节不监控。偏移 3 的字节（事件 1）与首字节（事件 65535）共享计时器，首次间隔为零。
  复制期间启用或重启监控，第 2、6 拍只有首字节到期。偏移 3 的字节仍可交付，旧帧不报 PREPASSED。
  若重启前两个字段均已超时，在下一次到期后也保留两个替代值。
  核对每帧只释放一次及下一帧的两个事件。最后一个所属组停止后即使重启也丢弃旧结果。
  若钩子在放行前停止并重启最后一个所属组，只归还本帧源缓冲区一次，不启动复制也不报丢失。
  同一句柄的下一帧仍能正常接收。
  启动或完成失败时归还源缓冲区一次，保留原有数据并报告 `0x06`（服务号 `0x42`）。
  对端可在释放期间发起下一次复制，即使当场完成或拒绝，也须等上次释放返回后再归还新缓冲区。
  核对 IMMEDIATE 在指示内通知成功，DEFERRED 在下一接收拍通知成功。
  复制失败不产生成功通知，也不替换暂存值。

## SchM 与共享数据

`SchM_Com.h` 提供两组无参数、返回 `void` 的独占区接口。
`SchM_Enter_Com_RxSignal` 和 `SchM_Exit_Com_RxSignal` 保护接收信号，
`SchM_Enter_Com_TxIPdu` 和 `SchM_Exit_Com_TxIPdu` 保护发送数据、
请求标志和超时计时器（[RTE §6.3.2](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=827)，`SWS_Rte_07502`、`SWS_Rte_07504`，
[§6.5](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=845)，`SWS_Rte_07250`、`SWS_Rte_07253`）。

只保护 Com 内部信号存储（[BSW General §7.1.12](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=42)，`SWS_BSW_00038`、
`SWS_BSW_00134`）。只读表和借用载荷无需共用通信栈锁。

- `Com_RxIndication` 在区外校验参数。固定 ID 路由在区外解码，按字段或组进入
  `RxSignal`。带元数据的路由在同一独占区内解码并发布或暂存整帧，防止 ID
  与数据分离。退出后才通知，首字段回调也可读到同帧后续字段。
  目标平台须核算最长 64 字节帧的独占时间。
  共享计时器在收帧时重载。独立计时器在信号被接受时重载，不受延迟处理影响。
- `Com_ReceiveSignal` 在区外检查输出地址。标量在区内取快照，退出后写入调用方缓冲区。定长和变长数组在区内复制。
- `Com_SendSignal` 在区内打包并更新请求标志。`Com_MainFunctionTx_Host` 在区内取快照并清除请求，
  退出后调用 PduR。

独占区内禁止调用 Det、回调、路由和阻塞操作。测试检查重复进入、未进入就退出，以及每次操作正常结束后深度是否归零。
不同独占区嵌套时按进入的逆序退出。同一区域禁止嵌套（[RTE §6.5.1](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=846)，`SWS_Rte_07252`、
`SWS_Rte_CONSTR_09047`）。

[串行绑定](../adapters/host/host_schm.c)不加锁。
[测试绑定](../tests/support/host_schm.c)记录进入次数，保留首次配对错误至重置。

目标验证须覆盖任务、第 1 类和第 2 类 ISR 上下文、OS 初始化后至 SchM
初始化前的调用、中断状态恢复、内存可见性和适用时的跨核互斥（`SWS_Rte_07578`、`SWS_Rte_07579`）。
主机配对检查无法证明并发互斥或重入性。集成
[RTE §6.7](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_RTE.pdf#page=877)
与
[EcuM 启动流程](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_ECUStateManager.pdf#page=37)
时再评审 `Rte_Main.h` 中的 `SchM_Init`、`SchM_Start`、`SchM_StartTiming` 和
`SchM_Deinit`。

## 调度

通过路由检查的帧同步到达 Com。[CanIf](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=137)、[LSduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=42)
和
[PduR](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=85)
均无需调度主函数。主机采用
[按 I-PDU 配置的处理方式](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45)。
`host-three` 配置一个 `ComMainFunctionRx`
实例（[ECUC_Com_10011](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=149)）。
[接收超时监控](com-groups.zh-CN.md#接收超时监控)使用 `host_comm_tick` 独立于发送调度推进
`Com_MainFunctionRx_Host`。每个接收周期先发布延迟信号并通知用户，再推进超时计时。

主机显式调用 `Com_MainFunctionTx_Host` 推进一次发送调度。调度主函数仅由调度器任务调用，无参数、返回
`void`、不得等待，模块未初始化时直接返回且不报错（[BSW General §7.1.11](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=41)，
`SWS_BSW_00133`、`SWS_BSW_00037`，[§8.4](https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=81)，
`SWS_BSW_00154`、`SWS_BSW_00156`）。

### 发送超时调度

每次调用 `Com_MainFunctionTx_Host` 推进一个周期。
Com 为每个[受监控的 I-PDU](tx-contract.zh-CN.md#发送超时监控)
保存剩余周期数和首次启动标志，两者独立于载荷快照。剩余周期数为零表示未计时。

TX-08 关闭 Retry。[开启 Retry](com-tx-timing.zh-CN.md) 后，
超时通知触发的新事件还可合入到期重试。

1. 在 `TxIPdu` 内推进计时器，记录到期事件，选定本拍请求和临时覆盖值。
2. 退出独占区后通知超时。TX-08 中的回调写入可更新本拍载荷，新触发的请求留到下一拍。
3. 对每个仍有效的请求，在 `TxIPdu` 内采样载荷、长度和持久 ID，在区外执行发送回调。
   路由前在区内启动已启用且空闲的计时器，退出后调用 PduR。成功确认在区内清零剩余周期数。

T0 启动的 5 周期计时器在 T5 到期。若在 T5 调度前处理成功确认，则不超时。
否则先通知超时，再提交 T5 已选定的该 I-PDU 请求。若仍未成功，新启动的 3 周期计时器在 T8 到期。

[ids]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=95
[ls]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_LSduRouter.pdf#page=39
[pr]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_PDURouter.pdf#page=79
[deinit]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=78

[defaulterrortracer-p14]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_DefaultErrorTracer.pdf#page=14
