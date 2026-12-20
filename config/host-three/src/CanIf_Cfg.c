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
#include "config_table.h"
#include "TxProvision.h"

/* The reception fixture also exercises deferred CAN_ID_32 routes. */
#ifndef AOSAR_TEST_RX_METADATA
#define AOSAR_TEST_RX_METADATA STD_OFF
#endif /* !defined(AOSAR_TEST_RX_METADATA) */

#ifndef AOSAR_HOST_TX_MDT
#define AOSAR_HOST_TX_MDT STD_OFF
#endif /* !defined(AOSAR_HOST_TX_MDT) */

AOSAR_TABLE_CONST CanIf_RxPduConfigType AOSAR_TABLE(CanIf_RxPdus,
                                                    CANIF_RX_PDU_COUNT) = {
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_VehicleStatus){
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && \
    ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .UseCanId32 = TRUE,
        .Match = CANIF_RX_MASK,
        .MaskOrUpper = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x7FEu,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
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
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_BatteryData){
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && \
    ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .UseCanId32 = TRUE,
        .Match = CANIF_RX_RANGE,
        .MaskOrUpper = 0x779u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Hrh = 0u,
        .CanId = 0x777u,
        .MinLength = 3u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_BatteryData,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_BodyNm){
        .Hrh = 0u,
        .CanId = 0x512u,
        .MinLength = 8u,
        .LSduRId = (LSDUR_RX_ROUTE_COUNT) + (NM_PDU_BODY),
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_LegacyNm){
        .Hrh = 0u,
        .CanId = 0x622u,
        .MinLength = 8u,
        .LSduRId = (LSDUR_RX_ROUTE_COUNT) + (NM_PDU_LEGACY),
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_FdStatus){
        .Hrh = 0u,
        .CanId = AOSAR_CAN_FD_FLAG | 0x123u,
        .MinLength = 4u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdStatus,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_FdTail){
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && \
    ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .UseCanId32 = TRUE,
        .Match = CANIF_RX_RANGE,
        .MaskOrUpper = 0x458u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Hrh = 0u,
        .CanId = AOSAR_CAN_FD_FLAG | 0x456u,
        .MinLength = 64u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdTail,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_FdStream){
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && \
    ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .UseCanId32 = TRUE,
        .Match = CANIF_RX_MASK,
        .MaskOrUpper = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x7FEu,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Hrh = 0u,
        .CanId = AOSAR_CAN_FD_FLAG | 0x423u,
        .MinLength = 1u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdStreamRx,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_FdPage){
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && \
    ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .UseCanId32 = TRUE,
        .Match = CANIF_RX_RANGE,
        .MaskOrUpper = 0x425u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Hrh = 0u,
        .CanId = AOSAR_CAN_FD_FLAG | 0x424u,
        .MinLength = 64u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_FdPageRx,
    },
    /* Overlap on purpose. The most specific match is last. */
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_ExtGroup){
#if (CANIF_META_DATA_SUPPORT) == STD_ON
        .UseCanId32 = TRUE,
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
        .Hrh = 0u,
        .CanId = AOSAR_CAN_EXTENDED_FLAG | 0x1FFFFF03u,
        .Match = CANIF_RX_MASK,
        .MaskOrUpper = AOSAR_CAN_EXTENDED_FLAG | 0x1FFFFF01u,
        .MinLength = 1u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_ExtGroup,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_ExtWindow){
#if (CANIF_META_DATA_SUPPORT) == STD_ON
        .UseCanId32 = TRUE,
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
        .Hrh = 0u,
        .CanId = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x1FFFFFF9u,
        .Match = CANIF_RX_RANGE,
        .MaskOrUpper = 0x1FFFFFFFu,
        .MinLength = 2u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_ExtWindow,
    },
    AOSAR_AT(CanIfConf_CanIfRxPduCfg_ExtNode){
        .Hrh = 0u,
        .CanId = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x1FFFFFFBu,
        .MinLength = 3u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_ExtNode,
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
#if (CANIF_META_DATA_SUPPORT) == STD_ON
        .UseCanId32 = TRUE,
#else
        .CanId = 0x421u,
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
        .Length = HOST_COMMAND_BYTES,
        .TriggerTransmit = HOST_PULL_COMMAND,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_Command,
    },
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_FdData){
        .Hth = CANIF_HTH,
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_HOST_TX_MDT) == STD_ON)
        .UseCanId32 = TRUE,
        .CanId = AOSAR_CAN_FD_FLAG | 0x400u,
        .CanIdMask = 0xFFFFFF00u,
#else
        .CanId = AOSAR_CAN_FD_FLAG | 0x422u,
#endif /* Metadata on MDT group routes */
        .Length = 64u,
        .TriggerTransmit = HOST_PULL_DATA,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_FdData,
    },
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_FdStream){
        .Hth = CANIF_HTH,
#if (CANIF_META_DATA_SUPPORT) == STD_ON
        .UseCanId32 = TRUE,
        .CanId = AOSAR_CAN_FD_FLAG | 0x400u,
        .CanIdMask = 0xFFFFFF00u,
#else
        .CanId = AOSAR_CAN_FD_FLAG | 0x423u,
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
        .Length = 64u,
        .TriggerTransmit = HOST_PULL_FD,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_FdStream,
    },
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_FdPage){
        .Hth = CANIF_HTH,
#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_HOST_TX_MDT) == STD_ON)
        .UseCanId32 = TRUE,
        .CanId = AOSAR_CAN_FD_FLAG | 0x400u,
        .CanIdMask = 0xFFFFFF00u,
#else
        .CanId = AOSAR_CAN_FD_FLAG | 0x424u,
#endif /* Metadata on MDT group routes */
        .Length = 64u,
        .TriggerTransmit = HOST_PULL_FD,
        .ConfirmationId = LSduRConf_LSduRPathDestinationPdu_FdPage,
    },
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_BodyNm){
        .Hth = CANIF_HTH,
        .CanId = 0x511u,
        .Length = 8u,
        .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + (NM_PDU_BODY),
    },
    AOSAR_AT(CanIfConf_CanIfTxPduCfg_LegacyNm){
        .Hth = CANIF_HTH,
        .CanId = 0x621u,
        .Length = 8u,
        .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + (NM_PDU_LEGACY),
    }
};

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(CanIf_TxPdus) ==
                   ((CANIF_TX_PDU_COUNT) * sizeof(CanIf_TxPdus[0])),
               "Unexpected CanIf_TxPdus length");
#endif /* AOSAR_COUNT_ROWS */
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
