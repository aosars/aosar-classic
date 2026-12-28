# Com I-PDU 组与接收超时监控

[English](com-groups.md) | 简体中文 | [架构](architecture.zh-CN.md) |
[配置设计](bsw-configuration.zh-CN.md#com-分组与接收超时配置) | [路线图](roadmap.zh-CN.md)

[host-three 配置](../config/host-three/src/Com_Cfg.c)按 AUTOSAR CP R26-11 实现组控制和接收超时监控。

## 分组控制

[Com.h](../bsw/communication/Com/include/Com.h) 提供[组启停接口][api]。下表四个服务的组句柄类型均为 `Com_IpduGroupIdType`（`uint16`）。
仅 `Com_IpduGroupStart` 另接收 `initialize` 参数。同一组的调用须串行执行。

| 服务 | ID | 作用 |
| --- | --- | --- |
| `Com_IpduGroupStart` | `0x03` | 启动组 |
| `Com_IpduGroupStop` | `0x04` | 停止组 |
| `Com_DisableReceptionDM` | `0x05` | 关闭监控 |
| `Com_EnableReceptionDM` | `0x06` | 启用监控 |

[各组初始均停止][init]。所属任一组启动，I-PDU 即处于活动状态。未分组的 I-PDU 始终活动，不启用接收监控。
重复启停不改变状态。

- I-PDU [转为活动][start]时，`TRUE` 恢复初值，`FALSE` 保留缓冲值。
  仅配置 `NONE` 时，激活即开始[发送监控](tx-contract.zh-CN.md#发送超时监控)。
  普通单次发送从提交请求开始计时。
  再启动其他所属组时，保留活动 I-PDU 的数据和运行中的计时器。
- [最后一个组停止][stop]时，取消计时和 Com 待发请求。停止期间忽略接收数据和发送确认。
  读取仍复制最近值或初值，写入仅更新缓冲区，不保留触发请求。两者均返回 `COM_SERVICE_NOT_AVAILABLE`。
  `Com_DeInit` 停止所有组。
- 发送超时回调期间停组会撤销尚未提交的请求。已到期的通知继续派发，驱动保留已接受的帧。

## 尚未确认的发送触发

最后一个所属组停止时，Com 对有回调且用户触发尚未确认的信号或信号组各通知一次
（`SWS_Com_00479`、`SWS_Com_91017`）。在发送独占区内取走触发记录，退出后同步调用应用。
仅写入影子成员不会触发整组发送。提交信号组或发送整组数组可以触发。

下层拒绝、回调否决或发送失败后，触发仍待确认。单次发送同步成功只确认本次采样，
硬件成功只确认原先已受理的帧，切换模式后也一样。二者均不清除采样后的新写入。
[N-Times](com-tx-timing.zh-CN.md) 累计到最后一次所需的成功才确认整轮请求，
MIXED 的纯周期帧也可提供这次成功（`SWS_Com_00494`）。

串行主机每条路由最多有一帧等待硬件确认。回调可启动共享已停 I-PDU 的另一个组并写入新值。
每次停组保留独立的通知位图，旧通知仍会送达，新触发也会保留。
同组调用需串行（`SWS_Com_91001`、`SWS_Com_91002`）。

## 接收超时监控

监控与组的活动状态分开管理。接收 I-PDU 转为活动时，无论 `initialize` 取值如何，均启动已配置的监控。
其他活动组仍启用监控时保持计时。重复请求和针对发送组的监控调用均忽略。

活动 I-PDU [启用监控][enable]时装载 `ComFirstTimeout`。关闭监控后仍可接收。
首次间隔为零的信号即使共享计时器，主机也在首次接收后才允许该信号的超时动作和通知。
已启动的 I-PDU 收到有效的 `Com_RxIndication` 时，在[接收回调](com-callouts.zh-CN.md)前
[重载][reload]共享的 `ComTimeout`，回调否决或数据不变也重载。只更新通过帧的完整字段。
上游拒收的帧不会触发重载。主机关闭入口或发生 Bus-off 本身不改变 Com 组和计时状态。

[保留缓冲区的 IF 接收](bsw-configuration.zh-CN.md#保留-if-缓冲区)在复制期间可能发生共享超时。
Com 只为到期时已纳入监控的字段保留超时处理结果。`ComFirstTimeout` 为零且尚未因接收而启动
监控的字段仍可接收复制值。重启监控不能撤销此前已发生的超时。
未监控字段和有独立更新位的字段仍按各自规则处理。
若复制期间启用或重启监控，完成时可以交付数据，但旧帧不能刷新新间隔或为其向 Dem 上报恢复。

更新位清零时保留信号值，独立计时器继续计时。置位后若[过滤未通过](rx-contract.zh-CN.md#信号过滤)，
独立计时器继续计时。通过的信号和无效通知均重载独立计时器。
短帧含完整信号但缺少更新位时，[按置位处理][partial]。

[SchM_Com.h][main] 声明 `Com_MainFunctionRx_Host`（`0x18`）。
每次通过 `host_comm_tick` 调用它推进一个接收周期。
装载 N 后，在随后的第 N 次调用到期。初始化前和反初始化后静默返回。
在 SchM 独占区内提交数据和计时变更，退出后再调用用户回调或 Dem。

到期后即使一直未收到帧，也按常规间隔重新计时。
[先执行超时动作][order]。`NONE` 保留当前值，`REPLACE` 恢复初值，`SUBSTITUTE` 写入配置的替代值。
随后按配置调用 [`COM_RX_TOUT` 回调][cbk]，传入 `CbkHandleIdType` 句柄。
若配置 `COM_E_TIMEOUT`，通知后向 [Dem][dem] 报告 `PREFAILED`，监控期间收到数据时报告 `PREPASSED`。

## 验收契约

`host-three` 的 `com_groups` 覆盖
[GRP-01 至 GRP-19](../tests/acceptance/test_com_groups.c)。
两个接收组共享经典 CAN I-PDU，两个发送组共享 CAN FD I-PDU。
`com_rx_timeout` 使用 Dem 测试替身验证
[DM-01 至 DM-17](../tests/acceptance/test_com_rx_timeout.c)。

| 用例 | 主机预期行为 |
| --- | --- |
| GRP-01 | 初始化后仅未分组的 I-PDU 能收发。 |
| GRP-02 | 重启传 `FALSE` 保留数据，传 `TRUE` 恢复初值。 |
| GRP-03 | 启动第二个所属组，活动 I-PDU 的数据和计时保持不变。 |
| GRP-04 | 停止一个所属组仍能接收，停止最后一个后忽略接收。 |
| GRP-05 | 停组后读取 8、16、32、64 位信号均复制数据并返回服务不可用。 |
| GRP-06 | 停组写入返回服务不可用，重启不补发旧请求。 |
| GRP-07 | 停止发送组清除触发和计时，停止期间忽略迟到确认。 |
| GRP-08 | 反初始化后再初始化，各组停止且无遗留通知。 |
| GRP-09 | 只有影子写入和一帧待确认的 MIXED 周期帧时，停组不通知。重启后，各自最后一个所属组停止时才通知已提交的信号组和已触发的信号。 |
| GRP-10 | 旧确认不清除较晚被拒的写入。后续成功提交的帧可以确认该写入。 |
| GRP-11 | 同步确认保留先前等待硬件确认的帧。其迟到确认不清除重启后的新触发。 |
| GRP-12 | Command 和 FdData 首次均为 5 拍，常规周期分别为 3 和 7 拍。切换所属组保持 FD 计时，全部停止再启动后恢复为先 5 拍、后 7 拍。 |
| GRP-13 | 单次发送切换至重复发送，确认旧帧后在下次提交前停组，不报错。 |
| GRP-14 | 总线关闭导致 FD 发送失败，最后一次停组仅报一次，单独重启不产生新触发。 |
| GRP-15 | Command 回调启动 DiagnosticTx 并重写 FdByte。两次停组分别通知各自尚未确认的写入。 |
| GRP-16 | 两次写 CommandByte。第二次因邮箱忙被拒，旧确认后停组仍报错一次。重启后重发保留的第二个字节。 |
| GRP-17 | 第二次写 FdByte 同步确认后，旧硬件帧再成功。每个绑定收到两次成功通知，停组无错误。 |
| GRP-18 | 总线关闭使 FdByte 发送失败。恢复后显式重发原字节，成功通知一次，停组无错误。 |
| GRP-19 | 重启后先收齐旧 FD 确认。独立拉取后的失败确认及重复结果都不通知，随后立即复用句柄。 |

`BatteryIPdu` 采用 10 ms 周期。首次和后续超时周期数分别为 `BatteryState` 10/5、
`BatteryVoltage` 20/10、`BatteryByte` 15/8。使用[帧 `0x777`][frame]，载荷为 `A5 3C 7E`。
三个信号依次选用 `NONE`、`REPLACE`、`SUBSTITUTE`。
DM-11 在起点接收两帧后注入 Bus-off，
`FdTailIPdu` 中的 `FdTailValue` 和 `FdSample` 首次接收后分别在第 3 和第 5 个周期到期。

| 用例 | 主机预期行为 |
| --- | --- |
| DM-01 | 超时缺省或为零的信号不参与监控，即使配置了首次超时。 |
| DM-02 | 始终无帧，共享计时器在第 10、15、20 个周期到期。 |
| DM-03 | 首次间隔均为零，首帧前不超时，首帧后 5 个周期到期。 |
| DM-04 | 起点接收一帧，第 4 个周期后重复接收相同帧，第 9 个周期到期。 |
| DM-05 | 过滤未命中或 CanIf 长度检查失败，到期时间不变。 |
| DM-06 | 直接向 Com 交付短帧，重载计时，仅更新完整字段。 |
| DM-07 | 关闭监控仍接收，重新启用时装载一次，重复启用不重载。 |
| DM-08 | 关闭一个所属组的监控，另一组仍启用时计时继续。 |
| DM-09 | 同次到期按上述顺序读到 `0x5`、零和 `0xA5`。 |
| DM-10 | 回调在独占区外读到处理后的值，按配置随后报告 Dem。 |
| DM-11 | Bus-off 期间，64 字节 FD 在第 3 个周期到期，经典 CAN 在第 5 个周期到期。 |
| DM-12 | 更新位清零时独立计时器继续计时，置位后重载。 |
| DM-13 | FD 组更新和到期时各上报一次事件 65535，更新位清零不重载。Dem 拒绝上报并重启分组后，关闭监控期间不上报。重新启用后先收电池帧，两拍后收 FD 组。两者同拍到期，拒绝电池事件 1 不影响事件 65535。 |
| DM-14 | 连续 15 拍拒绝 FD 上报。第 3 拍在 Dem 内刷新 FD 组影子，核对三个成员均已恢复初值。逐拍核对电池事件 1 每 5 拍到期、FD 事件 65535 每 3 拍到期，第 15 拍两者同时到期。恢复收帧后，在 FD 剩 1 拍时反初始化并重新初始化。启动分组后电池首期为 10 拍，FD 组等待首次更新。 |
| DM-15 | 第 2 拍刷新电池，第 4 拍刷新 FD 组。拒绝 FD 上报，两路仍在第 7 拍同拍到期。随后改为拒绝电池上报。第 9 拍刷新 FD 组，第 11 拍刷新电池。第 12、15 拍只有 FD 组到期，第 16 拍只有电池到期。 |
| DM-16 | 两路都剩一拍时关闭 VehicleRx 的监控。BatteryRx 保持电池计时，FD 组继续发布更新但不向 Dem 上报。两个组都不再监控后，重新启用 VehicleRx。电池等待十拍，第 7 拍更新 FD，第 9 拍重复启用。第 10 拍两路同时到期，Dem 拒绝电池上报不影响 FD。 |
| DM-17 | 电池剩 1～5 拍时交接监控。两组监控重叠时保留余量，短暂中断则重新计首次 10 拍。分别拒绝一路 Dem 上报，从第一次同拍到期逐拍检查到 15 拍后再次同拍到期。 |

[partial]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=45
[frame]: ../config/README.zh-CN.md#多信号接收
[api]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=88
[init]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=30
[start]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=41
[stop]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=43
[enable]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=50
[reload]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=49
[main]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=116
[order]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=76
[cbk]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=122
[dem]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_COM.pdf#page=75
