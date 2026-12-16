/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf.c
 * @brief Manage the CAN channel and filter received Classical CAN frames.
 */

#include "CanIf.h"
#include "CanIf_Cfg.h"
#include CANIF_CTRL_MODE_HEADER /* IWYU pragma: keep */
#include "CanIf_Internal.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "LSduR_Cfg.h"

#include "Can.h"
#if CANIF_SET_BAUDRATE_API == STD_ON
#include "Can_Cfg.h"
#endif /* CANIF_SET_BAUDRATE_API == STD_ON */
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#include "Det.h"
#include "LSduR_CanIf.h"

/** @name Service IDs used in CanIf development and runtime reports
 * @{ */
#define CANIF_SID_INIT                0x01u
#define CANIF_SID_DEINIT              0x02u
#define CANIF_SID_SET_CONTROLLER_MODE 0x03u
#define CANIF_SID_GET_CONTROLLER_MODE 0x04u
#define CANIF_SID_SET_BAUDRATE        0x27u
#define CANIF_SID_SET_PDU_MODE        0x09u
#define CANIF_SID_GET_PDU_MODE        0x0Au
#define CANIF_SID_RX_INDICATION       0x14u
#define CANIF_SID_BUS_OFF             0x16u
#define CANIF_SID_CONTROLLER_MODE     0x17u
#define CANIF_SID_GET_TX_CONFIRMATION 0x19u
/** @} */

/* Extended and FD flags in Can_IdType. */
#define CANIF_FORMAT_MASK 0xC0000000u

/* The host serializes controller changes with requests and callbacks. */
#define CANIF_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanIf_MemMap.h" /* IWYU pragma: keep */

CanIf_ChannelType CanIf_Channel;

#define CANIF_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanIf_MemMap.h" /* IWYU pragma: keep */

#define CANIF_START_SEC_CODE
#include "CanIf_MemMap.h" /* IWYU pragma: keep */

static boolean CanIf_ValidateConfig(void)
{
    if (CanIf_RxPduCount != CANIF_RX_PDU_COUNT) {
        return FALSE;
    }

    for (uint32 rxId = 0u; rxId < CanIf_RxPduCount; ++rxId) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[rxId];

        if (!CanIf_IsValidRxFilter(filter) ||
            filter->LSduRId >= LSDUR_RX_ROUTE_COUNT + LSDUR_NM_ROUTE_COUNT ||
            CanIf_FirstRxConflict(rxId) != rxId) {
            return FALSE;
        }
    }
#if CANIF_TX_PDU_COUNT > 0u
    for (uint32 id = 0u; id < CANIF_TX_PDU_COUNT; ++id) {
        const CanIf_TxPduConfigType *frame = &CanIf_TxPdus[id];

        if (!CanIf_IsValidTxPdu(frame) ||
            frame->ConfirmationId >=
                LSDUR_TX_ROUTE_COUNT + LSDUR_NM_ROUTE_COUNT) {
            return FALSE;
        }
    }
#endif /* CANIF_TX_PDU_COUNT > 0u */
    return TRUE;
}

static void CanIf_ResetChannel(void)
{
    /* Start offline with no outstanding writes (SWS_CANIF_00864). */
    CanIf_Channel = (CanIf_ChannelType){ .ControllerMode = CAN_CS_UNINIT,
                                         .PduMode = CANIF_OFFLINE };
}

#if CANIF_TX_PDU_COUNT > 0u
void CanIf_FinishTx(PduIdType id, Std_ReturnType result)
{
    const CanIf_TxNotifyType notify = CanIf_Channel.Pending[id];

    /* Suppress ordinary confirmations when offline (SWS_CANIF_00489).
     * Stop notifications still close every pending request. */
    if (!notify) {
        return;
    }
    CanIf_Channel.Pending[id] = 0;
#if CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON
    /* Track the hardware confirmation even if PDU mode suppresses the
     * upper callback. Ignore unmatched and failed writes (SWS_CANIF_00740). */
    if (result == E_OK && CanIf_Channel.ControllerMode == CAN_CS_STARTED) {
        CanIf_Channel.TxConfirmation = CANIF_TX_RX_NOTIFICATION;
    }
#endif /* CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON */
    if (result == E_NOT_OK || CanIf_TxEnabled(CanIf_Channel.PduMode)) {
        notify(CanIf_TxPdus[id].ConfirmationId, result);
    }
}
#endif /* CANIF_TX_PDU_COUNT > 0u */

void CanIf_Init(const CanIf_ConfigType *ConfigPtr)
{
    CanIf_ResetChannel();
    if (ConfigPtr != NULL_PTR || !CanIf_ValidateConfig()) {
        CANIF_REPORT(CANIF_SID_INIT, CANIF_E_INIT_FAILED);
        return;
    }

    CanIf_Channel.Initialized = TRUE;
}

void CanIf_DeInit(void)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_REPORT(CANIF_SID_DEINIT, CANIF_E_UNINIT);
        return;
    }

    CanIf_ResetChannel();
}

static boolean CanIf_CheckController(uint8 controllerId, uint8 serviceId)
{
#if CANIF_DEV_ERROR_DETECT != STD_ON
    (void)serviceId;
#endif /* CANIF_DEV_ERROR_DETECT != STD_ON */
    if (!CanIf_Channel.Initialized) {
        CANIF_REPORT(serviceId, CANIF_E_UNINIT);
        return FALSE;
    }
    if (controllerId != CANIF_CONTROLLER_ID) {
        CANIF_REPORT(serviceId, CANIF_E_PARAM_CONTROLLERID);
        return FALSE;
    }
    return TRUE;
}

#if CANIF_SET_BAUDRATE_API == STD_ON
_Static_assert(CAN_SET_BAUDRATE_API == STD_ON,
               "CanIf baud rate selection requires Can_SetBaudrate");

Std_ReturnType CanIf_SetBaudrate(uint8 ControllerId, uint16 BaudRateConfigID)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_SET_BAUDRATE)) {
        return E_NOT_OK;
    }
    return Can_SetBaudrate(ControllerId, BaudRateConfigID);
}
#endif /* CANIF_SET_BAUDRATE_API == STD_ON */

static boolean CanIf_IsControllerMode(Can_ControllerStateType mode)
{
    return mode == CAN_CS_STARTED || mode == CAN_CS_STOPPED ||
           mode == CAN_CS_SLEEP;
}

Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerStateType ControllerMode)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_SET_CONTROLLER_MODE)) {
        return E_NOT_OK;
    }
    if (!CanIf_IsControllerMode(ControllerMode)) {
        CANIF_REPORT(CANIF_SID_SET_CONTROLLER_MODE, CANIF_E_PARAM_CTRLMODE);
        return E_NOT_OK;
    }

    /* The driver may indicate the transition inline. Only an indication
     * or bus-off changes the controller state (SWS_CANIF_00308). */
    const CanIf_PduModeType previous = CanIf_Channel.PduMode;

    if (ControllerMode == CAN_CS_SLEEP) {
        CanIf_Channel.PduMode = CANIF_OFFLINE;
    } else if (ControllerMode == CAN_CS_STOPPED) {
        CanIf_Channel.PduMode = CANIF_TX_OFFLINE;
    }
    if (Can_SetControllerMode(ControllerId, ControllerMode) != E_OK) {
        CanIf_Channel.PduMode = previous;
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType
CanIf_GetControllerMode(uint8 ControllerId,
                        Can_ControllerStateType *ControllerModePtr)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_GET_CONTROLLER_MODE)) {
        return E_NOT_OK;
    }
    if (ControllerModePtr == NULL_PTR) {
        CANIF_REPORT(CANIF_SID_GET_CONTROLLER_MODE, CANIF_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return Can_GetControllerMode(ControllerId, ControllerModePtr);
}

static void CanIf_HandleStop(void)
{
    /* Block new writes and invalidate history before any upper callback
     * can observe the stop (SWS_CANIF_00739). */
    CanIf_Channel.ControllerMode = CAN_CS_STOPPED;
    /* An unsolicited wake-up indication alone must not enable reception. */
    if (CanIf_TxEnabled(CanIf_Channel.PduMode)) {
        CanIf_Channel.PduMode = CANIF_TX_OFFLINE;
    }
#if CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON
    CanIf_Channel.TxConfirmation = CANIF_NO_NOTIFICATION;
#endif /* CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON */
#if CANIF_TX_PDU_COUNT > 0u
    for (uint32 id = 0u; id < CANIF_TX_PDU_COUNT; ++id) {
        CanIf_FinishTx((PduIdType)id, E_NOT_OK);
    }
#endif /* CANIF_TX_PDU_COUNT > 0u */
}

void CanIf_ControllerBusOff(uint8 ControllerId)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_BUS_OFF)) {
        return;
    }
    CanIf_Channel.PduMode = CANIF_TX_OFFLINE;
    CanIf_HandleStop();
    CANIF_DISPATCH_USER_CTRL_BUS_OFF_NAME(ControllerId);
}

void CanIf_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_CONTROLLER_MODE)) {
        return;
    }
    if (!CanIf_IsControllerMode(ControllerMode)) {
        CANIF_REPORT(CANIF_SID_CONTROLLER_MODE, CANIF_E_PARAM_CTRLMODE);
        return;
    }

    if (ControllerMode == CAN_CS_STOPPED) {
        CanIf_HandleStop();
    } else {
        CanIf_Channel.ControllerMode = ControllerMode;
        if (ControllerMode == CAN_CS_SLEEP) {
            CanIf_Channel.PduMode = CANIF_OFFLINE;
        }
    }

    CANIF_DISPATCH_USER_CTRL_MODE_INDICATION_NAME(ControllerId, ControllerMode);
}

#if CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON
CanIf_NotifStatusType CanIf_GetTxConfirmationState(uint8 ControllerId)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_GET_TX_CONFIRMATION)) {
        return CANIF_NO_NOTIFICATION;
    }
    return CanIf_Channel.TxConfirmation;
}
#endif /* CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON */

Std_ReturnType CanIf_GetPduMode(uint8 ControllerId,
                                CanIf_PduModeType *PduModePtr)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_GET_PDU_MODE)) {
        return E_NOT_OK;
    }
    if (PduModePtr == NULL_PTR) {
        CANIF_REPORT(CANIF_SID_GET_PDU_MODE, CANIF_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *PduModePtr = CanIf_Channel.PduMode;
    return E_OK;
}

Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest)
{
    if (!CanIf_CheckController(ControllerId, CANIF_SID_SET_PDU_MODE)) {
        return E_NOT_OK;
    }
    if (PduModeRequest != CANIF_OFFLINE && PduModeRequest != CANIF_TX_OFFLINE &&
        !CanIf_TxEnabled(PduModeRequest)) {
        CANIF_REPORT(CANIF_SID_SET_PDU_MODE, CANIF_E_PARAM_PDU_MODE);
        return E_NOT_OK;
    }
    /* Only a started controller accepts PDU mode changes (SWS_CANIF_00874). */
    if (CanIf_Channel.ControllerMode != CAN_CS_STARTED) {
        return E_NOT_OK;
    }

    CanIf_Channel.PduMode = PduModeRequest;
    return E_OK;
}

void CanIf_RxIndication(const Can_HwType *Mailbox,
                        const PduInfoType *PduInfoPtr)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_REPORT(CANIF_SID_RX_INDICATION, CANIF_E_UNINIT);
        return;
    }
    if (Mailbox == NULL_PTR || PduInfoPtr == NULL_PTR ||
        PduInfoPtr->SduDataPtr == NULL_PTR) {
        CANIF_REPORT(CANIF_SID_RX_INDICATION, CANIF_E_PARAM_POINTER);
        return;
    }
    if (Mailbox->ControllerId != CANIF_CONTROLLER_ID) {
        CANIF_REPORT(CANIF_SID_RX_INDICATION, CANIF_E_PARAM_CONTROLLERID);
        return;
    }
    /* Invalid HRHs have a development diagnostic (SWS_CANIF_00416).
     * A valid HRH without a matching filter is a normal miss. */
    if (Mailbox->Hoh >= CANIF_HRH_COUNT) {
        CANIF_REPORT(CANIF_SID_RX_INDICATION, CANIF_E_PARAM_HOH);
        return;
    }

    /* Never match an extended or FD identifier by its low eleven bits. */
    if ((Mailbox->CanId & CANIF_FORMAT_MASK) != 0u) {
        return;
    }
    if (Mailbox->CanId > AOSAR_CAN_STANDARD_ID_MAX) {
        CANIF_REPORT(CANIF_SID_RX_INDICATION, CANIF_E_PARAM_CANID);
        return;
    }
    if (CanIf_Channel.ControllerMode != CAN_CS_STARTED ||
        CanIf_Channel.PduMode == CANIF_OFFLINE) {
        return;
    }

    for (uint32 rxId = 0u; rxId < CanIf_RxPduCount; ++rxId) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[rxId];

        if (filter->Hrh != Mailbox->Hoh || filter->CanId != Mailbox->CanId) {
            continue;
        }

        /* MinLength is a lower bound (SWS_CANIF_00026). The upper bound
         * comes from the host selection of Classical CAN. */
        if (PduInfoPtr->SduLength < filter->MinLength ||
            PduInfoPtr->SduLength > AOSAR_CAN_CLASSIC_MAX_LEN) {
            /* A failed length check is a runtime error even with
             * development detection disabled (SWS_CANIF_00168). */
            (void)Det_ReportRuntimeError(CANIF_MODULE_ID, 0u,
                                         CANIF_SID_RX_INDICATION,
                                         CANIF_E_INVALID_DATA_LENGTH);
            return;
        }

        /* Forward the received length even when it exceeds the minimum
         * (SWS_CANIF_00829). */
        LSduR_CanIfRxIndication(filter->LSduRId, PduInfoPtr);
        return;
    }
}

#define CANIF_STOP_SEC_CODE
#include "CanIf_MemMap.h" /* IWYU pragma: keep */
