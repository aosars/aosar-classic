/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR.c
 * @brief Validate static routes and dispatch received PDUs to PduR.
 */

#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"
#include "LSduR_Internal.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "CanIf_Cfg.h"
#include "PduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "PduR_LSduR.h"

#if LSDUR_DEV_ERROR_DETECT == STD_ON
#include "CanIf.h"
#endif /* LSDUR_DEV_ERROR_DETECT == STD_ON */

/** @name Service IDs used in LSduR development reports
 * @{ */
#define LSDUR_SID_INIT          0x01u
#define LSDUR_SID_RX_INDICATION 0x42u
/** @} */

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

        if (target >= limit || assigned[target]) {
            return FALSE;
        }
        assigned[target] = TRUE;
    }
    return TRUE;
}

static boolean LSduR_ValidateConfig(void)
{
    boolean inputs[PDUR_RX_ROUTE_COUNT] = { FALSE };

    if (LSduR_RxDestinationCount != LSDUR_RX_ROUTE_COUNT ||
        !LSduR_ValidateMap(LSduR_RxDestinations, LSDUR_RX_ROUTE_COUNT,
                           PDUR_RX_ROUTE_COUNT, inputs)) {
        return FALSE;
    }
#if CANIF_TX_PDU_COUNT > 0u
    boolean writes[CANIF_TX_PDU_COUNT] = { FALSE };
#endif /* CANIF_TX_PDU_COUNT > 0u */
#if LSDUR_TX_ROUTE_COUNT > 0u
    boolean callbacks[PDUR_TX_ROUTE_COUNT] = { FALSE };

    if (!LSduR_ValidateMap(LSduR_TxDestinations, LSDUR_TX_ROUTE_COUNT,
                           CANIF_TX_PDU_COUNT, writes) ||
        !LSduR_ValidateMap(LSduR_TxConfirmations, LSDUR_TX_ROUTE_COUNT,
                           PDUR_TX_ROUTE_COUNT, callbacks)) {
        return FALSE;
    }
#endif /* LSDUR_TX_ROUTE_COUNT > 0u */
    return TRUE;
}

void LSduR_Init(const LSduR_PBConfigType *ConfigPtr)
{
    if (LSduR_State != LSDUR_UNINIT) {
        LSDUR_REPORT(0u, LSDUR_SID_INIT, LSDUR_E_UNINIT);
        return;
    }
    if (ConfigPtr != NULL_PTR || !LSduR_ValidateConfig()) {
        LSDUR_REPORT(0u, LSDUR_SID_INIT, LSDUR_E_INIT_FAILED);
        return;
    }

    /* Only successful initialization enables routing (CP_SWS_LSduR_00029). */
    LSduR_State = LSDUR_ONLINE;
}

void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    /* Block routing even when diagnostics are off (CP_SWS_LSduR_00031). */
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_REPORT(CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION, LSDUR_E_UNINIT);
        return;
    }
    if (RxPduId >= LSduR_RxDestinationCount) {
        LSDUR_REPORT(CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                     LSDUR_E_PDU_ID_INVALID);
        return;
    }
    if (PduInfoPtr == NULL_PTR || PduInfoPtr->SduDataPtr == NULL_PTR) {
        LSDUR_REPORT(CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                     LSDUR_E_PARAM_POINTER);
        return;
    }

    /* Direct forwarding skips the length check (CP_SWS_LSduR_00012). */
    const PduIdType pduRId = LSduR_RxDestinations[RxPduId];
    PduR_LSduRRxIndication(pduRId, PduInfoPtr);
}

#define LSDUR_STOP_SEC_CODE
#include "LSduR_MemMap.h" /* IWYU pragma: keep */
