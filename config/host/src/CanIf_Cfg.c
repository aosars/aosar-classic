/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.c
 * @brief Bind CanIf receive and transmit handles for the host ECU.
 */

#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"
#include "config_table.h"

AOSAR_TABLE_CONST CanIf_RxPduConfigType AOSAR_TABLE(CanIf_RxPdus,
                                                    CANIF_RX_PDU_COUNT) = {
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_VehicleStatus){
        .Hrh = 0u,
        .CanId = 0x123u,
        .MinLength = 4u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_VehicleStatus,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_WheelData){
        .Hrh = 0u,
        .CanId = 0x456u,
        .MinLength = 2u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_WheelData,
    }
};

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(CanIf_RxPdus) ==
                   ((CANIF_RX_PDU_COUNT) * sizeof(CanIf_RxPdus[0])),
               "Unexpected CanIf table length");
#endif /* AOSAR_COUNT_ROWS */
const uint32 CanIf_RxPduCount = CANIF_RX_PDU_COUNT;

#if (CANIF_TX_PDU_COUNT) > 0u
AOSAR_TABLE_CONST CanIf_TxPduConfigType AOSAR_TABLE(CanIf_TxPdus,
                                                    CANIF_TX_PDU_COUNT) = {
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_Command){
        .Hth = CANIF_HTH,
        .CanId = 0x321u,
        .Length = 3u,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_Command,
    },
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_Limit){
        .Hth = CANIF_HTH,
        .CanId = 0x322u,
        .Length = 2u,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_Limit,
    }
};

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(CanIf_TxPdus) ==
                   ((CANIF_TX_PDU_COUNT) * sizeof(CanIf_TxPdus[0])),
               "Unexpected CanIf_TxPdus length");
#endif /* AOSAR_COUNT_ROWS */
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
