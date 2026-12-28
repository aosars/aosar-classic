/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receiver.c
 * @brief Use only public Classic interfaces from a C99 application.
 */

#include "receiver.h"

#include "Aosar_HostCan.h"
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanNm.h"
#include "CanSM.h"
#include "CanSM_Cfg.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComM.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR.h"
#include "Nm.h"
#include "Nm_Cfg.h"
#include "NmStack_Types.h"
#include "OsekNm.h"
#include "PduR.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanSM.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#if defined(AOSAR_TEST_RECEIVER_HOOKS_H) || \
    defined(AOSAR_TEST_RECEIVER_NOTIFY_H)
#error "Public Classic headers must not import application declarations"
#endif /* Application header guards */
#ifdef COM_USER_CBK_HEADER_FILE
#include COM_USER_CBK_HEADER_FILE
#else
#include "receiver_hooks.h"
#endif /* defined(COM_USER_CBK_HEADER_FILE) */
#ifdef COM_USER_HEADER_INCLUDE
#include COM_USER_HEADER_INCLUDE
#else
#include "receiver_notify.h"
#endif /* defined(COM_USER_HEADER_INCLUDE) */

#if defined(COM_USER_HEADER_INCLUDE) && ((COM_DEV_ERROR_DETECT) == STD_ON)
#include "../support/host_det.h"
#endif /* user notifications with DET */

#if (CANSM_TRCV_SUPPORT) == STD_ON
#include "../support/host_pn.h"
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

#include <stdint.h>
#include <stdio.h>

#if !defined(_MSC_VER) && __STDC_VERSION__ != 199901L
#error "Compile the external receiver as C99"
#endif /* !defined(_MSC_VER) && __STDC_VERSION__ != 199901L */

/* The application supplies the two observers until ComM and BswM take over. */
static ComM_ModeType reported_mode;
static CanSM_BswMCurrentStateType reported_state;

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    if (Channel == CANSM_NETWORK_HANDLE) {
        reported_mode = ComMode;
    }
}

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    if (Network == CANSM_NETWORK_HANDLE) {
        reported_state = CurrentState;
    }
}

static boolean request_mode(ComM_ModeType mode,
                            CanSM_BswMCurrentStateType state)
{
    if (CanSM_RequestComMode(CANSM_NETWORK_HANDLE, mode) != E_OK) {
        return FALSE;
    }
    /* The simulated driver confirms both steps in the same tick. */
    CanSM_MainFunction();
    return reported_mode == mode && reported_state == state;
}

static boolean matches(Com_SignalIdType id, unsigned expected)
{
    uint8 value = 0u;

    return Com_ReceiveSignal(id, &value) == E_OK && value == expected;
}

static boolean signals_match(unsigned status, unsigned wheel, unsigned battery)
{
    return matches(ComConf_ComSignal_StatusByte, status) &&
           matches(ComConf_ComSignal_WheelByte, wheel) &&
           matches(ComConf_ComSignal_BatteryByte, battery);
}

#if (AOSAR_TEST_RX_CALLOUT) == STD_ON
/* CAL-02. Only the final C99 application links this hook. The serial
 * consumer expects one FD indication before the first receive tick. */
static unsigned tail_calls;

boolean receiver_filter(PduIdType id, const PduInfoType *pdu)
{
    if (id == ComConf_ComIPdu_FdTailIPdu) {
        /* A permitted call back into Com must resolve at final link.
         * FdTrim is pending, so this write schedules no transmission. */
        const sint8 trim = 0;
        if ((pdu->SduLength != 64u) ||
            (Com_SendSignal(ComConf_ComSignal_FdTrim, &trim) != E_OK)) {
            return FALSE;
        }
        ++tail_calls;
    }
    return TRUE;
}
#endif /* (AOSAR_TEST_RX_CALLOUT) == STD_ON */

/* The serial application counts notifications from startup through the
 * final FD send. Selecting a declaration header never enables a callback. */
static unsigned unexpected_notifications;

#if (AOSAR_HOST_RX_ACK) == STD_ON
static unsigned status_acks;
static unsigned group_acks;

void receiver_rx_ack(CbkHandleIdType handle)
{
    if (handle == 0u) {
        ++status_acks;
    } else if (handle == 0x713u) {
        ++group_acks;
    } else if ((handle != 0x711u) && (handle != 0x712u)) {
        ++unexpected_notifications;
    }
}
#endif /* (AOSAR_HOST_RX_ACK) == STD_ON */

#if (AOSAR_HOST_RX_INV) == STD_ON
static unsigned invalid_status;

void receiver_invalid(CbkHandleIdType handle)
{
    if (handle == 0u) {
        ++invalid_status;
    } else {
        ++unexpected_notifications;
    }
}
#endif /* (AOSAR_HOST_RX_INV) == STD_ON */

#if (AOSAR_HOST_RX_NOTIFICATIONS) == STD_ON
static unsigned tail_timeouts;

void receiver_rx_timeout(CbkHandleIdType handle)
{
    if (handle == 0x703u) {
        ++tail_timeouts;
    } else {
        ++unexpected_notifications;
    }
}
#endif /* (AOSAR_HOST_RX_NOTIFICATIONS) == STD_ON */

int receiver_start(void)
{
#if defined(COM_USER_HEADER_INCLUDE) && ((COM_DEV_ERROR_DETECT) == STD_ON)
    static const Det_HookType hooks[] = { &host_det_print };
    static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    Det_Init(&config);
#else
    Det_Init(NULL_PTR);
#endif /* user notifications with DET */
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    if (Com_GetStatus() != COM_UNINIT) {
        return 1;
    }
    Com_Init(NULL_PTR);
    if (Com_GetStatus() != COM_INIT) {
        return 1;
    }
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    Nm_Init(NULL_PTR);
    CanNm_Init(NULL_PTR);
    OsekNm_Init();

    /* Legacy is the second channel. Both the lookup and OSEK startup
     * must reach it before the first network request. */
    Nm_StateType state;
    Nm_ModeType mode;
    if ((Nm_GetState(NmConf_NmChannelConfig_Legacy, &state, &mode) != E_OK) ||
        (state != NM_STATE_BUS_SLEEP) || (mode != NM_MODE_BUS_SLEEP)) {
        return 1;
    }
    CanSM_MainFunction();
    if (!request_mode(COMM_FULL_COMMUNICATION, CANSM_BSWM_FULL_COMMUNICATION) ||
        !request_mode(COMM_SILENT_COMMUNICATION,
                      CANSM_BSWM_SILENT_COMMUNICATION)) {
        return 1;
    }
#if (CANSM_TRCV_SUPPORT) == STD_ON
    if (!host_pn_available()) {
        return 1;
    }
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    /* Silent still receives FD. A matching Classical ID must stay untouched. */
    const Can_HwType mailbox = { AOSAR_CAN_FD_FLAG | 0x456u, 0u,
                                 CANIF_CONTROLLER_ID };
    uint8 data[64] = { [0] = 0x11u,  [1] = 0xAAu,  [2] = 0x33u,  [24] = 0x04u,
                       [38] = 0xFEu, [39] = 0x01u, [45] = 0x08u, [50] = 0xECu,
                       [56] = 0x11u, [57] = 0x0Fu, [58] = 0xF6u, [62] = 0x34u,
                       [63] = 0x12u };
    const PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    uint8 block[7];
    uint16 count = 0u;
    uint8 tag = 0u;
    uint16 tail = 0u;
    sint16 delta = 0;
    sint32 position = 0;
    uint64 timestamp = 0u;
    boolean ready = FALSE;
    float32 speed = 0.0F;
    CanIf_RxIndication(&mailbox, &pdu);
#if (AOSAR_TEST_RX_CALLOUT) == STD_ON
    if (tail_calls != 1u) {
        return 1;
    }
#endif /* (AOSAR_TEST_RX_CALLOUT) == STD_ON */
    data[50] = 0u;
    data[63] = 0u;
    if (Com_ReceiveSignal(ComConf_ComSignal_FdTailValue, &tail) != E_OK ||
        tail != 0u) {
        return 1;
    }
    Com_MainFunctionRx_Host();
    if (Com_ReceiveSignalGroup(ComConf_ComSignalGroup_FdRecord) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdCount, &count) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdTag, &tag) != E_OK ||
        count != 0xAA1u || tag != 0x33u) {
        return 1;
    }
    if (Com_ReceiveSignal(ComConf_ComSignal_FdTailValue, &tail) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdDelta, &delta) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdPosition, &position) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdTime, &timestamp) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdReady, &ready) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdSpeed, &speed) != E_OK ||
        Com_ReceiveSignal(ComConf_ComSignal_FdBlock, block) != E_OK ||
        block[0] != 0xECu || block[1] != 0u || block[6] != 0x11u ||
        speed != 1.5F || !ready || timestamp != (UINT64_C(1) << 63u) ||
        position != INT32_MIN || delta != -3 || tail != 0x1234u ||
        !signals_match(0u, 0u, 0x42u)) {
        fputs("Unexpected initial signal values\n", stderr);
        return 1;
    }
    const Can_HwType stream = { AOSAR_CAN_FD_FLAG | 0x423u, 0u,
                                CANIF_CONTROLLER_ID };
    uint8 bytes[] = { 0x80u, 0x11u, 0u };
    const PduInfoType packet = { bytes, NULL_PTR, sizeof(bytes) };
    CanIf_RxIndication(&stream, &packet);
    Com_MainFunctionRx_Host();

    /* The required length exceeds the first buffer's capacity.
     * Retry with the actual size of the larger buffer. */
    uint8 small[1] = { 0xA5u };
    uint32 size = sizeof(small);
    if (Com_ReceiveDynSignal(ComConf_ComSignal_FdStream, small, &size) !=
            E_NOT_OK ||
        size != 2u || small[0] != 0xA5u) {
        return 1;
    }
    size = sizeof(block);
    if (Com_ReceiveDynSignal(ComConf_ComSignal_FdStream, block, &size) !=
            E_OK ||
        size != 2u || block[0] != 0x11u || block[1] != 0u) {
        return 1;
    }
#if (AOSAR_HOST_RX_ACK) == STD_ON
    if ((group_acks != 1u) || (status_acks != 0u)) {
        return 1;
    }
#endif /* (AOSAR_HOST_RX_ACK) == STD_ON */
    return 0;
}

int receiver_check(unsigned id, unsigned length, unsigned status,
                   unsigned wheel, unsigned battery)
{
    const Can_HwType mailbox = { id, 0u, CANIF_CONTROLLER_ID };
    uint8 data[] = { 0x5Au, 0x3Cu, 0xA5u, 0x11u };
    const PduInfoType pdu = { data, NULL_PTR, length };

    if (length > sizeof(data)) {
        return 1;
    }
    CanIf_RxIndication(&mailbox, &pdu);
    Com_MainFunctionRx_Host();
    if (!signals_match(status, wheel, battery)) {
        fprintf(stderr, "Unexpected signal values after CAN ID 0x%03X\n", id);
        return 1;
    }
#if (AOSAR_HOST_RX_INV) == STD_ON
    /* The invalid status byte reports handle zero without replacing the
     * last good value or issuing a second success notification. */
    if ((id == 0x123u) && (length == sizeof(data))) {
        data[0] = 0xFFu;
        CanIf_RxIndication(&mailbox, &pdu);
        Com_MainFunctionRx_Host();
        if ((invalid_status != 1u) ||
            !matches(ComConf_ComSignal_StatusByte, status)) {
            return 1;
        }
    }
#endif /* (AOSAR_HOST_RX_INV) == STD_ON */
#if (AOSAR_HOST_RX_ACK) == STD_ON
    if ((id == 0x123u) && (length == sizeof(data)) && (status_acks != 1u)) {
        return 1;
    }
#endif /* (AOSAR_HOST_RX_ACK) == STD_ON */
    return 0;
}

#if ((AOSAR_HOST_TX_ACK) == STD_ON) || ((AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON)
void receiver_unexpected(CbkHandleIdType handle)
{
    (void)handle;
    ++unexpected_notifications;
}
#endif /* Tx acknowledgement or timeout notifications */

#if (AOSAR_HOST_TX_ACK) == STD_ON
/* The C99 caller supplies separate functions even without stop bindings. */
static unsigned fd_byte_acks;
static unsigned record_acks;
static unsigned page_acks;

void receiver_fd_ack(CbkHandleIdType handle)
{
    if (handle == 0x412u) {
        ++fd_byte_acks;
    } else if (handle == 0x413u) {
        ++record_acks;
    } else if (handle == 0x414u) {
        ++page_acks;
    } else {
        ++unexpected_notifications;
    }
}
#endif /* (AOSAR_HOST_TX_ACK) == STD_ON */

/* Use the requested host profile so a missing table cannot skip the test. */
#if (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON
static unsigned timeouts;

void receiver_timeout(CbkHandleIdType handle)
{
    const uint8 last = 0xA5u;

    ++timeouts;
    if (handle == 0x412u) {
        (void)Com_SendSignal(ComConf_ComSignal_FdByte, &last);
    }
}
#endif /* (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON */

#if (AOSAR_TEST_TX_CALLOUT) == STD_ON
/* The C99 application must see the serialized FdPage at the local handle.
 * Only the outgoing copy of byte zero carries this marker. */
boolean receiver_mark_page(PduIdType id, PduInfoType *pdu)
{
    if (id == ComConf_ComIPdu_FdPageTx) {
        if ((pdu->SduLength != 64u) || (pdu->SduDataPtr[2] != 0x12u)) {
            return FALSE;
        }
        pdu->SduDataPtr[0] = 0x56u;
    }
    return TRUE;
}
#endif /* (AOSAR_TEST_TX_CALLOUT) == STD_ON */

int receiver_send_fd(void)
{
    const sint8 trim = -1;
    const uint32 ticks = 0x80000000u;
    const sint64 balance = INT64_MIN;
    const boolean ready = TRUE;
    const float64 distance = -2.5;
    const uint8 expected[62] = { [0] = 1u,    [2] = 0x33u,  [3] = 0x0Cu,
                                 [5] = 0x40u, [26] = 0x08u, [44] = 0x04u,
                                 [50] = 1u,   [56] = 0xFFu, [58] = 0x02u };
    const uint8 last = 0xA5u;
    Aosar_HostCanFrameType frame;

    if (Com_SendSignal(ComConf_ComSignal_FdTagTx, &expected[2]) != E_OK ||
        Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx) != E_OK) {
        return 1;
    }
    if (Com_SendSignal(ComConf_ComSignal_FdTrim, &trim) != E_OK ||
        Com_SendSignal(ComConf_ComSignal_FdTicksTx, &ticks) != E_OK ||
        Com_SendSignal(ComConf_ComSignal_FdBalanceTx, &balance) != E_OK ||
        Com_SendSignal(ComConf_ComSignal_FdReadyTx, &ready) != E_OK ||
        Com_SendSignal(ComConf_ComSignal_FdBlockTx, &expected[50]) != E_OK ||
        Com_SendSignal(ComConf_ComSignal_FdDistanceTx, &distance) != E_OK) {
        return 1;
    }

#if (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON
    /* The offline write expires at T5. Only the C99 callback can queue
     * the replacement frame that reaches the driver at T6. */
    const uint8 first = 0x11u;
    if (Com_SendSignal(ComConf_ComSignal_FdByte, &first) != E_OK) {
        return 1;
    }
    for (unsigned i = 0u; i < 6u; ++i) {
        Com_MainFunctionTx_Host();
    }
    if (timeouts != 1u || Aosar_HostCanComplete(&frame)) {
        return 1;
    }
#else
    if (Com_SendSignal(ComConf_ComSignal_FdByte, &last) != E_OK) {
        return 1;
    }
#endif /* (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON */
    if (!request_mode(COMM_FULL_COMMUNICATION, CANSM_BSWM_FULL_COMMUNICATION)) {
        return 1;
    }
    Com_MainFunctionTx_Host();
#if (AOSAR_HOST_TX_ACK) == STD_ON
    if (fd_byte_acks != 0u || record_acks != 0u || page_acks != 0u) {
        return 1;
    }
#endif /* (AOSAR_HOST_TX_ACK) == STD_ON */
    if (!Aosar_HostCanComplete(&frame) ||
        frame.CanId != (AOSAR_CAN_FD_FLAG | 0x422u) || frame.Length != 64u ||
        frame.Data[62] != 0xFFu || frame.Data[63] != last) {
        return 1;
    }
    for (unsigned i = 0u; i < sizeof(expected); ++i) {
        if (frame.Data[i] != expected[i]) {
            return 1;
        }
    }
    if (Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, expected, 11u) !=
        E_OK) {
        return 1;
    }
    Com_MainFunctionTx_Host();
    if (!Aosar_HostCanComplete(&frame) ||
        frame.CanId != (AOSAR_CAN_FD_FLAG | 0x423u) || frame.Length != 12u ||
        frame.Data[0] != 0x80u || frame.Data[4] != expected[3]) {
        return 1;
    }
    uint8 page[COM_FD_PAGE_LENGTH];
    if (Com_ReceiveSignalGroupArray(ComConf_ComSignalGroup_FdPage, page) !=
            E_OK ||
        page[0] != 0x12u || page[1] != 0x34u) {
        return 1;
    }
    if (Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, page) !=
        E_OK) {
        return 1;
    }
    Com_MainFunctionTx_Host();
    if (!Aosar_HostCanComplete(&frame) ||
        frame.CanId != (AOSAR_CAN_FD_FLAG | 0x424u) || frame.Length != 64u ||
        frame.Data[2] != 0x12u || frame.Data[3] != 0x34u) {
        return 1;
    }
#if (AOSAR_HOST_TX_ACK) == STD_ON
    if (fd_byte_acks != 1u || record_acks != 1u || page_acks != 1u) {
        return 1;
    }
#endif /* (AOSAR_HOST_TX_ACK) == STD_ON */
#if (AOSAR_HOST_RX_ACK) == STD_ON
    if ((status_acks != 1u) || (group_acks != 1u)) {
        return 1;
    }
#endif /* (AOSAR_HOST_RX_ACK) == STD_ON */
#if (AOSAR_HOST_RX_INV) == STD_ON
    if (invalid_status != 1u) {
        return 1;
    }
#endif /* (AOSAR_HOST_RX_INV) == STD_ON */
#if (AOSAR_HOST_RX_NOTIFICATIONS) == STD_ON
    if (tail_timeouts != 2u) {
        return 1;
    }
#endif /* (AOSAR_HOST_RX_NOTIFICATIONS) == STD_ON */
    if (unexpected_notifications != 0u) {
        return 1;
    }
#if (AOSAR_TEST_TX_CALLOUT) == STD_ON
    if (frame.Data[0] != 0x56u) {
        return 1;
    }
#endif /* (AOSAR_TEST_TX_CALLOUT) == STD_ON */
    return 0;
}
