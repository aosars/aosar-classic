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
 * @file LSduR.c
 * @brief Validate static routes and dispatch received PDUs to PduR.
 */

#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"

#if (LSDUR_NM_ROUTE_COUNT) > 0u
#include "LSduR_NmConfig.h"
#include "Nm_Cfg.h"
#include "CanNm.h"
#include "OsekNm.h"
#include "NmStack_Types.h"
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
#include "LSduR_CanTp.h"
#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
#include "CanTp.h"
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */
#include "LSduR_Internal.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "CanIf_Cfg.h"
#include "PduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "PduR_LSduR.h"

#if (LSDUR_DEV_ERROR_DETECT) == STD_ON
#include "CanIf.h"

/** @name Service IDs used in LSduR development reports
 * @{ */
#define LSDUR_SID_INIT          0x01u
#define LSDUR_SID_RX_INDICATION 0x42u
/** @} */
#endif /* (LSDUR_DEV_ERROR_DETECT) == STD_ON */

#define LSDUR_START_SEC_VAR_INIT_UNSPECIFIED
#include "LSduR_MemMap.h" /* IWYU pragma: keep */

/* Routes remain active until process exit. */
LSduR_StateType LSduR_State = LSDUR_UNINIT;

#define LSDUR_STOP_SEC_VAR_INIT_UNSPECIFIED
#include "LSduR_MemMap.h" /* IWYU pragma: keep */

#define LSDUR_START_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */

/* The ECU checks end-to-end coverage. Each local map needs unique targets
 * within the receiving module's handle range. */
static boolean LSduR_ValidateMap(const PduIdType *map, uint32 count,
                                 uint32 limit, boolean *assigned)
{
    for (uint32 i = 0u; i < count; ++i) {
        const PduIdType target = map[i];

        if ((target >= limit) || assigned[target]) {
            return FALSE;
        }
        assigned[target] = TRUE;
    }
    return TRUE;
}

/* The caller checks the Rx count before any map access. All assignment
 * tables are local, so rejected routes leave no persistent state. */
static boolean LSduR_ValidateRoutes(void)
{
#if (LSDUR_RX_ROUTE_COUNT) > 0u
    boolean inputs[PDUR_RX_ROUTE_COUNT] = { [0] = FALSE };
    if (!LSduR_ValidateMap(LSduR_RxDestinations, LSDUR_RX_ROUTE_COUNT,
                           PDUR_RX_ROUTE_COUNT, inputs)) {
        return FALSE;
    }
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */
#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
    boolean rxFrames[LSDUR_TP_RX_ROUTE_COUNT] = { [0] = FALSE };
    if (!LSduR_ValidateMap(LSduR_TpRxDestinations, LSDUR_TP_RX_ROUTE_COUNT,
                           LSDUR_TP_RX_ROUTE_COUNT, rxFrames)) {
        return FALSE;
    }
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (CANIF_TX_PDU_COUNT) > 0u
    boolean writes[CANIF_TX_PDU_COUNT] = { [0] = FALSE };
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
#if (LSDUR_TX_ROUTE_COUNT) > 0u
    if (!LSduR_ValidateMap(LSduR_TxDestinations, LSDUR_TX_ROUTE_COUNT,
                           CANIF_TX_PDU_COUNT, writes)) {
        return FALSE;
    }
    boolean callbacks[PDUR_TX_ROUTE_COUNT] = { [0] = FALSE };
    if (!LSduR_ValidateMap(LSduR_TxConfirmations, LSDUR_TX_ROUTE_COUNT,
                           PDUR_TX_ROUTE_COUNT, callbacks)) {
        return FALSE;
    }
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
    boolean txFrames[LSDUR_TP_TX_ROUTE_COUNT] = { [0] = FALSE };
    if (!LSduR_ValidateMap(LSduR_TpTxDestinations, LSDUR_TP_TX_ROUTE_COUNT,
                           CANIF_TX_PDU_COUNT, writes)) {
        return FALSE;
    }
    if (!LSduR_ValidateMap(LSduR_TpTxConfirmations, LSDUR_TP_TX_ROUTE_COUNT,
                           LSDUR_TP_TX_ROUTE_COUNT, txFrames)) {
        return FALSE;
    }
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#if (LSDUR_NM_ROUTE_COUNT) > 0u
    const uint32 writeCount = CANIF_TX_PDU_COUNT;
    for (uint32 i = 0u; i < (LSDUR_NM_ROUTE_COUNT); ++i) {
        const LSduR_NmRouteType *route = &LSduR_NmRoutes[i];
        if (((route->Bus != NM_BUSNM_CANNM) &&
             (route->Bus != NM_BUSNM_GENERICNM)) ||
            (route->CanIfTxId >= writeCount) || writes[route->CanIfTxId]) {
            return FALSE;
        }
        writes[route->CanIfTxId] = TRUE;
    }
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
    return TRUE;
}

void LSduR_Init(const LSduR_PBConfigType *ConfigPtr)
{
    if (LSduR_State != LSDUR_UNINIT) {
        LSDUR_STOP_OR_RETURN_VOID(0u, LSDUR_SID_INIT, LSDUR_E_UNINIT);
    }
    if ((ConfigPtr != NULL_PTR) ||
        (LSduR_RxDestinationCount != (LSDUR_RX_ROUTE_COUNT)) ||
        !LSduR_ValidateRoutes()) {
        LSDUR_STOP_OR_RETURN_VOID(0u, LSDUR_SID_INIT, LSDUR_E_INIT_FAILED);
    }

    /* Only successful initialization enables routing (CP_SWS_LSduR_00029). */
    LSduR_State = LSDUR_ONLINE;
}

void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    /* Block routing even when diagnostics are off (CP_SWS_LSduR_00031). */
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_STOP_OR_RETURN_VOID(CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                                  LSDUR_E_UNINIT);
    }
    if (RxPduId >= (LSduR_RxDestinationCount + (LSDUR_NM_ROUTE_COUNT) +
                    (LSDUR_TP_RX_ROUTE_COUNT))) {
        LSDUR_STOP_OR_RETURN_VOID(CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                                  LSDUR_E_PDU_ID_INVALID);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        LSDUR_STOP_OR_RETURN_VOID(CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                                  LSDUR_E_PARAM_POINTER);
    }

#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
    const uint32 base = LSduR_RxDestinationCount + (LSDUR_NM_ROUTE_COUNT);
#if ((LSDUR_RX_ROUTE_COUNT) > 0u) || ((LSDUR_NM_ROUTE_COUNT) > 0u)
    if (RxPduId >= base)
#endif /* Earlier routes in this direction */
    {
        CanTp_RxIndication(LSduR_TpRxDestinations[RxPduId - base], PduInfoPtr);
        return;
    }
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (LSDUR_NM_ROUTE_COUNT) > 0u
#if (LSDUR_RX_ROUTE_COUNT) > 0u
    if (RxPduId >= LSduR_RxDestinationCount)
#endif /* Earlier routes in this direction */
    {
        const PduIdType id = (PduIdType)(RxPduId - LSduR_RxDestinationCount);
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
        if (LSduR_NmRoutes[id].Bus == NM_BUSNM_CANNM) {
            CanNm_RxIndication(id, PduInfoPtr);
        }
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
        if (LSduR_NmRoutes[id].Bus == NM_BUSNM_GENERICNM) {
            OsekNm_RxIndication(id, PduInfoPtr);
        }
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
        return;
    }
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
#if (LSDUR_RX_ROUTE_COUNT) > 0u
    /* Direct forwarding skips the length check (CP_SWS_LSduR_00012). */
    const PduIdType pduRId = LSduR_RxDestinations[RxPduId];
    PduR_LSduRRxIndication(pduRId, PduInfoPtr);
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */
}

#define LSDUR_STOP_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */
