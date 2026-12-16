/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR.c
 * @brief Validate LSduR routes and dispatch received PDUs to PduR.
 */

#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "PduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "PduR_LSduR.h"

/* Arguments must be side-effect free. Disabled reports skip evaluation. */
#if LSDUR_DEV_ERROR_DETECT == STD_ON
#include "Det.h"
#define LSDUR_REPORT(instance, api, error) \
    ((void)Det_ReportError(LSDUR_MODULE_ID, (instance), (api), (error)))
#else
#define LSDUR_REPORT(instance, api, error) ((void)0)
#endif /* LSDUR_DEV_ERROR_DETECT == STD_ON */

/** @name Service IDs used in LSduR development reports
 * @{ */
#define LSDUR_SID_INIT          0x01u
#define LSDUR_SID_RX_INDICATION 0x42u
/** @} */

/* Det identifies the lower layer without a reverse module dependency. */
#define LSDUR_CANIF_MODULE_ID 60u

/* Written at serial startup. Routes remain active until process exit. */
static LSduR_StateType LSduR_State = LSDUR_UNINIT;

void LSduR_Init(const LSduR_PBConfigType *ConfigPtr)
{
    boolean assignedInputs[PDUR_RX_ROUTE_COUNT] = { FALSE };

    if (LSduR_State != LSDUR_UNINIT) {
        LSDUR_REPORT(0u, LSDUR_SID_INIT, LSDUR_E_UNINIT);
        return;
    }
    if (ConfigPtr != NULL_PTR ||
        LSduR_RxDestinationCount != LSDUR_RX_ROUTE_COUNT) {
        LSDUR_REPORT(0u, LSDUR_SID_INIT, LSDUR_E_INIT_FAILED);
        return;
    }

    /* The ECU checks coverage. Each local path needs a unique, valid target. */
    for (uint32 inputId = 0u; inputId < LSduR_RxDestinationCount; ++inputId) {
        const PduIdType pduRId = LSduR_RxDestinations[inputId];

        if (pduRId >= PDUR_RX_ROUTE_COUNT || assignedInputs[pduRId]) {
            LSDUR_REPORT(0u, LSDUR_SID_INIT, LSDUR_E_INIT_FAILED);
            return;
        }
        assignedInputs[pduRId] = TRUE;
    }

    /* Only successful initialization enables routing (CP_SWS_LSduR_00029). */
    LSduR_State = LSDUR_ONLINE;
}

void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    /* Block routing even when diagnostics are off (CP_SWS_LSduR_00031). */
    if (LSduR_State != LSDUR_ONLINE) {
        LSDUR_REPORT(LSDUR_CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                     LSDUR_E_UNINIT);
        return;
    }
    if (RxPduId >= LSduR_RxDestinationCount) {
        LSDUR_REPORT(LSDUR_CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                     LSDUR_E_PDU_ID_INVALID);
        return;
    }
    if (PduInfoPtr == NULL_PTR || PduInfoPtr->SduDataPtr == NULL_PTR) {
        LSDUR_REPORT(LSDUR_CANIF_MODULE_ID, LSDUR_SID_RX_INDICATION,
                     LSDUR_E_PARAM_POINTER);
        return;
    }

    /* Direct forwarding skips the length check (CP_SWS_LSduR_00012). */
    const PduIdType pduRId = LSduR_RxDestinations[RxPduId];
    PduR_LSduRRxIndication(pduRId, PduInfoPtr);
}
