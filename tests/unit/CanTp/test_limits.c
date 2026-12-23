/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_limits.c
 * @brief ADR-30. Loop data and FC through the last two local N-PDUs.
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
#include <string.h>

/* One serial test owns the zero-initialized tables and peer state.
 * Each loopback resets the counters and configures both directions
 * before Init. Delivery clears size before any synchronous reply.
 * Shutdown releases the tables before the next case reuses them.
 * Reversed slot order puts the last local frame on LSduR handle zero. */
static CanTp_FrameType frames[65536];
static CanTp_RxNSduType rx[1];
static CanTp_TxNSduType tx[1];
const CanTp_ConfigType CanTp_Config = { .PeriodUs = 1000u,
                                        .ChannelCount = 1u,
                                        .FlexibleDataRate = TRUE,
                                        .RxFrames = CANTP_TABLE(frames),
                                        .TxFrames = CANTP_TABLE(frames),
                                        .Rx = CANTP_TABLE(rx),
                                        .Tx = CANTP_TABLE(tx) };

static uint8 bytes[12];      /**< Last submitted frame until delivery. */
static uint32 size;          /**< Zero when the peer has no pending frame. */
static PduIdType slot;       /**< LSduR handle of that frame. */
static uint32 sent;          /**< Payload bytes supplied to CanTp. */
static uint32 received;      /**< Payload bytes checked in order. */
static uint32 indications;   /**< Successful Rx completions. */
static uint32 confirmations; /**< Successful Tx completions. */

void setUp(void)
{
    host_det_clear();
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr)
{
    TEST_ASSERT_EQUAL_UINT16(65535u, id);
    TEST_ASSERT_NULL(retry);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(availableDataPtr);
    TEST_ASSERT_TRUE(sent <= tx[0].Link.Length);
    TEST_ASSERT_TRUE(info->SduLength <= tx[0].Link.Length - sent);
    if (info->SduLength != 0u) {
        TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    }
    for (uint32 i = 0u; i < info->SduLength; ++i) {
        info->SduDataPtr[i] = (uint8)sent;
        ++sent;
    }
    *availableDataPtr = tx[0].Link.Length - sent;
    return BUFREQ_OK;
}

BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_EQUAL_UINT16(65535u, id);
    TEST_ASSERT_EQUAL_UINT32(rx[0].Link.Length, TpSduLength);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    TEST_ASSERT_EQUAL_UINT32(TpSduLength - 2u, info->SduLength);
    *bufferSizePtr = TpSduLength;
    return BUFREQ_OK;
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_EQUAL_UINT16(65535u, id);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    TEST_ASSERT_TRUE(received <= rx[0].Link.Length);
    TEST_ASSERT_TRUE(info->SduLength <= rx[0].Link.Length - received);
    if (info->SduLength != 0u) {
        TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    }
    for (uint32 i = 0u; i < info->SduLength; ++i) {
        TEST_ASSERT_EQUAL_UINT8((uint8)received, info->SduDataPtr[i]);
        ++received;
    }
    *bufferSizePtr = rx[0].Link.Length - received;
    return BUFREQ_OK;
}

void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(65535u, id);
    TEST_ASSERT_EQUAL(E_OK, result);
    ++indications;
}

void PduR_CanTpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(65535u, id);
    TEST_ASSERT_EQUAL(E_OK, result);
    ++confirmations;
}

Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_UINT32(0u, size);
    TEST_ASSERT_NOT_NULL(PduInfoPtr);
    TEST_ASSERT_NOT_NULL(PduInfoPtr->SduDataPtr);
    TEST_ASSERT_TRUE(PduInfoPtr->SduLength != 0u);
    TEST_ASSERT_TRUE(PduInfoPtr->SduLength <= sizeof(bytes));
    size = PduInfoPtr->SduLength;
    slot = TxPduId;
    (void)memcpy(bytes, PduInfoPtr->SduDataPtr, size);
    return E_OK;
}

/* Echo only after confirmation. Neither callback on the low LSduR
 * handle may consume the frame or advance the other direction. */
static void deliver(PduIdType local, uint8 pci, uint32 length)
{
    TEST_ASSERT_EQUAL_UINT16(65535u - local, slot);
    TEST_ASSERT_EQUAL_UINT32(length, size);
    TEST_ASSERT_EQUAL_UINT8(pci, bytes[0]);
    uint8 copy[12];
    (void)memcpy(copy, bytes, size);
    const PduInfoType frame = { .SduDataPtr = copy, .SduLength = size };
    size = 0u;
    CanTp_TxConfirmation(slot, E_NOT_OK);
    CanTp_RxIndication(slot, &frame);
    TEST_ASSERT_EQUAL_UINT32(0u, size);
    TEST_ASSERT_EQUAL_UINT32(0u, indications);
    TEST_ASSERT_EQUAL_UINT32(0u, confirmations);
    CanTp_TxConfirmation(local, E_OK);
    CanTp_RxIndication(local, &frame);
}

/* Swap the data and FC handles so each reaches 65535 independently.
 * A one-based FC slot of 65536 must remain distinct from absent FC. */
static void loopback(boolean fd, PduIdType data, PduIdType fc)
{
    const uint8 width = fd ? 12u : 8u;
    for (uint32 i = 0u; i < 65536u; ++i) {
        frames[i].LSduRId = (PduIdType)(65535u - i);
        frames[i].CanId = AOSAR_CAN_EXTENDED_FLAG | i;
        frames[i].Length = 8u;
    }
    if (fd) {
        frames[data].CanId |= AOSAR_CAN_FD_FLAG;
        frames[fc].CanId |= AOSAR_CAN_FD_FLAG;
        frames[data].Length = width;
    }
    const CanTp_ConnectionType link = { .CallbackId = 65535u,
                                        .Length = width,
                                        .DataFrame = data,
                                        .FcSlot = (uint32)fc + 1u };
    rx[0] = (CanTp_RxNSduType){ .Link = link,
                                .NarUs = 1000u,
                                .NbrUs = 2000u,
                                .NcrUs = 5000u,
                                .PeerNbsUs = 10000u };
    tx[0] = (CanTp_TxNSduType){ .Link = link,
                                .NasUs = 1000u,
                                .NbsUs = 5000u,
                                .NcsUs = 2000u,
                                .PeerNcrUs = 10000u };
    sent = 0u;
    size = 0u;
    received = 0u;
    indications = 0u;
    confirmations = 0u;
    CanTp_Init(&CanTp_Config);
    const PduInfoType request = { .SduLength = width };
    TEST_ASSERT_EQUAL(E_OK, CanTp_Transmit(0u, &request));
    deliver(data, 0x10u, width);
    /* Both directions now depend on the original reverse frame. */
    CanTp_ConfigType bad = CanTp_Config;
    CanTp_RxNSduType invalid[1] = { rx[0] };
    invalid[0].Link.FcSlot = 65537u;
    bad.Rx = (CanTp_RxTableType)CANTP_TABLE(invalid);
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&bad));
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    CanTp_Init(&bad);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    deliver(fc, 0x30u, 3u);
    deliver(data, 0x21u, 3u);
    TEST_ASSERT_EQUAL_UINT32(0u, size);
    TEST_ASSERT_EQUAL_UINT32(width, sent);
    TEST_ASSERT_EQUAL_UINT32(width, received);
    TEST_ASSERT_EQUAL_UINT32(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT32(1u, indications);
    CanTp_Shutdown();
}

static void test_frame_limits(void)
{
    loopback(FALSE, 65534u, 65535u);
    loopback(FALSE, 65535u, 65534u);
    loopback(TRUE, 65534u, 65535u);
    loopback(TRUE, 65535u, 65534u);
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_frame_limits);
    return UNITY_END();
}
