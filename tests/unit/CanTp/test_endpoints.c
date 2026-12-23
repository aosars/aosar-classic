/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_endpoints.c
 * @brief Link both frame callbacks with only one upper data direction.
 */
#include "CanTp.h"
/* ADR-23. Check the one-way ECU before PduR_CanTp.h supplies the
 * missing direction's default route count. */
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#include "SchM_CanTp.h"
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#include "Std_Types.h"
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
#include "cantp_service.h"
#include <string.h>
#else
#include "CanTp_Internal.h"
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
#include "host_det.h"
#include "unity.h"
#include "../../support/check_type.h"

CHECK_TYPE(&LSduR_CanTpTransmit,
           Std_ReturnType (*)(PduIdType, const PduInfoType *));

/* A physical eight-byte SDU fits in one FD frame. A shorter RX_DL
 * still requires a reverse frame in the static configuration. */
static const CanTp_FrameType incoming[1] = {
    { .CanId = AOSAR_CAN_FD_FLAG | 0x321u, .Length = 12u }
};
static const CanTp_FrameType outgoing[1] = {
    { .CanId = AOSAR_CAN_FD_FLAG | 0x322u, .Length = 12u }
};

static const uint8 widths[8] = { 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };

/* Independent DLC oracle for both one-way fixtures. */
static uint32 wire_bytes(uint32 used)
{
    const uint32 step = (used <= 8u) ? 1u : ((used <= 24u) ? 4u : 16u);
    return ((used + step - 1u) / step) * step;
}

/* Count offers or confirmations during one synchronous test. */
static uint32 calls;

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* Refused offers must leave both copy and FC counts at zero for SF. */
static uint32 copies;
static uint32 flows;     /**< CTS frames confirmed inline. */
static uint8 block_size; /**< Expected BS in each CTS. */
static uint32 received;  /**< Session cursor into a repeating byte pattern. */
static uint32 expected;  /**< Zero selects the refused SF fixture. */
static const CanTp_RxNSduType rx[1] = { { .Link = { .Length = 8u,
                                                    .FcSlot = 1u },
                                          .NarUs = 1000u,
                                          .NbrUs = 2000u,
                                          .NcrUs = 5000u,
                                          .PeerNbsUs = 10000u } };

BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    if (expected != 0u) {
        TEST_ASSERT_EQUAL_UINT32(expected, TpSduLength);
        TEST_ASSERT_EQUAL_UINT8(0u, info->SduDataPtr[0]);
        *bufferSizePtr = expected;
        return BUFREQ_OK;
    }
    TEST_ASSERT_EQUAL_UINT32(9u, TpSduLength);
    TEST_ASSERT_EQUAL_UINT32(TpSduLength, info->SduLength);
    TEST_ASSERT_EQUAL_UINT8(0xA5u, info->SduDataPtr[8]);
    ++calls;
    return BUFREQ_E_OVFL;
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    TEST_ASSERT_TRUE(info->SduLength <= expected - received);
    for (uint32 i = 0u; i < info->SduLength; ++i) {
        TEST_ASSERT_EQUAL_UINT8((uint8)received, info->SduDataPtr[i]);
        ++received;
    }
    *bufferSizePtr = expected - received;
    ++copies;
    return BUFREQ_OK;
}

void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_EQUAL(E_OK, result);
    TEST_ASSERT_EQUAL_UINT32(expected, received);
    ++calls;
}

Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(3u, PduInfoPtr->SduLength);
    TEST_ASSERT_EQUAL_UINT8(0x30u, PduInfoPtr->SduDataPtr[0]);
    TEST_ASSERT_EQUAL_UINT8(block_size, PduInfoPtr->SduDataPtr[1]);
    TEST_ASSERT_EQUAL_UINT8(0u, PduInfoPtr->SduDataPtr[2]);
    ++flows;
    CanTp_TxConfirmation(TxPduId, E_OK);
    return E_OK;
}
#else
/* One serialized Tx stream. Verify the frame at the LSduR boundary
 * independently of CanIf DLC conversion. Zero length selects SF. */
static uint32 total_bytes; /**< Requested segmented length. */
static uint32 sent_bytes;  /**< Payload accepted by the lower peer. */
static uint32 frame_count; /**< Next sequence number before wrapping. */
static uint32 width_bytes; /**< Selected TX_DL. */

static const CanTp_TxNSduType tx[1] = { { .Link = { .Length = 8u,
                                                    .FcSlot = 1u },
                                          .NasUs = 1000u,
                                          .NbsUs = 5000u,
                                          .NcsUs = 2000u,
                                          .PeerNcrUs = 10000u } };

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_NULL(retry);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    TEST_ASSERT_TRUE(info->SduLength <= 63u);
    const uint32 remaining =
        (total_bytes == 0u) ? 8u : (total_bytes - sent_bytes);
    TEST_ASSERT_TRUE(info->SduLength <= remaining);
    if (total_bytes == 0u) {
        TEST_ASSERT_EQUAL_UINT32(8u, info->SduLength);
    }
    for (uint32 i = 0u; i < info->SduLength; ++i) {
        info->SduDataPtr[i] = (uint8)(sent_bytes + i);
    }
    *availableDataPtr = remaining - info->SduLength;
    return BUFREQ_OK;
}

Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, TxPduId);
    const uint8 *bytes = PduInfoPtr->SduDataPtr;
    if (total_bytes == 0u) {
        TEST_ASSERT_EQUAL_UINT32(12u, PduInfoPtr->SduLength);
        TEST_ASSERT_EQUAL_UINT8(8u, bytes[1]);
        return E_OK;
    }
    /* Determine the entire wire length before inspecting any byte.
     * Short SF fixtures run only at TX_DL 64. */
    uint32 header = 1u;
    if (frame_count == 0u) {
        if (total_bytes > 4095u) {
            header = 6u;
        } else if (total_bytes > 7u) {
            header = 2u;
        } else {
            /* One-byte SF length. */
        }
    }
    const uint32 available = header + (total_bytes - sent_bytes);
    const uint32 used = (available < width_bytes) ? available : width_bytes;
    const uint32 size = wire_bytes(used);
    TEST_ASSERT_EQUAL_UINT32(size, PduInfoPtr->SduLength);
    if (frame_count != 0u) {
        TEST_ASSERT_EQUAL_UINT8(0x20u | (frame_count % 16u), bytes[0]);
    } else if (total_bytes > 4095u) {
        const uint8 escape[6] = { 0x10u, 0u, 0u, 0u, 0x10u, 0u };
        TEST_ASSERT_EQUAL_UINT8_ARRAY(escape, bytes, 6u);
    } else if (total_bytes > 62u) {
        TEST_ASSERT_EQUAL_UINT8(0x10u | (total_bytes >> 8u), bytes[0]);
        TEST_ASSERT_EQUAL_UINT8(total_bytes & 0xFFu, bytes[1]);
    } else {
        TEST_ASSERT_EQUAL_UINT8(total_bytes <= 7u ? total_bytes : 0u, bytes[0]);
        if (total_bytes > 7u) {
            TEST_ASSERT_EQUAL_UINT8(total_bytes, bytes[1]);
        }
    }
    for (uint32 i = header; i < used; ++i) {
        TEST_ASSERT_EQUAL_UINT8((uint8)sent_bytes, bytes[i]);
        ++sent_bytes;
    }
    for (uint32 i = used; i < size; ++i) {
        TEST_ASSERT_EQUAL_UINT8(0xA5u, bytes[i]);
    }
    ++frame_count;
    CanTp_TxConfirmation(TxPduId, E_OK);
    return E_OK;
}

void PduR_CanTpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_EQUAL(E_OK, result);
    ++calls;
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

const CanTp_ConfigType CanTp_Config = { .PeriodUs = 1000u,
                                        .ChannelCount = 1u,
                                        .FlexibleDataRate = TRUE,
                                        .RxFrames = CANTP_TABLE(incoming),
                                        .TxFrames = CANTP_TABLE(outgoing),
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
                                        .Rx = CANTP_TABLE(rx)
#else
                                        .Tx = CANTP_TABLE(tx)
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
};

void setUp(void)
{
    calls = 0u;
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    copies = 0u;
    flows = 0u;
    block_size = 0u;
    expected = 0u;
#else
    total_bytes = 0u;
    sent_bytes = 0u;
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    host_det_clear();
    CanTp_Init(&CanTp_Config);
}

void tearDown(void)
{
    CanTp_Shutdown();
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* Keep both frame routes intact. Only the extra upper direction or the
 * active direction's timer is invalid. Rejection must precede reinit. */
static void init_invalid(boolean extra_direction)
{
    CanTp_ConfigType bad = CanTp_Config;
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    const CanTp_TxNSduType extra[1] = {
        { .Link = { .Length = 1u }, .NasUs = 1000u, .NcsUs = 1000u }
    };
    CanTp_RxNSduType timed[1] = { rx[0] };
    if (extra_direction) {
        bad.Tx = (CanTp_TxTableType)CANTP_TABLE(extra);
    } else {
        timed[0].NbrUs = timed[0].NarUs;
        bad.Rx = (CanTp_RxTableType)CANTP_TABLE(timed);
    }
#else
    const CanTp_RxNSduType extra[1] = { { .Link = { .Length = 1u } } };
    CanTp_TxNSduType timed[1] = { tx[0] };
    if (extra_direction) {
        bad.Rx = (CanTp_RxTableType)CANTP_TABLE(extra);
    } else {
        timed[0].NcsUs = 0u;
        bad.Tx = (CanTp_TxTableType)CANTP_TABLE(timed);
    }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* Check the shared validator independently of Init's row limit. */
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&CanTp_Config));
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&bad));
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&bad));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    CanTp_Init(&bad);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_PTR(&CanTp_Config, CanTp_Runtime.Config);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
}

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* An eight-byte payload fits in one FD SF, but a peer can use an
 * eight-byte FF. Reinit must preserve the live reverse route. */
static void init_missing_fc(void)
{
    CanTp_ConfigType bad = CanTp_Config;
    CanTp_RxNSduType input[1] = { rx[0] };
    input[0].Link.FcSlot = 0u;
    bad.Rx = (CanTp_RxTableType)CANTP_TABLE(input);
    CanTp_Init(&bad);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_PTR(&CanTp_Config, CanTp_Runtime.Config);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

static void test_reverse_frame(void)
{
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
    const PduInfoType request = { .SduLength = 8u };
    TEST_ASSERT_EQUAL(E_OK, CanTp_Transmit(0u, &request));
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    init_invalid(TRUE);
    init_invalid(FALSE);
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    init_missing_fc();
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    /* Frame zero remains usable for FC even when N-SDU zero is absent
     * in the opposite direction. A live Tx must still complete below. */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    const PduInfoType request = { .SduLength = 1u };
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(0u, &request));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(0u));
#else
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(0u));
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    /* The 9-byte SF exceeds the upper capacity but fits on the wire.
     * The reverse-only endpoint has no session and must stay silent. */
    uint8 bytes[12] = { 0u, 9u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 0xA5u, 0u };
    const PduInfoType frame = { .SduDataPtr = bytes, .SduLength = 12u };
    CanTp_RxIndication(0u, &frame);
    CanTp_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, calls);
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    TEST_ASSERT_EQUAL_UINT32(0u, copies);
    TEST_ASSERT_EQUAL_UINT32(0u, flows);
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
}

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* Normal addressing, BS zero or 255. Derive the last DLC independently
 * and count through the 15 to 0 sequence number wrap.
 * @see SWS_CanTp_00278, SWS_CanTp_00067, ECUC_CanTp_00276 */
static void stream(uint32 total, uint32 width)
{
    const uint32 before = calls;
    uint32 expected_flows = flows + 1u;
    expected = total;
    received = 0u;
    uint32 sent = 0u;
    uint32 index = 0u;
    while (sent < total) {
        uint8 bytes[64] = { 0u };
        uint32 start = 1u;
        if (index != 0u) {
            bytes[0] = (uint8)(0x20u | (index % 16u));
        } else if (total <= 4095u) {
            bytes[0] = (uint8)(0x10u | (total >> 8u));
            bytes[1] = (uint8)total;
            start = 2u;
        } else {
            bytes[0] = 0x10u;
            /* All extended lengths in this fixture fit in 16 bits. */
            bytes[4] = (uint8)(total >> 8u);
            bytes[5] = (uint8)total;
            start = 6u;
        }
        uint32 used = start;
        while ((used < width) && (sent < total)) {
            bytes[used] = (uint8)sent;
            ++used;
            ++sent;
        }
        const uint32 size = wire_bytes(used);
        for (uint32 i = used; i < size; ++i) {
            bytes[i] = 0xA5u;
        }
        const PduInfoType frame = { .SduDataPtr = bytes, .SduLength = size };
        CanTp_RxIndication(0u, &frame);
        /* At most 256 CFs in the BS 255 cases. No extra CTS when the
         * last payload byte falls exactly on the block boundary. */
        if ((block_size == 255u) && (index == 255u) && (sent < total)) {
            ++expected_flows;
        }
        TEST_ASSERT_EQUAL_UINT32(expected_flows, flows);
        ++index;
        TEST_ASSERT_EQUAL_UINT32(sent, received);
    }
    TEST_ASSERT_EQUAL_UINT32(before + 1u, calls);
}

/* TP-38. The Classical FF carries six bytes. The 32-bit FD FF carries
 * 58. Compare exact blocks with a one-byte tail after 255 full CFs. */
static void test_max_block(void)
{
    static CanTp_FrameType data[1];
    static CanTp_FrameType flow[1];
    static CanTp_RxNSduType input[1];
    static CanTp_ConfigType cfg;
    for (uint32 i = 0u; i < 2u; ++i) {
        const boolean fd = i != 0u;
        const uint32 full = fd ? 16123u : 1791u;
        CanTp_Shutdown();
        data[0] = incoming[0];
        data[0].CanId = fd ? (AOSAR_CAN_FD_FLAG | 0x321u) : 0x321u;
        data[0].Length = fd ? 64u : 8u;
        flow[0] = outgoing[0];
        flow[0].CanId = fd ? (AOSAR_CAN_FD_FLAG | 0x322u) : 0x322u;
        flow[0].Length = 8u;
        input[0] = rx[0];
        input[0].Link.Length = full + 1u;
        input[0].Bs = 255u;
        cfg = CanTp_Config;
        cfg.FlexibleDataRate = fd;
        cfg.RxFrames = (CanTp_FrameTableType)CANTP_TABLE(data);
        cfg.TxFrames = (CanTp_FrameTableType)CANTP_TABLE(flow);
        cfg.Rx = (CanTp_RxTableType)CANTP_TABLE(input);
        CanTp_Init(&cfg);
        block_size = 255u;
        stream(full, data[0].Length);
        stream(full + 1u, data[0].Length);
    }
}

static void test_fd_segments(void)
{
    static const CanTp_FrameType data[1] = {
        { .CanId = AOSAR_CAN_FD_FLAG | 0x321u, .Length = 64u }
    };
    static const CanTp_RxNSduType large[1] = { { .Link = { .Length = 4096u,
                                                           .FcSlot = 1u },
                                                 .NarUs = 1000u,
                                                 .NbrUs = 2000u,
                                                 .NcrUs = 5000u,
                                                 .PeerNbsUs = 10000u } };
    static const CanTp_ConfigType cfg = { .PeriodUs = 1000u,
                                          .ChannelCount = 1u,
                                          .FlexibleDataRate = TRUE,
                                          .RxFrames = CANTP_TABLE(data),
                                          .TxFrames = CANTP_TABLE(outgoing),
                                          .Rx = CANTP_TABLE(large) };
    CanTp_Shutdown();
    CanTp_Init(&cfg);
    for (uint32 i = 0u; i < 8u; ++i) {
        stream(520u, widths[i]);
    }
    /* Every last-frame rounding boundary plus a second full CF. */
    for (uint32 size = 63u; size <= 126u; ++size) {
        stream(size, 64u);
    }
    stream(4095u, 64u);
    stream(4096u, 64u);
}
#else
/* TP-34 to TP-36. The simulated clock advances by exactly 100 us.
 * Confirm inline and check each gap before and at its deadline. */
static void send_stream(uint32 length, uint8 code, uint32 periods)
{
    const uint32 before = calls;
    total_bytes = length;
    sent_bytes = 0u;
    frame_count = 0u;
    const PduInfoType request = { .SduLength = length };
    TEST_ASSERT_EQUAL(E_OK, CanTp_Transmit(0u, &request));
    TEST_ASSERT_EQUAL_UINT32(1u, frame_count);
    if (length > 62u) {
        uint8 bytes[3] = { 0x30u, 0u, code };
        const PduInfoType fc = { .SduDataPtr = bytes, .SduLength = 3u };
        TEST_ASSERT_EQUAL_UINT32(before, calls);
        CanTp_RxIndication(0u, &fc);
        TEST_ASSERT_EQUAL_UINT32(2u, frame_count);
        while (sent_bytes < length) {
            const uint32 previous = frame_count;
            for (uint32 tick = 1u; tick < periods; ++tick) {
                CanTp_MainFunction();
                TEST_ASSERT_EQUAL_UINT32(previous, frame_count);
            }
            CanTp_MainFunction();
            TEST_ASSERT_EQUAL_UINT32(previous + 1u, frame_count);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(length, sent_bytes);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, calls);
}

static void test_fd_segments(void)
{
    /* With N_Cs equal to one tick the first zero-gap attempt must
     * still progress, including after synchronous confirmations. */
    CanTp_TxNSduType large[1] = { { .Link = { .Length = 4096u, .FcSlot = 1u },
                                    .NasUs = 1000u,
                                    .NbsUs = 5000u,
                                    .NcsUs = 100u,
                                    .PeerNcrUs = 10000u } };
    CanTp_FrameType data[1] = { { .CanId = AOSAR_CAN_FD_FLAG | 0x322u } };
    const CanTp_ConfigType cfg = { .PeriodUs = 100u,
                                   .ChannelCount = 1u,
                                   .FlexibleDataRate = TRUE,
                                   .PaddingByte = 0xA5u,
                                   .RxFrames = CANTP_TABLE(incoming),
                                   .TxFrames = CANTP_TABLE(data),
                                   .Tx = CANTP_TABLE(large) };
    for (uint32 i = 0u; i < 8u; ++i) {
        CanTp_Shutdown();
        data[0].Length = widths[i];
        width_bytes = widths[i];
        CanTp_Init(&cfg);
        send_stream(520u, 0xF1u, 1u);
    }
    send_stream(7u, 0u, 0u);
    send_stream(8u, 0u, 0u);
    send_stream(4095u, 0u, 1u);
    /* Keep one-tick coverage above. Give the longer gaps a budget
     * that also leaves N_As inside 90% of the peer deadline. */
    CanTp_Shutdown();
    large[0].NcsUs = 127000u;
    large[0].PeerNcrUs = 150000u;
    CanTp_Init(&cfg);
    for (uint32 length = 62u; length <= 126u; ++length) {
        send_stream(length, 0xF9u, 9u);
    }
    send_stream(4096u, 1u, 10u);
    send_stream(126u, 127u, 1270u);
    /* Release the borrowed table before this fixture leaves scope. */
    CanTp_Shutdown();
    CanTp_Init(&CanTp_Config);
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

int main(int argc, char **argv)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (argc == 2) {
        static const Det_HookType hooks[1] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        CanTp_Init(&CanTp_Config);
        if (strcmp(argv[1], "direction") == 0) {
            init_invalid(TRUE);
        } else if (strcmp(argv[1], "timing") == 0) {
            init_invalid(FALSE);
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
        } else if (strcmp(argv[1], "missing_fc") == 0) {
            init_missing_fc();
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
        } else {
            cantp_probe_service(argv[1], 0u, 0u);
        }
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_reverse_frame);
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    RUN_TEST(test_max_block);
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    RUN_TEST(test_fd_segments);
    return UNITY_END();
}
