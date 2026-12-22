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
    TEST_ASSERT_FALSE(valid());
    link->FcSlot = 0u;
    TEST_ASSERT_TRUE(valid());
    link->Format = CANTP_EXTENDED;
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
        TEST_ASSERT_TRUE(valid());
        ++link->Length;
        TEST_ASSERT_FALSE(valid());
    }
    link->Length = 1u;
    outgoing[0].Length = 63u;
    TEST_ASSERT_FALSE(valid());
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
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    frames[2].LSduRId = 5u;
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    local.RxFrames = ecu.RxFrames;
    local.TxFrames = table;
    frames[2].LSduRId = frames[1].LSduRId;
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
    frames[2].LSduRId = 5u;
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&local, rx, 2u, tx, 2u));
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
    link->Source = 1u;
    link->Target = 2u;
    TEST_ASSERT_FALSE(valid());
    incoming[0].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x18CE0201u;
    outgoing[1].CanId = incoming[0].CanId;
    TEST_ASSERT_FALSE(valid());
    outgoing[1].CanId = AOSAR_CAN_EXTENDED_FLAG | 0x18CE0102u;
    TEST_ASSERT_TRUE(valid());
    link->Extension = 256u;
    TEST_ASSERT_FALSE(valid());
    link->Extension = 0u;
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
    receivers[1].Link.Format = CANTP_EXTENDED;
    TEST_ASSERT_FALSE(valid());
    receivers[1].Link.Target = 1u;
    TEST_ASSERT_TRUE(valid());
    receivers[1].Link.Id = 1u;
    TEST_ASSERT_FALSE(valid());
    ecu.Rx.Count = 1u;
    ecu.Tx.Count = 2u;
    senders[0].Link.Format = CANTP_EXTENDED;
    senders[1] = senders[0];
    senders[1].Link.Id = 1u;
    senders[1].Link.CallbackId = 1u;
    senders[1].Link.Channel = 1u;
    /* Shared Tx frames are legal. Incoming Extended FC uses N_SA. */
    senders[1].Link.Target = 1u;
    TEST_ASSERT_FALSE(valid());
    senders[1].Link.Source = 1u;
    TEST_ASSERT_TRUE(valid());
    ecu.GenericConnections = TRUE;
    ecu.DynId = TRUE;
    senders[0].Link.Generic = TRUE;
    senders[1].Link.Generic = TRUE;
    TEST_ASSERT_TRUE(valid());
    senders[1].Link.Source = 0u;
    TEST_ASSERT_FALSE(valid());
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
    RUN_TEST(test_projection);
    RUN_TEST(test_capacity);
    RUN_TEST(test_frame_extent);
    RUN_TEST(test_fd_receive_capacity);
    RUN_TEST(test_addressing);
    RUN_TEST(test_shared_handles);
    RUN_TEST(test_timing);
    return UNITY_END();
}
