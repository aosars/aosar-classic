# Classic C coding standard

English | [简体中文](c-coding-standard.zh-CN.md) |
[Comment standard](c-comment-standard.md) | [Architecture](architecture.md) |
[Contributing](../CONTRIBUTING.md)

Apply these rules to Classic C code, tests and generated files. Keep upstream
style in third-party code. Fix generation defects in the model or template.
Module specifications take precedence for names, signatures and behavior.
Record differences in the [module design](../bsw/README.md).

C implementations of BSW modules must follow MISRA C:2025
([SWS_BSW_00115][misra]). The [clang-tidy checks](../.clang-tidy) cover
selected issues. Review remaining rules and directives separately.
See the [host baseline](misra-baseline.md) for open items and evidence limits.

[misra]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35

## Language and file boundaries

- Public headers must stand alone. Keep transitive includes, generated APIs,
  inline definitions, macro expansions and callbacks compatible with strict C99.
  Use restricted C11 for implementations, private headers and tables. Host
  fixtures may use C11.
  Keep `_Static_assert`, `_Alignas` and `_Alignof` internal.
- Portable BSW forbids runtime allocation, variable-length arrays, C11 threads
  and host dependencies. Isolate vendor headers and extensions in platform
  bindings. Review target support, lock freedom, runtime dependencies and ISR
  limits before using atomics there.
- Use unique guards for ordinary headers. Include the implementation's own
  interface first and include the owner of each declaration directly. Never
  include another module's private headers or a `.c` file.
- Use `static` for file-local symbols and `src/` for shared
  internal declarations.
  Declare external objects with `extern` in headers and define them once. Keep
  tables read-only and mutable state local to its owner.

## Naming and layout

- Retain standard spelling and case for modules, files, public symbols and
  parameters. Prefix project-specific public functions with `Aosar_` and
  macros with `AOSAR_`.
- Prefix private BSW functions and state with the module name, as in
  `CanIf_ValidateConfig` and `Com_RxSignals`. Use lower camel case for
  private parameters and locals. Indicate handle scope or units, as in
  `rxPduId` and `payloadBytes`.
- Use uppercase with underscores for macros and custom enum constants. Prefix
  module-specific names. Use lowercase with underscores for fixtures and tests,
  identifying shared symbols by owner, as in `host_rx_inject`.
- Use UTF-8, LF, four spaces, no trailing whitespace and a final newline.
  Write one statement per line and one object per declaration. Aim for 80
  characters in C and comments. Split conditions by logic and lists by argument.
- Open functions, structs and enums with a brace on a new line. Open control
  blocks on the condition line and always use braces. Bind the pointer star
  to the name, as in `const PduInfoType *pdu`.

## Types, expressions and lifetime

- Follow the API and [foundation types](foundation-types.md). Use `boolean` for
  logic and `STD_ON` / `STD_OFF` for switches. Compare pointers explicitly.
  Use `NULL_PTR` for object pointers and `NULL` for function pointers.
  Map CAN IDs, HRHs, routes, I-PDUs and signals in their own domains.
- Check pointers, bounds, capacity and width before dereferencing, indexing,
  narrowing or shifting. Never cast away warnings. Check the start first, then
  compare with remaining capacity to avoid overflowing an end position.

```c
if (offset > capacity || length > capacity - offset) {
    return E_NOT_OK;
}
```

- For `memcpy`, check compatible pointed-to types, non-overlapping ranges
  and a byte count within both buffers (MISRA C:2025 rules 21.15, 19.1
  and 21.18). Pointer casts cannot establish compatibility.
- Prefer functions. In function-like macros, parenthesize expression arguments
  and the whole expression. Evaluate each argument at most once. Never rely
  on unspecified evaluation order.
- Treat borrowed descriptors and buffers as read-only. Never retain their
  pointers. Copy payload and metadata before returning if work is deferred.

## State and errors

- Give each function one responsibility. Separate device operations, lifecycle
  and observation. Check dependencies in integration and guard module entries.
- Treat [MISRA C:2025 R15.5][r15-5] as advisory. Prefer one exit at the end.
  Guard clauses and mutually exclusive results may return early when this
  reduces nesting and leaves no cleanup or reporting pending. Share cleanup
  after acquiring resources. Review existing exits when changing a function,
  preserving DET reporting order and SchM pairing.
- Check state and inputs first. Publish transitions only after dependencies
  succeed. Release only newly acquired resources on failure and preserve state
  or enter the specified failure state. All injection paths must honor the
  same stop condition. Separate controller recovery from resuming reception.
- Respect output conditions, return values and diagnostic order. Never invent
  success for a `void` callback. Keep bounds checks and runtime reporting with
  development detection off. Complete required cleanup before a fatal report.
- Limit [exclusive areas](host-runtime.md) to essential reads and writes.
  Balance every entry on all returning paths. Call upper layers, diagnostics
  and blocking services outside the area. `volatile` cannot provide exclusion.

[r15-5]: https://misra.org.uk/app/uploads/2025/03/MISRA-C-2025-ADD6.pdf#page=14

## Verification

With GCC and Clang, link strict C99 callers to C11 code using the same ABI.
MSVC checks functionality with both sides in C11. Use matching module libraries
by default. Restrict instrumentation to dedicated test targets. Check outputs,
signals and dispatch counts on success, rejection, retry and recovery against
the [receive contract](rx-contract.md).
