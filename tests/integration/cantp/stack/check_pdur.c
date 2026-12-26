/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_pdur.c
 * @brief Check N-SDU IDs, callbacks and PduR targets after a rebuild.
 * @see ECUC_CanTp_00301, ECUC_CanTp_00268, SWS_CanTp_00147,
 * SWS_PduR_00326, SWS_PduR_00330, SWS_PduR_00673, SWS_PduR_00301,
 * SWS_PduR_00828
 */
#include "CanTp_Config.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "PduR.h"
#include "PduR_LSduR.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Std_Types.h"
#include "stack.h"

#include <string.h>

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

/**
 * @brief Try each occupied ID on row five of each linked table.
 * @pre Both directions have five valid rows. Only local copies are edited.
 * @retval TRUE All collisions fail and the restored copy validates.
 * @retval FALSE A collision passed or the restored copy was invalid.
 * @see SWS_CanTp_00147, ECUC_CanTp_00301, ECUC_CanTp_00268
 */
static boolean rejects_duplicates(void)
{
    CanTp_RxNSduType rx[5];
    CanTp_TxNSduType tx[5];
    CanTp_ConfigType cfg = CanTp_Config;
    (void)memcpy(rx, cfg.Rx.Items, sizeof(rx));
    (void)memcpy(tx, cfg.Tx.Items, sizeof(tx));
    cfg.Rx.Items = rx;
    cfg.Tx.Items = tx;
    for (uint32 i = 0u; i < 4u; ++i) {
        rx[4].Link.Id = rx[i].Link.Id;
        if (CanTp_DeriveChannelCount(&cfg) != 0u) {
            return FALSE;
        }
        rx[4].Link.Id = CanTp_Config.Rx.Items[4].Link.Id;
        tx[4].Link.Id = tx[i].Link.Id;
        if (CanTp_DeriveChannelCount(&cfg) != 0u) {
            return FALSE;
        }
        tx[4].Link.Id = CanTp_Config.Tx.Items[4].Link.Id;
    }
    return CanTp_ValidateChannels(&cfg);
}

/**
 * @brief Check the five linked routes against the expected ECU bindings.
 * @retval 0 All bindings and the PduR initialization probe passed.
 * @retval 1 A table, N-SDU, callback, duplicate or initialization check failed.
 * @retval 2 A TP reception targets the wrong Com I-PDU.
 * @retval 3 A TP confirmation targets the wrong Com I-PDU.
 * @retval 4 A TP reception has the wrong metadata requirement.
 */
int main(void)
{
    const PduIdType com[5] = { CLASSIC, FD, FIXED, NORMAL_FIXED, MIXED };
    /* Only Normal Fixed and Mixed 29 use generic SDU addresses here. */
    const boolean metadata[5] = { FALSE, FALSE, FALSE, TRUE, TRUE };
    const PduIdType rx[5] = { EXPECTED_FIXED, EXPECTED_RX };
    const PduIdType tx[5] = { EXPECTED_FIXED, EXPECTED_TX };
    uint8 data = 0u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };

    if ((CanTp_Config.Rx.Count != 5u) || (CanTp_Config.Tx.Count != 5u) ||
        (CanTp_Config.Rx.Items == NULL_PTR) ||
        (CanTp_Config.Tx.Items == NULL_PTR)) {
        return 1;
    }
    /* ADR-52. Sparse N-SDU IDs must leave both callback maps dense. */
    for (uint32 i = 0u; i < 5u; ++i) {
        if ((CanTp_Config.Rx.Items[i].Link.Id != rx[i]) ||
            (CanTp_Config.Tx.Items[i].Link.Id != tx[i]) ||
            (CanTp_Config.Rx.Items[i].Link.CallbackId != i) ||
            (CanTp_Config.Tx.Items[i].Link.CallbackId != i) ||
            (PduR_TpTxRoutes[i].CanTpId != tx[i])) {
            return 1;
        }
        /* ADR-67/68. Distinguish each target-only change in cross.cmake.
         * Both callback maps use the same Com IDs in this ECU. */
        if (PduR_TpRxRoutes[i].ComId != com[i]) {
            return 2;
        }
        if (PduR_TpTxConfirmations[i] != com[i]) {
            return 3;
        }
        if (PduR_TpRxRoutes[i].RequiresMetaData != metadata[i]) {
            return 4;
        }
    }
    if (!rejects_duplicates()) {
        return 1;
    }
    /* A rejected TP destination leaves even the valid IF route offline. */
    PduR_Init(NULL_PTR);
    PduR_LSduRRxIndication(0u, &pdu);
    return (deliveries == 1u) ? 0 : 1;
}
