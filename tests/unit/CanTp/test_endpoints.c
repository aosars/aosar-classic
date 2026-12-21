/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_endpoints.c
 * @brief Link both frame callbacks with only one upper data direction.
 */
#include "CanTp.h"
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#include "Std_Types.h"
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

/* Count offers or confirmations during one synchronous test. */
static uint32 calls;

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* A refused offer must leave this count at zero for the entire test. */
static uint32 copies;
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
    (void)bufferSizePtr;
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_EQUAL_UINT32(9u, TpSduLength);
    TEST_ASSERT_EQUAL_UINT32(TpSduLength, info->SduLength);
    TEST_ASSERT_EQUAL_UINT8(0xA5u, info->SduDataPtr[8]);
    ++calls;
    return BUFREQ_E_OVFL;
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    (void)id;
    (void)info;
    (void)bufferSizePtr;
    ++copies;
    return BUFREQ_E_NOT_OK;
}

void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType result)
{
    (void)id;
    (void)result;
    TEST_FAIL_MESSAGE("Refused SF never acquired a session");
}
#else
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
    TEST_ASSERT_EQUAL_UINT32(8u, info->SduLength);
    for (uint32 i = 0u; i < 8u; ++i) {
        info->SduDataPtr[i] = (uint8)i;
    }
    *availableDataPtr = 0u;
    return BUFREQ_OK;
}

Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(12u, PduInfoPtr->SduLength);
    TEST_ASSERT_EQUAL_UINT8(8u, PduInfoPtr->SduDataPtr[1]);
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
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    host_det_clear();
    CanTp_Init(&CanTp_Config);
}

void tearDown(void)
{
    CanTp_Shutdown();
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_reverse_frame(void)
{
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
    const PduInfoType request = { .SduLength = 8u };
    TEST_ASSERT_EQUAL(E_OK, CanTp_Transmit(0u, &request));
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
    /* The 9-byte SF exceeds the upper capacity but fits on the wire.
     * The reverse-only endpoint has no session and must stay silent. */
    uint8 bytes[12] = { 0u, 9u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 0xA5u, 0u };
    const PduInfoType frame = { .SduDataPtr = bytes, .SduLength = 12u };
    CanTp_RxIndication(0u, &frame);
    CanTp_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, calls);
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    TEST_ASSERT_EQUAL_UINT32(0u, copies);
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_reverse_frame);
    return UNITY_END();
}
