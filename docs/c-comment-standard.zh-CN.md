# Classic C 注释规范

[English](c-comment-standard.md) | 简体中文 | [C 编码规范](c-coding-standard.zh-CN.md) |
[模块设计模板](../bsw/README.zh-CN.md) | [贡献指南](../CONTRIBUTING.zh-CN.md)

Classic 自有的源码、头文件、测试和生成文件使用英文注释。公共契约用 Doxygen，
局部说明用 `/* ... */`。生成文件的说明由模型或模板维护，第三方文件保留原注释和许可。

## 注释放在哪里

- **文件头**　保留实际版权年份、权利人和 SPDX 标识。`@file` 写文件名，`@brief` 用一句话说明职责。
  修改历史交给 Git。见 [host_comm.h](../tests/support/host_comm.h)。
- **接口**　函数、回调和共享夹具的契约只在调用方包含的头文件中维护。实现处说明算法、约束和取舍。
- **成员**　每个结构体和联合体成员都须独立注释，包括嵌套成员、函数指针和测试夹具。
  在声明后用 `/**< ... */` 说明含义，按需注明单位、范围、零值、空指针或索引所属表。
  区分 DLC、实际长度与容量。
- **类型与宏**　说明用途、枚举和常量的编码、开关默认值和宏参数的求值限制。
- **条件编译**　每个 `#endif` 都须标明对应的起始条件，例如
  `#endif /* COM_RX_DM == STD_ON */`。头文件保护用宏名，长条件可概括关键开关。
  有 `#elif` 或 `#else` 时仍对应最初的条件。
- **MISRA 偏差**　仅在技术上有充分理由且允许偏离时，在相关代码旁注明 MISRA 版本、
  规则或指令编号及具体理由（[SWS_BSW_00115][misra]）。屏蔽告警不能代替理由。
- **状态**　说明所有者、生命周期、初值、复位时机、允许的访问上下文和保护范围。
- **实现与测试**　在相关逻辑前说明不变量、失败后果或特殊输入。间接观察要说明能证明什么。
  删除复述代码的注释、失效说明和被注释掉的旧代码。

[misra]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35

## 函数与回调

先用 `@brief` 说明行为，只填写适用字段。

- **`@param[in]`、`@param[out]`、`@param[in,out]`**　按声明顺序逐个写出准确参数名。
  交代可空性、长度单位、缓冲区容量、所有权和借用期。输出参数说明何时写入、失败时是否保留原值。
- **`@retval`、`@return`**　离散结果逐项使用 `@retval`。连续数值、范围或指针使用 `@return`。
  `void` 省略返回标签，说明可观察的副作用、拒绝行为和诊断。
- **`@pre`、`@post`**　只记录调用方必须保证的前提和服务保证的结果。接口明确定义的非法状态返回值应写入失败分支。
- **`@note`、`@warning`**　明确任务或 ISR 上下文、阻塞、重入与并发限制。仅对可能造成实际误用的风险使用警告。
- `@see`　需要说明关联接口、配置或条款时使用。保留准确的模块名和需求编号。

下面的例子区分帧交付和信号更新，并指出可能终止执行的调用。

```c
/**
 * @brief Offer one Classical CAN frame to CanIf synchronously.
 *
 * @param[in] frame Caller-owned frame and payload borrowed for this call.
 *                  A null frame or payload is rejected.
 * @retval TRUE CanIf received the indication. It may still reject the frame.
 * @retval FALSE Ingress is closed, the fixture is busy or the driver
 *               rejected the input. CanIf received no indication.
 * @note Call from the serial host task. Nested injection is rejected.
 * @warning With CanIf development detection enabled, an invalid HRH
 *          reaching CanIf triggers a non-returning Det report.
 */
boolean host_rx_inject(const host_can_frame *frame);
```

状态转换写清允许的起点、成功后的状态和失败影响。对终止执行的服务不得承诺返回值。
输出写入条件见 [Com.h](../bsw/communication/Com/include/Com.h)。

## 规范追踪

按项目基线核对条款原文、适用条件和状态，保留完整编号与大小写。
例如，R26-11 的 `CP_SWS_LSduR_00012` 仍为草案。每条要求选一个主要标注位置。
Doxygen 中的 AUTOSAR 条目编号一律放在 `@see`，包括类型、分组和宏。
`@brief` 只说明用途，`@name` 只写分组名。
实现中的普通注释把编号放在相关判断或调用旁。

```c
/* Forward the received length even when it exceeds the minimum
 * (SWS_CANIF_00829). */
LSduR_CanIfRxIndication(filter->LSduRId, PduInfoPtr);
```

主机策略引用[接收用例](rx-contract.zh-CN.md)，例如 `RX-07`。
偏差与证据放在模块设计记录中。避免照抄规范或堆叠编号。变更时核对参数、寿命、输出、
终止路径和双语文档。注释不能代替访问控制、边界检查和错误处理。
