/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_config.c
 * @brief Check CanTp table projection without linking transport services.
 */
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "Std_Types.h"
#include "check_cantp.h"
#include "unity.h"
#include <stdint.h>

/* Each test owns a fresh ECU. Frame indices deliberately differ from
 * LSduR handles and the receive N-SDU leaves a hole at index zero. */
static CanTp_FrameType incoming[2];   /**< Data and reverse FC indications. */
static CanTp_FrameType outgoing[2];   /**< Data and FC confirmations. */
static CanTp_RxNSduType receivers[2]; /**< Second channel for sharing checks. */
static CanTp_TxNSduType senders[2];   /**< Second source for FC collisions. */
static CanTp_ConfigType ecu; /**< Table view borrowed by the native checker. */

void setUp(void)
{
    const CanTp_FrameType data = { 4u, 0x321u, 8u, FALSE };
    const CanTp_FrameType fc = { 2u, 0x123u, 8u, FALSE };
    incoming[0] = data;
    incoming[1] = fc;
    outgoing[0] = data;
    outgoing[1] = fc;
    const CanTp_RxNSduType rx = {
        .Link = { .Id = 1u, .Length = 12u, .FcSlot = 2u },
        .Bs = 8u,
        .STmin = 0xF1u,
        .WftMax = 2u,
        .NarUs = 2000u,
        .NbrUs = 7000u,
        .NcrUs = 10000u,
        .PeerNbsUs = 10000u
    };
    const CanTp_TxNSduType tx = { .Link = { .Length = 520u, .FcSlot = 2u },
                                  .Tc = TRUE,
                                  .NasUs = 2000u,
                                  .NbsUs = 10000u,
                                  .NcsUs = 5000u,
                                  .PeerNcrUs = 10000u };
    receivers[0] = rx;
    senders[0] = tx;
    const CanTp_ConfigType config = { .PeriodUs = 1000u,
                                      .ChannelCount = 1u,
                                      .PaddingByte = 0xAAu,
                                      .RxFrames = CANTP_TABLE(incoming),
                                      .TxFrames = CANTP_TABLE(outgoing),
                                      .Rx = CANTP_TABLE(receivers),
                                      .Tx = CANTP_TABLE(senders) };
    ecu = config;
    /* Expose the second row only in tests of shared handles. */
    ecu.Rx.Count = 1u;
    ecu.Tx.Count = 1u;
}

void tearDown(void)
{
}

/* All checks use the same sparse handle capacities. */
static boolean valid(void)
{
    Aosar_TpBindingType rx[2];
    Aosar_TpBindingType tx[2];
    return Aosar_CheckCanTp(&ecu, rx, 2u, tx, 2u);
}

static void test_channel_count(void)
{
    /* The two directions can share a channel despite sparse handles. */
    ecu.ChannelCount = 0u;
    TEST_ASSERT_EQUAL_UINT16(1u, CanTp_DeriveChannelCount(&ecu));
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    receivers[0].Link.Channel = 1u;
    TEST_ASSERT_EQUAL_UINT16(2u, CanTp_DeriveChannelCount(&ecu));
    TEST_ASSERT_EQUAL_UINT16(0u, ecu.ChannelCount);
    ecu.ChannelCount = 1u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    ecu.ChannelCount = 2u;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&ecu));

    /* Channel zero is missing, then the Tx row exceeds static capacity. */
    senders[0].Link.Channel = 1u;
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&ecu));
    senders[0].Link.Channel = 65535u;
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&ecu));
    senders[0].Link.Channel = 0u;
    ecu.Rx.Count = 0u;
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&ecu));
    ecu.Rx.Items = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT16(1u, CanTp_DeriveChannelCount(&ecu));
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    ecu.Tx.Count = 0u;
    ecu.Tx.Items = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&ecu));
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(NULL_PTR));
}

static void test_projection(void)
{
    Aosar_TpBindingType rx[2];
    Aosar_TpBindingType tx[2];
    /* PduR IDs are checked against the router in the TP fixtures. */
    receivers[0].Link.CallbackId = 3u;
    senders[0].Link.CallbackId = 2u;
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&ecu, rx, 2u, tx, 2u));
    TEST_ASSERT_EQUAL_UINT16(3u, rx[1].CallbackId);
    TEST_ASSERT_EQUAL_UINT16(2u, tx[0].CallbackId);
    TEST_ASSERT_EQUAL_UINT8(8u, rx[1].FrameBytes);
    TEST_ASSERT_EQUAL_UINT8(8u, tx[0].FrameBytes);
    TEST_ASSERT_EQUAL_UINT32(0u, rx[0].Length);
    TEST_ASSERT_EQUAL_UINT32(12u, rx[1].Length);
    TEST_ASSERT_EQUAL_UINT32(520u, tx[0].Length);
    TEST_ASSERT_EQUAL(AOSAR_TP_TX_FC, rx[1].FlowControl);
    TEST_ASSERT_EQUAL(AOSAR_TP_RX_FC, tx[0].FlowControl);
    receivers[0].Link.Id = 2u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].Link.Id = 1u;
    receivers[0].Link.Channel = 2u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].Link.Channel = 0u;
    senders[0].Link.DataFrame = 2u;
    TEST_ASSERT_FALSE(valid());
    senders[0].Link.DataFrame = 0u;
    senders[0].Link.FcSlot = 3u;
    TEST_ASSERT_FALSE(valid());
    senders[0].Link.FcSlot = 0u;
    TEST_ASSERT_FALSE(valid());
    senders[0].Link.Length = 7u;
    TEST_ASSERT_TRUE(valid());
    /* No FC is needed for this SF, but CopyTxData can still be busy. */
    senders[0].NcsUs = 0u;
    TEST_ASSERT_FALSE(valid());
    senders[0].NcsUs = 5000u;
    /* A missing count must not silently discard an entire table. */
    ecu.Tx.Count = 0u;
    TEST_ASSERT_FALSE(valid());
    ecu.Tx.Count = 1u;
    ecu.Tx.Items = NULL_PTR;
    TEST_ASSERT_FALSE(valid());
    ecu.Tx.Count = 0u;
    TEST_ASSERT_TRUE(valid());
}

static void test_capacity(void)
{
    CanTp_ConnectionType *link = &senders[0].Link;
    link->Functional = TRUE;
    link->Length = 7u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    TEST_ASSERT_FALSE(valid());
    link->FcSlot = 0u;
    TEST_ASSERT_TRUE(valid());
    link->Format = CANTP_EXTENDED;
    link->NTa.Present = TRUE;
    TEST_ASSERT_FALSE(valid());
    link->Length = 6u;
    TEST_ASSERT_TRUE(valid());
    outgoing[0].CanId = 0x800u;
    TEST_ASSERT_FALSE(valid());
    outgoing[0].CanId |= AOSAR_CAN_EXTENDED_FLAG;
    TEST_ASSERT_TRUE(valid());
    outgoing[0].Length = 12u;
    TEST_ASSERT_FALSE(valid());
    outgoing[0].CanId |= AOSAR_CAN_FD_FLAG;
    TEST_ASSERT_FALSE(valid());
    ecu.FlexibleDataRate = TRUE;
    const uint8 sizes[8] = { 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
    for (uint32 i = 0u; i < 8u; ++i) {
        outgoing[0].Length = sizes[i];
        /* Extended addressing uses one byte in addition to the PCI. */
        link->Length = (uint32)sizes[i] - ((i == 0u) ? 2u : 3u);
        TEST_ASSERT_TRUE(CanTp_ValidateChannels(&ecu));
        TEST_ASSERT_TRUE(valid());
        ++link->Length;
        TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
        TEST_ASSERT_FALSE(valid());
    }
    link->Length = 1u;
    outgoing[0].Length = 63u;
    TEST_ASSERT_FALSE(valid());
}

/* ADR-21. Exercise each table as data and as reverse FC. The FDF
 * flags must agree even when the capacities differ. */
static void check_frame_pair(CanTp_FrameType *data, CanTp_FrameType *flow)
{
    data->Length = 12u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    data->Length = 8u;
    flow->Length = 12u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    flow->Length = 8u;
    data->CanId |= AOSAR_CAN_FD_FLAG;
    flow->CanId |= AOSAR_CAN_FD_FLAG;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    TEST_ASSERT_FALSE(valid());
    ecu.FlexibleDataRate = TRUE;
    TEST_ASSERT_TRUE(valid());
    flow->CanId &= ~AOSAR_CAN_FD_FLAG;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    TEST_ASSERT_FALSE(valid());
    flow->CanId |= AOSAR_CAN_FD_FLAG;
    data->Length = 9u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    data->Length = 64u;
    TEST_ASSERT_TRUE(valid());
    flow->Length = 63u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    flow->Length = 12u;
    TEST_ASSERT_TRUE(valid());
}

static void test_rx_frame_pair(void)
{
    check_frame_pair(&incoming[0], &outgoing[1]);
}

static void test_tx_frame_pair(void)
{
    check_frame_pair(&outgoing[0], &incoming[1]);
}

static void test_frame_extent(void)
{
    /* The third row is not referenced by any connection. It must still
     * participate in endpoint uniqueness checks in either direction. */
    CanTp_FrameType frames[3] = { incoming[0], incoming[1], incoming[0] };
    const CanTp_FrameTableType table = CANTP_TABLE(frames);
    CanTp_ConfigType local = ecu;
    Aosar_TpBindingType rx[2];
    Aosar_TpBindingType tx[2];
    local.RxFrames = table;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    frames[2].LSduRId = 5u;
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    frames[2].CanId |= AOSAR_CAN_FD_FLAG;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    frames[2].CanId = incoming[0].CanId;
    local.RxFrames = ecu.RxFrames;
    local.TxFrames = table;
    frames[2].LSduRId = frames[1].LSduRId;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    frames[2].LSduRId = 5u;
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    frames[2].CanId32 = TRUE;
    local.DynId = TRUE;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    frames[2].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x1FFFFFFFu;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&local));
    frames[2].CanId |= 0x20000000u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    frames[2].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x1FFFFFFFu;
    local.DynId = FALSE;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    frames[2].CanId32 = FALSE;
    frames[2].Length = 0u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
}

/* Init and the native checker must agree even without any FC timers.
 * @see ECUC_CanTp_00259, SWS_CanTp_00350 */
static void test_no_reverse_fc(void)
{
    CanTp_RxNSduType *rx = &receivers[0];
    rx->Link.FcSlot = 0u;
    rx->NarUs = 0u;
    rx->NbrUs = 0u;
    rx->NcrUs = 0u;
    rx->PeerNbsUs = 0u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            ecu.FlexibleDataRate = TRUE;
            incoming[0].CanId |= AOSAR_CAN_FD_FLAG;
            incoming[0].Length = 64u;
        }
        for (uint32 prefix = 0u; prefix < 2u; ++prefix) {
            rx->Link.Format = (prefix == 0u) ? CANTP_STANDARD : CANTP_MIXED;
            rx->Link.NAe.Present = prefix != 0u;
            rx->Link.Functional = FALSE;
            rx->Link.Length = 7u - prefix;
            TEST_ASSERT_TRUE(CanTp_ValidateChannels(&ecu));
            TEST_ASSERT_TRUE(valid());
            ++rx->Link.Length;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
            TEST_ASSERT_FALSE(valid());
            rx->Link.Functional = TRUE;
            rx->Link.Length = ((bus == 0u) ? 7u : 62u) - prefix;
            TEST_ASSERT_TRUE(CanTp_ValidateChannels(&ecu));
            TEST_ASSERT_TRUE(valid());
            ++rx->Link.Length;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
            TEST_ASSERT_FALSE(valid());
        }
    }
    rx->Link.Length = 1u;
    incoming[0].Length = 0u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    incoming[0].Length = 63u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    incoming[0].Length = 64u;
    ecu.FlexibleDataRate = FALSE;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
    incoming[0].CanId = 0x321u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
}

static void test_fd_receive_capacity(void)
{
    CanTp_RxNSduType *rx = &receivers[0];
    ecu.FlexibleDataRate = TRUE;
    incoming[0].CanId |= AOSAR_CAN_FD_FLAG;
    incoming[0].Length = 64u;
    outgoing[1].CanId |= AOSAR_CAN_FD_FLAG;

    /* A physical 12-byte SDU can start with an 8-byte FF. Only
     * functional addressing guarantees SF at the configured capacity. */
    rx->Link.FcSlot = 0u;
    TEST_ASSERT_FALSE(valid());
    rx->Link.Length = 7u;
    TEST_ASSERT_TRUE(valid());
    rx->Link.Functional = TRUE;
    rx->Link.Length = 62u;
    /* The local parameter is readable even without a reverse FC.
     * Only the N_Cr comparison is inapplicable on this SF route. */
    rx->STmin = 0x80u;
    TEST_ASSERT_FALSE(valid());
    rx->STmin = 0x7Fu;
    TEST_ASSERT_TRUE(valid());
    ++rx->Link.Length;
    TEST_ASSERT_FALSE(valid());

    /* With RX_DL=12 the 72-byte SDU requires several CFs. The same
     * transfer at RX_DL=64 would hide the 127 ms gap from the check. */
    rx->Link.Functional = FALSE;
    rx->Link.FcSlot = 2u;
    rx->Link.Length = 72u;
    rx->STmin = 0x7Fu;
    TEST_ASSERT_FALSE(valid());
    rx->Bs = 1u;
    TEST_ASSERT_FALSE(valid());
    rx->Bs = 8u;
    rx->STmin = 10u;
    TEST_ASSERT_FALSE(valid());
    rx->STmin = 9u;
    /* STmin alone reaches 90% of N_Cr, before any frame time. */
    TEST_ASSERT_FALSE(valid());
    rx->STmin = 8u;
    TEST_ASSERT_TRUE(valid());
    rx->NcrUs = 1000u;
    rx->STmin = 0xF9u;
    TEST_ASSERT_FALSE(valid());
    ++rx->NcrUs;
    TEST_ASSERT_TRUE(valid());
}

static void test_addressing(void)
{
    CanTp_ConnectionType *link = &receivers[0].Link;
    link->Format = CANTP_MIXED29BIT;
    link->NSa.Present = TRUE;
    link->NTa.Present = TRUE;
    link->NAe.Present = TRUE;
    link->NSa.Value = 1u;
    link->NTa.Value = 2u;
    TEST_ASSERT_FALSE(valid());
    incoming[0].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x18CE0201u;
    outgoing[1].CanId = incoming[0].CanId;
    TEST_ASSERT_FALSE(valid());
    outgoing[1].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x18CE0102u;
    TEST_ASSERT_TRUE(valid());
    /* Missing Present must not silently redirect a nonzero octet to
     * zero, even where a static ID can supply an omitted address. */
    link->NSa.Present = FALSE;
    TEST_ASSERT_FALSE(valid());
    /* Static IDs resolve omitted containers but cannot override a
     * configured zero. Reverse FC must still swap the actual pair. */
    link->NSa.Value = 0u;
    link->NTa.Present = FALSE;
    link->NTa.Value = 0u;
    TEST_ASSERT_TRUE(valid());
    outgoing[1].CanId = incoming[0].CanId;
    TEST_ASSERT_FALSE(valid());
    outgoing[1].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x18CE0102u;
    link->NSa.Present = TRUE;
    TEST_ASSERT_FALSE(valid());
    link->NSa.Value = 1u;
    link->NTa.Present = TRUE;
    TEST_ASSERT_FALSE(valid());
    link->NTa.Value = 2u;
    TEST_ASSERT_TRUE(valid());
    link->NAe.Value = 256u;
    TEST_ASSERT_FALSE(valid());
    link->NAe.Value = 0u;
    link->Generic = TRUE;
    ecu.GenericConnections = TRUE;
    TEST_ASSERT_FALSE(valid());
    ecu.DynId = TRUE;
    TEST_ASSERT_FALSE(valid());
    incoming[0].CanId32 = TRUE;
    TEST_ASSERT_FALSE(valid());
    outgoing[1].CanId32 = TRUE;
    Aosar_TpBindingType rx[2];
    Aosar_TpBindingType tx[2];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&ecu, rx, 2u, tx, 2u));
    TEST_ASSERT_EQUAL_UINT8(5u, rx[1].AddressBytes);
    link->Format = CANTP_NORMALFIXED;
    TEST_ASSERT_FALSE(valid());
    incoming[0].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x18DA0000u;
    outgoing[1].CanId = incoming[0].CanId;
    TEST_ASSERT_TRUE(valid());
    link->Format = CANTP_MIXED;
    TEST_ASSERT_FALSE(valid());
    incoming[0] = incoming[1];
    incoming[0].LSduRId = 4u;
    outgoing[1] = outgoing[0];
    outgoing[1].LSduRId = 2u;
    TEST_ASSERT_TRUE(valid());
    link->Format = CANTP_STANDARD;
    TEST_ASSERT_FALSE(valid());
}

/* ADR-01..04. Separate ECU capabilities, per-frame ID transport and
 * upper metadata. A zero container is present even on a generic row. */
static void test_address_sources(void)
{
    CanTp_ConnectionType *rx = &receivers[0].Link;
    CanTp_ConnectionType *tx = &senders[0].Link;
    const CanTp_FrameType dynamic = { 4u, 0x98DA0000u, 8u, TRUE };
    incoming[0] = dynamic;
    outgoing[0] = dynamic;
    incoming[1].CanId = dynamic.CanId;
    outgoing[1].CanId = dynamic.CanId;
    incoming[1].CanId32 = TRUE;
    outgoing[1].CanId32 = TRUE;
    rx->Format = CANTP_NORMALFIXED;
    tx->Format = CANTP_NORMALFIXED;
    rx->NSa.Present = TRUE;
    rx->NTa.Present = TRUE;
    tx->NSa.Present = TRUE;
    tx->NTa.Present = TRUE;
    TEST_ASSERT_FALSE(valid());
    ecu.DynId = TRUE;
    TEST_ASSERT_TRUE(valid());
    /* A static FC with an otherwise matching ID still loses metadata. */
    incoming[1].CanId32 = FALSE;
    TEST_ASSERT_FALSE(valid());
    incoming[1].CanId32 = TRUE;
    outgoing[1].CanId32 = FALSE;
    TEST_ASSERT_FALSE(valid());
    outgoing[1].CanId32 = TRUE;
    rx->NSa.Present = FALSE;
    TEST_ASSERT_FALSE(valid());
    rx->NSa.Present = TRUE;
    tx->NTa.Present = FALSE;
    TEST_ASSERT_FALSE(valid());
    tx->Generic = TRUE;
    TEST_ASSERT_FALSE(valid());
    ecu.GenericConnections = TRUE;
    Aosar_TpBindingType inputs[2];
    Aosar_TpBindingType outputs[2];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&ecu, inputs, 2u, outputs, 2u));
    TEST_ASSERT_EQUAL_UINT8(0u, inputs[1].AddressBytes);
    TEST_ASSERT_EQUAL_UINT8(4u, outputs[0].AddressBytes);
    rx->NSa.Present = FALSE;
    TEST_ASSERT_FALSE(valid());
    rx->Generic = TRUE;
    TEST_ASSERT_TRUE(valid());
    rx->NTa.Present = FALSE;
    TEST_ASSERT_FALSE(valid());
    rx->NTa.Present = TRUE;
    tx->NSa.Present = FALSE;
    TEST_ASSERT_FALSE(valid());
    tx->NSa.Present = TRUE;
    rx->NTa.Value = 255u;
    tx->NSa.Value = 255u;
    TEST_ASSERT_TRUE(valid());
    tx->NSa.Value = 256u;
    TEST_ASSERT_FALSE(valid());
    tx->NSa.Value = 0u;
    rx->NTa.Value = 256u;
    TEST_ASSERT_FALSE(valid());
    rx->NTa.Value = 0u;
    incoming[1].CanId32 = FALSE;
    TEST_ASSERT_FALSE(valid());
    incoming[1].CanId32 = TRUE;
    outgoing[1].CanId32 = FALSE;
    TEST_ASSERT_FALSE(valid());
}

/* ADR-22. Compare derivation, channel validation and native projection. */
static void check_binding(boolean expected)
{
    TEST_ASSERT_EQUAL_UINT16(expected ? 1u : 0u,
                             CanTp_DeriveChannelCount(&ecu));
    TEST_ASSERT_EQUAL(expected, CanTp_ValidateChannels(&ecu));
    TEST_ASSERT_EQUAL(expected, valid());
}

/* ADR-03/04. Extended requires N_TA and, for physical traffic, N_SA.
 * Mixed requires N_AE even if its value is zero.
 * @see ECUC_CanTp_00139, ECUC_CanTp_00253, ECUC_CanTp_00284 */
static void test_prefix_containers(void)
{
    CanTp_ConnectionType *const links[2] = { &receivers[0].Link,
                                             &senders[0].Link };
    for (uint32 i = 0u; i < 2u; ++i) {
        CanTp_ConnectionType *link = links[i];
        link->Format = CANTP_EXTENDED;
        link->Length = 6u;
        link->NTa.Present = TRUE;
        check_binding(FALSE);
        link->NSa.Present = TRUE;
        check_binding(TRUE);
        link->NTa.Present = FALSE;
        check_binding(FALSE);
        link->NSa.Present = FALSE;
        link->Functional = TRUE;
        link->FcSlot = 0u;
        check_binding(FALSE);
        link->NTa.Present = TRUE;
        check_binding(TRUE);
        link->NTa.Present = FALSE;
        link->Format = CANTP_MIXED;
        check_binding(FALSE);
        link->NAe.Present = TRUE;
        link->NAe.Value = 255u;
        check_binding(TRUE);
        link->NAe.Value = 256u;
        check_binding(FALSE);
        link->NAe.Value = 0u;
        check_binding(TRUE);
    }
}

/* ADR-22. Check ID limits independently on data and FC frames.
 * Use distinct priorities and the two extreme address octets.
 * @see ECUC_CanTp_00281, ECUC_CanTp_00262, ECUC_CanTp_00254,
 *      ECUC_CanTp_00255, ECUC_CanTp_00285 */
static void check_static_pair(CanTp_ConnectionType *link, CanTp_FrameType *data,
                              CanTp_FrameType *flow, boolean fd)
{
    const Can_IdType flags = fd ? AOSAR_CAN_FD_FLAG : 0u;
    ecu.FlexibleDataRate = fd;
    data->Length = fd ? 64u : 8u;
    link->NAe.Present = TRUE;
    link->NAe.Value = 255u;
    link->Format = CANTP_MIXED;
    data->CanId = flags | 0x7FFu;
    flow->CanId = flags | 0x7FFu;
    check_binding(TRUE);
    data->CanId = flags | 0x800u;
    check_binding(FALSE);
    data->CanId = flags | 0x321u;
    flow->CanId = flags | 0x800u;
    check_binding(FALSE);
    flow->CanId = flags | 0x123u;
    check_binding(TRUE);
    flow->CanId |= AOSAR_CAN_EXTENDED_FLAG;
    check_binding(FALSE);
    flow->CanId = flags | 0x123u;
    data->CanId |= AOSAR_CAN_EXTENDED_FLAG;
    check_binding(FALSE);

    for (uint32 i = 0u; i < 2u; ++i) {
        const boolean mixed = i != 0u;
        const Can_IdType base = flags | (mixed ? 0x98CE0000u : 0x98DA0000u);
        link->Format = mixed ? CANTP_MIXED29BIT : CANTP_NORMALFIXED;
        link->NAe.Present = mixed;
        link->NAe.Value = mixed ? 255u : 0u;
        link->NSa.Present = TRUE;
        link->NTa.Present = TRUE;
        link->NSa.Value = 255u;
        link->NTa.Value = 0u;
        data->CanId = base | 0xFFu;
        flow->CanId = (base ^ 0x04000000u) | 0xFF00u;
        check_binding(TRUE);
        data->CanId |= 0x20000000u;
        check_binding(FALSE);
        data->CanId = base | 0xFFu;
        flow->CanId |= 0x20000000u;
        check_binding(FALSE);
        flow->CanId = (base ^ 0x04000000u) | 0xFF00u;
        check_binding(TRUE);
        if (mixed) {
            link->NAe.Value = 0u;
            link->NAe.Present = FALSE;
            check_binding(FALSE);
            link->NAe.Present = TRUE;
            check_binding(TRUE);
        }
        link->NTa.Value = 1u;
        check_binding(FALSE);
        link->NTa.Value = 0u;
        link->NSa.Value = 0u;
        check_binding(FALSE);
        link->NSa.Present = FALSE;
        check_binding(TRUE);
        flow->CanId = data->CanId;
        check_binding(FALSE);
        flow->CanId = base | 0xFF00u;
        data->CanId = flags | 0xFFu;
        check_binding(FALSE);
        data->CanId = base | 1u;
        flow->CanId = flags | 0x100u;
        check_binding(FALSE);
    }
}

static void test_rx_static_pair(void)
{
    check_static_pair(&receivers[0].Link, &incoming[0], &outgoing[1], FALSE);
    check_static_pair(&receivers[0].Link, &incoming[0], &outgoing[1], TRUE);
}

static void test_tx_static_pair(void)
{
    check_static_pair(&senders[0].Link, &outgoing[0], &incoming[1], FALSE);
    check_static_pair(&senders[0].Link, &outgoing[0], &incoming[1], TRUE);
}

/* ADR-05/06/22. PF is a host rule. A functional row has no reverse
 * frame and cannot exceed its SF capacity.
 * @see ECUC_CanTp_00250, ECUC_CanTp_00270, SWS_CanTp_00092 */
static void check_pf(boolean receive, CanTp_FormatType format,
                     Can_IdType physical, Can_IdType functional, uint32 limit)
{
    CanTp_ConnectionType *link =
        receive ? &receivers[0].Link : &senders[0].Link;
    CanTp_FrameType *data = receive ? &incoming[0] : &outgoing[0];
    CanTp_FrameType *flow = receive ? &outgoing[1] : &incoming[1];
    data->Length = ecu.FlexibleDataRate ? 64u : 8u;
    link->Format = format;
    link->NAe.Present = format == CANTP_MIXED29BIT;
    link->Length = limit;
    link->FcSlot = 2u;
    link->Functional = FALSE;
    data->CanId = physical;
    flow->CanId = physical ^ 0x04000000u;
    check_binding(TRUE);
    flow->CanId = functional;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&ecu));
    TEST_ASSERT_FALSE(valid());
    data->CanId = functional;
    link->Functional = TRUE;
    check_binding(FALSE);
    link->FcSlot = 0u;
    check_binding(TRUE);
    ++link->Length;
    check_binding(FALSE);
    link->Length = limit;
    data->CanId = physical;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&ecu));
    TEST_ASSERT_FALSE(valid());
    data->CanId = 0x123u;
    check_binding(FALSE);
}

static void check_pf_direction(boolean receive)
{
    check_pf(receive, CANTP_NORMALFIXED, 0x98DA0000u, 0x98DB0000u, 7u);
    check_pf(receive, CANTP_MIXED29BIT, 0x98CE0000u, 0x98CD0000u, 6u);
    ecu.FlexibleDataRate = TRUE;
    check_pf(receive, CANTP_NORMALFIXED, 0xD8DA0000u, 0xD8DB0000u, 62u);
    check_pf(receive, CANTP_MIXED29BIT, 0xD8CE0000u, 0xD8CD0000u, 61u);
}

static void test_rx_pf(void)
{
    check_pf_direction(TRUE);
}

static void test_tx_pf(void)
{
    check_pf_direction(FALSE);
}

/* ADR-16. Prefix zero overlaps unprefixed data. A shared handle
 * with only unprefixed static roles must stay on one channel. */
static void test_shared_pci(void)
{
    CanTp_ConnectionType *tx = &senders[0].Link;
    tx->FcSlot = 1u;
    TEST_ASSERT_TRUE(valid());
    ecu.ChannelCount = 2u;
    tx->Channel = 1u;
    TEST_ASSERT_FALSE(valid());
    ecu.ChannelCount = 1u;
    tx->Channel = 0u;
    tx->Format = CANTP_EXTENDED;
    tx->NSa.Present = TRUE;
    tx->NTa.Present = TRUE;
    TEST_ASSERT_FALSE(valid());
    receivers[0].Link.Format = CANTP_EXTENDED;
    receivers[0].Link.NSa.Present = TRUE;
    receivers[0].Link.NTa.Present = TRUE;
    TEST_ASSERT_TRUE(valid());
    ecu.ChannelCount = 2u;
    tx->Channel = 1u;
    TEST_ASSERT_TRUE(valid());
    receivers[0].Link.Format = CANTP_STANDARD;
    TEST_ASSERT_FALSE(valid());
}

/* ADR-23/29. A second data and reverse pair needs its own N-SDU ID
 * and PduR callback, even with distinct frame handles.
 * The same numeric ID is legal in the opposite direction.
 * @see SWS_CanTp_00035, ECUC_CanTp_00301, ECUC_CanTp_00268 */
static void test_unique_sdu(void)
{
    receivers[1] = receivers[0];
    senders[1] = senders[0];
    const CanTp_ConnectionType other = {
        .CallbackId = 1u, .Length = 12u, .DataFrame = 1u, .FcSlot = 1u
    };
    receivers[1].Link = other;
    senders[1].Link = other;
    senders[1].Link.Id = 1u;
    ecu.Rx.Count = 2u;
    ecu.Tx.Count = 2u;
    for (uint32 i = 0u; i < 2u; ++i) {
        ecu.FlexibleDataRate = i != 0u;
        const Can_IdType flags = ecu.FlexibleDataRate ? AOSAR_CAN_FD_FLAG : 0u;
        for (uint32 j = 0u; j < 2u; ++j) {
            incoming[j].CanId |= flags;
            outgoing[j].CanId |= flags;
        }
        TEST_ASSERT_TRUE(valid());
        receivers[1].Link.Id = 1u;
        TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
        TEST_ASSERT_FALSE(valid());
        receivers[1].Link.Id = 0u;
        senders[1].Link.Id = 0u;
        TEST_ASSERT_FALSE(CanTp_ValidateChannels(&ecu));
        TEST_ASSERT_FALSE(valid());
        senders[1].Link.Id = 1u;
        receivers[1].Link.CallbackId = 0u;
        TEST_ASSERT_FALSE(valid());
        receivers[1].Link.CallbackId = 1u;
        senders[1].Link.CallbackId = 0u;
        TEST_ASSERT_FALSE(valid());
        senders[1].Link.CallbackId = 1u;
        TEST_ASSERT_TRUE(valid());
    }
}

/* ADR-29. The first row is in the last group. Unsorted IDs sharing
 * a bit position in different groups are distinct. */
static void test_sparse_handles(void)
{
    const PduIdType ids[5] = { 65535u, 1023u, 0u, 1024u, 65534u };
    CanTp_RxNSduType inputs[5];
    CanTp_FrameType frames[5];
    for (uint32 i = 0u; i < 5u; ++i) {
        inputs[i] = receivers[0];
        inputs[i].Link.Id = ids[i];
        inputs[i].Link.CallbackId = ids[4u - i];
        inputs[i].Link.DataFrame = (PduIdType)i;
        frames[i] = incoming[0];
        frames[i].LSduRId = ids[i];
    }
    CanTp_ConfigType local = ecu;
    local.Rx = (CanTp_RxTableType)CANTP_TABLE(inputs);
    local.RxFrames = (CanTp_FrameTableType)CANTP_TABLE(frames);
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&local));
    /* The first and last rows both belong to the highest group.
     * Visiting that group first would skip the middle duplicate. */
    inputs[2].Link.Id = 1024u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    inputs[2].Link.Id = 0u;
    inputs[4].Link.Id = 65535u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    inputs[4].Link.Id = 65534u;
    inputs[0].Link.CallbackId = 65535u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    inputs[0].Link.CallbackId = 65534u;
    frames[4].LSduRId = 65535u;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&local));
    frames[4].LSduRId = 65534u;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&local));
}

static void test_shared_handles(void)
{
    ecu.ChannelCount = 2u;
    TEST_ASSERT_FALSE(valid());
    ecu.Rx.Count = 2u;
    receivers[1] = receivers[0];
    receivers[1].Link.Channel = 1u;
    receivers[1].Link.CallbackId = 1u;
    receivers[1].Link.Id = 0u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].Link.Format = CANTP_EXTENDED;
    receivers[0].Link.NSa.Present = TRUE;
    receivers[0].Link.NTa.Present = TRUE;
    receivers[1].Link.Format = CANTP_EXTENDED;
    receivers[1].Link.NSa.Present = TRUE;
    receivers[1].Link.NTa.Present = TRUE;
    TEST_ASSERT_FALSE(valid());
    receivers[1].Link.NTa.Value = 1u;
    /* Distinct data targets alone cannot separate the reverse replies. */
    TEST_ASSERT_FALSE(valid());
    receivers[1].Link.NSa.Value = 2u;
    TEST_ASSERT_TRUE(valid());
    receivers[1].Link.Id = 1u;
    TEST_ASSERT_FALSE(valid());
    ecu.Rx.Count = 1u;
    ecu.Tx.Count = 2u;
    senders[0].Link.Format = CANTP_EXTENDED;
    senders[0].Link.NSa.Present = TRUE;
    senders[0].Link.NTa.Present = TRUE;
    senders[1] = senders[0];
    senders[1].Link.Id = 1u;
    senders[1].Link.CallbackId = 1u;
    senders[1].Link.Channel = 1u;
    /* Shared Tx frames are legal. Incoming Extended FC uses N_SA. */
    senders[1].Link.NTa.Value = 1u;
    TEST_ASSERT_FALSE(valid());
    senders[1].Link.NSa.Value = 1u;
    TEST_ASSERT_TRUE(valid());
    ecu.GenericConnections = TRUE;
    ecu.DynId = TRUE;
    senders[0].Link.Generic = TRUE;
    senders[1].Link.Generic = TRUE;
    TEST_ASSERT_TRUE(valid());
    senders[1].Link.NSa.Value = 0u;
    TEST_ASSERT_FALSE(valid());
}

/* ADR-16. Normal Fixed keys use the pair in both directions. A Mixed
 * FC still needs a unique N_AE even when its ID carries a distinct pair. */
static void test_shared_pairs(void)
{
    ecu.DynId = TRUE;
    ecu.GenericConnections = TRUE;
    incoming[0].CanId = 0x98DA0000u;
    incoming[0].CanId32 = TRUE;
    incoming[1].CanId = incoming[0].CanId;
    incoming[1].CanId32 = TRUE;
    outgoing[0] = incoming[0];
    outgoing[1] = incoming[1];
    CanTp_ConnectionType *rx = &receivers[0].Link;
    rx->Format = CANTP_NORMALFIXED;
    rx->NSa.Present = TRUE;
    rx->NSa.Value = 0x12u;
    rx->NTa.Present = TRUE;
    rx->NTa.Value = 0x34u;
    senders[0].Link = *rx;
    receivers[1] = receivers[0];
    receivers[1].Link.Id = 0u;
    receivers[1].Link.CallbackId = 1u;
    ecu.Rx.Count = 2u;
    TEST_ASSERT_FALSE(valid());
    receivers[1].Link.NSa.Value = 0x56u;
    TEST_ASSERT_TRUE(valid());
    receivers[1].Link.Generic = TRUE;
    TEST_ASSERT_FALSE(valid());
    ecu.Rx.Count = 1u;
    senders[1] = senders[0];
    senders[1].Link.Id = 0u;
    senders[1].Link.CallbackId = 1u;
    ecu.Tx.Count = 2u;
    TEST_ASSERT_FALSE(valid());
    senders[1].Link.NTa.Value = 0x56u;
    TEST_ASSERT_TRUE(valid());
    senders[0].Link.Generic = TRUE;
    TEST_ASSERT_FALSE(valid());
    senders[0].Link.Generic = FALSE;
    outgoing[0].CanId = 0x98CE0000u;
    incoming[1].CanId = outgoing[0].CanId;
    for (uint32 i = 0u; i < 2u; ++i) {
        senders[i].Link.Format = CANTP_MIXED29BIT;
        senders[i].Link.NAe.Present = TRUE;
    }
    TEST_ASSERT_FALSE(valid());
    senders[1].Link.NAe.Value = 1u;
    TEST_ASSERT_TRUE(valid());
    senders[1].Link.Generic = TRUE;
    TEST_ASSERT_FALSE(valid());

    /* ADR-26. The reverse CAN ID pair also differs on outgoing FC.
     * A shared Mixed 29 handle still needs distinct extensions. */
    ecu.Tx = (CanTp_TxTableType){ 0 };
    ecu.Rx.Count = 2u;
    receivers[1].Link.Generic = FALSE;
    incoming[0].CanId = outgoing[0].CanId;
    outgoing[1].CanId = incoming[0].CanId;
    for (uint32 i = 0u; i < 2u; ++i) {
        receivers[i].Link.Format = CANTP_MIXED29BIT;
        receivers[i].Link.NAe.Present = TRUE;
    }
    for (uint32 i = 0u; i < 2u; ++i) {
        const CanTp_RxNSduType saved = receivers[0];
        receivers[0] = receivers[1];
        receivers[1] = saved;
        TEST_ASSERT_FALSE(valid());
        receivers[1].Link.NAe.Value = 1u;
        TEST_ASSERT_TRUE(valid());
        receivers[1].Link.NAe.Value = 0u;
    }
    for (uint32 i = 0u; i < 2u; ++i) {
        receivers[i].Link.FcSlot = 0u;
        receivers[i].Link.Length = 6u;
    }
    TEST_ASSERT_TRUE(valid());
}

/* ADR-26. Different data handles isolate collisions on the reply.
 * Generic Extended still replies to its fixed source. Mixed uses the
 * received N_AE, which a generic row cannot constrain.
 * @see SWS_CanTp_00094, SWS_CanTp_00283, SWS_CanTp_00328 */
static void check_reply_prefixes(uint32 i)
{
    CanTp_ConnectionType *link = &receivers[i].Link;
    const CanTp_ConnectionType saved = *link;
    const CanTp_ConnectionType *other = &receivers[1u - i].Link;
    link->DataFrame = 1u;
    link->Generic = TRUE;
    TEST_ASSERT_TRUE(valid());
    link->NSa.Value = other->NSa.Value;
    TEST_ASSERT_FALSE(valid());
    link->Format = CANTP_MIXED;
    TEST_ASSERT_FALSE(valid());
    link->Generic = FALSE;
    link->NAe.Value = other->NTa.Value;
    TEST_ASSERT_TRUE(valid());
    link->NAe.Value = other->NSa.Value;
    TEST_ASSERT_FALSE(valid());
    link->FcSlot = 1u;
    TEST_ASSERT_TRUE(valid());
    *link = saved;
}

/* ADR-16. Put the generic row in each position. Extended FC always
 * uses the fixed N_SA, while Mixed FC can match any N_AE. */
static void check_shared_prefixes(void)
{
    for (uint32 i = 0u; i < 2u; ++i) {
        CanTp_ConnectionType *rx = &receivers[i].Link;
        CanTp_ConnectionType *tx = &senders[i].Link;
        tx->Generic = TRUE;
        TEST_ASSERT_TRUE(valid());
        rx->Generic = TRUE;
        TEST_ASSERT_FALSE(valid());
        rx->Generic = FALSE;
        tx->Format = CANTP_MIXED;
        TEST_ASSERT_FALSE(valid());
        tx->Generic = FALSE;
        TEST_ASSERT_TRUE(valid());
        /* Extended FC targets the data source. Mixed uses N_AE even
         * when the other row uses a different addressing format.
         * @see SWS_CanTp_00094, SWS_CanTp_00328 */
        const uint16 saved = tx->NAe.Value;
        tx->NAe.Value = senders[1u - i].Link.NSa.Value;
        TEST_ASSERT_FALSE(valid());
        tx->NAe.Value = saved;
        tx->Format = CANTP_EXTENDED;
        check_reply_prefixes(i);
    }
}

static void use_fd_frames(void)
{
    ecu.FlexibleDataRate = TRUE;
    for (uint32 i = 0u; i < 2u; ++i) {
        incoming[i].CanId |= AOSAR_CAN_FD_FLAG;
        outgoing[i].CanId |= AOSAR_CAN_FD_FLAG;
    }
}

/* ADR-27. A fixed prefix must be outside the other role's PCI range.
 * Test both row orders, with independent data and reverse FC keys.
 * @see SWS_CanTp_00328, SWS_CanTp_00248, SWS_CanTp_00094, SWS_CanTp_00095 */
static void check_pci_ranges(uint32 index)
{
    CanTp_ConnectionType *rx = &receivers[index].Link;
    CanTp_ConnectionType *tx = &senders[index].Link;
    const CanTp_ConnectionType saved_rx = *rx;
    const CanTp_ConnectionType saved_tx = *tx;
    rx->Format = CANTP_EXTENDED;
    rx->NTa = (CanTp_AddressType){ 0x30u, TRUE };
    rx->NSa = (CanTp_AddressType){ 0x2Fu, TRUE };
    tx->Format = CANTP_MIXED;
    tx->NAe = (CanTp_AddressType){ 0x40u, TRUE };
    TEST_ASSERT_TRUE(valid());
    rx->NTa.Value = 0x2Fu;
    TEST_ASSERT_FALSE(valid());
    rx->NTa.Value = 0x30u;
    rx->Generic = TRUE;
    TEST_ASSERT_FALSE(valid());
    rx->Generic = FALSE;
    rx->NSa.Value = 0x30u;
    TEST_ASSERT_FALSE(valid());
    rx->NSa.Value = 0x40u;
    TEST_ASSERT_TRUE(valid());
    tx->NAe.Value = 0x3Fu;
    TEST_ASSERT_FALSE(valid());
    tx->NAe.Value = 0x2Fu;
    TEST_ASSERT_TRUE(valid());
    tx->Generic = TRUE;
    TEST_ASSERT_FALSE(valid());
    tx->Generic = FALSE;

    /* Put the two data and two FC roles on the same input. */
    senders[0].Link.FcSlot = 1u;
    senders[1].Link.FcSlot = 1u;
    tx->NAe.Value = 0x40u;
    TEST_ASSERT_FALSE(valid());
    rx->NTa.Value = 0x40u;
    TEST_ASSERT_TRUE(valid());
    tx->NAe.Value = 0x2Fu;
    TEST_ASSERT_FALSE(valid());
    tx->Format = CANTP_EXTENDED;
    tx->Generic = TRUE;
    tx->NTa = (CanTp_AddressType){ 0x30u, TRUE };
    tx->NSa = (CanTp_AddressType){ 0x40u, TRUE };
    ecu.ChannelCount = 2u;
    rx->Channel = 1u;
    tx->Channel = 1u;
    TEST_ASSERT_TRUE(valid());
    tx->NSa.Value = 0x30u;
    TEST_ASSERT_FALSE(valid());
    ecu.ChannelCount = 1u;
    senders[1u - index].Link.FcSlot = 2u;
    *rx = saved_rx;
    *tx = saved_tx;
}

static void test_pci_ranges(void)
{
    ecu.GenericConnections = TRUE;
    ecu.DynId = TRUE;
    ecu.Rx.Count = 2u;
    ecu.Tx.Count = 2u;
    receivers[1] = receivers[0];
    receivers[1].Link.Id = 0u;
    receivers[1].Link.CallbackId = 1u;
    senders[1] = senders[0];
    senders[1].Link.Id = 1u;
    senders[1].Link.CallbackId = 1u;
    check_pci_ranges(0u);
    check_pci_ranges(1u);
    use_fd_frames();
    check_pci_ranges(0u);
    check_pci_ranges(1u);
}

static void test_shared_prefixes(void)
{
    ecu.ChannelCount = 2u;
    ecu.GenericConnections = TRUE;
    ecu.DynId = TRUE;
    ecu.Rx.Count = 2u;
    ecu.Tx.Count = 2u;
    receivers[1] = receivers[0];
    senders[1] = senders[0];
    /* ADR-24. Each Mixed N_AE initially equals the other row's
     * data target, never its source. Only the source selects FC. */
    CanTp_ConnectionType link = { .Length = 12u,
                                  .FcSlot = 2u,
                                  .Format = CANTP_EXTENDED,
                                  .NSa = { 0u, TRUE },
                                  .NTa = { 255u, TRUE },
                                  .NAe = { 0u, TRUE } };
    receivers[0].Link = link;
    senders[0].Link = link;
    link.Id = 1u;
    link.CallbackId = 1u;
    link.Channel = 1u;
    link.NSa.Value = 255u;
    link.NTa.Value = 0u;
    link.NAe.Value = 255u;
    receivers[1].Link = link;
    senders[1].Link = link;
    check_shared_prefixes();
    use_fd_frames();
    check_shared_prefixes();
}

/* TP-42. The sum is six ticks but the two phases need three and four.
 * Two jitter allowances of 700 us reach exactly 90% of 7000 us.
 * @see ECUC_CanTp_00240, ECUC_CanTp_00245, ECUC_CanTp_00277,
 *      ECUC_CanTp_00263, ECUC_CanTp_00265 */
static void test_rounded_budgets(void)
{
    ecu.PeriodUs = 700u;
    receivers[0].NarUs = 1401u;
    receivers[0].NbrUs = 4200u;
    senders[0].NcsUs = 1401u;
    senders[0].NasUs = 2799u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            use_fd_frames();
        }
        receivers[0].PeerNbsUs = 7000u;
        senders[0].PeerNcrUs = 7000u;
        ecu.JitterUs = 699u;
        TEST_ASSERT_TRUE(valid());
        ecu.JitterUs = 700u;
        ++senders[0].PeerNcrUs;
        TEST_ASSERT_FALSE(valid());
        ++receivers[0].PeerNbsUs;
        TEST_ASSERT_TRUE(valid());
        --senders[0].PeerNcrUs;
        TEST_ASSERT_FALSE(valid());
    }
}

/* ADR-42. Keep the local N_Cr above the 127 ms gap, independently
 * of the Tx peer budget. The first three splits total 132 ms before
 * rounding. Two 6 us jitter terms give exactly 90% of 146680 us.
 * @see ECUC_CanTp_00240, ECUC_CanTp_00252, ECUC_CanTp_00263,
 *      ECUC_CanTp_00265, ECUC_CanTp_00279, SWS_CanTp_00147 */
static void test_delayed_cts_budget(void)
{
    static const struct
    {
        uint32 ncs_us;    /**< Copy budget including the remaining gap. */
        uint32 nas_us;    /**< Independent confirmation budget. */
        uint32 jitter_us; /**< Jitter per timer. */
        uint32 limit_us;  /**< Largest rejected peer N_Cr. */
    } cases[] = { { 130000u, 2000u, 0u, 146666u },
                  { 130001u, 1999u, 0u, 146777u },
                  { 129999u, 2001u, 0u, 146777u },
                  { 130000u, 2000u, 6u, 146680u } };
    ecu.PeriodUs = 100u;
    receivers[0].Link.Length = 128u;
    receivers[0].STmin = 0x7Fu;
    receivers[0].Bs = 1u;
    receivers[0].NcrUs = 150000u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            use_fd_frames();
            incoming[0].Length = 64u;
            outgoing[0].Length = 64u;
        }
        for (uint32 i = 0u; i < (sizeof(cases) / sizeof(cases[0])); ++i) {
            senders[0].NcsUs = cases[i].ncs_us;
            senders[0].NasUs = cases[i].nas_us;
            ecu.JitterUs = cases[i].jitter_us;
            senders[0].PeerNcrUs = cases[i].limit_us;
            TEST_ASSERT_FALSE(valid());
            ++senders[0].PeerNcrUs;
            TEST_ASSERT_TRUE(valid());
        }
    }
}

/* ADR-39/40. Use explicit tick counts for both phases at a 1 ms period.
 * The largest rejected peer timeout is floor(10 * budget / 9).
 * @see ECUC_CanTp_00245, ECUC_CanTp_00277, ECUC_CanTp_00263,
 *      ECUC_CanTp_00265, SWS_CanTp_00147 */
static void check_budget_edges(boolean receive)
{
    static const struct
    {
        uint32 us;    /**< Duration of one local phase in microseconds. */
        uint32 ticks; /**< Expected whole ticks including the last fraction. */
    } phase[9] = { { 1u, 1u },    { 999u, 1u },  { 1000u, 1u },
                   { 1001u, 2u }, { 1999u, 2u }, { 2000u, 2u },
                   { 2001u, 3u }, { 2999u, 3u }, { 3000u, 3u } };
    static const uint32 jitter[4] = { 0u, 1u, 2u, 7u };
    uint32 *const peer =
        receive ? &receivers[0].PeerNbsUs : &senders[0].PeerNcrUs;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            use_fd_frames();
        }
        for (uint32 first = 0u; first < 9u; ++first) {
            for (uint32 ack = 0u; ack < 9u; ++ack) {
                if (receive) {
                    receivers[0].NarUs = phase[ack].us;
                    receivers[0].NbrUs = phase[first].us + phase[ack].us;
                } else {
                    senders[0].NasUs = phase[ack].us;
                    senders[0].NcsUs = phase[first].us;
                }
                const uint32 ticks = phase[first].ticks + phase[ack].ticks;
                for (uint32 k = 0u; k < 4u; ++k) {
                    ecu.JitterUs = jitter[k];
                    const uint32 budget = (ticks * 1000u) + (2u * jitter[k]);
                    *peer = budget + (budget / 9u);
                    TEST_ASSERT_FALSE(valid());
                    ++(*peer);
                    TEST_ASSERT_TRUE(valid());
                }
            }
        }
    }
}

static void test_rx_budget_edges(void)
{
    check_budget_edges(TRUE);
}

static void test_tx_budget_edges(void)
{
    check_budget_edges(FALSE);
}

/* TP-44. Each side needs 3.6 billion us. Either comparison product
 * exceeds 32 bits. Round before comparing and charge both jitter terms.
 * @see ECUC_CanTp_00245, ECUC_CanTp_00277, ECUC_CanTp_00263,
 *      ECUC_CanTp_00265, SWS_CanTp_00147 */
static void test_wide_budgets(void)
{
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            use_fd_frames();
        }
        receivers[0].NarUs = 1800000000u;
        receivers[0].NbrUs = 3600000000u;
        senders[0].NcsUs = 1800000000u;
        senders[0].NasUs = 1800000000u;
        receivers[0].PeerNbsUs = 4000000001u;
        senders[0].PeerNcrUs = 4000000001u;
        TEST_ASSERT_TRUE(valid());
        --receivers[0].PeerNbsUs;
        TEST_ASSERT_FALSE(valid());
        ++receivers[0].PeerNbsUs;
        --senders[0].PeerNcrUs;
        TEST_ASSERT_FALSE(valid());
        ++senders[0].PeerNcrUs;
        /* Rounding the peer up to the next tick would hide this
         * overrun. Doubling the second jitter must not wrap to zero. */
        ecu.JitterUs = 1u;
        TEST_ASSERT_FALSE(valid());
        ecu.JitterUs = 0x80000000u;
        TEST_ASSERT_FALSE(valid());
        ecu.JitterUs = 0u;
        /* Unequal high words also expose truncating both products. */
        receivers[0].PeerNbsUs = 300000000u;
        TEST_ASSERT_FALSE(valid());
        receivers[0].PeerNbsUs = 4000000001u;
        /* Round each phase past UINT32_MAX separately. The opposite
         * phase alone would fit if the rounded duration wrapped. */
        receivers[0].NarUs = 1u;
        receivers[0].NbrUs = UINT32_MAX;
        TEST_ASSERT_FALSE(valid());
        receivers[0].NarUs = UINT32_MAX - 1u;
        TEST_ASSERT_FALSE(valid());
        receivers[0].NarUs = 1u;
        receivers[0].NbrUs = 2000u;
        TEST_ASSERT_TRUE(valid());
        senders[0].NcsUs = UINT32_MAX;
        TEST_ASSERT_FALSE(valid());
        senders[0].NcsUs = 1000u;
        TEST_ASSERT_TRUE(valid());
        senders[0].NasUs = UINT32_MAX;
        TEST_ASSERT_FALSE(valid());
    }
}

/* TP-44. A second CF first becomes possible at 14 bytes (12 with
 * an address prefix). Even a 64-byte FD route can receive an 8-byte FF.
 * @see ECUC_CanTp_00252, ECUC_CanTp_00279, SWS_CanTp_00350 */
static void test_stmin_budget(void)
{
    receivers[0].Bs = 1u;
    receivers[0].STmin = 0xF9u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            use_fd_frames();
            incoming[0].Length = 64u;
        }
        for (uint32 prefix = 0u; prefix < 2u; ++prefix) {
            CanTp_ConnectionType *link = &receivers[0].Link;
            link->Format = (prefix == 0u) ? CANTP_STANDARD : CANTP_MIXED;
            link->NAe.Present = prefix != 0u;
            link->Length = (prefix == 0u) ? 13u : 11u;
            receivers[0].NcrUs = 1000u;
            TEST_ASSERT_TRUE(valid());
            ++link->Length;
            TEST_ASSERT_FALSE(valid());
            ++receivers[0].NcrUs;
            TEST_ASSERT_TRUE(valid());
        }
    }
}

/* ADR-41. Test every byte with room for two CFs. A reserved code
 * must fail even when 127 ms would fit. For a valid code find the
 * last rejected N_Cr, then move one microsecond into the valid range.
 * @see ECUC_CanTp_00252, ECUC_CanTp_00279, SWS_CanTp_00147 */
static void test_stmin_codes(void)
{
    CanTp_RxNSduType *const rx = &receivers[0];
    rx->Link.Length = 14u;
    rx->Bs = 1u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        if (bus != 0u) {
            use_fd_frames();
            incoming[0].Length = 64u;
        }
        for (uint32 code = 0u; code <= 255u; ++code) {
            rx->STmin = (uint8)code;
            if ((code <= 0x7Fu) || ((code >= 0xF1u) && (code <= 0xF9u))) {
                const uint32 gap_us =
                    (code <= 0x7Fu) ? (code * 1000u) : ((code & 0x0Fu) * 100u);
                rx->NcrUs = (10u * gap_us) / 9u;
                TEST_ASSERT_FALSE(valid());
                ++rx->NcrUs;
                TEST_ASSERT_TRUE(valid());
            } else {
                rx->NcrUs = 150000u;
                TEST_ASSERT_FALSE(valid());
            }
        }
        /* Even the longest legal gap fits on both sides of the first
         * N_Cr for which the comparison product exceeds 32 bits. */
        rx->STmin = 0x7Fu;
        rx->NcrUs = UINT32_MAX / 9u;
        TEST_ASSERT_TRUE(valid());
        ++rx->NcrUs;
        TEST_ASSERT_TRUE(valid());
        rx->NcrUs = UINT32_MAX;
        TEST_ASSERT_TRUE(valid());
    }
}

static void test_timing(void)
{
    ecu.PeriodUs = 0u;
    TEST_ASSERT_FALSE(valid());
    ecu.PeriodUs = 1000u;
    ecu.JitterUs = 1000u;
    /* Two 1 ms scheduling delays reach exactly 90% of 10 ms. */
    TEST_ASSERT_FALSE(valid());
    ecu.JitterUs = 999u;
    TEST_ASSERT_TRUE(valid());
    ++senders[0].NcsUs;
    TEST_ASSERT_FALSE(valid());
    --senders[0].NcsUs;
    senders[0].NbsUs = 0u;
    TEST_ASSERT_FALSE(valid());
    senders[0].NbsUs = 10000u;
    receivers[0].NcrUs = 0u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].NcrUs = 10000u;
    receivers[0].NarUs = 0u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].NarUs = 2000u;
    receivers[0].NbrUs = receivers[0].NarUs;
    TEST_ASSERT_FALSE(valid());
    receivers[0].NbrUs = 7000u;
    receivers[0].STmin = 0xF0u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].STmin = 0x7Fu;
    TEST_ASSERT_TRUE(valid());
    receivers[0].Link.Length = 14u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].Bs = 1u;
    TEST_ASSERT_FALSE(valid());
    receivers[0].Bs = 0u;
    receivers[0].STmin = 0xF9u;
    TEST_ASSERT_TRUE(valid());
    senders[0].NasUs = 0u;
    TEST_ASSERT_FALSE(valid());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_channel_count);
    RUN_TEST(test_projection);
    RUN_TEST(test_capacity);
    RUN_TEST(test_rx_frame_pair);
    RUN_TEST(test_tx_frame_pair);
    RUN_TEST(test_frame_extent);
    RUN_TEST(test_no_reverse_fc);
    RUN_TEST(test_fd_receive_capacity);
    RUN_TEST(test_addressing);
    RUN_TEST(test_address_sources);
    RUN_TEST(test_prefix_containers);
    RUN_TEST(test_rx_static_pair);
    RUN_TEST(test_tx_static_pair);
    RUN_TEST(test_rx_pf);
    RUN_TEST(test_tx_pf);
    RUN_TEST(test_shared_pci);
    RUN_TEST(test_pci_ranges);
    RUN_TEST(test_unique_sdu);
    RUN_TEST(test_sparse_handles);
    RUN_TEST(test_shared_handles);
    RUN_TEST(test_shared_pairs);
    RUN_TEST(test_shared_prefixes);
    RUN_TEST(test_timing);
    RUN_TEST(test_rounded_budgets);
    RUN_TEST(test_delayed_cts_budget);
    RUN_TEST(test_rx_budget_edges);
    RUN_TEST(test_tx_budget_edges);
    RUN_TEST(test_wide_budgets);
    RUN_TEST(test_stmin_budget);
    RUN_TEST(test_stmin_codes);
    return UNITY_END();
}
