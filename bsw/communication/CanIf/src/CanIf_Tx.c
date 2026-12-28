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
 * @file CanIf_Tx.c
 * @brief Submit writes and handle asynchronous driver confirmations.
 */

#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"

#if (CANIF_TX_PDU_COUNT) > 0u
#include "CanIf_Internal.h"
#include "CanIf_TxConfig.h"

#include "Can.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanIf.h"
#include "Std_Types.h"

#include <stddef.h>

/** @name Transmit service IDs for Det
 * @{ */
#define CANIF_SID_TRANSMIT 0x49u
#if (CANIF_DEV_ERROR_DETECT) == STD_ON
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
#define CANIF_SID_TRIGGER_TRANSMIT 0x41u
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#define CANIF_SID_TX_CONFIRMATION 0x13u
#endif /* (CANIF_DEV_ERROR_DETECT) == STD_ON */
/** @} */

#define CANIF_START_SEC_CODE
#include "CanIf_MemMap.h" /* IWYU pragma: keep */

static boolean CanIf_CheckTxLength(const CanIf_TxPduConfigType *frame,
                                   Can_IdType canId, PduLengthType length)
{
    /* Before narrowing to Can_PduType.length, use only the FD flag so an
     * unsupported ID cannot mask a length error or force a zero limit.
     * The host rejects empty frames and disables truncation
     * (SWS_CANIF_00893, SWS_CANIF_00900). */
    const Can_IdType format = canId & AOSAR_CAN_FD_FLAG;
    if ((length == 0u) || (length > CanIf_FrameLengthLimit(format))) {
        (void)Det_ReportRuntimeError(CANIF_MODULE_ID, 0u, CANIF_SID_TRANSMIT,
                                     CANIF_E_DATA_LENGTH_MISMATCH);
        return FALSE;
    }
    if (length > frame->Length) {
        (void)Det_ReportRuntimeError(CANIF_MODULE_ID, 0u, CANIF_SID_TRANSMIT,
                                     CANIF_E_TXPDU_LENGTH_EXCEEDED);
        return FALSE;
    }
    return TRUE;
}

Std_ReturnType CanIf_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_STOP_OR_RETURN(CANIF_SID_TRANSMIT, CANIF_E_UNINIT, E_NOT_OK);
    }
    if (!CanIf_IsValidTxId(TxPduId)) {
        CANIF_STOP_OR_RETURN(CANIF_SID_TRANSMIT, CANIF_E_INVALID_TXPDUID,
                             E_NOT_OK);
    }
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    const boolean pull = CanIf_TxPdus[TxPduId].TriggerTransmit;
    if ((PduInfoPtr == NULL_PTR) ||
        (!pull && (PduInfoPtr->SduDataPtr == NULL_PTR))) {
#else
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
        CANIF_STOP_OR_RETURN(CANIF_SID_TRANSMIT, CANIF_E_PARAM_POINTER,
                             E_NOT_OK);
    }

    const CanIf_TxPduConfigType *frame = &CanIf_TxPdus[TxPduId];
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (frame->UseCanId32 && (PduInfoPtr->MetaDataPtr == NULL_PTR)) {
        CANIF_STOP_OR_RETURN(CANIF_SID_TRANSMIT, CANIF_E_PARAM_POINTER,
                             E_NOT_OK);
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

    const CanIf_ControllerType *controller =
        CanIf_Controller(CanIf_HohController(frame->Hth));
    /* Only full offline reports a stopped channel (SWS_CANIF_00382). */
    if (controller->PduMode == CANIF_OFFLINE) {
        (void)Det_ReportRuntimeError(CANIF_MODULE_ID, 0u, CANIF_SID_TRANSMIT,
                                     CANIF_E_STOPPED);
        return E_NOT_OK;
    }
    if ((controller->ControllerMode != CAN_CS_STARTED) ||
        !CanIf_TxEnabled(controller->PduMode)) {
        return E_NOT_OK;
    }

    Can_IdType canId = frame->CanId;
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (frame->UseCanId32) {
        canId = CanIf_ResolveTxId(frame, PduInfoPtr->MetaDataPtr);
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

    if (!CanIf_CheckTxLength(frame, canId, PduInfoPtr->SduLength)) {
        return E_NOT_OK;
    }
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    /* Check the composed ID before either inline confirmation or Can_Write.
     * A malformed ID alone must not raise a length diagnostic. */
    if (CanIf_FrameLengthLimit(canId) == 0u) {
        return E_NOT_OK;
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    if (controller->PduMode == CANIF_TX_OFFLINE_ACTIVE) {
        /* Confirm inline without disturbing a previous hardware write
         * or qualifying bus-off recovery (SWS_CANIF_00072, SWS_CANIF_00740). */
        LSduR_CanIfTxConfirmation(frame->ConfirmationId, E_OK);
        return E_OK;
    }
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    if (CanIf_Channel.Pending[TxPduId] != NULL) {
        return E_NOT_OK;
    }

    /* Pull permission allows a null SDU. A supplied pointer still requests
     * a direct copy (SWS_CANIF_00318, SWS_CANIF_00882). */
    const Can_PduType request = { .swPduHandle = TxPduId,
                                  .length = (uint8)PduInfoPtr->SduLength,
                                  .id = canId,
                                  .sdu = PduInfoPtr->SduDataPtr };

    /* No software queue. The serial driver cannot complete a write until
     * after return, so only an accepted request needs a pending record. */
    if (Can_Write(frame->Hth, &request) != E_OK) {
        return E_NOT_OK;
    }
    CanIf_Channel.Pending[TxPduId] = &LSduR_CanIfTxConfirmation;
    return E_OK;
}

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
Std_ReturnType CanIf_TriggerTransmit(PduIdType TxPduId, PduInfoType *PduInfoPtr)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_STOP_OR_RETURN(CANIF_SID_TRIGGER_TRANSMIT, CANIF_E_UNINIT,
                             E_NOT_OK);
    }
    if (!CanIf_IsValidTxId(TxPduId) || !CanIf_TxPdus[TxPduId].TriggerTransmit) {
        CANIF_STOP_OR_RETURN(CANIF_SID_TRIGGER_TRANSMIT,
                             CANIF_E_INVALID_TXPDUID, E_NOT_OK);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        CANIF_STOP_OR_RETURN(CANIF_SID_TRIGGER_TRANSMIT, CANIF_E_PARAM_POINTER,
                             E_NOT_OK);
    }
    return LSduR_CanIfTriggerTransmit(CanIf_TxPdus[TxPduId].ConfirmationId,
                                      PduInfoPtr);
}
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

void CanIf_TxConfirmation(PduIdType CanTxPduId)
{
    if (!CanIf_Channel.Initialized) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_TX_CONFIRMATION, CANIF_E_UNINIT);
    }
    if (!CanIf_IsValidTxId(CanTxPduId)) {
        CANIF_STOP_OR_RETURN_VOID(CANIF_SID_TX_CONFIRMATION,
                                  CANIF_E_PARAM_LPDU);
    }
    CanIf_FinishTx(CanTxPduId, E_OK);
}

#define CANIF_STOP_SEC_CODE
#include "CanIf_MemMap.h" /* IWYU pragma: keep */
#endif                    /* (CANIF_TX_PDU_COUNT) > 0u */
