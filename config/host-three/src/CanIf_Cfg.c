/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.c
 * @brief Bind CanIf receive and transmit handles for the host-three ECU.
 */

#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "Can_GeneralTypes.h"
#include "LSduR_Cfg.h"
#include "Nm_Cfg.h"
#include "Std_Types.h"

const CanIf_RxPduConfigType CanIf_RxPdus[] = {
    [CanIfConf_CanIfRxPduCfg_VehicleStatus] = {
        .Hrh = 0u,
        .CanId = 0x123u,
        .MinLength = 4u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_VehicleStatus,
    },
    [CanIfConf_CanIfRxPduCfg_WheelData] = {
        .Hrh = 0u,
        .CanId = 0x456u,
        .MinLength = 2u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_WheelData,
    },
    [CanIfConf_CanIfRxPduCfg_BatteryData] = {
        .Hrh = 0u,
        .CanId = 0x777u,
        .MinLength = 3u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_BatteryData,
    },
    [CanIfConf_CanIfRxPduCfg_BodyNm] = {
        .Hrh = 0u, .CanId = 0x512u, .MinLength = 8u,
        .LSduRId = LSDUR_RX_ROUTE_COUNT + NM_PDU_BODY,
    },
    [CanIfConf_CanIfRxPduCfg_LegacyNm] = {
        .Hrh = 0u, .CanId = 0x622u, .MinLength = 8u,
        .LSduRId = LSDUR_RX_ROUTE_COUNT + NM_PDU_LEGACY,
    },
    [CanIfConf_CanIfRxPduCfg_FdStatus] = {
        .Hrh = 0u,
        .CanId = AOSAR_CAN_FD_FLAG | 0x123u,
        .MinLength = 4u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdStatus,
    },
    [CanIfConf_CanIfRxPduCfg_FdTail] = {
        .Hrh = 0u,
        .CanId = AOSAR_CAN_FD_FLAG | 0x456u,
        .MinLength = 64u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdTail,
    },
    [CanIfConf_CanIfRxPduCfg_FdStream] = {
        .Hrh = 0u, .CanId = AOSAR_CAN_FD_FLAG | 0x423u, .MinLength = 1u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdStreamRx,
    },
    [CanIfConf_CanIfRxPduCfg_FdPage] = {
        .Hrh = 0u, .CanId = AOSAR_CAN_FD_FLAG | 0x424u, .MinLength = 64u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdPageRx,
    },
    /* Overlap on purpose. The most specific match is last. */
    [CanIfConf_CanIfRxPduCfg_ExtGroup] = {
        .Hrh = 0u,
        .CanId = AOSAR_CAN_EXTENDED_FLAG | 0x1FFFFF03u,
        .Match = CANIF_RX_MASK,
        .MaskOrUpper = AOSAR_CAN_EXTENDED_FLAG | 0x1FFFFF01u,
        .MinLength = 1u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_ExtGroup,
    },
    [CanIfConf_CanIfRxPduCfg_ExtWindow] = {
        .Hrh = 0u,
        .CanId = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x1FFFFFF9u,
        .Match = CANIF_RX_RANGE,
        .MaskOrUpper = 0x1FFFFFFFu,
        .MinLength = 2u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_ExtWindow,
    },
    [CanIfConf_CanIfRxPduCfg_ExtNode] = {
        .Hrh = 0u,
        .CanId = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x1FFFFFFBu,
        .MinLength = 3u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_ExtNode,
    }
};

_Static_assert(sizeof(CanIf_RxPdus) ==
                   CANIF_RX_PDU_COUNT * sizeof(CanIf_RxPdus[0]),
               "Unexpected CanIf table length");
const uint32 CanIf_RxPduCount = CANIF_RX_PDU_COUNT;

#if CANIF_TX_PDU_COUNT > 0u
const CanIf_TxPduConfigType CanIf_TxPdus[] = {
    [CanIfConf_CanIfTxPduCfg_Command] = {
        .Hth = CANIF_HTH,
        .CanId = 0x421u,
        .Length = 3u,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_Command,
    },
    [CanIfConf_CanIfTxPduCfg_FdData] = {
        .Hth = CANIF_HTH,
        .CanId = AOSAR_CAN_FD_FLAG | 0x422u,
        .Length = 64u,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_FdData,
    },
    [CanIfConf_CanIfTxPduCfg_FdStream] = {
        .Hth = CANIF_HTH, .CanId = AOSAR_CAN_FD_FLAG | 0x423u, .Length = 64u,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_FdStream,
    },
    [CanIfConf_CanIfTxPduCfg_FdPage] = {
        .Hth = CANIF_HTH, .CanId = AOSAR_CAN_FD_FLAG | 0x424u, .Length = 64u,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_FdPage,
    },
    [CanIfConf_CanIfTxPduCfg_BodyNm] = {
        .Hth = CANIF_HTH, .CanId = 0x511u, .Length = 8u,
        .ConfirmationId = LSDUR_TX_ROUTE_COUNT + NM_PDU_BODY,
    },
    [CanIfConf_CanIfTxPduCfg_LegacyNm] = {
        .Hth = CANIF_HTH, .CanId = 0x621u, .Length = 8u,
        .ConfirmationId = LSDUR_TX_ROUTE_COUNT + NM_PDU_LEGACY,
    }
};

_Static_assert(sizeof(CanIf_TxPdus) ==
                   CANIF_TX_PDU_COUNT * sizeof(CanIf_TxPdus[0]),
               "Unexpected CanIf_TxPdus length");
#endif /* CANIF_TX_PDU_COUNT > 0u */
