/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file CanIf.c
 * @brief Manage the CAN channel and filter Classical CAN and CAN FD frames.
 */

#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include CANIF_CTRL_MODE_HEADER /* IWYU pragma: keep */
#include "CanIf_Internal.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"

#include "Can.h"
#if (CANIF_SET_BAUDRATE_API) == STD_ON
#include "Can_Cfg.h"
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#if (CANIF_META_DATA_SUPPORT) == STD_ON
#include "Platform_Types.h"
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
#include "Std_Types.h"

#include "Det.h"
#include "LSduR_CanIf.h"

#include <stddef.h>

/** @name Service IDs used in CanIf development and runtime reports
 * @{ */
#define CANIF_SID_RX_INDICATION 0x14u
#if (CANIF_DEV_ERROR_DETECT) == STD_ON
#define CANIF_SID_INIT                0x01u
#define CANIF_SID_DEINIT              0x02u
#define CANIF_SID_SET_CONTROLLER_MODE 0x03u
#define CANIF_SID_GET_CONTROLLER_MODE 0x04u
#define CANIF_SID_SET_PDU_MODE        0x09u
#define CANIF_SID_GET_PDU_MODE        0x0Au
#define CANIF_SID_BUS_OFF             0x16u
#define CANIF_SID_CONTROLLER_MODE     0x17u
#if (CANIF_SET_BAUDRATE_API) == STD_ON
#define CANIF_SID_SET_BAUDRATE 0x27u
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
#define CANIF_SID_GET_TX_CONFIRMATION 0x19u
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
#endif /* (CANIF_DEV_ERROR_DETECT) == STD_ON */
/** @} */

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
    if (CanIf_RxPduCount != (CANIF_RX_PDU_COUNT)) {
        return FALSE;
    }

    for (uint32 rxId = 0u; rxId < CanIf_RxPduCount; ++rxId) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[rxId];

        if (!CanIf_IsValidRxFilter(filter) ||
            (filter->LSduRId >=
             ((LSDUR_RX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT) +
              (LSDUR_TP_RX_ROUTE_COUNT))) ||
            (CanIf_FirstRxConflict(rxId) != rxId)) {
            return FALSE;
        }
    }
#if (CANIF_TX_PDU_COUNT) > 0u
    for (uint32 id = 0u; id < (CANIF_TX_PDU_COUNT); ++id) {
        const CanIf_TxPduConfigType *frame = &CanIf_TxPdus[id];

        if (!CanIf_IsValidTxPdu(frame) ||
            (frame->ConfirmationId >=
             ((LSDUR_TX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT) +
              (LSDUR_TP_TX_ROUTE_COUNT)))) {
            return FALSE;
        }
    }
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
    return TRUE;
}

static void CanIf_ResetChannel(void)
{
    /* Start offline with no outstanding writes (SWS_CANIF_00864). */
    CanIf_Channel = (CanIf_ChannelType){ .ControllerMode = CAN_CS_UNINIT,
                                         .PduMode = CANIF_OFFLINE };
}

#if (CANIF_TX_PDU_COUNT) > 0u
void CanIf_FinishTx(PduIdType id, Std_ReturnType result)
{
    const CanIf_TxNotifyType notify = CanIf_Channel.Pending[id];

    /* Suppress ordinary confirmations when offline (SWS_CANIF_00489).
     * Stop notifications still close every pending request. */
    if (notify == NULL) {
        return;
    }
    CanIf_Channel.Pending[id] = NULL;
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    /* Track the hardware confirmation even if PDU mode suppresses the
     * upper callback. Ignore unmatched and failed writes (SWS_CANIF_00740). */
    if ((result == E_OK) && (CanIf_Channel.ControllerMode == CAN_CS_STARTED)) {
        CanIf_Channel.TxConfirmation = CANIF_TX_RX_NOTIFICATION;
    }
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    if ((result == E_NOT_OK) || CanIf_TxEnabled(CanIf_Channel.PduMode)) {
        notify(CanIf_TxPdus[id].ConfirmationId, result);
    }
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

void CanIf_Init(const CanIf_ConfigType *ConfigPtr)
{
    CanIf_ResetChannel();
    if ((ConfigPtr != NULL_PTR) || !CanIf_ValidateConfig()) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_INIT, CANIF_E_INIT_FAILED);
    }

    CanIf_Channel.Initialized = TRUE;
}

void CanIf_DeInit(void)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_DEINIT, CANIF_E_UNINIT);
    }

    CanIf_ResetChannel();
}

/* Return the first development error, or zero for a valid controller. */
static uint8 CanIf_ControllerError(uint8 controllerId)
{
    if (!CanIf_Channel.Initialized) {
        return CANIF_E_UNINIT;
    }
    if (controllerId != (CANIF_CONTROLLER_ID)) {
        return CANIF_E_PARAM_CONTROLLERID;
    }
    return 0u;
}

#if (CANIF_SET_BAUDRATE_API) == STD_ON
_Static_assert((CAN_SET_BAUDRATE_API) == STD_ON,
               "CanIf baud rate selection requires Can_SetBaudrate");

Std_ReturnType CanIf_SetBaudrate(uint8 ControllerId, uint16 BaudRateConfigID)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN(CANIF_SID_SET_BAUDRATE, error, E_NOT_OK);
    }
    return Can_SetBaudrate(ControllerId, BaudRateConfigID);
}
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */

static boolean CanIf_IsControllerMode(Can_ControllerStateType mode)
{
    return (mode == CAN_CS_STARTED) || (mode == CAN_CS_STOPPED) ||
           (mode == CAN_CS_SLEEP);
}

Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerStateType ControllerMode)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN(CANIF_SID_SET_CONTROLLER_MODE, error, E_NOT_OK);
    }
    if (!CanIf_IsControllerMode(ControllerMode)) {
        CANIF_STOP_OR_RETURN(CANIF_SID_SET_CONTROLLER_MODE,
                             CANIF_E_PARAM_CTRLMODE, E_NOT_OK);
    }

    /* The driver may indicate the transition inline. Only an indication
     * or bus-off changes the controller state (SWS_CANIF_00308). */
    const CanIf_PduModeType previous = CanIf_Channel.PduMode;

    if (ControllerMode == CAN_CS_SLEEP) {
        CanIf_Channel.PduMode = CANIF_OFFLINE;
    } else if (ControllerMode == CAN_CS_STOPPED) {
        CanIf_Channel.PduMode = CANIF_TX_OFFLINE;
    } else {
        /* A start request preserves the current PDU mode. */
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
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN(CANIF_SID_GET_CONTROLLER_MODE, error, E_NOT_OK);
    }
    if (ControllerModePtr == NULL_PTR) {
        CANIF_STOP_OR_RETURN(CANIF_SID_GET_CONTROLLER_MODE,
                             CANIF_E_PARAM_POINTER, E_NOT_OK);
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
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    CanIf_Channel.TxConfirmation = CANIF_NO_NOTIFICATION;
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
#if (CANIF_TX_PDU_COUNT) > 0u
    for (uint32 id = 0u; id < (CANIF_TX_PDU_COUNT); ++id) {
        CanIf_FinishTx((PduIdType)id, E_NOT_OK);
    }
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
}

void CanIf_ControllerBusOff(uint8 ControllerId)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_BUS_OFF, error);
    }
    CanIf_Channel.PduMode = CANIF_TX_OFFLINE;
    CanIf_HandleStop();
    CANIF_DISPATCH_USER_CTRL_BUS_OFF_NAME(ControllerId);
}

void CanIf_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_CONTROLLER_MODE, error);
    }
    if (!CanIf_IsControllerMode(ControllerMode)) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_CONTROLLER_MODE,
                                  CANIF_E_PARAM_CTRLMODE);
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

#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
CanIf_NotifStatusType CanIf_GetTxConfirmationState(uint8 ControllerId)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        /* Polling requires a notification enum on rejection. */
#if (CANIF_DEV_ERROR_DETECT) == STD_ON
        (void)Det_ReportError(CANIF_MODULE_ID, 0u,
                              CANIF_SID_GET_TX_CONFIRMATION, error);
#else
        return CANIF_NO_NOTIFICATION;
#endif /* (CANIF_DEV_ERROR_DETECT) == STD_ON */
    }
    return CanIf_Channel.TxConfirmation;
}
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */

Std_ReturnType CanIf_GetPduMode(uint8 ControllerId,
                                CanIf_PduModeType *PduModePtr)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN(CANIF_SID_GET_PDU_MODE, error, E_NOT_OK);
    }
    if (PduModePtr == NULL_PTR) {
        CANIF_STOP_OR_RETURN(CANIF_SID_GET_PDU_MODE, CANIF_E_PARAM_POINTER,
                             E_NOT_OK);
    }
    *PduModePtr = CanIf_Channel.PduMode;
    return E_OK;
}

Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest)
{
    const uint8 error = CanIf_ControllerError(ControllerId);
    if (error != 0u) {
        CANIF_STOP_OR_RETURN(CANIF_SID_SET_PDU_MODE, error, E_NOT_OK);
    }
    if ((PduModeRequest != CANIF_OFFLINE) &&
        (PduModeRequest != CANIF_TX_OFFLINE) &&
        !CanIf_TxEnabled(PduModeRequest)) {
        CANIF_STOP_OR_RETURN(CANIF_SID_SET_PDU_MODE, CANIF_E_PARAM_PDU_MODE,
                             E_NOT_OK);
    }
    /* Only a started controller accepts PDU mode changes (SWS_CANIF_00874). */
    if (CanIf_Channel.ControllerMode != CAN_CS_STARTED) {
        return E_NOT_OK;
    }

    CanIf_Channel.PduMode = PduModeRequest;
    return E_OK;
}

/* Each unconstrained bit doubles the set of accepted identifiers. */
static uint32 CanIf_CountCombinations(Can_IdType bits)
{
    Can_IdType remainingBits = bits;
    uint32 count = 1u;
    while (remainingBits != 0u) {
        remainingBits &= remainingBits - 1u;
        count *= 2u;
    }
    return count;
}

/* Count legal wire IDs only. A mask may span both identifier widths. */
static uint32 CanIf_MaskSize(Can_IdType base, Can_IdType mask)
{
    const Can_IdType fixed = base & mask;
    uint32 size = 0u;

    if ((fixed & ~(AOSAR_CAN_STANDARD_ID_MAX | AOSAR_CAN_FD_FLAG)) == 0u) {
        size = CanIf_CountCombinations(AOSAR_CAN_STANDARD_ID_MAX & ~mask);
    }
    if (((mask & AOSAR_CAN_EXTENDED_FLAG) == 0u) ||
        ((fixed & AOSAR_CAN_EXTENDED_FLAG) != 0u)) {
        size += CanIf_CountCombinations(AOSAR_CAN_EXTENDED_ID_MAX & ~mask);
    }
    return ((mask & AOSAR_CAN_FD_FLAG) == 0u) ? (2u * size) : size;
}

/* SWS_CANIF_00852 gives exact IDs precedence over the smallest matching
 * range. Equal sizes keep the lower receive handle. */
static const CanIf_RxPduConfigType *CanIf_FindRxPdu(const Can_HwType *mailbox)
{
    const CanIf_RxPduConfigType *best = NULL_PTR;
    const Can_IdType id = mailbox->CanId;
    uint32 bestSize = 0u;

    for (uint32 i = 0u; i < CanIf_RxPduCount; ++i) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[i];
        if (filter->Hrh != mailbox->Hoh) {
            continue;
        }

        const Can_IdType base = filter->CanId;
        const Can_IdType bound = filter->MaskOrUpper;
        uint32 size;
        if (filter->Match == CANIF_RX_EXACT) {
            if (id == base) {
                return filter;
            }
            continue;
        }
        if (filter->Match == CANIF_RX_MASK) {
            /* Apply the mask to both IDs (SWS_CANIF_00877). */
            if (((id ^ base) & bound) != 0u) {
                continue;
            }
            size = CanIf_MaskSize(base, bound);
        } else {
            const Can_IdType upper =
                (base & ~AOSAR_CAN_EXTENDED_ID_MAX) | bound;
            if ((id < base) || (id > upper)) {
                continue;
            }
            size = upper - base + 1u;
        }
        if ((best == NULL_PTR) || (size < bestSize)) {
            best = filter;
            bestSize = size;
        }
    }
    return best;
}

/**
 * @brief Filter a frame after checking the controller and HRH.
 * @param[in] mailbox Validated hardware context borrowed for this call.
 * @param[in] pdu Non-null frame with a non-null borrowed payload.
 */
static void CanIf_FilterRxFrame(const Can_HwType *mailbox,
                                const PduInfoType *pdu)
{
    const uint8 limit = CanIf_FrameLengthLimit(mailbox->CanId);
    if (limit == 0u) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_RX_INDICATION, CANIF_E_PARAM_CANID);
    }
    if ((CanIf_Channel.ControllerMode != CAN_CS_STARTED) ||
        (CanIf_Channel.PduMode == CANIF_OFFLINE)) {
        return;
    }

    const CanIf_RxPduConfigType *filter = CanIf_FindRxPdu(mailbox);
    if (filter == NULL_PTR) {
        return;
    }

    /* MinLength is a lower bound (SWS_CANIF_00026). */
    if ((pdu->SduLength < filter->MinLength) || (pdu->SduLength > limit)) {
        /* A failed length check is a runtime error even with
         * development detection disabled (SWS_CANIF_00168). */
        (void)Det_ReportRuntimeError(CANIF_MODULE_ID, 0u,
                                     CANIF_SID_RX_INDICATION,
                                     CANIF_E_INVALID_DATA_LENGTH);
        return;
    }

    /* Forward the received length even when it exceeds the minimum
     * (SWS_CANIF_00829). */
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (filter->UseCanId32) {
        /* The synchronous route borrows the actual ID, including IDE and FDF,
         * until Com copies it (SWS_CANIF_00848, SWS_COMTYPE_00011). */
        uint8 bytes[4];
        for (uint32 i = 0u; i < 4u; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
            bytes[i] = (uint8)(mailbox->CanId >> (8u * i));
#else
            bytes[3u - i] = (uint8)(mailbox->CanId >> (8u * i));
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
        }
        const PduInfoType routed = { .SduDataPtr = pdu->SduDataPtr,
                                     .MetaDataPtr = bytes,
                                     .SduLength = pdu->SduLength };
        LSduR_CanIfRxIndication(filter->LSduRId, &routed);
        return;
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    LSduR_CanIfRxIndication(filter->LSduRId, pdu);
}

void CanIf_RxIndication(const Can_HwType *Mailbox,
                        const PduInfoType *PduInfoPtr)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_RX_INDICATION, CANIF_E_UNINIT);
    } else if ((Mailbox == NULL_PTR) || (PduInfoPtr == NULL_PTR) ||
               (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_RX_INDICATION,
                                  CANIF_E_PARAM_POINTER);
    } else if (Mailbox->ControllerId != (CANIF_CONTROLLER_ID)) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_RX_INDICATION,
                                  CANIF_E_PARAM_CONTROLLERID);
    } else if (Mailbox->Hoh >= (CANIF_HRH_COUNT)) {
        /* Invalid HRHs have a development diagnostic (SWS_CANIF_00416).
         * A valid HRH without a matching filter is a normal miss. */
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_RX_INDICATION, CANIF_E_PARAM_HOH);
    } else {
        CanIf_FilterRxFrame(Mailbox, PduInfoPtr);
    }
}

#define CANIF_STOP_SEC_CODE
#include "CanIf_MemMap.h" /* IWYU pragma: keep */
