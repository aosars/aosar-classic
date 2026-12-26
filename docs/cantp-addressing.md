# CanTp addressing and dynamic CAN IDs

English | [简体中文](cantp-addressing.zh-CN.md) |
[CanTp](cantp.md) | [Configuration](bsw-configuration.md#cantp) |
[Coverage](bsw-requirements.md#cantp)

## Address sources

In AUTOSAR CP R26-11 a [generic connection][model] can leave a peer
unspecified. The addressing format and physical or functional type stay
fixed. [ECUC_CanTp_00302 and 00303][flags] enable two separate capabilities.
`DynId` permits frame metadata. `GenericConnections` requires `DynId` and
permits N-SDU metadata. Select each connection with `Generic` and each
frame with `CanId32`. Both capabilities default to off.

| Normal Fixed / Mixed 29 | N-SDU address | Data and reverse FC IDs |
| --- | --- | --- |
| Specific, static ID | Configured | Fixed, no metadata |
| Specific, dynamic ID | Configured | CAN_ID_32 |
| Generic | From Tx metadata or Rx frame | CAN_ID_32 |

Specific N-SDUs carry no metadata, even with both capabilities on.
For a specific dynamic ID, encode the configured pair on Tx and match
both octets on Rx before offering a payload or applying FC.
Channel derivation, the [native checker](../config/check_cantp.c) and
`CanTp_Init` share the ID width, static address and metadata checks.
For every frame slot, strip only IDE and FDF before checking the 11-bit
or 29-bit limit. Reserved bit 29 must be zero.
The native checker also verifies PF and rejects ambiguous routes.
Keep Normal static.
Generic Extended and Mixed 11 use a payload prefix without frame metadata.

Apply the [ECUC container rules][params] before building the tables.
For both 29-bit formats with `DynId`, require Rx N_TA and Tx N_SA.
With generic support off also require Rx N_SA and Tx N_TA. Extended
requires N_TA and, for physical traffic, N_SA. Both Mixed formats require
N_AE. Preserve explicit zero. Resolve specific addresses completely and
keep generic runtime items authoritative for each transfer.

## Frame mapping

The host adopts the following [29-bit mapping][pf]. Check the PDU format
(PF) independently of priority, IDE and FDF. A functional route permits
only SF and has no FC. A physical FC uses the same format and bus type.

| Format | Physical PF | Functional PF | Before PCI |
| --- | --- | --- | --- |
| Normal Fixed | 0xDA | 0xDB | — |
| Mixed 29 | 0xCE | 0xCD | N_AE |

In the CAN ID, bits 15–8 hold N_TA and 7–0 hold N_SA. For Mixed 29 with
SA 0x12, TA 0x34 and AE 0x56, data uses `0x18CE3412` and FC `0x18CE1234`.
Both start with 0x56. These IDs exclude the Can_IdType flags.
Preserve the configured upper ID bits and flags. In the [CanIf Tx mask][mask],
set bits select the configured ID. Leave variable address bits clear.
Rx filters may narrow the accepted addresses only where the route fixes them.
Keep all peers reachable and check remaining fixed bits in CanTp.

On [Rx][rx], match the frame handle, PCI position, role and configured
address fields before selecting a connection. Snapshot SF/FF addresses
and pass generic items only at StartOfReception. On [Tx][tx], freeze the
address at acceptance, including while queued. Match CF against the FF
and FC against the reversed pair, retaining N_AE. Reject ambiguous routes
at configuration time. A shared handle never grants another session for
the same N-SDU.

## Acceptance contract

These are acceptance targets. Reuse the [Com loopback][loop] and
[controlled peers](../tests/integration/cantp/test_frames.c).
Run protocol cases on Classical CAN and CAN FD with DET off and on.
The [generic peer](../tests/integration/cantp/test_generic.c) observes
N-SDU and frame metadata separately for ADR-10–15 and checks short FD
frames for ADR-19. The [queued peer](../tests/integration/cantp/test_pending.c)
checks address reuse for ADR-18. Both Com loopbacks count terminal calls
at the PduR/Com boundary for ADR-20.

- **ADR-01** Accept both switches off, DynId alone and both on. With both
  on, let specific and generic rows coexist.
- **ADR-02** Reject generic support without DynId, use of either disabled
  capability, generic Normal and mismatched data/FC metadata. Require
  CAN_ID_32 on every configured generic Normal Fixed or Mixed 29 frame.
- **ADR-03** Omit each required address in turn and reject the configuration.
  Repeat with explicit zero and accept it.
- **ADR-04** Accept 255. Reject 256 in static fields and Tx defaults.
  Reject a runtime SA or TA above 255 before queueing or writing a frame.
- **ADR-05** Normal Fixed accepts DA physical and DB functional. Reject
  wrong PF, standard IDs, functional multi-frame routes and functional FC.
  A functional FF or segmented Tx request reports CANTP_E_INVALID_TATYPE.
- **ADR-06** Repeat ADR-05 with CE physical and CD functional for Mixed 29.
  Check reverse PF and vary priority independently.
- **ADR-07** For both specific dynamic formats, transmit without upper
  metadata. Verify configured SA/TA on SF, FF and every CF, including
  the configured AE prefix for Mixed 29.
- **ADR-08** Accept only the configured pair and any required prefix on
  specific dynamic Rx. Deliver no N-SDU metadata.
- **ADR-09** Check both FC directions for specific dynamic sessions.
  Swap SA/TA, retain AE where present and reject wrong reverse bindings.
- **ADR-10** Round-trip generic Normal Fixed. Compare two 16-bit items
  in platform order and the four-byte frame ID separately.
- **ADR-11** Repeat with Mixed 29. Verify the nonzero fifth byte before
  PCI on every frame including FC. Only four bytes carry the frame ID.
- **ADR-12** Vary generic Tx metadata between transfers. Check the SF,
  FF and CF prefix and the item at StartOfReception. Extended uses TA
  (TARGET_ADDRESS_16 in platform order) and returns FC to the data source.
  Mixed 11 uses AE (ADDRESS_EXTENSION_8) on data and FC. Neither frame
  format uses CAN_ID_32.
- **ADR-13** Vary each applicable SA, TA or AE alone on CF. Keep SN and N_Cr
  unchanged. Accept the correct CF or expire on the original deadline.
- **ADR-14** Repeat on FC. Wrong CTS, WAIT and OVFLW must neither advance
  nor abort Tx nor extend N_Bs.
- **ADR-15** During [active Rx][busy] before expiry, inject a valid SF/FF.
  Without frame metadata, fail the old Rx before a same-address restart.
  Ignore other addresses and all starts with frame metadata, even on
  a specific N-SDU. Preserve the original deadline on ignore.
- **ADR-16** Share a dynamic Normal Fixed Rx handle between specific
  routes to TA 0x34 from SA 0x12 and 0x56. Accept a software mask fixing
  TA and leaving SA open. Route each source once and ignore a third.
  Reject masks excluding either peer, overlapping keys and addresses
  that collide with a PCI. For Extended and Mixed, the [FC][fc] handle and prefix
  must identify one N-SDU. Reject two Mixed 29 Tx rows sharing both FC
  handle and AE, even with different address pairs.
  On both buses, place a generic row before and after a specific row.
  Reject a wildcard data prefix or Mixed FC prefix that overlaps the
  specific row. Allow Extended FC when the configured data sources differ.
  Include 0x00 and 0xFF as explicit addresses.
- **ADR-17** At configuration time reject missing, short or reordered items on
  either route. Check types even for equal widths (pair vs CAN_ID_32).
- **ADR-18** Queue generic Normal Fixed and Mixed 29 in separate runs.
  Overwrite only the caller's metadata after acceptance. Keep the
  [payload][payload] frozen through confirmation. Check the original
  address at promotion. With Tx cancellation enabled, run both cases.
  Cancel while awaiting FC or let N_Bs expire.
  Expect one E_NOT_OK confirmation. Change TA on the same route.
  After the new FF confirmation, ignore CTS with the old reversed pair
  and accept the new one. Extended cannot distinguish these replies
  by a change in data TA alone.
- **ADR-19** Use TX_DL 8 on both buses and 64 on FD. Normal Fixed / Mixed 29
  SF limits are 7 / 6 then 62 / 61. With physical multi-frame support,
  one more byte requires FF. On a 64-byte FD route receive SF_DL 7 / 6
  with CAN_DL 8. Also start with an eight-byte FF and verify RX_DL 8
  on subsequent CFs. Check IDE and FDF separately.
- **ADR-20** Loop both 29-bit formats through Com, PduR, CanTp, LSduR
  and CanIf on both buses. Check wire IDs, reverse FC, payload, address
  delivery and one terminal result per accepted transfer.
- **ADR-21** Check [frame capacities](bsw-configuration.md#cantp) in both
  directions, including spare slots. Reject disabled FD at 8 bytes, illegal
  capacities and mismatched FDF. Accept 64-byte FD data with an 8-byte FD
  FC slot. On invalid replacement, expect `CANTP_E_INIT_FAILED` with DET
  on. With DET off, preserve the active configuration and deadline.
- **ADR-22** Check data and reverse FC in both directions on both buses.
  Mixed 11 uses standard IDs. Normal Fixed and Mixed 29 use extended IDs.
  A static pair must agree with each supplied address octet, including
  zero. Reverse the actual pair for FC even if a container is absent.
  Permit independent priorities. Reject a mismatched replacement before
  changing a running session. Check the physical and functional PF values
  separately during native validation.

- **ADR-23** With four local N-SDU slots and two callbacks, admit ID 3
  with callback 1. Reject ID 4, callback 2 and LSduR slot 2 independently
  in each direction. Reject a bad replacement without losing active or
  queued Tx. During native projection, reject a second binding for one
  N-SDU ID even on different frame handles. Rx and Tx can reuse the number.
- **ADR-24** Two senders on different channels share data and incoming FC
  handles on both buses. In either row order, accept a Mixed 11 N_AE
  matching only the Extended data target and reject a match with the
  source. At runtime use three distinct addresses. Ignore a CTS for the
  data target, then grant Mixed and Extended in turn. Check each complete
  final CF (five bytes on Classical CAN, four on FD) and its confirmation.
- **ADR-25** [Disable FD at compile time](../tests/unit/CanTp/test_classic.c).
  Accept a Classical CAN table. Reject FD permission with or without an
  eight-byte FD slot. With DET off, a rejected replacement preserves the
  current BS. In the [cross build](../tests/integration/cantp/cross.cmake),
  switch only the ECU header off and back on. The same mixed table must
  fail channel derivation and then build again.
- **ADR-26** Check the reverse FC prefix even when two Rx rows use
  different data handles. Accept distinct Extended sources or Mixed
  extensions. Reject overlaps in both row orders, including a generic
  Mixed wildcard and equal Mixed 29 extensions on different CAN ID pairs.
  Allow separate FC handles and absent replies. Check the same collision
  in an Rx-only cross build. On both buses, loop back Mixed 11 and Extended
  OVFLW replies in both orders. Verify the shared LSduR handle separately
  from the confirmation slot. The queued reply must retain its prefix
  after reuse of the input buffer. Each reply must end only the matching
  transmission, with no upper Rx indication.
- **ADR-27** On Classical CAN and eight-byte CAN FD, share one input
  among Standard data and FC, Mixed 11 data and Extended FC (00328).
  With both addressed roles using `0x40`, distinguish SF, FF, CF and FC by
  the next byte. In both Rx row orders, a missing PCI must cause no
  upper calls or lower writes. Verify copied bytes, both grants and
  final confirmations. Move Standard FC off the handle, accept Extended
  target `0x30` and check the CTS targets source `0x40`.
  In the [native checker](../config/check_cantp.c),
  test `0x2F`, `0x30`, `0x3F`, `0x40` and wildcards against the
  [role ranges](bsw-configuration.md). In an Rx-only cross build,
  change only Mixed 11 N_AE from `0x40` to `0x2F` and require rejection.
- **ADR-28** In the [Com loopback](../tests/integration/cantp/stack/test_stack.c),
  use ID 65535 for Mixed 29 Rx and Tx with callback and frame index 4.
  Verify segmented transfers on Classical CAN and 64-byte CAN FD,
  BS access and Rx cancellation. With DET off, IDs 4 and 65534 must
  leave the active reception intact. Check Tx cancellation on FD.
  Compile both directions with 65536 slots and reject negative or
  oversized counts. In the [cross build](../tests/integration/cantp/cross.cmake)
  shrink each count independently to 65535 and require channel derivation
  to fail. Restore both counts and reject a PduR target in a hole.
  The [PduR test](../tests/unit/Com/tptx/test_pdur_ids.c) accepts distinct
  targets 0, 31, 32, 65534 and 65535. Replacing 65534 with 65535 must
  trigger `PDUR_E_INIT_FAILED` with DET on and block even a valid IF
  route with DET off.
- **ADR-29** Check each direction for duplicate N-SDU IDs, PduR callbacks
  and LSduR frame endpoints. Include spare frames, unsorted IDs across
  1023/1024 and duplicates at 65535. Accept independent Rx and Tx reuse
  and shared data or FC frame indices. In the cross build inject each
  duplicate separately into Rx and Tx. Require all six cases to fail
  during channel derivation.
  On Classical CAN and CAN FD, try invalid tables while waiting for CTS
  confirmation and a CF. With DET off, finish Rx, preserve BS and STmin,
  expire the original N_Bs on time and confirm the queued successor once.
  With DET on, expect `CANTP_E_INIT_FAILED` before the repeat-init check.
  Keep Tx active on both buses. On FD also keep Rx waiting for CTS
  confirmation for an endpoint duplicate or a CF for a sender duplicate.
- **ADR-30** In the [controlled loopback](../tests/unit/CanTp/test_limits.c),
  swap local IDs 65534 and 65535 between data and FC on Classical CAN
  and CAN FD. Use PduR callback 65535 on both sides. Ignore indications
  and confirmations on the low LSduR source handles. Reject `FcSlot`
  65537 during validation. With DET off, attempt that replacement while
  CTS awaits confirmation. Check the original payload and exactly one
  completion per direction. Compile each local route count at 65536 and
  reject 65537. With two IF handles, accept 65534 TP slots and reject
  65535 in each CanIf-facing table. Compile CanIf, LSduR and the native
  checker with the same two IF handles and 65534 TP slots. On `host-three`,
  reserve two NM handles plus ten Rx or four Tx IF handles. Accept
  65524 Rx and 65530 Tx slots and reject one more in each direction.
  These probes do not link or run full-size ECU tables.
- **ADR-31** In the [five-route ECU](../tests/integration/cantp/stack/ecu.c),
  give each CanTp Tx frame a different LSduR slot, CanIf Tx row and confirmation
  slot within the TP suffix. On Classical CAN and CAN FD, check the wire ID,
  payload and reverse CTS. A CTS or intermediate data confirmation leaves
  both transfers open. The last write completes Tx once and its echo
  completes Rx once, each on the expected Com handle with `E_OK`.
  In the [cross build](../tests/integration/cantp/cross.cmake), keep the
  CanTp table valid and require the native checker to identify the failing
  direction. Swap Rx destinations, equal-capacity Tx destinations or
  confirmation targets. Also check a wrong Rx ID or minimum length,
  an undersized FD output, a pull-only PDU, a mask that fixes an address
  bit and a confirmation in the IF prefix. Repeat the confirmation swap
  with only reverse FC transmissions. The [frame tests](../tests/integration/cantp/test_frames.c)
  also change just the Rx slot while keeping the FD filter, then just
  the Tx CAN ID while keeping the confirmation path.
- **ADR-32** Use separate Rx and Tx frame tables. The Classical CAN, FD
  and fixed-length routes use Rx indices 2, 0 and 1 and Tx indices 0, 1
  and 2 respectively. For each route, receive data and incoming FC on
  the Rx index. Send data and reverse FC on the Tx index. Check the
  [loopback](../tests/integration/cantp/stack/test_stack.c) with and
  without queueing, including the late OVFLW confirmation from TP-43.
  While CTS is pending, ignore a confirmation on the idle Tx handle
  numbered like the incoming FF. With DET off, also ignore 5 and 65535.
  On each bus, force bus-off at tick 1 or just after N_Ar expires at
  tick 2. The first case reports a failed write. The second reports
  only the timeout and Rx communication error. Fail Rx once, keep Tx
  waiting until the original N_Bs expires at tick 10 and fail Tx once.
  Publish no partial payload. Repeat the segmented transfer successfully.
  In the cross build reject a reverse FC on the other bus and an invalid
  FD length independently in each direction. Reject out-of-range router
  destinations and confirmation IDs 7 and 65535 with two IF and five TP
  rows. With only five FC outputs, reject confirmation ID 5.
- **ADR-33** Run Normal Fixed and Mixed 29 on Classical CAN at 8 bytes
  and on CAN FD at each TX_DL of 8, 12, 16, 20, 24, 32, 48 and 64.
  Keep the FD Rx ceiling at 64 and the reverse FC capacity at 8. Check
  both projected capacities, the largest SF and a payload one byte larger.
  In the [generic loopback](../tests/integration/cantp/test_generic.c),
  follow an FF with two full CFs and a short final CF. With BS 2, start
  one byte short of the first block and grant exactly enough on the
  second N_Br poll. After CF2, stay one byte short of the tail through
  two consecutive expiries. Confirm each WAIT after two ticks with no
  polls in flight. Grant the tail on the second poll after the second
  confirmation. Check eight polls and four replies, each with reversed
  addresses, BS 2 and STmin 1 ms. With TX_DL 8 the five-byte final CF
  stays unpadded. On FD above 8 bytes, change the three pad bytes of
  the 12-byte final CF and verify only the payload reaches the upper layer.
  In the [cross build](../tests/integration/cantp/cross.cmake), shorten
  only the CanTp FD output to 12 bytes. Reject the stale 64-byte CanIf
  output, then accept a matching 12-byte output with Rx still at 64.
- **ADR-34** Use a 1 ms task period and a combined 5 ms budget for the
  same 18 cases. Allow two ticks for N_Br and three for N_Ar. Before
  the successful transfer, leave the buffer one byte short after the FF.
  Confirm the first WAIT after two ticks. Deliver it one tick later,
  after the first poll of the next N_Br window.
  Hold the second WAIT until N_Ar expires. Expect one failed Rx indication
  and no more polls. Confirm late with E_OK without delivering the frame.
  With N_Bs at 10 ms, expect one failed Tx confirmation ten ticks after
  the first WAIT reached the sender. Check the runtime error and service
  ID at each expiry.
  Reuse the route for ADR-33 without reinitializing.
  In the same cross build, accept Rx 12 with Tx and CanIf at 64 bytes.
  Reject shortening only the CanIf output to match Rx.
- **ADR-35** Repeat ADR-34 and ADR-33 with N_Bs set to 6 ms and a late
  E_NOT_OK for the lost WAIT. In both runs, the late result must leave
  the Rx failure count unchanged. Check each tick until N_Bs expires.
  Neither the timeout report nor the Tx callback may arrive early.
  On the successful retry, CTS arrives six ticks after the first WAIT
  and two after the second. With the shorter budget the second WAIT
  must renew N_Bs for CTS to be accepted.
  In the cross build, configure separate FD tables for Rx 16 and Tx 48.
  Accept a 48-byte CanIf output and reject a 16-byte output.
- **ADR-36** For each ADR-33 route, deliver one or two WAITs and lose
  the next one. Deliver each WAIT one tick after local confirmation.
  With no CTS, measure the entire N_Bs from the last WAIT received.
  At a 1 ms period, expect expiry on ticks 6, 7, 10 and 10 for 6000,
  6001, 9999 and 10000 microseconds respectively. Check that neither
  the Tx callback nor the diagnostic arrives early. For each case,
  confirm the lost WAIT after N_Ar expiry with E_OK and E_NOT_OK in
  separate transfers. Expect just one Rx failure per transfer.
  In the cross build, also accept Rx 48 and Tx 16 with a 16-byte CanIf
  output and reject a 48-byte output. With a 4000 us local Rx budget,
  reject a peer N_Bs of 4444 us and accept 4445 us.
- **ADR-37** Repeat ADR-36 with the missing WAIT confirmation held
  until both N_Ar and N_Bs expire. Return success or failure, then
  run one more tick. Neither result may cause another callback,
  diagnostic, buffer poll or frame. Together the two confirmation
  timings cover 576 cases across Classical CAN and CAN FD.
  In the cross build, shorten the peer N_Bs on just one of the five
  Rx routes at a time. Each route must reject 4444 us with no jitter
  and 4446 us with 1 us of jitter per timer. Adding 1 us to each
  rejected value must pass. For FD capacities of 12 and 32 bytes,
  test both directions. CanIf output must match Tx in each case.
- **ADR-38** Hold the missing WAIT for 14 more ticks after N_Bs
  expires, then confirm success or failure and run one more tick.
  Across all three confirmation timings (864 cases), neither peer
  may request another buffer or call CopyRxData or CopyTxData after
  N_Ar expiry. Keep the original failure notifications and diagnostics.
  In the cross build, reject equality at 90% on each Rx route. Give
  the final route a different timer pair and verify its own deadline
  after rounding each interval separately. Swap the 20-byte and
  24-byte FD capacities and require CanIf output to match Tx each way.
- **ADR-39** Check every tick of the 14-tick hold. The old WAIT must
  remain pending, with no additional offers, copies, terminal callbacks
  or diagnostics. Keep the idle tick after confirmation in ADR-38.
  In 288 additional cases, immediately reuse the address and both
  handles after either late result. Complete a new FF, CTS and final
  CF before the next main tick. In another 288 cases, start the new
  FF just before confirming the old WAIT. The new receiver must
  obtain its buffer but cannot send CTS while WAIT owns the FC handle.
  After either confirmation result, expect one poll and CTS on the next
  tick, then complete the transfer. This brings the total to 1440 cases.
  Test both splits of the five-tick budget on each Rx route. On both
  buses, check the two adjacent peer deadlines for each pair of local
  intervals and jitter setting. In both 20/24-byte FD configurations,
  also reject a 16-byte CanIf output, which matches neither direction.
- **ADR-40** Exercise four CF2 outcomes in Normal Fixed and Mixed 29
  addressing at the Classical CAN width and all eight CAN FD widths
  (72 runs). With a 1 ms period, confirm and deliver CF1 one tick after
  CTS. Count from CF1. STmin occupies two ticks of the 3001 µs N_Cs.
  Check the CTS length before reading STmin. On tick two the sender
  requests one byte. BUSY leaves the payload and available count
  unchanged. Retry on tick three. A second BUSY leads to N_Cs expiry
  on tick four. Check the length and last byte of every submitted CF2.
  A submitted CF2 gets a fresh 1001 µs N_As. Confirm it on tick four
  and check the last byte, or withhold it until N_As expires on tick
  five. Without CF2 the receiver expires its own 6667 µs N_Cr on tick
  seven. Check each timeout and communication error in order. With CF2
  still pending, reject a new request on the same handle on ticks
  five, six and seven. Either late confirmation result must release the
  frame for immediate reuse without another copy, callback or error.
- **ADR-41** Run all 256 STmin bytes with Normal Fixed and Mixed 29
  addressing on Classical CAN and all eight CAN FD widths. Use a 100 µs
  period and BS one. Check both outgoing CTS frames against the local
  setting. Reject changes during reception and read back the original
  value. CF1 can start immediately. Delay its confirmation by one tick
  and count the gap from that confirmation. Check that neither copying
  nor submission of CF2 starts early, including the zero-gap case where
  the second CTS releases CF2 immediately. Before that grant only the
  CF1 receive copy is due. Compare 0x7F and 0x80 in the first CTS at
  the same address. Both select 127 ms initially. A second CTS with
  0xF3 shortens the gap to 300 µs only after the valid 0x7F.
  For each reserved byte, retain 0xF3 locally and inject the reserved
  byte only in the first CTS delivered to the sender. The second CTS
  cannot shorten the 127 ms fallback. CF2 must start on the last N_Cs
  tick (1270). Without changing parameters, use another address on the
  same row for the next SDU and check that CF2 resumes after 300 µs.
- **ADR-42** Keep the 100 µs task and BS one. Extend N_Cs to 130 ms.
  Across the same two formats and nine bus and length combinations,
  delay confirmation and delivery of the second CTS after CF1. With
  0x7F followed by 0xF3, delays of one, three and four ticks leave
  two, zero and zero ticks before CF2. With 0x80 followed by 0xF3,
  a one-tick delay leaves 1269 ticks of the 127 ms fallback.
  Count from the second CTS for the remaining checks. If the last
  byte is ready, submit CF2 on tick 1269. Otherwise require one Tx
  copy attempt returning BUSY per tick from 1269 through 1299.
  Check that no Rx poll occurs and neither payload cursor advances
  so an Rx callback cannot mask a missing retry. Supply the byte on
  tick 1300. N_Cs must expire without another attempt. N_Cr expires
  on tick 1500. Check both failures and their diagnostics, then send
  to another address on the same row with the original 300 µs gap.
- **ADR-43** Separate confirmation of the second CTS from delivery
  to the sender. First check two more confirmation delays with
  immediate delivery. Two ticks leave one tick for the updated
  300 µs gap. With the reserved code, 19 ticks leave 1251 ticks.
  If the second CTS is still unconfirmed after 20 ticks, expect
  N_Ar expiry. Return either late result without delivering the CTS.
  N_Bs must expire 100 ticks after CF1 confirmation in both cases.
  Then confirm the second CTS one tick after CF1 and deliver it
  two ticks later. Count from delivery. The reserved gap leaves
  1267 ticks and N_Cr expires on tick 1498. If the last byte becomes
  available on tick 1300, N_Cs expires after 33 BUSY replies. If it
  becomes available on tick 1299, submit CF2 after 32 BUSY replies.
  Confirm after 19 more ticks for success or withhold confirmation
  for 20 ticks to expire N_As. In the latter case, retain the handle
  through N_Cr expiry, then accept either late confirmation result
  without another upper-layer notification. Check recovery on the
  next transfer. Run both formats on Classical CAN and all FD widths.
- **ADR-44** Keep the 100 µs period and both addressing formats at
  all nine bus and frame size combinations. Count from CF1 confirmation.
  Confirm the second CTS on tick 1. Deliver it after tick 99, one tick
  before N_Bs expires. From delivery, 1171 ticks of the reserved gap
  and 1402 ticks of N_Cr remain. After 128 BUSY replies, supply the
  last byte on tick 1299. Check CF2 confirmation after 19 more ticks
  or N_As expiry after 20, then both late results after N_Cr expiry.
  With 129 BUSY replies, tick 1300 expires N_Cs without another copy.
  Check recovery on a new address.
  In a separate run deliver the same CTS immediately after tick 100
  from CF1 confirmation. Tx has already failed with N_Bs. Ignore the
  grant, make no copies and expire N_Cr 1401 ticks later.
  Finally withhold both confirmation and delivery. Check N_Ar on
  tick 20 and N_Bs on tick 100, then check each of 14 more ticks.
  Return success or failure on tick 114 without another notification,
  diagnostic or copy. Reuse the route immediately.
- **ADR-45** At 100 µs per tick, confirm the second CTS on tick 1.
  Round N_Cr of 9801 µs up to 99 ticks so it expires with N_Bs on
  tick 100. In the serial host, deliver that CTS from the Rx failure
  callback before the Tx failure notification. Expect one failure and
  both diagnostics per direction, no extra copy and no CF. Start a
  successful transfer at another address. Repeat for both formats on
  Classical CAN and all eight FD widths.
  In the [incremental build](bsw-configuration.md), backdate ECU inputs.
  Build CanTp first and backdate the native stamps. Reject disabled
  FD on a mixed table and an excessive N_Cs twice each. Reject a bad
  frame binding. Verify changed target objects for a legal replacement
  and a channel change in PduR. Use `nm` on Linux to check that the
  native library defines `CanTp_ReadParameter` only when enabled
  (on, off, on). Build the tables before PduR and backdate stamps
  between builds. Move the last Tx ID from 4 to 65535. For each ID,
  verify the linked destination, initialize PduR and deliver an IF
  frame to Com through the public receive callback.
- **ADR-46** In the [Com loopback](../tests/integration/cantp/stack/test_stack.c),
  set Mixed 29 Rx to 65534 and keep Tx at 65535. Both use channel 0
  and callback 4. Send 201 bytes on Classical CAN and 64-byte CAN FD.
  With DET off, reject swapped IDs for cancellation and parameter access.
  Leave the read output untouched. Keep BS at 1 during reception.
  Cancel Tx after CF1 confirmation and still grant the next block on Rx.
  In the other order, cancel Rx after confirming the second CTS. Allow
  a BS change immediately. Deliver that CTS and send CF2 after one tick.
  Cancel the remaining side. Expect one failure per direction and no
  further frame or notification over ten ticks.
  In the [cross build](../tests/integration/cantp/cross.cmake), use Rx/Tx
  counts of 5/5, 65536/5, 5/65536, 65535/65536 and 65536/65536. Assign
  each last ID to the fifth route. Backdate the headers. Reduce either
  count by one, require channel derivation to fail, then restore it
  and rebuild successfully in the same directory.
- **ADR-47** Run both cancellation orders from ADR-46 for Rx/Tx ID
  pairs 65534/65535, 65535/65534, 4/65535, 65534/4, 31/32 and 32/31
  in the [three loopback profiles](../tests/integration/cantp/CMakeLists.txt).
  Use Classical CAN, 64-byte CAN FD and FD with pending Tx enabled.
  Keep BS locked at 1 before and after the second CTS, including
  when Tx has already been cancelled. After Rx cancellation, set BS
  to 3 and read it back. Start a 321-byte reception. Check the new
  grant, reject a change to 2 and verify BS is still 3. The next CTS
  must follow CF3. Cancel Rx again without another Tx notification.
  Add Rx/Tx counts 65536/65535, 32/33 and 33/32 to the five cross
  builds above. For all eight pairs reject each one-sided reduction
  twice. Before the reductions and after each recovery, link the
  native and Generic table objects separately to the same
  [PduR check](../tests/integration/cantp/stack/check_pdur.c).
  Verify both fifth-row IDs, the PduR Tx destination and IF delivery.
- **ADR-48** Extend the [Mixed 29 loopback](../tests/integration/cantp/stack/test_stack.c)
  after each cancellation order. With BS 3 and STmin 1 ms, start a
  520-byte reception. Expect CTS after the FF, CF3 and CF6. Check
  the BS lock before and after each CTS confirmation and before each
  CF. Cancel while at least two CFs remain.
  Switch source, target and address extension on the same Rx N-SDU.
  Finish on CF3 or CF4 using 23 or 29 bytes on Classical CAN and
  247 or 309 bytes on 64-byte CAN FD. Renew after CF3 only when CF4
  follows. Once the last CF is pending, reject cancellation and BS
  changes. Check one successful delivery, the tail length, last byte
  and metadata. Verify that BS can change again after the last CF.
  In the [cross build](../tests/integration/cantp/cross.cmake), start
  with Rx/Tx counts 33/65, 65/33, 65535/65536 and 65536/65535.
  After two rejections keep the reduced count and move only the affected
  ID down by one. Read both linked objects, including the PduR target.
  Reintroduce the old ID and require rejection again. Restore the count
  and verify the original IDs in the same build directory.
- **ADR-49** Continue the [ADR-48 loopback](../tests/integration/cantp/stack/test_stack.c)
  on Classical CAN and 64-byte CAN FD. With BS 3, finish at CF6
  (41/433 bytes) or use one more grant for CF7 (47/495 bytes).
  Also end at CF3 (18/186 bytes) or CF4 (24/248 bytes) with a
  three-byte frame carrying N_AE, PCI and one payload byte.
  Check the last byte, delivered length and metadata in each case.
  The data marker differs from the PCI so copying the sequence byte
  instead of the only payload byte fails the check.
  For a full CF4 (29/309 bytes), cancel before the second CTS
  confirmation. Expect one failed Rx indication and no Com delivery.
  Change BS to 2 and wait ten ticks before confirming the original
  grant with BS 3. Check BS 2 before confirmation, immediately after
  it and ten ticks later. Expect no further indication or frame.
  On the second address, check BS 2 in the CTS after the FF and CF2,
  then finish on CF3 with one payload byte. Restore BS 3 and repeat
  the four-CF case with confirmation first. The final N_Cr now
  prevents cancellation and CF4 completes the transfer.
  Extend the [incremental build](../tests/integration/cantp/cross.cmake)
  to 6/7, 7/6, 1025/2049, 2049/1025 and 65536/65536 Rx/Tx slots.
  Shrinking six slots to five must reject both ID 5 and occupied ID 3.
  Accept ID 4 and verify both linked objects as in ADR-48.
- **ADR-50** In the [Mixed 29 loopback](../tests/integration/cantp/stack/test_stack.c),
  end with one data byte on CF6 (36 bytes on Classical CAN, 372 on
  64-byte CAN FD) or CF7 (42/434 bytes). With BS 3, only the latter
  needs a third CTS. Before confirming it, cancel with either one
  byte or a full CF7 pending (47/495 bytes). As in ADR-49, confirm
  the old grant ten ticks late. With parameter changes enabled, the
  next 256-byte reception must use BS 2. Cancel after the CTS at CF2
  while at least two CFs remain, then restore BS 3.
  For a one-byte CF7, leave the third CTS unconfirmed for two ticks
  to expire N_Ar, or confirm after one tick and withhold CF7 for
  seven more to expire N_Cr. In the latter case reject cancellation
  one tick before expiry. Check the BS lock, one failed indication,
  the specific timeout followed by RX_COM and no Com delivery.
  Confirm the expired CTS and check ten more ticks for duplicates.
  Complete a fresh transfer on the second address.
  In the [cross build](../tests/integration/cantp/cross.cmake),
  add 6/6, 1024/1025, 1025/1024, 64513/65536 and 65536/64513.
  For these five pairs, try all four occupied IDs in each reduced
  range before repair. Read back both tables after repair and again
  after restoring the original ID and capacity.
- **ADR-51** Repeat the [Mixed 29 cases](../tests/integration/cantp/stack/test_stack.c)
  from ADR-50 on Classical CAN and 64-byte CAN FD. Keep immediate
  delivery and also deliver a full or one-byte CF6 or CF7 six ticks
  into N_Cr. Use distinct tail markers for the two runs. Reject
  cancellation while waiting for the last CF. With BS 3,
  wait one tick after the third CTS before either cancelling or
  confirming it. Only confirmation starts the final seven-tick N_Cr.
  Withhold confirmation or CF7 for the full timeout. For both CF7
  lengths, check one failure and the two diagnostics from ADR-50.
  With parameter changes enabled, set BS 2 immediately after failure.
  For N_Ar, wait ten ticks before confirming the old BS 3 grant.
  Check for unchanged BS and no duplicate indications or reports
  over ten more ticks. On the second address, verify BS 2 in the
  grants after the FF and CF2 and finish with one data byte on CF3.
  The [cross build](../tests/integration/cantp/cross.cmake) assigns
  0, 1023, 1024 and 64511 to the first four rows in both directions.
  With Rx/Tx capacities of 64514/65536 and 65536/64514, shrink one
  side at a time. Reject each occupied ID before repairing row five.
  [Read all five rows](../tests/integration/cantp/stack/check_pdur.c)
  in both objects, including PduR destinations. Restore the original
  dense bindings and check them in the same build directory.
- **ADR-52** In the [Mixed 29 loopbacks](../tests/integration/cantp/stack/test_stack.c)
  on Classical CAN and 64-byte CAN FD, let one tick pass between CF4
  and CF5. With BS 3, a final CF6 six ticks after CF5 can succeed only
  if CF5 renewed N_Cr. When CF7 is the last frame, wait one tick from
  CF5 to CF6, one more for the third CTS confirmation and six more
  before delivering CF7. Check both full and one-byte tails.
  In separate runs, cancel before CTS confirmation or let N_Ar expire
  with CF7 outstanding. Return the old CTS in the same tick or ten
  ticks later. Complete the pending write or inject bus-off and
  bring the controller back online. Neither result may change the
  new BS, repeat the Rx indication or add a diagnostic. In same-tick
  runs, start the next transfer without advancing CanTp. In delayed
  runs, observe ten further ticks before reuse.
  The [cross build](../tests/integration/cantp/cross.cmake) starts both
  ID spaces at 65536 with IDs 0, 1023, 64512, 65533 and 65535. Shrink
  one direction to 65535, reject each occupied ID, then repair the last
  binding with 65534. [Read back](../tests/integration/cantp/stack/check_pdur.c)
  both objects after repair and restoration. Check all five N-SDU IDs
  in each direction, their callback IDs 0 through 4 and the PduR Tx targets.
- **ADR-53** In the [Mixed 29 loopbacks](../tests/integration/cantp/stack/test_stack.c)
  on Classical CAN and 64-byte CAN FD, keep the one-tick spacing from
  ADR-52 and also wait six ticks before CF5 and non-final CF6. With
  BS 3, CF5 renews N_Cr. With fixed BS 1, confirm its CTS one tick later
  to start N_Cr. For full and one-byte tails, accept final CF6 on tick
  six. If CF6 is withheld, reject cancellation on tick six. On tick
  seven require one failed Rx indication, the N_Cr diagnostic then RX_COM,
  and no Com delivery. Verify BS reuse on the second address.
  After cancellation or N_Ar expiry with CF7 outstanding, return the
  old CTS after one or ten ticks. Check successful completion and bus-off
  separately. Reuse the handle without a further CanTp tick once the
  controller is online. Keep the same-tick and ten-tick observation
  cases. Check BS, indication and diagnostic counts at each tick.
  In the [cross build](../tests/integration/cantp/cross.cmake), place
  65532 before 64512 with capacities 65535/65536 and 65536/65535.
  Place 65533 before 64512 with both capacities at 65536. Shrink Rx
  and Tx separately, reject all four occupied IDs and repair row five.
  Repeat the ADR-52 readback after each repair and restoration.
- **ADR-54** The [Mixed 29 tests](../tests/integration/cantp/stack/test_stack.c)
  vary the gap from CF4 to CF5 from one through six ticks on Classical
  CAN and 64-byte CAN FD. Use the same gap before a non-final CF6.
  Deliver a full or one-byte final CF6 or CF7 on tick six of its N_Cr.
  In separate runs, withhold CF6 with one or two CFs still due.
  Only attempt cancellation when CF6 is final. In both cases, check
  for one failure on tick seven, N_Cr followed by RX_COM, no Com
  delivery and successful reuse on a second address.
  After cancellation or N_Ar expiry before CF7, delay the old CTS
  confirmation by 2, 7 or 255 ticks in addition to the ADR-53 cases.
  Check BS and terminal counts every tick. After success or bus-off
  recovery, complete a new transfer on the second address without
  waiting another tick to start it. With BS changes enabled, separately
  repeat cancellation on the original address after the new BS 2 grant.
  The [cross build](../tests/integration/cantp/cross.cmake) checks
  descending IDs across the final bitmap word and group boundaries.
  After shrinking either direction, reject each of the four occupied
  IDs before repairing row five and repeating the ADR-52 readback.
- **ADR-55** In the [Mixed 29 loopbacks](../tests/integration/cantp/stack/test_stack.c),
  vary the gaps before CF5 and non-final CF6 independently from one
  through six ticks. For each of the 36 pairs, finish with a full or
  one-byte CF7 on tick six of its own N_Cr. Read back the last byte
  of each CF from Com, including CF5 and CF6. Use a different marker
  for each gap pair and address. Withhold CF6 in separate runs.
  On tick six, cancellation succeeds if CF7 is still due and fails
  if CF6 is final. Successful cancellation gives one failed Rx
  indication, no timeout and no Com delivery. Keep the tick-seven
  expiry runs independent.
  Before CF7, cancel with the CTS pending or let N_Ar expire. Add
  successful and failed callbacks after 3, 6, 8 and 254 ticks to the
  previous delays. With no observation delay, start a new reception
  as soon as the callback returns and the controller is online. Repeat
  the setup for each address and each ending. Check the grant after
  CF2 with BS 2 and finish on CF3 or CF4 with a one-byte tail. Check
  metadata and payload. Keep separate marker ranges for the retired
  transfer and each address on reuse. This exposes stale CF1 or CF2
  data even if the address and timing are unchanged.
  With changes disabled, keep BS 1. With changes
  enabled, also cancel again on the original address after the BS 2
  grant, including after N_Ar expiry.
  The [cross build](../tests/integration/cantp/cross.cmake) repeats
  the descending ID checks at an earlier word and group boundary.
- **ADR-56** Repeat the 36 ADR-55 gap pairs in the
  [Mixed 29 loopbacks](../tests/integration/cantp/stack/test_stack.c)
  on Classical CAN and 64-byte CAN FD. After CF6, confirm CTS one tick
  later and withhold CF7. Reject cancellation on tick six of the new
  N_Cr. On tick seven require one failed indication, N_Cr then RX_COM,
  and no Com delivery. For a missing full CF7, recover on the original
  address. For a missing one-byte CF7, recover on the second address.
  Finish both transfers on CF4 and verify each CF marker and metadata.
  Add successful and failed CTS callbacks delayed by 4, 5, 9, 11, 127,
  128 and 253 ticks after cancellation or N_Ar expiry. With BS changes
  enabled, independently reuse each address and cancel again after
  the BS 2 grant following CF2. Two CFs or more still remain.
  [CTest](../tests/integration/cantp/CMakeLists.txt) also runs
  `cantp_fixed_specific` and `cantp_fixed_stack` with parameter changes
  disabled. The Mixed 29 cancellation fixture then keeps BS 1.
  The [cross build](../tests/integration/cantp/cross.cmake) reverses
  the ADR-54 word pair and adds the group 60 to 59 transition.
- **ADR-57** In the [Mixed 29 loopbacks](../tests/integration/cantp/stack/test_stack.c),
  repeat each of the 36 gap pairs with a full or one-byte CF7 missing.
  On the N_Cr expiry tick start a fresh reception on the original
  address, then repeat the timeout to give the second address its own
  first use. Check all four CF markers and the metadata. Keep ADR-56's
  ten-tick observation in separate runs.
  After cancellation or N_Ar expiry, extend the successful and failed
  CTS confirmation delays to cover 0–16, 31–32, 63–64, 126–129 and
  252–255 ticks. For each address cancel the first reuse after the
  grant following CF2. Fixed BS 1 requires three grants through that
  point, while BS 2 requires two. Both leave at least two CFs due.
  The [cross build](../tests/integration/cantp/cross.cmake) also checks
  ascending IDs across groups 59 and 60 and across the word boundary
  between 65471 and 65472.
- **ADR-58** The [Mixed 29 loopbacks](../tests/integration/cantp/stack/test_stack.c)
  cover every CTS confirmation delay from 0 through 255 task ticks
  after cancellation or N_Ar expiry, for success and bus-off. This
  range belongs to the test counter. It imposes no protocol limit.
  On Classical CAN and 64-byte CAN FD, rebuild the old reception
  before every first reuse on either address. Cancel after the CF2
  grant or finish on CF3 or CF4 with a one-byte tail. Check the same
  three outcomes on the CF7 timeout tick for all 36 gap pairs and
  both missing lengths. Retain the separate ten-tick observations.
  The [cross build](../tests/integration/cantp/cross.cmake) adds
  ascending ID pairs across groups 58/59 and the 65439/65440 word
  boundary.
- **ADR-59** The [controlled peer](../tests/integration/cantp/test_frames.c)
  checks N_Br before upper processing of FF and block boundaries.
  The [loopback](cantp.md) varies the OVFLW and replacement FF
  deadlines. Reverse both ADR-58 ID pairs and verify each direction
  after a one-slot reduction, ID repair and restoration.
- **ADR-60** Check the timer at CF4 with and without a final CF5.
  Sweep eight OVFLW budgets and report failing timing pairs.
  After shrinking either ID space, check descending IDs across
  59392 and 65408 and read back both repairs and restorations.
  Isolate failed pair and rejected budget output. Verify the next
  reception after cleanup with development checks off and on.
- **ADR-61** Verify the final copy and notification after up to
  seven full blocks, with and without a trailing byte. Check all
  [16 N_Ar and N_Br tick pairs](cantp.md) on both buses. Repeat
  the previous ID checks in ascending order.
- **ADR-62** Check every Mixed 29 length from 10 to 160 bytes,
  including SN 0 on CF16. Exercise [both timer endpoint grids](cantp.md)
  on both buses and cross 58368 and 65376 in descending order
  in the [ID bitmap](bsw-configuration.md).
- **ADR-63** Exchange the local N_Br values at both FD waits,
  [cross lower and upper timer endpoints](cantp.md) on both buses
  and repeat the [ID checks](bsw-configuration.md) in ascending order.
- **ADR-64** Check both FD waits at every length in both budget
  orders. [Move each mixed endpoint one microsecond inward](cantp.md)
  and check [two more ascending ID pairs](bsw-configuration.md).
- **ADR-65** Alternate FD waits, verify the remaining N_Cr before
  each CF on both buses, [pair like inner endpoints](cantp.md)
  and reverse the [sparse ID pairs](bsw-configuration.md) from ADR-64.
- **ADR-66** Include zero-tick FD waits, swap [midpoint timer
  offsets](cantp.md) and reject [duplicate sparse IDs](bsw-configuration.md)
  across two more bitmap boundaries.
- **ADR-67** Vary [Classical CAN and FD gaps independently](cantp.md),
  pair equal timer offsets and verify [sparse IDs and PduR Rx
  destinations](bsw-configuration.md) in both builds.
- **ADR-68** Swap [independent N_Cr intervals](cantp.md), cross two
  more bitmap boundaries and [verify PduR destinations, confirmations
  and Rx metadata flags](bsw-configuration.md) in both objects.
- **ADR-69** Overlap [Classic and FD receive deadlines](cantp.md)
  in both start orders. Check every pair of [PduR Rx destinations
  and Tx confirmations](bsw-configuration.md) and each Rx metadata
  flag. Reverse both ADR-68 ID pairs in a separate incremental build.
- **ADR-70** [Interleave Classic and FD data](cantp.md) with distinct
  buffers. Finish both messages or complete one after its peer times
  out. [Rotate all five Com IDs](bsw-configuration.md) independently
  in the Rx and Tx confirmation tables.
- **ADR-71** Check [late CF2 and the reloaded N_Cr](cantp.md) on
  both routes and the inactive timer on SF-only routes. Run the
  [full PduR permutations](bsw-configuration.md) on demand.
- **ADR-72** On the [N_Cr expiry tick](cantp.md), reuse the released
  route with the same address or a new Mixed 29 tuple. Repeated final
  frames must leave the live receiver and its deadline intact. Reject
  an invalid budget on either row and check Tx results on both buses.
- **ADR-73** Replay the missed CF on either side of the replacement
  SF. Stagger CF1s and repeat the first final frame while the other
  N_Cr runs. Swap the live budgets before testing rejection again.
  Fail FF, CF1 and CF2 separately and verify the next SF on the same
  handle. [Cross builds](bsw-configuration.md) must still read back
  both current ECU objects after restoring either ID range.
- **ADR-74** Count the missed CF on each side of the new SF at expiry.
  Check before only, after only and once on each side. Choose
  either CF2 order for every live CF1 gap up to four ticks. Reject new
  budgets on each live tick. Verify N_As before failure and check the
  [new SF payload](cantp.md) independently of the failed frame.
- **ADR-75** Stagger CF1s by up to four ticks and check both N_Cr
  deadlines. After a rejected configuration, two waits due on the same
  tick must still fail together. Ignore both late CF2s. Swap the
  [per-route N_As budgets](cantp.md) and check the failed frame and
  the next SF down to the last microsecond.
- **ADR-76** Replay a late CF2 until the other route finishes on its
  last live tick. Repeat both final frames after completion. Reject
  [invalid Tx timing](cantp.md) while both receivers await CF2. Vary
  the confirmation delays of the failed segment and new SF independently.
- **ADR-77** Derive [both deadlines](cantp.md) from the actual start
  ticks even when the first CF1 belongs to the last route to expire.
  Reject Tx budgets with jitter on both timers without resetting the
  live BS or STmin. After the new SF times out, reject a request on
  its handle until a late success or failure, then reuse it immediately.

[model]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_TPS_SystemTemplate.pdf#page=702
[flags]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=77
[params]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=104
[rx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=28
[tx]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=32
[busy]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=41
[mask]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANInterface.pdf#page=32
[pf]: https://can-isotp.readthedocs.io/en/latest/isotp/addressing.html
[fc]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=39
[payload]: https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_SWS_CANTransportLayer.pdf#page=52
[loop]: ../tests/integration/cantp/stack/test_stack.c

<!-- SPDX-License-Identifier: Apache-2.0 -->
