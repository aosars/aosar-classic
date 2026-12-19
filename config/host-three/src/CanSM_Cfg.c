/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Cfg.c
 * @brief Configure host controller ownership and bus-off recovery.
 */

#include "CanSM_Cfg.h"
#include "CanSM_NetworkConfig.h"
#include "CanIf_Cfg.h"
#include "Std_Types.h"
#include "config_table.h"

AOSAR_TABLE_CONST
uint8 AOSAR_TABLE(CanSM_ControllerIds,
                  CANSM_CONTROLLER_COUNT) = { CANIF_CONTROLLER_ID };

#if (CANSM_TRCV_SUPPORT) == STD_ON
static const CanSM_TransceiverConfigType CanSM_Transceiver = {
    .Id = CANSM_TRCV_ID, .PnEnabled = TRUE
};
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

AOSAR_TABLE_CONST CanSM_NetworkConfigType AOSAR_TABLE(CanSM_NetworkConfigs,
                                                      CANSM_NETWORK_COUNT) = { {
    .Handle = CANSM_NETWORK_HANDLE,
#if (CANSM_TRCV_SUPPORT) == STD_ON
    .Transceiver = &CanSM_Transceiver,
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
    .ControllerCount = 1u,
    .BorCounterL1ToL2 = 2u,
    .BorTimeL1Ms = 20u,
    .BorTimeL2Ms = 50u,
    .BorTimeTxEnsuredMs = 30u,
    .BorTxConfirmationPolling = (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) ==
                                STD_ON,
} };

#ifdef AOSAR_COUNT_ROWS
_Static_assert((sizeof(CanSM_ControllerIds) / sizeof(CanSM_ControllerIds[0])) ==
                   (CANSM_CONTROLLER_COUNT),
               "Unexpected controller count");
_Static_assert((sizeof(CanSM_NetworkConfigs) /
                sizeof(CanSM_NetworkConfigs[0])) == (CANSM_NETWORK_COUNT),
               "Unexpected network count");
#endif /* AOSAR_COUNT_ROWS */
