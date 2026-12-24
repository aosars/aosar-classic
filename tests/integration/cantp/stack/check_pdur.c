/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_pdur.c
 * @brief Check both CanTp IDs and PduR after an incremental build.
 * @see ECUC_CanTp_00301, ECUC_CanTp_00268, SWS_CanTp_00147,
 * SWS_PduR_00326, SWS_PduR_00330
 */
#include "CanTp_Config.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "PduR.h"
#include "PduR_LSduR.h"
#include "PduR_TxConfig.h"
#include "Std_Types.h"

static uint32 deliveries;

void Com_RxIndication(PduIdType id, const PduInfoType *info)
{
    if ((id == 0u) && (info != NULL_PTR)) {
        ++deliveries;
    }
}

/* Initialization must not start a TP transfer. */
BufReq_ReturnType Com_StartOfReception(PduIdType id, const PduInfoType *info,
                                       PduLengthType length,
                                       PduLengthType *available)
{
    (void)id;
    (void)info;
    (void)length;
    (void)available;
    return BUFREQ_E_NOT_OK;
}

BufReq_ReturnType Com_CopyRxData(PduIdType id, const PduInfoType *info,
                                 PduLengthType *available)
{
    (void)id;
    (void)info;
    (void)available;
    return BUFREQ_E_NOT_OK;
}

void Com_TpRxIndication(PduIdType id, Std_ReturnType result)
{
    (void)id;
    (void)result;
}

int main(void)
{
    uint8 data = 0u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };

    if ((CanTp_Config.Rx.Count != 5u) || (CanTp_Config.Tx.Count != 5u) ||
        (CanTp_Config.Rx.Items == NULL_PTR) ||
        (CanTp_Config.Tx.Items == NULL_PTR) ||
        (CanTp_Config.Rx.Items[4].Link.Id != EXPECTED_RX) ||
        (CanTp_Config.Tx.Items[4].Link.Id != EXPECTED_TX) ||
        (PduR_TpTxRoutes[4].CanTpId != EXPECTED_TX)) {
        return 1;
    }
    /* A rejected TP destination leaves even the valid IF route offline. */
    PduR_Init(NULL_PTR);
    PduR_LSduRRxIndication(0u, &pdu);
    return (deliveries == 1u) ? 0 : 1;
}
