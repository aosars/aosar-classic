/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.c
 * @brief Place data and reverse FC after the enabled NORMAL routes.
 */
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"
#include "config_table.h"

const uint32 CanIf_RxPduCount = CANIF_RX_PDU_COUNT;
AOSAR_TABLE_CONST CanIf_RxPduConfigType AOSAR_TABLE(CanIf_RxPdus,
                                                    CANIF_RX_PDU_COUNT) = {
#if (CANIF_RX_PDU_COUNT) > (LSDUR_TP_RX_ROUTE_COUNT)
    { .CanId = 1u, .MinLength = 1u, .LSduRId = 0u },
    { .CanId = 2u, .MinLength = 1u, .LSduRId = 1u },
#endif /* (CANIF_RX_PDU_COUNT) > (LSDUR_TP_RX_ROUTE_COUNT) */
    { .CanId = 0x301u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 0u },
    { .CanId = 0x40000302u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 5u },
    { .CanId = 0x303u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 2u },
    { .CanId = 0x304u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 3u },
    { .CanId = 0x305u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 4u },
    { .CanId = 0x311u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 1u },
    { .CanId = 0x40000312u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 6u },
    { .CanId = 0x313u,
      .MinLength = 1u,
      .LSduRId = (LSDUR_RX_ROUTE_COUNT) + 7u },
};

AOSAR_TABLE_CONST CanIf_TxPduConfigType AOSAR_TABLE(CanIf_TxPdus,
                                                    CANIF_TX_PDU_COUNT) = {
#if (CANIF_TX_PDU_COUNT) > (LSDUR_TP_TX_ROUTE_COUNT)
    { .CanId = 1u, .Hth = CANIF_HTH, .Length = 1u, .ConfirmationId = 0u },
    { .CanId = 2u, .Hth = CANIF_HTH, .Length = 1u, .ConfirmationId = 1u },
#endif /* (CANIF_TX_PDU_COUNT) > (LSDUR_TP_TX_ROUTE_COUNT) */
    { .CanId = 0x301u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 4u },
    { .CanId = 0x40000302u,
      .Hth = CANIF_HTH,
      .Length = 64u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 5u },
    { .CanId = 0x303u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 6u },
    { .CanId = 0x304u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 7u },
    { .CanId = 0x311u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 0u },
    { .CanId = 0x40000312u,
      .Hth = CANIF_HTH,
      .Length = 64u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 1u },
    { .CanId = 0x313u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 2u },
    { .CanId = 0x314u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 3u },
};

#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(CanIf_RxPdus, CANIF_RX_PDU_COUNT);
AOSAR_CHECK_TABLE(CanIf_TxPdus, CANIF_TX_PDU_COUNT);
#endif /* AOSAR_COUNT_ROWS */
