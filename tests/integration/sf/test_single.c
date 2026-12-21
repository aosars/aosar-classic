/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_single.c
 * @brief Exercise transport routing with a synchronous Com peer.
 */
#include "Aosar_HostCan.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "CanSM_CanIf.h"
#include "CanTp.h"
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "Platform_Types.h"
#include "PduR.h"
#include "PduR_Com.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "SchM_CanTp.h"
#include "Std_Types.h"
#include "host_det.h"
#include "tp_frames.h"
#include "unity.h"

#include <string.h>

/* Distinguish local N-SDU IDs, callback IDs, frame slots and CanIf IDs.
 * Frame zero is FD. The first TP source and callback slot are Classical. */
#define FD_ID (AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x18CD0000u)
const PduIdType PduR_RxDestinations[2] = { 0u, 1u };
const uint32 PduR_RxDestinationCount = 2u;
const PduIdType PduR_TxDestinations[2] = { 0u, 1u };
const PduIdType PduR_TxConfirmations[2] = { 0u, 1u };
const PduR_TpTxRouteType PduR_TpTxRoutes[2] = { { 3u, TRUE, FALSE },
                                                { 1u, TRUE, TRUE } };
const PduIdType PduR_TpTxConfirmations[2] = { 3u, 2u };
const PduR_TpRxRouteType PduR_TpRxRoutes[2] = { { 3u, TRUE }, { 2u, FALSE } };
const PduIdType LSduR_RxDestinations[2] = { 0u, 1u };
const uint32 LSduR_RxDestinationCount = 2u;
const PduIdType LSduR_TxDestinations[2] = { 0u, 1u };
const PduIdType LSduR_TxConfirmations[2] = { 0u, 1u };
const PduIdType LSduR_TpRxDestinations[2] = { 1u, 0u };
const PduIdType LSduR_TpTxDestinations[2] = { 3u, 2u };
const PduIdType LSduR_TpTxConfirmations[2] = { 1u, 0u };

const CanIf_RxPduConfigType CanIf_RxPdus[4] = {
    { .CanId = 1u, .MinLength = 1u },
    { .CanId = 2u, .MinLength = 1u, .LSduRId = 1u },
    { .CanId = FD_ID,
      .MinLength = 1u,
      .LSduRId = 3u,
      .Match = CANIF_RX_MASK,
      .MaskOrUpper = 0xDFFF0000u,
      .UseCanId32 = TRUE },
    { .CanId = 0x321u, .MinLength = 1u, .LSduRId = 2u }
};
const uint32 CanIf_RxPduCount = 4u;
const CanIf_TxPduConfigType CanIf_TxPdus[4] = {
    { .CanId = 1u, .Hth = CANIF_HTH, .Length = 1u },
    { .CanId = 2u, .Hth = CANIF_HTH, .Length = 1u, .ConfirmationId = 1u },
    { .CanId = FD_ID,
      .Hth = CANIF_HTH,
      .Length = 64u,
      .ConfirmationId = 3u,
      .UseCanId32 = TRUE,
      .CanIdMask = 0xFFFF0000u },
    { .CanId = 0x321u, .Hth = CANIF_HTH, .Length = 8u, .ConfirmationId = 2u }
};

static const CanTp_FrameType frames[2] = { { 1u, FD_ID, 64u, TRUE },
                                           { 0u, 0x321u, 8u, FALSE } };
static const CanTp_RxNSduType rx[2] = { { .Link = { .Id = 3u,
                                                    .CallbackId = 1u,
                                                    .Length = 7u,
                                                    .DataFrame = 1u,
                                                    .Padding = TRUE } },
                                        { .Link = { .Id = 1u,
                                                    .Length = 61u,
                                                    .Channel = 1u,
                                                    .Generic = TRUE,
                                                    .Format = CANTP_MIXED29BIT,
                                                    .Functional = TRUE } } };
static const CanTp_TxNSduType tx[2] = { { .Link = { .Id = 3u,
                                                    .CallbackId = 1u,
                                                    .Length = 7u,
                                                    .DataFrame = 1u,
                                                    .Padding = TRUE },
                                          .NasUs = 2000u,
                                          .NcsUs = 3000u,
                                          .Tc = TRUE },
                                        { .Link = { .Id = 1u,
                                                    .Length = 61u,
                                                    .Channel = 1u,
                                                    .Generic = TRUE,
                                                    .Format = CANTP_MIXED29BIT,
                                                    .Functional = TRUE },
                                          .NasUs = 2000u,
                                          .NcsUs = 3000u } };
const CanTp_ConfigType CanTp_Config = { .ChannelCount = 2u,
                                        .PeriodUs = 1000u,
                                        .PaddingByte = 0xA5u,
                                        .FlexibleDataRate = TRUE,
                                        .GenericConnections = TRUE,
                                        .DynId = TRUE,
                                        .RxFrames = CANTP_TABLE(frames),
                                        .TxFrames = CANTP_TABLE(frames),
                                        .Rx = CANTP_TABLE(rx),
                                        .Tx = CANTP_TABLE(tx) };

/* One observation record per test, never retaining borrowed pointers. */
typedef struct
{
    uint32 Copies;            /**< Tx attempts including BUSY. */
    uint32 Confirmations;     /**< Final N-SDU results. */
    uint32 Offers;            /**< Rx buffer requests. */
    uint32 Writes;            /**< Successful or rejected Rx copies. */
    uint32 Indications;       /**< Final reception results. */
    PduIdType TxId;           /**< Com confirmation ID. */
    PduIdType RxId;           /**< Com receive ID. */
    Std_ReturnType TxResult;  /**< Last Tx status. */
    Std_ReturnType RxResult;  /**< Last Rx status. */
    BufReq_ReturnType Supply; /**< Next CopyTxData result. */
    BufReq_ReturnType Offer;  /**< Next StartOfReception result. */
    BufReq_ReturnType Write;  /**< Next CopyRxData result. */
    PduLengthType Capacity;   /**< Offered bytes. */
    PduLengthType Length;     /**< Bytes presented to Com. */
    uint8 Address[5];         /**< Mixed 29 tuple copied at the offer. */
    uint8 Bytes[64];          /**< Delivered payload only. */
    boolean Chain; /**< Submit FD from the Classical completion once. */
} Peer;

/** @brief Reset between tests on the serial host. */
static Peer peer;

void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    (void)ControllerId;
    (void)ControllerMode;
}
void CanSM_ControllerBusOff(uint8 ControllerId)
{
    (void)ControllerId;
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    (void)TxPduId;
    (void)result;
    TEST_FAIL_MESSAGE("TP confirmation escaped to IF");
}
void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    (void)RxPduId;
    (void)PduInfoPtr;
    TEST_FAIL_MESSAGE("TP frame escaped to IF");
}

BufReq_ReturnType Com_CopyTxData(PduIdType id, const PduInfoType *info,
                                 const RetryInfoType *retry,
                                 PduLengthType *availableDataPtr)
{
    TEST_ASSERT_NULL(retry);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    ++peer.Copies;
    if (peer.Supply == BUFREQ_OK) {
        for (uint32 i = 0u; i < info->SduLength; ++i) {
            info->SduDataPtr[i] = (uint8)(i + id);
        }
        *availableDataPtr = 0u;
    }
    return peer.Supply;
}
void Com_TpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    ++peer.Confirmations;
    peer.TxId = id;
    peer.TxResult = result;
    if (peer.Chain) {
        peer.Chain = FALSE;
        uint8 address[5] = { 0u };
        const PduInfoType next = { .SduLength = 8u, .MetaDataPtr = address };
        TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(3u, &next));
    }
}
BufReq_ReturnType Com_StartOfReception(PduIdType id, const PduInfoType *info,
                                       PduLengthType TpSduLength,
                                       PduLengthType *bufferSizePtr)
{
    ++peer.Offers;
    peer.RxId = id;
    /* Com ID 2 maps to N-SDU 3. A live SF cannot be cancelled and
     * must not produce the idle-connection diagnostic. */
    if (id == 2u) {
        TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(3u));
    }
    TEST_ASSERT_EQUAL_UINT32(TpSduLength, info->SduLength);
    peer.Length = TpSduLength;
    if (id == 3u) {
        TEST_ASSERT_NOT_NULL(info->MetaDataPtr);
        (void)memcpy(peer.Address, info->MetaDataPtr, sizeof(peer.Address));
    } else {
        TEST_ASSERT_NULL(info->MetaDataPtr);
    }
    if (peer.Offer == BUFREQ_OK) {
        *bufferSizePtr = peer.Capacity;
    }
    return peer.Offer;
}
BufReq_ReturnType Com_CopyRxData(PduIdType id, const PduInfoType *info,
                                 PduLengthType *bufferSizePtr)
{
    ++peer.Writes;
    TEST_ASSERT_EQUAL_UINT16(peer.RxId, id);
    TEST_ASSERT_EQUAL_UINT32(peer.Length, info->SduLength);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    if (peer.Write == BUFREQ_OK) {
        TEST_ASSERT_TRUE(info->SduLength <= sizeof(peer.Bytes));
        TEST_ASSERT_TRUE(info->SduLength <= peer.Capacity);
        (void)memcpy(peer.Bytes, info->SduDataPtr, info->SduLength);
        *bufferSizePtr = peer.Capacity - info->SduLength;
    }
    return peer.Write;
}
void Com_TpRxIndication(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(peer.RxId, id);
    ++peer.Indications;
    peer.RxResult = result;
}

void setUp(void)
{
    const Peer ready = { .Capacity = 64u };
    peer = ready;
    host_det_clear();
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STOPPED));
    CanTp_Shutdown();
    CanIf_DeInit();
    Can_DeInit();
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void receive(Can_IdType id, uint8 *bytes, uint32 size)
{
    const Can_HwType mailbox = { .CanId = id };
    const PduInfoType pdu = { .SduDataPtr = bytes, .SduLength = size };
    CanIf_RxIndication(&mailbox, &pdu);
}

static void check_report(uint32 index, uint8 service, uint8 error)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANTP_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(service, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(error, event->error_id);
}

static void test_classic(void)
{
    const PduInfoType request = { .SduLength = 3u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    const uint8 expected[8] = { 3u, 2u, 3u, 4u, 0xA5u, 0xA5u, 0xA5u, 0xA5u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, 8u);
    TEST_ASSERT_EQUAL_UINT32(0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(2u, peer.TxId);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    receive(frame.CanId, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT16(2u, peer.RxId);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&expected[1], peer.Bytes, 3u);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_fd(void)
{
    /* Two uint16 address items in platform order and a nonzero N_AE. */
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
    uint8 tuple[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
#else
    uint8 tuple[5] = { 0u, 0x12u, 0u, 0x34u, 0x56u };
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    PduInfoType request = { .MetaDataPtr = tuple };
    Aosar_HostCanFrameType frame;
    for (uint32 length = 1u; length <= 61u; ++length) {
        request.SduLength = length;
        TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(3u, &request));
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x3412u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(0x56u, frame.Data[0]);
        TEST_ASSERT_EQUAL_UINT8(length <= 6u ? length : 0u, frame.Data[1]);
        const uint32 start = length <= 6u ? 2u : 3u;
        if (start == 3u) {
            TEST_ASSERT_EQUAL_UINT8(length, frame.Data[2]);
        }
        const uint32 used = length + start;
        static const uint8 dlc[8] = { 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
        uint32 wire = used;
        for (uint32 i = 1u; i < 8u; ++i) {
            if ((used > dlc[i - 1u]) && (used <= dlc[i])) {
                wire = dlc[i];
            }
        }
        TEST_ASSERT_EQUAL_UINT8(wire, frame.Length);
        for (uint32 i = used; i < wire; ++i) {
            TEST_ASSERT_EQUAL_UINT8(0xA5u, frame.Data[i]);
        }
        receive(frame.CanId, frame.Data, wire);
        TEST_ASSERT_EQUAL_UINT32(length, peer.Indications);
        TEST_ASSERT_EQUAL_UINT32(length, peer.Confirmations);
        TEST_ASSERT_EQUAL_UINT16(3u, peer.RxId);
        TEST_ASSERT_EQUAL_UINT16(3u, peer.TxId);
        TEST_ASSERT_EQUAL_UINT32(length, peer.Length);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(tuple, peer.Address, 5u);
        for (uint32 i = 0u; i < length; ++i) {
            TEST_ASSERT_EQUAL_UINT8(i + 3u, peer.Bytes[i]);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    request.SduLength = 62u;
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(3u, &request));
    check_report(0u, 0x49u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

static void test_rejection(void)
{
    uint8 data[12] = { 2u, 1u, 2u };
    receive(0x321u, data, 3u);
    check_report(0u, 0x42u, CANTP_E_PADDING);
    receive(FD_ID, data, 12u);
    data[1] = 0u;
    data[2] = 10u;
    receive(FD_ID, data, 12u);
    data[2] = 6u;
    receive(FD_ID, data, 12u);
    /* A functional FF is rejected before any upper buffer request. */
    data[1] = 0x10u;
    data[2] = 62u;
    receive(FD_ID, data, 12u);
    check_report(1u, 0x42u, CANTP_E_INVALID_TATYPE);
    data[1] = 1u;
    receive(FD_ID, data, 4u);
    data[0] = 0u;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Offers);
    data[0] = 7u;
    peer.Offer = BUFREQ_E_NOT_OK;
    receive(0x321u, data, 8u);
    peer.Offer = BUFREQ_E_OVFL;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    peer.Offer = BUFREQ_OK;
    peer.Capacity = 6u;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    peer.Capacity = 7u;
    peer.Write = BUFREQ_E_NOT_OK;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    peer.Write = BUFREQ_OK;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
}

static void test_deadlines(void)
{
    const PduInfoType request = { .SduLength = 7u };
    Aosar_HostCanFrameType frame;
    peer.Supply = BUFREQ_E_BUSY;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    peer.Supply = BUFREQ_OK;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(2u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Confirmations);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Confirmations);
}

/* A BUSY request created in a timeout callback must wait until the
 * next main period, even when its channel follows the expiring one. */
static void test_callback_tick(void)
{
    const PduInfoType request = { .SduLength = 1u };
    peer.Chain = TRUE;
    peer.Supply = BUFREQ_E_BUSY;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    CanTp_MainFunction();
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(3u, peer.TxId);
}

static void test_inline_and_busy(void)
{
    uint8 address[5] = { 0u, 0u, 0u, 0u, 0x45u };
    const PduInfoType request = { .SduLength = 7u, .MetaDataPtr = address };
    Aosar_HostCanFrameType frame;
    peer.Supply = BUFREQ_E_BUSY;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(3u, &request));
    address[4] = 0x67u;
    peer.Supply = BUFREQ_OK;
    CanTp_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x45u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
}

/* Swap just the transport destination or mask. A valid CanIf row alone
 * cannot prove that the confirmation returns to the same local frame. */
static void test_paths(void)
{
    TEST_ASSERT_TRUE(valid_tp_input(0u, &CanIf_RxPdus[3]));
    TEST_ASSERT_TRUE(valid_tp_input(1u, &CanIf_RxPdus[2]));
    CanIf_RxPduConfigType filter = CanIf_RxPdus[2];
    filter.MaskOrUpper |= 1u;
    TEST_ASSERT_FALSE(valid_tp_input(1u, &filter));
    TEST_ASSERT_FALSE(valid_tp_input(0u, &CanIf_RxPdus[2]));
    TEST_ASSERT_TRUE(valid_tp_outputs(&CanTp_Config.TxFrames));
    CanTp_FrameType wrong[2] = { frames[0], frames[1] };
    const CanTp_FrameTableType table = CANTP_TABLE(wrong);
    wrong[0].LSduRId = 0u;
    TEST_ASSERT_FALSE(valid_tp_outputs(&table));
    wrong[0] = frames[0];
    wrong[0].Length = 48u;
    TEST_ASSERT_FALSE(valid_tp_outputs(&table));
}

static void test_failure(void)
{
    const PduInfoType request = { .SduLength = 7u };
    peer.Supply = BUFREQ_E_NOT_OK;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x49u, CANTP_E_COM);
    peer.Supply = BUFREQ_OK;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(1u, 0x40u, CANTP_E_COM);
    CanTp_TxConfirmation(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(3u));
    check_report(2u, 0x4Cu, CANTP_E_OPER_NOT_SUPPORTED);
    /* Bus-off already stopped the controller. Restore the fixture. */
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
}

#if (CANTP_DEV_ERROR_DETECT) == STD_ON
/* The subprocess must stop on the requested service and error pair. */
static void trigger_error(const char *mode)
{
    static const Det_HookType hooks[1] = { &host_det_print };
    static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    const PduInfoType request = { .SduLength = 1u };
    Det_Init(&config);
    Det_Start();
    if (strcmp(mode, "uninit") == 0) {
        (void)CanTp_Transmit(3u, &request);
        return;
    }
    CanTp_Init(&CanTp_Config);
    if (strcmp(mode, "tx") == 0) {
        (void)CanTp_Transmit(0u, &request);
    } else if (strcmp(mode, "rx") == 0) {
        CanTp_RxIndication(2u, &request);
    } else if (strcmp(mode, "confirm") == 0) {
        CanTp_TxConfirmation(2u, E_OK);
    } else {
        (void)CanTp_Transmit(1u, &request);
    }
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

int main(int argc, char **argv)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (argc == 2) {
        trigger_error(argv[1]);
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    Det_Init(&host_det_config);
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    UNITY_BEGIN();
    RUN_TEST(test_paths);
    RUN_TEST(test_failure);
    RUN_TEST(test_classic);
    RUN_TEST(test_fd);
    RUN_TEST(test_rejection);
    RUN_TEST(test_deadlines);
    RUN_TEST(test_callback_tick);
    RUN_TEST(test_inline_and_busy);
    return UNITY_END();
}
