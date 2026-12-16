/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Tx.c
 * @brief Route direct transmit requests to CanIf and confirmations to PduR.
 */

#include "LSduR_PduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"

#if LSDUR_TX_ROUTE_COUNT > 0u
#include "LSduR.h"
#include "LSduR_Internal.h"
#include "LSduR_TxConfig.h"

#include "CanIf.h"
#include "ComStack_Types.h"
#include "PduR_LSduR.h"
#include "Std_Types.h"

#if LSDUR_DEV_ERROR_DETECT == STD_ON
#include "PduR.h"
#endif /* LSDUR_DEV_ERROR_DETECT == STD_ON */

/** @name Transmit service IDs for Det
 * @see CP_SWS_LSduR_91009, CP_SWS_LSduR_91013
 * @{ */
#define LSDUR_SID_TRANSMIT        0x49u
#define LSDUR_SID_TX_CONFIRMATION 0x40u
/** @} */

#define LSDUR_START_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */

Std_ReturnType LSduR_PduRTransmit(PduIdType TxPduId,
                                  const PduInfoType *PduInfoPtr)
{
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_REPORT(PDUR_MODULE_ID, LSDUR_SID_TRANSMIT, LSDUR_E_UNINIT);
        return E_NOT_OK;
    }
    if (TxPduId >= LSDUR_TX_ROUTE_COUNT) {
        LSDUR_REPORT(PDUR_MODULE_ID, LSDUR_SID_TRANSMIT,
                     LSDUR_E_PDU_ID_INVALID);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR || PduInfoPtr->SduDataPtr == NULL_PTR) {
        LSDUR_REPORT(PDUR_MODULE_ID, LSDUR_SID_TRANSMIT, LSDUR_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    /* CanIf checks the actual length against the configured frame format.
     * Singlecast preserves its result (CP_SWS_LSduR_00017,
     * CP_SWS_LSduR_00018, CP_SWS_LSduR_00019). */
    return CanIf_Transmit(LSduR_TxDestinations[TxPduId], PduInfoPtr);
}

void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_REPORT(CANIF_MODULE_ID, LSDUR_SID_TX_CONFIRMATION,
                     LSDUR_E_UNINIT);
        return;
    }
    if (TxPduId >= LSDUR_TX_ROUTE_COUNT) {
        LSDUR_REPORT(CANIF_MODULE_ID, LSDUR_SID_TX_CONFIRMATION,
                     LSDUR_E_PDU_ID_INVALID);
        return;
    }

    /* The confirmation has its own handle space. Forward both success and
     * controller-stop failure without tracking requests (CP_SWS_LSduR_00016). */
    PduR_LSduRTxConfirmation(LSduR_TxConfirmations[TxPduId], result);
}

#define LSDUR_STOP_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */
#endif                    /* LSDUR_TX_ROUTE_COUNT > 0u */
