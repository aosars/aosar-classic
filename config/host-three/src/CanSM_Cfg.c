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

const uint8 CanSM_ControllerIds[] = { CANIF_CONTROLLER_ID };

const CanSM_NetworkConfigType CanSM_NetworkConfigs[] = { {
    .Handle = CANSM_NETWORK_HANDLE,
    .ControllerCount = 1u,
    .BorCounterL1ToL2 = 2u,
    .BorTimeL1Ms = 20u,
    .BorTimeL2Ms = 50u,
    .BorTimeTxEnsuredMs = 30u,
    .BorTxConfirmationPolling =
        (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT == STD_ON),
} };

_Static_assert(sizeof(CanSM_ControllerIds) / sizeof(CanSM_ControllerIds[0]) ==
                   CANSM_CONTROLLER_COUNT,
               "Unexpected controller count");
_Static_assert(sizeof(CanSM_NetworkConfigs) / sizeof(CanSM_NetworkConfigs[0]) ==
                   CANSM_NETWORK_COUNT,
               "Unexpected network count");
