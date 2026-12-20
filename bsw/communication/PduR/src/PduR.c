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
 * @file PduR.c
 * @brief Validate PduR routes and dispatch received PDUs to Com.
 */

#include "PduR.h"
#include "PduR_LSduR.h"
#include "PduR_Cfg.h"
#include "PduR_Internal.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "PduR_Com.h"
#include "Com_Cfg.h"
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#include "CanTp_Cfg.h"
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#include "LSduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "Com.h"

#if (PDUR_DEV_ERROR_DETECT) == STD_ON
#include "LSduR.h"

/** @name Service IDs used in PduR development reports
 * @{ */
#define PDUR_SID_INIT          0xF0u
#define PDUR_SID_RX_INDICATION 0x42u
/** @} */
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_ON */

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
_Static_assert(((PDUR_TP_TX_ROUTE_COUNT) > 0) &&
                   ((PDUR_TP_TX_ROUTE_COUNT) == (COM_TX_TP_COUNT)) &&
                   ((PDUR_TX_ROUTE_COUNT) <=
                    (65536u - (PDUR_TP_TX_ROUTE_COUNT))),
               "Invalid TP route count");
#else
_Static_assert((PDUR_TP_TX_ROUTE_COUNT) == 0, "Invalid TP route count");
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

#define PDUR_START_SEC_VAR_INIT_UNSPECIFIED
#include "PduR_MemMap.h" /* IWYU pragma: keep */

/* Routes remain active until process exit. */
PduR_StateType PduR_State = PDUR_UNINIT;

#define PDUR_STOP_SEC_VAR_INIT_UNSPECIFIED
#include "PduR_MemMap.h" /* IWYU pragma: keep */

#define PDUR_START_SEC_CODE
#include "PduR_MemMap.h" /* IWYU pragma: keep */

static boolean PduR_ValidateConfig(void)
{
    boolean assignedIPdus[COM_RX_IPDU_COUNT] = { [0] = FALSE };

    if (PduR_RxDestinationCount != (PDUR_RX_ROUTE_COUNT)) {
        return FALSE;
    }
    for (uint32 routeId = 0u; routeId < PduR_RxDestinationCount; ++routeId) {
        const PduIdType comIPduId = PduR_RxDestinations[routeId];

        if ((comIPduId >= (COM_RX_IPDU_COUNT)) || assignedIPdus[comIPduId]) {
            return FALSE;
        }
        assignedIPdus[comIPduId] = TRUE;
    }

#if ((PDUR_TX_ROUTE_COUNT) > 0u) || ((PDUR_TP_TX_ROUTE_COUNT) > 0)
    boolean callbacks[COM_TX_IPDU_COUNT] = { [0] = FALSE };
#endif /* NORMAL or TP sources */
#if (PDUR_TX_ROUTE_COUNT) > 0u
    /* Check each map independently. Only the ECU can verify the round trip
     * through LSduR and CanIf back to the originating Com I-PDU. */
    boolean writes[LSDUR_TX_ROUTE_COUNT] = { [0] = FALSE };
    for (uint32 id = 0u; id < (PDUR_TX_ROUTE_COUNT); ++id) {
        const PduIdType source = PduR_TxDestinations[id];
        const PduIdType ipdu = PduR_TxConfirmations[id];

        if ((source >= (LSDUR_TX_ROUTE_COUNT)) || writes[source] ||
            (ipdu >= (COM_TX_IPDU_COUNT)) || callbacks[ipdu]) {
            return FALSE;
        }
        writes[source] = TRUE;
        callbacks[ipdu] = TRUE;
    }
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
    boolean destinations[CANTP_TX_NSDU_COUNT] = { [0] = FALSE };
    for (uint32 i = 0u; i < (PDUR_TP_TX_ROUTE_COUNT); ++i) {
        const PduIdType dest = PduR_TpTxRoutes[i].CanTpId;
        const PduIdType ipdu = PduR_TpTxConfirmations[i];
        if ((dest >= (CANTP_TX_NSDU_COUNT)) || destinations[dest] ||
            (ipdu >= (COM_TX_IPDU_COUNT)) || callbacks[ipdu]) {
            return FALSE;
        }
        destinations[dest] = TRUE;
        callbacks[ipdu] = TRUE;
    }
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
    return TRUE;
}

void PduR_Init(const PduR_PBConfigType *ConfigPtr)
{
    if (PduR_State != PDUR_UNINIT) {
        PDUR_STOP_OR_RETURN_VOID(0u, PDUR_SID_INIT, PDUR_E_UNINIT);
    }
    if ((ConfigPtr != NULL_PTR) || !PduR_ValidateConfig()) {
        PDUR_STOP_OR_RETURN_VOID(0u, PDUR_SID_INIT, PDUR_E_INIT_FAILED);
    }

    /* Only successful initialization enables routing (SWS_PduR_00326). */
    PduR_State = PDUR_ONLINE;
}

void PduR_LSduRRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    /* Block routing even when diagnostics are off (SWS_PduR_00330). */
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                                 PDUR_E_UNINIT);
    }
    if (RxPduId >= PduR_RxDestinationCount) {
        PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                                 PDUR_E_PDU_ID_INVALID);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                                 PDUR_E_PARAM_POINTER);
    }

    /* Direct forwarding skips the length check (SWS_PduR_00744). */
    const PduIdType comIPduId = PduR_RxDestinations[RxPduId];
    Com_RxIndication(comIPduId, PduInfoPtr);
}

#define PDUR_STOP_SEC_CODE
#include "PduR_MemMap.h" /* IWYU pragma: keep */
