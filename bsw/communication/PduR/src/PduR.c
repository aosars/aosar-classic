/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR.c
 * @brief Validate PduR routes and dispatch received PDUs to Com.
 */

#include "PduR.h"
#include "PduR_LSduR.h"
#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "Com_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "Com.h"

/* Arguments must be side-effect free. Disabled reports skip evaluation. */
#if PDUR_DEV_ERROR_DETECT == STD_ON
#include "Det.h"
#define PDUR_REPORT(instance, api, error) \
    ((void)Det_ReportError(PDUR_MODULE_ID, (instance), (api), (error)))
#else
#define PDUR_REPORT(instance, api, error) ((void)0)
#endif /* PDUR_DEV_ERROR_DETECT == STD_ON */

/** @name Service IDs used in PduR development reports
 * @{ */
#define PDUR_SID_INIT          0xF0u
#define PDUR_SID_RX_INDICATION 0x42u
/** @} */

/* Det identifies the lower layer without a reverse module dependency. */
#define PDUR_LSDUR_MODULE_ID 132u

/* Written at serial startup. Routes remain active until process exit. */
static PduR_StateType PduR_State = PDUR_UNINIT;

void PduR_Init(const PduR_PBConfigType *ConfigPtr)
{
    boolean assignedIPdus[COM_RX_IPDU_COUNT] = { FALSE };

    if (PduR_State != PDUR_UNINIT) {
        PDUR_REPORT(0u, PDUR_SID_INIT, PDUR_E_UNINIT);
        return;
    }
    if (ConfigPtr != NULL_PTR ||
        PduR_RxDestinationCount != PDUR_RX_ROUTE_COUNT) {
        PDUR_REPORT(0u, PDUR_SID_INIT, PDUR_E_INIT_FAILED);
        return;
    }

    /* The ECU checks coverage. Each local path needs a unique, valid target. */
    for (uint32 routeId = 0u; routeId < PduR_RxDestinationCount; ++routeId) {
        const PduIdType comIPduId = PduR_RxDestinations[routeId];

        if (comIPduId >= COM_RX_IPDU_COUNT || assignedIPdus[comIPduId]) {
            PDUR_REPORT(0u, PDUR_SID_INIT, PDUR_E_INIT_FAILED);
            return;
        }
        assignedIPdus[comIPduId] = TRUE;
    }

    /* Only successful initialization enables routing (SWS_PduR_00326). */
    PduR_State = PDUR_ONLINE;
}

void PduR_LSduRRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    /* Block routing even when diagnostics are off (SWS_PduR_00330). */
    if (PduR_State != PDUR_ONLINE) {
        PDUR_REPORT(PDUR_LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                    PDUR_E_UNINIT);
        return;
    }
    if (RxPduId >= PduR_RxDestinationCount) {
        PDUR_REPORT(PDUR_LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                    PDUR_E_PDU_ID_INVALID);
        return;
    }
    if (PduInfoPtr == NULL_PTR || PduInfoPtr->SduDataPtr == NULL_PTR) {
        PDUR_REPORT(PDUR_LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                    PDUR_E_PARAM_POINTER);
        return;
    }

    /* Direct forwarding skips the length check (SWS_PduR_00744). */
    const PduIdType comIPduId = PduR_RxDestinations[RxPduId];
    Com_RxIndication(comIPduId, PduInfoPtr);
}
