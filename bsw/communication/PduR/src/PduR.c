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
#include "PduR_CanTp.h"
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
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
#include "CanTp.h"
#define PDUR_SID_TP_RX_INDICATION 0x45u
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

/** @name Service IDs used in PduR development reports
 * @{ */
#define PDUR_SID_INIT          0xF0u
#define PDUR_SID_RX_INDICATION 0x42u
/** @} */
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_ON */

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* Start and copy also distinguish pointer requirements without DET. */
#define PDUR_SID_COPY_RX_DATA 0x44u
#define PDUR_SID_TP_START     0x46u
_Static_assert(((PDUR_TP_RX_ROUTE_COUNT) > 0) &&
                   ((PDUR_TP_RX_ROUTE_COUNT) <= 65535u) &&
                   ((COM_RX_IPDU_COUNT) <= 65536u) &&
                   (((PDUR_RX_ROUTE_COUNT) + (PDUR_TP_RX_ROUTE_COUNT)) ==
                    (COM_RX_IPDU_COUNT)),
               "Incomplete PduR receive paths");
#else
_Static_assert((PDUR_TP_RX_ROUTE_COUNT) == 0, "Invalid TP receive count");
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
_Static_assert((PDUR_TP_RX_ROUTE_COUNT) == (COM_RX_TP_COUNT),
               "Inconsistent TP receive count");

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
_Static_assert(((uint64)(CANTP_TX_NSDU_COUNT) > 0u) &&
                   ((uint64)(CANTP_TX_NSDU_COUNT) <= 65536u),
               "Invalid CanTp Tx N-SDU count");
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
#if (PDUR_RX_ROUTE_COUNT) > 0u
    for (uint32 routeId = 0u; routeId < PduR_RxDestinationCount; ++routeId) {
        const PduIdType comIPduId = PduR_RxDestinations[routeId];

        if ((comIPduId >= (COM_RX_IPDU_COUNT)) || assignedIPdus[comIPduId]) {
            return FALSE;
        }
        assignedIPdus[comIPduId] = TRUE;
    }
#endif /* (PDUR_RX_ROUTE_COUNT) > 0u */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    /* IF and TP share the Com receive ID space. Reject aliases so a
     * callback can only reach its own session (SWS_PduR_00673). */
    for (uint32 id = 0u; id < (PDUR_TP_RX_ROUTE_COUNT); ++id) {
        const PduIdType dest = PduR_TpRxRoutes[id].ComId;
        if ((dest >= (COM_RX_IPDU_COUNT)) || assignedIPdus[dest]) {
            return FALSE;
        }
        assignedIPdus[dest] = TRUE;
    }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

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
    /* Keep one bit per possible CanTp ID, including holes. The bitmap
     * alone uses 8 KiB for the full ID space.
     * @see ECUC_CanTp_00268 */
    uint32 destinations[((uint32)(CANTP_TX_NSDU_COUNT) + 31u) / 32u] = { 0u };
    for (uint32 i = 0u; i < (PDUR_TP_TX_ROUTE_COUNT); ++i) {
        const uint32 dest = PduR_TpTxRoutes[i].CanTpId;
        const PduIdType ipdu = PduR_TpTxConfirmations[i];
        const uint32 mask = (uint32)1u << (dest % 32u);
        if ((dest >= (uint32)(CANTP_TX_NSDU_COUNT)) ||
            ((destinations[dest / 32u] & mask) != 0u) ||
            (ipdu >= (COM_TX_IPDU_COUNT)) || callbacks[ipdu]) {
            return FALSE;
        }
        destinations[dest / 32u] |= mask;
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

/* MISRA C:2025 R17.11 deviation. Without NORMAL Rx, DET always stops
 * this callback. Keep the C99 signature shared with returning builds. */
void PduR_LSduRRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    /* Block routing even when diagnostics are off (SWS_PduR_00330). */
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                                 PDUR_E_UNINIT);
    }
#if (PDUR_RX_ROUTE_COUNT) > 0u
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
#else
    /* No valid input exists. Reject before inspecting the descriptor. */
    (void)RxPduId;
    (void)PduInfoPtr;
    PDUR_STOP_OR_RETURN_VOID(LSDUR_MODULE_ID, PDUR_SID_RX_INDICATION,
                             PDUR_E_PDU_ID_INVALID);
#endif /* (PDUR_RX_ROUTE_COUNT) > 0u */
}

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* Keep Det's Std_ReturnType separate from the buffer result. Only
 * StartOfReception permits a missing descriptor or requires metadata. */
static Std_ReturnType PduR_CheckTpRx(PduIdType id, uint8 service,
                                     const PduInfoType *info,
                                     const PduLengthType *bufferSizePtr)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN(CANTP_MODULE_ID, service, PDUR_E_UNINIT, E_NOT_OK);
    }
    if (id >= (PDUR_TP_RX_ROUTE_COUNT)) {
        PDUR_STOP_OR_RETURN(CANTP_MODULE_ID, service, PDUR_E_PDU_ID_INVALID,
                            E_NOT_OK);
    }
    if ((bufferSizePtr == NULL_PTR) ||
        ((service == PDUR_SID_COPY_RX_DATA) && (info == NULL_PTR)) ||
        ((info != NULL_PTR) && (info->SduLength != 0u) &&
         (info->SduDataPtr == NULL_PTR)) ||
        ((service == PDUR_SID_TP_START) &&
         PduR_TpRxRoutes[id].RequiresMetaData &&
         ((info == NULL_PTR) || (info->MetaDataPtr == NULL_PTR)))) {
        PDUR_STOP_OR_RETURN(CANTP_MODULE_ID, service, PDUR_E_PARAM_POINTER,
                            E_NOT_OK);
    }
    return E_OK;
}

BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    if (PduR_CheckTpRx(id, PDUR_SID_TP_START, info, bufferSizePtr) != E_OK) {
        return BUFREQ_E_NOT_OK;
    }
    return Com_StartOfReception(PduR_TpRxRoutes[id].ComId, info, TpSduLength,
                                bufferSizePtr);
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    if (PduR_CheckTpRx(id, PDUR_SID_COPY_RX_DATA, info, bufferSizePtr) !=
        E_OK) {
        return BUFREQ_E_NOT_OK;
    }
    return Com_CopyRxData(PduR_TpRxRoutes[id].ComId, info, bufferSizePtr);
}

void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType result)
{
    if (PduR_State != PDUR_ONLINE) {
        PDUR_STOP_OR_RETURN_VOID(CANTP_MODULE_ID, PDUR_SID_TP_RX_INDICATION,
                                 PDUR_E_UNINIT);
    }
    if (id >= (PDUR_TP_RX_ROUTE_COUNT)) {
        PDUR_STOP_OR_RETURN_VOID(CANTP_MODULE_ID, PDUR_SID_TP_RX_INDICATION,
                                 PDUR_E_PDU_ID_INVALID);
    }
    Com_TpRxIndication(PduR_TpRxRoutes[id].ComId, result);
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

#define PDUR_STOP_SEC_CODE
#include "PduR_MemMap.h" /* IWYU pragma: keep */
