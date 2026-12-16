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

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#include "Det.h"
#include "LSduR_CanIf.h"

/** @name Service IDs used in CanIf development and runtime reports
 * @{ */
#define CANIF_SID_INIT            0x01u
#define CANIF_SID_DEINIT          0x02u
#define CANIF_SID_SET_PDU_MODE    0x09u
#define CANIF_SID_RX_INDICATION   0x14u
#define CANIF_SID_CONTROLLER_MODE 0x17u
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
    if (result == E_NOT_OK || CanIf_Channel.PduMode == CANIF_ONLINE) {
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

void CanIf_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_REPORT(CANIF_SID_CONTROLLER_MODE, CANIF_E_UNINIT);
        return;
    }
    if (ControllerId != CANIF_CONTROLLER_ID) {
        CANIF_REPORT(CANIF_SID_CONTROLLER_MODE, CANIF_E_PARAM_CONTROLLERID);
        return;
    }
    if (ControllerMode != CAN_CS_STARTED && ControllerMode != CAN_CS_STOPPED &&
        ControllerMode != CAN_CS_SLEEP) {
        CANIF_REPORT(CANIF_SID_CONTROLLER_MODE, CANIF_E_PARAM_CTRLMODE);
        return;
    }

    CanIf_Channel.ControllerMode = ControllerMode;
    if (ControllerMode == CAN_CS_SLEEP) {
        CanIf_Channel.PduMode = CANIF_OFFLINE;
    } else if (ControllerMode == CAN_CS_STOPPED) {
        if (CanIf_Channel.PduMode == CANIF_ONLINE) {
            CanIf_Channel.PduMode = CANIF_TX_OFFLINE;
        }
#if CANIF_TX_PDU_COUNT > 0u
        /* Block new writes before failure callbacks (SWS_CANIF_00739). */
        for (uint32 id = 0u; id < CANIF_TX_PDU_COUNT; ++id) {
            CanIf_FinishTx((PduIdType)id, E_NOT_OK);
        }
#endif /* CANIF_TX_PDU_COUNT > 0u */
    }

    /* Publish only after the local mode and pending requests agree. */
    CANIF_DISPATCH_USER_CTRL_MODE_INDICATION_NAME(ControllerId, ControllerMode);
}

Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_REPORT(CANIF_SID_SET_PDU_MODE, CANIF_E_UNINIT);
        return E_NOT_OK;
    }
    if (ControllerId != CANIF_CONTROLLER_ID) {
        CANIF_REPORT(CANIF_SID_SET_PDU_MODE, CANIF_E_PARAM_CONTROLLERID);
        return E_NOT_OK;
    }
    if (PduModeRequest != CANIF_OFFLINE && PduModeRequest != CANIF_TX_OFFLINE &&
        PduModeRequest != CANIF_ONLINE) {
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
