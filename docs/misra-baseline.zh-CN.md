# MISRA C:2025 主机阶段基线

[English](misra-baseline.md) | 简体中文 | [编码规范](c-coding-standard.zh-CN.md)

[条目索引](misra-baseline.csv) · [BSW 快照 dd977b6][base]

范围为 Classic BSW 的两套串行主机配置。**32 项待核**，含 19 条规则和 13 条指令。
按条目编号去重，数量不能换算为违规数或合规率。
[SWS_BSW_00115][bsw] 的合规证据仍不完整。

## 索引读法

按 [MISRA C:2025 ADD6][add] 的 C 原始等级统计，项目重分类另行确认。
`EvidenceCommit` 标明各项证据对应的源码快照。本轮复核 42 项，沿用 181 项。
复用历史证据前应检查该提交以后的相关变更。

| 等级 | 总数 | 待核规则 | 待核指令 |
| --- | ---: | ---: | ---: |
| Mandatory 强制级 | 22 | 3 | 0 |
| Required 要求级 | 152 | 6 | 8 |
| Advisory 建议级 | 49 | 10 | 5 |
| 合计 | 223 | 19 | 13 |

201 条规则和 22 条指令中，以下 191 项在本快照无待办。

- `Addressed`（23）已处理原发现，含派生表达式和延时换算涉及的七项[配置整改][delta]。
- `Policy`（1）已明确 [R15.5 项目策略](c-coding-standard.zh-CN.md#状态与错误)。
- `Screened`（83）现有检查未证实问题。
- `Absent`（84）评审范围内未见适用构造。

## 待核事项

筛选 `Open` 后按 `Workstream` 查看。前 14 项可在主机阶段推进。

| 工作项 | 数量 | 所需证据 |
| --- | ---: | --- |
| Trace | 1 | D3.1 · 双向核对[需求矩阵][matrix] |
| BSW | 10 | 核对[模块记录][design]和 D4.7 批准情况 |
| Host | 3 | 确认工具链、MemMap 和主机终止的适用范围 |

D3.1 要核对链接对应的配置行为。区分项目要求与 AUTOSAR 条款、模拟回调与真实协议服务。
13 项处置中，两项要求级为 D4.7 和纳入范围时的 R21.8，另 11 项对照项目策略复核。
仅有技术理由不足以确认批准。

其余 18 项需要交付配置的证据。

| 工作项 | 数量 | 所需证据 |
| --- | ---: | --- |
| Objects | 7 | 实际调用方缓冲区、寿命、长度和库调用 |
| Build | 6 | 目标 ABI、编译选项、最终符号和链接映射 |
| Execution | 5 | 调用图、OS 调度、ISR 嵌套和互斥 |

## 验证与限制

[dd977b6][base] 在 WSL x86-64 以 Clang 18 配合 ASan、UBSan 通过 157 项测试。
调试 37、Det 42、三路由 20、发布 37、三路由开启五个 Det 开关 20、外部 C99 调用方 1。
配置间包含重复用例。
264 条 BSW 编译命令把未定义宏、括号、转换和符号转换告警视为错误，
全部通过。

- R19.1、R21.17、R21.18 为强制级，须核实实际调用的重叠关系、两端对象边界和长度参数。
  主机执行过 11 处 `memcpy`、两处 `memset`、各一处 `memmove` 和 `memcmp`。
  行覆盖无法证明所有输入均满足约束。
- [调用方核查][design]统计 11 个测试文件中的 76 处直接调用。
  动态读写分别 15、14 处，组数组读写各 12 处，触发发送 20 处，Nm 报文读取 3 处。
  保留 CAN FD 填充和调用方容量检查。目标上另核间接调用、应用对象和驱动指针留存。
- 每次交付核实执行计划、工具覆盖、最终分类、偏差批准及[合规总结][guide]。
  代码、配置或前提改变时重评受影响条目。

[matrix]: bsw-requirements.zh-CN.md
[design]: ../bsw/README.zh-CN.md
[base]: https://github.com/aosars/aosar-classic/tree/dd977b641e5a3dbafb5f455ca00969f26cbfac58
[delta]: https://github.com/aosars/aosar-classic/compare/ade563b95de0ac64de0272299352fa714b4c6b02...dd977b641e5a3dbafb5f455ca00969f26cbfac58
[bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[add]: https://misra.org.uk/app/uploads/2025/03/MISRA-C-2025-ADD6.pdf#page=10
[guide]: https://misra.org.uk/app/uploads/2021/06/MISRA-Compliance-2020.pdf#page=20
