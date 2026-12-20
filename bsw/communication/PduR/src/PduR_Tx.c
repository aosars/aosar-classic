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
 * @file PduR_Tx.c
 * @brief Route I-PDU writes to LSduR and confirmations to Com.
 */

#include "PduR_Com.h"
#include "PduR_LSduR.h"
#include "PduR_Cfg.h"

#if ((PDUR_TX_ROUTE_COUNT) > 0u) || ((PDUR_TP_TX_ROUTE_COUNT) > 0)
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#include "PduR_CanTp.h"
#include "CanTp.h"
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#include "PduR.h"
#include "PduR_Internal.h"
#include "PduR_TxConfig.h"

#include "Com.h"
#include "ComStack_Types.h"
#include "LSduR_PduR.h"
#include "Std_Types.h"

#if (PDUR_DEV_ERROR_DETECT) == STD_ON
#include "LSduR.h"

/** @name Transmit service IDs for Det
 * @see SWS_PduR_00406, SWS_PduR_00365
 * @{ */
#define PDUR_SID_TRANSMIT 0x49u
#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
#define PDUR_SID_TRIGGER_TRANSMIT 0x41u
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#if (PDUR_TX_ROUTE_COUNT) > 0u
#define PDUR_SID_TX_CONFIRMATION 0x40u
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#define PDUR_SID_CANCEL_TRANSMIT    0x4Au
#define PDUR_SID_COPY_TX_DATA       0x43u
#define PDUR_SID_TP_TX_CONFIRMATION 0x48u
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
/** @} */
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_ON */

#define PDUR_START_SEC_CODE
#include "PduR_MemMap.h" /* IWYU pragma: keep */

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Resolve the same TP source for transmission and cancellation.
 * @param[in] id Unchecked PduR source handle from Com.
 * @return Immutable ECU route for the life of the configuration, or
 *         NULL_PTR for a NORMAL or out-of-range handle.
 */
static const PduR_TpTxRouteType *PduR_TpSource(PduIdType id)
{
#if (PDUR_TX_ROUTE_COUNT) > 0u
    if (id < (PDUR_TX_ROUTE_COUNT)) {
        return NULL_PTR;
    }
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
    const uint32 index = (uint32)id - (PDUR_TX_ROUTE_COUNT);
    return (index < (PDUR_TP_TX_ROUTE_COUNT)) ? &PduR_TpTxRoutes[index]
                                              : NULL_PTR;
}
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

Std_ReturnType PduR_ComTransmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_TRANSMIT, PDUR_E_UNINIT,
                            E_NOT_OK);
    }
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#if (PDUR_TX_ROUTE_COUNT) > 0u
    if (TxPduId >= (PDUR_TX_ROUTE_COUNT))
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
    {
        const PduR_TpTxRouteType *route = PduR_TpSource(TxPduId);
        if (route == NULL_PTR) {
            PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_TRANSMIT,
                                PDUR_E_PDU_ID_INVALID, E_NOT_OK);
        }
        if ((PduInfoPtr == NULL_PTR) ||
            (route->RequiresMetaData &&
             (PduInfoPtr->MetaDataPtr == NULL_PTR))) {
            PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_TRANSMIT,
                                PDUR_E_PARAM_POINTER, E_NOT_OK);
        }
        if (!route->Enabled) {
            return E_NOT_OK;
        }
        return CanTp_Transmit(route->CanTpId, PduInfoPtr);
    }
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#if (PDUR_TX_ROUTE_COUNT) > 0u
#if (PDUR_TP_TX_ROUTE_COUNT) == 0
    if (TxPduId >= (PDUR_TX_ROUTE_COUNT)) {
        PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_TRANSMIT,
                            PDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
#endif /* (PDUR_TP_TX_ROUTE_COUNT) == 0 */
#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    const boolean pull = PduR_TxPullSources[TxPduId];
    if ((PduInfoPtr == NULL_PTR) ||
        (!pull && (PduInfoPtr->SduDataPtr == NULL_PTR))) {
#else
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
        PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_TRANSMIT,
                            PDUR_E_PARAM_POINTER, E_NOT_OK);
    }

    /* Singlecast preserves the descriptor, length and lower-layer result
     * (SWS_PduR_00745, SWS_PduR_00625, SWS_PduR_00626). */
    return LSduR_PduRTransmit(PduR_TxDestinations[TxPduId], PduInfoPtr);
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
}

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
Std_ReturnType PduR_ComCancelTransmit(PduIdType TxPduId)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_CANCEL_TRANSMIT,
                            PDUR_E_UNINIT, E_NOT_OK);
    }
    const PduR_TpTxRouteType *route = PduR_TpSource(TxPduId);
    if (route == NULL_PTR) {
        PDUR_STOP_OR_RETURN(COM_MODULE_ID, PDUR_SID_CANCEL_TRANSMIT,
                            PDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
    if (!route->Enabled) {
        return E_NOT_OK;
    }
    return CanTp_CancelTransmit(route->CanTpId);
}

/* Report through the Std_ReturnType Det interface before translating
 * a development error into a buffer result in the public callback. */
static Std_ReturnType PduR_CheckTpCopy(PduIdType id, const PduInfoType *info,
                                       const PduLengthType *availableDataPtr)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN(CANTP_MODULE_ID, PDUR_SID_COPY_TX_DATA,
                            PDUR_E_UNINIT, E_NOT_OK);
    }
    if (id >= (PDUR_TP_TX_ROUTE_COUNT)) {
        PDUR_STOP_OR_RETURN(CANTP_MODULE_ID, PDUR_SID_COPY_TX_DATA,
                            PDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
    if ((info == NULL_PTR) || (availableDataPtr == NULL_PTR) ||
        ((info->SduLength != 0u) && (info->SduDataPtr == NULL_PTR))) {
        PDUR_STOP_OR_RETURN(CANTP_MODULE_ID, PDUR_SID_COPY_TX_DATA,
                            PDUR_E_PARAM_POINTER, E_NOT_OK);
    }
    return E_OK;
}

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr)
{
    if (PduR_CheckTpCopy(id, info, availableDataPtr) != E_OK) {
        return BUFREQ_E_NOT_OK;
    }
    return Com_CopyTxData(PduR_TpTxConfirmations[id], info, retry,
                          availableDataPtr);
}

void PduR_CanTpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN_VOID(CANTP_MODULE_ID, PDUR_SID_TP_TX_CONFIRMATION,
                                 PDUR_E_UNINIT);
    }
    if (id >= (PDUR_TP_TX_ROUTE_COUNT)) {
        PDUR_STOP_OR_RETURN_VOID(CANTP_MODULE_ID, PDUR_SID_TP_TX_CONFIRMATION,
                                 PDUR_E_PDU_ID_INVALID);
    }
    Com_TpTxConfirmation(PduR_TpTxConfirmations[id], result);
}
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

#if (PDUR_TX_ROUTE_COUNT) > 0u
#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
Std_ReturnType PduR_LSduRTriggerTransmit(PduIdType TxPduId,
                                         PduInfoType *PduInfoPtr)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN(LSDUR_MODULE_ID, PDUR_SID_TRIGGER_TRANSMIT,
                            PDUR_E_UNINIT, E_NOT_OK);
    }
    if ((TxPduId >= (PDUR_TX_ROUTE_COUNT)) ||
        !PduR_TxPullDestinations[TxPduId]) {
        PDUR_STOP_OR_RETURN(LSDUR_MODULE_ID, PDUR_SID_TRIGGER_TRANSMIT,
                            PDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        PDUR_STOP_OR_RETURN(LSDUR_MODULE_ID, PDUR_SID_TRIGGER_TRANSMIT,
                            PDUR_E_PARAM_POINTER, E_NOT_OK);
    }
    return Com_TriggerTransmit(PduR_TxConfirmations[TxPduId], PduInfoPtr);
}
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

void PduR_LSduRTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_TX_CONFIRMATION,
                                 PDUR_E_UNINIT);
    }
    if (TxPduId >= (PDUR_TX_ROUTE_COUNT)) {
        PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_TX_CONFIRMATION,
                                 PDUR_E_PDU_ID_INVALID);
    }

    /* LSduR supplies the destination handle, independent of the source
     * handle used for submission. Preserve the result (SWS_PduR_00627). */
    Com_TxConfirmation(PduR_TxConfirmations[TxPduId], result);
}

#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

#define PDUR_STOP_SEC_CODE
#include "PduR_MemMap.h" /* IWYU pragma: keep */
#endif                   /* NORMAL or TP sources */
