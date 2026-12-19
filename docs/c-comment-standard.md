# Classic C comment standard

English | [简体中文](c-comment-standard.zh-CN.md) |
[C coding standard](c-coding-standard.md) |
[Module design template](../bsw/README.md) | [Contributing](../CONTRIBUTING.md)

Use English in Classic C sources, headers, tests and generated files. Use
Doxygen for public contracts and `/* ... */` for local explanations. Maintain
generated comments in the model or template. Preserve third-party comments
and licenses.

## Where comments belong

- **File header** — Keep the actual copyright year, owner and SPDX identifier.
  Name the file in `@file` and summarize its purpose in `@brief`. Leave
  change history to Git. See [host_comm.h](../tests/support/host_comm.h).
- **Interfaces** — Maintain the contract for each function, callback or shared
  fixture in the caller's header. Explain algorithms, constraints and tradeoffs
  at the implementation.
- **Members** — Document every struct and union member individually,
  including nested fields, function pointers and test fixtures. Use
  `/**< ... */` after the declaration. Describe meaning and any units, range,
  zero or null semantics and indexed table. Distinguish DLC,
  length and capacity.
- **Types and macros** — Explain purpose, enum and constant encodings,
  switch defaults and macro evaluation limits.
- **Conditional compilation** — Label every `#endif` with its opening condition,
  as in `#endif /* COM_RX_DM == STD_ON */`. Use the macro name for a header
  guard. Summarize long conditions by their key switches. After `#elif` or
  `#else`, still identify the original condition.
- **MISRA deviations** — For each permitted exception, identify the MISRA
  edition, rule or directive and technical justification beside the affected
  code ([SWS_BSW_00115][misra]). A suppression alone gives no justification.
- **State** — Describe ownership, lifetime, initial values, reset, allowed
  contexts and protection.
- **Implementation and tests** — Explain invariants, failure consequences or
  unusual inputs before the relevant logic. State what indirect observations
  prove. Remove redundant descriptions, stale comments and commented-out code.

[misra]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35

## Functions and callbacks

Start with `@brief` and include only applicable fields.

- **`@param[in]`, `@param[out]`, `@param[in,out]`** — Use exact parameter
  names in declaration order. Cover nullability, length units, buffer
  capacity, ownership and borrowing. Document when outputs are written and
  whether failure preserves them.
- **`@retval`, `@return`** — Use `@retval` for each discrete result. Use
  `@return` for quantities, ranges or pointers. For `void`, omit return tags
  and describe observable effects, rejection and diagnostics.
- **`@pre`, `@post`** — Describe caller obligations and guarantees made by the
  service. Document defined results for invalid states under the failure
  cases.
- **`@note`, `@warning`** — State task or ISR context, blocking, reentrancy
  and concurrency restrictions. Reserve warnings for concrete misuse risks.
- `@see` — Identify related interfaces, configuration or requirements where
  useful. Preserve exact module names and requirement IDs.

This example distinguishes frame delivery from signal updates and identifies
a call that can terminate execution.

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

For transitions, state the allowed starting state, successful result and failure
effects. Never promise a result from a non-returning service. See
[Com.h](../bsw/communication/Com/include/Com.h) for conditional output writes.

## Requirements traceability

Check wording, applicability and status against the selected baseline. Preserve
complete identifiers and case. For example, `CP_SWS_LSduR_00012` remains draft
in R26-11. Choose one primary location per requirement.
In Doxygen, put AUTOSAR requirement IDs only in `@see`, including on types,
groups and macros. Keep `@brief` for purpose and `@name` for the group name.
In plain implementation comments, place IDs beside the relevant check or call.

```c
/* Forward the received length even when it exceeds the minimum
 * (SWS_CANIF_00829). */
LSduR_CanIfRxIndication(filter->LSduRId, PduInfoPtr);
```

Cite [receive cases](rx-contract.md) such as `RX-07` for host policy. Keep
deviations and evidence in the module design. Avoid copied specification text
and unrelated identifiers. Review parameters, lifetime, output, termination
and both language versions together. Comments cannot replace access control,
bounds checks or error handling.
