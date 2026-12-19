# MISRA C:2025 host baseline

English | [简体中文](misra-baseline.zh-CN.md) | [Coding standard](c-coding-standard.md)

[Guideline index](misra-baseline.csv) · [BSW snapshot dd977b6][base]

This review covers Classic BSW in two serial host profiles. It leaves
**32 items open** (19 rules and 13 directives). Counts refer to unique
guidelines, not violations or a compliance score. The project has yet to
establish compliance with [SWS_BSW_00115][bsw].

## Reading the index

Use the original C categories in [MISRA C:2025 ADD6][add]. Confirm any
project reclassification separately. `EvidenceCommit` identifies the source
snapshot for each assessment. This review revisited 42 entries and carried
181 forward. Check changes since that commit before relying on older evidence.

| Category | Total | Open rules | Open directives |
| --- | ---: | ---: | ---: |
| Mandatory | 22 | 3 | 0 |
| Required | 152 | 6 | 8 |
| Advisory | 49 | 10 | 5 |
| Total | 223 | 19 | 13 |

Of 201 rules and 22 directives, 191 have no open action in this snapshot.

- `Addressed` (23) tracks specific findings corrected, including seven
  [configuration cases][delta] across derived expressions and delay rounding.
- `Policy` (1) refers to the [R15.5 policy](c-coding-standard.md#state-and-errors).
- `Screened` (83) means the checks found no confirmed issue.
- `Absent` (84) means the reviewed scope showed no applicable construct.

## Open work

Filter `Open` by `Workstream`. The first 14 items can progress on the host.

| Workstream | Count | Next evidence |
| --- | ---: | --- |
| Trace | 1 | D3.1 · verify both directions in the [matrix][matrix] |
| BSW | 10 | Check [module records][design] and D4.7 approval |
| Host | 3 | Confirm toolchain, MemMap and scope of host termination |

For D3.1, verify the configured behavior behind each link. Distinguish
project requirements from AUTOSAR clauses and simulated callbacks from
real protocol services. For the 13 dispositions, resolve the two Required
items (D4.7 and R21.8 if in scope) and review the other 11 against project
policy. A technical rationale alone does not establish approval.

The remaining 18 need evidence from a delivery configuration.

| Workstream | Count | Next evidence |
| --- | ---: | --- |
| Objects | 7 | Actual caller buffers, lifetimes, lengths and library use |
| Build | 6 | Target ABI, compiler options, final symbols and link map |
| Execution | 5 | Call graph, OS scheduling, ISR nesting and exclusion |

## Evidence and limits

At [dd977b6][base], 157 Clang 18 tests passed under ASan and UBSan on
WSL x86-64. This includes debug (37), Det (42), three routes (20), release
(37), three routes with five Det switches on (20) and the C99 consumer (1).
Cases repeat across configurations. All 264 BSW compile commands passed
with undefined macro, parentheses, conversion and sign conversion warnings
treated as errors.

- R19.1, R21.17 and R21.18 are Mandatory. Verify overlap, both object
  bounds and size arguments for the actual callers. The host exercised
  11 `memcpy`, two `memset`, one `memmove` and one `memcmp` site.
  Line coverage cannot establish these properties for all inputs.
- The [caller review][design] counted 76 direct calls in 11 test files.
  These include 15 dynamic reads, 14 dynamic writes, 12 group array reads,
  12 group array writes, 20 trigger transmits and three Nm PDU reads.
  Retain the CAN FD padding and caller capacity checks. Recheck indirect
  calls, application objects and driver retention on target.
- For each release, verify the enforcement plan, tool coverage, effective
  categories, approved deviations and [compliance summary][guide].
  Reassess affected entries when code, configuration or assumptions change.

[matrix]: bsw-requirements.md
[design]: ../bsw/README.md
[base]: https://github.com/aosars/aosar-classic/tree/dd977b641e5a3dbafb5f455ca00969f26cbfac58
[delta]: https://github.com/aosars/aosar-classic/compare/ade563b95de0ac64de0272299352fa714b4c6b02...dd977b641e5a3dbafb5f455ca00969f26cbfac58
[bsw]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_BSWGeneral.pdf#page=35
[add]: https://misra.org.uk/app/uploads/2025/03/MISRA-C-2025-ADD6.pdf#page=10
[guide]: https://misra.org.uk/app/uploads/2021/06/MISRA-Compliance-2020.pdf#page=20
