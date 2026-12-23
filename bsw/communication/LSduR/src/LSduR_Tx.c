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
 * @file LSduR_Tx.c
 * @brief Route requests to CanIf and confirmations to PduR or BusNm.
 */

#include "LSduR_PduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"

#if (LSDUR_NM_ROUTE_COUNT) > 0u
#include "LSduR_NmConfig.h"
#include "Nm_Cfg.h"
#include "LSduR_CanNm.h"
#include "LSduR_OsekNm.h"
#include "CanNm.h"
#include "OsekNm.h"
#include "NmStack_Types.h"
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */

#if ((LSDUR_TX_ROUTE_COUNT) > 0u) || ((LSDUR_NM_ROUTE_COUNT) > 0u) || \
    ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
#include "LSduR.h"
#include "LSduR_Internal.h"

#include "CanIf.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
#include "CanTp.h"
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#include "LSduR_TxConfig.h"
#if (LSDUR_TX_ROUTE_COUNT) > 0u
#include "PduR_LSduR.h"
#if (LSDUR_DEV_ERROR_DETECT) == STD_ON
#include "PduR.h"
#endif /* (LSDUR_DEV_ERROR_DETECT) == STD_ON */
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */
#if ((LSDUR_TX_ROUTE_COUNT) > 0u) || ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
#if (LSDUR_DEV_ERROR_DETECT) == STD_ON
/**
 * @brief Development report ID for upper transmit requests.
 * @see CP_SWS_LSduR_91009 (draft)
 */
#define LSDUR_SID_TRANSMIT 0x49u
#endif /* (LSDUR_DEV_ERROR_DETECT) == STD_ON */
#endif /* PduR or CanTp requests */

#if (LSDUR_DEV_ERROR_DETECT) == STD_ON
#if ((LSDUR_TX_ROUTE_COUNT) > 0u) && \
    ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON)
/** @brief CanIf pull service ID.
 * @see CP_SWS_LSduR_91014 (draft)
 */
#define LSDUR_SID_TRIGGER_TRANSMIT 0x41u
#endif /* ((LSDUR_TX_ROUTE_COUNT) > 0u) && ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) */
/**
 * @brief Development report ID for CanIf confirmations, including NM routes.
 * @see CP_SWS_LSduR_91013 (draft)
 */
#define LSDUR_SID_TX_CONFIRMATION 0x40u
#endif /* (LSDUR_DEV_ERROR_DETECT) == STD_ON */

#define LSDUR_START_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */

#if (LSDUR_NM_ROUTE_COUNT) > 0u
static Std_ReturnType LSduR_TransmitNm(Nm_BusNmType bus, PduIdType id,
                                       const PduInfoType *pdu)
{
    if ((LSduR_State != LSDUR_ONLINE) || (id >= (LSDUR_NM_ROUTE_COUNT)) ||
        (LSduR_NmRoutes[id].Bus != bus) || (pdu == NULL_PTR) ||
        (pdu->SduDataPtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    return CanIf_Transmit(LSduR_NmRoutes[id].CanIfTxId, pdu);
}

Std_ReturnType LSduR_CanNmTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    return LSduR_TransmitNm(NM_BUSNM_CANNM, TxPduId, PduInfoPtr);
}

Std_ReturnType LSduR_OsekNmTransmit(PduIdType TxPduId,
                                    const PduInfoType *PduInfoPtr)
{
    return LSduR_TransmitNm(NM_BUSNM_GENERICNM, TxPduId, PduInfoPtr);
}
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_STOP_OR_RETURN(CANTP_MODULE_ID, LSDUR_SID_TRANSMIT,
                             LSDUR_E_UNINIT, E_NOT_OK);
    }
    const uint32 tpCount = LSDUR_TP_TX_ROUTE_COUNT;
    if (TxPduId >= tpCount) {
        LSDUR_STOP_OR_RETURN(CANTP_MODULE_ID, LSDUR_SID_TRANSMIT,
                             LSDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        LSDUR_STOP_OR_RETURN(CANTP_MODULE_ID, LSDUR_SID_TRANSMIT,
                             LSDUR_E_PARAM_POINTER, E_NOT_OK);
    }
    return CanIf_Transmit(LSduR_TpTxDestinations[TxPduId], PduInfoPtr);
}
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */

#if (LSDUR_TX_ROUTE_COUNT) > 0u
Std_ReturnType LSduR_PduRTransmit(PduIdType TxPduId,
                                  const PduInfoType *PduInfoPtr)
{
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_STOP_OR_RETURN(PDUR_MODULE_ID, LSDUR_SID_TRANSMIT, LSDUR_E_UNINIT,
                             E_NOT_OK);
    }
    if (TxPduId >= (LSDUR_TX_ROUTE_COUNT)) {
        LSDUR_STOP_OR_RETURN(PDUR_MODULE_ID, LSDUR_SID_TRANSMIT,
                             LSDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
#if (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    const boolean pull = LSduR_TxPullSources[TxPduId];
    if ((PduInfoPtr == NULL_PTR) ||
        (!pull && (PduInfoPtr->SduDataPtr == NULL_PTR))) {
#else
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
#endif /* (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
        LSDUR_STOP_OR_RETURN(PDUR_MODULE_ID, LSDUR_SID_TRANSMIT,
                             LSDUR_E_PARAM_POINTER, E_NOT_OK);
    }

    /* CanIf checks the actual length against the configured frame format.
     * Singlecast preserves its result (CP_SWS_LSduR_00017,
     * CP_SWS_LSduR_00018, CP_SWS_LSduR_00019). */
    return CanIf_Transmit(LSduR_TxDestinations[TxPduId], PduInfoPtr);
}
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

#if ((LSDUR_TX_ROUTE_COUNT) > 0u) && \
    ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON)
Std_ReturnType LSduR_CanIfTriggerTransmit(PduIdType TxPduId,
                                          PduInfoType *PduInfoPtr)
{
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_STOP_OR_RETURN(CANIF_MODULE_ID, LSDUR_SID_TRIGGER_TRANSMIT,
                             LSDUR_E_UNINIT, E_NOT_OK);
    }
    if ((TxPduId >= (LSDUR_TX_ROUTE_COUNT)) ||
        !LSduR_TxPullDestinations[TxPduId]) {
        LSDUR_STOP_OR_RETURN(CANIF_MODULE_ID, LSDUR_SID_TRIGGER_TRANSMIT,
                             LSDUR_E_PDU_ID_INVALID, E_NOT_OK);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        LSDUR_STOP_OR_RETURN(CANIF_MODULE_ID, LSDUR_SID_TRIGGER_TRANSMIT,
                             LSDUR_E_PARAM_POINTER, E_NOT_OK);
    }
    return PduR_LSduRTriggerTransmit(LSduR_TxConfirmations[TxPduId],
                                     PduInfoPtr);
}
#endif /* ((LSDUR_TX_ROUTE_COUNT) > 0u) && ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) */

void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_STOP_OR_RETURN_VOID(CANIF_MODULE_ID, LSDUR_SID_TX_CONFIRMATION,
                                  LSDUR_E_UNINIT);
    }
    /* Forward the result unchanged to the upper layer (CP_SWS_LSduR_00016,
     * draft). PduR handles precede BusNm handles. */
#if (LSDUR_TX_ROUTE_COUNT) > 0u
    if (TxPduId < (LSDUR_TX_ROUTE_COUNT)) {
        PduR_LSduRTxConfirmation(LSduR_TxConfirmations[TxPduId], result);
        return;
    }
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */
#if (LSDUR_NM_ROUTE_COUNT) > 0u
    if (TxPduId < ((LSDUR_TX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT))) {
        const PduIdType id = (PduIdType)(TxPduId - (LSDUR_TX_ROUTE_COUNT));
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
        if (LSduR_NmRoutes[id].Bus == NM_BUSNM_CANNM) {
            CanNm_TxConfirmation(id, result);
        }
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
        if (LSduR_NmRoutes[id].Bus == NM_BUSNM_GENERICNM) {
            OsekNm_TxConfirmation(id, result);
        }
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
        return;
    }
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
    const uint32 slot =
        (uint32)TxPduId - ((LSDUR_TX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT));
    if (slot < (LSDUR_TP_TX_ROUTE_COUNT)) {
        CanTp_TxConfirmation(LSduR_TpTxConfirmations[slot], result);
        return;
    }
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
    LSDUR_STOP_OR_RETURN_VOID(CANIF_MODULE_ID, LSDUR_SID_TX_CONFIRMATION,
                              LSDUR_E_PDU_ID_INVALID);
}

#define LSDUR_STOP_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */
#endif                    /* Any CanIf confirmation */
