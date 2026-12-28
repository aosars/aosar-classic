/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file network_tables.c
 * @brief Bind the same Classic and FD PDUs to independent or grouped networks.
 */

#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "CanSM_Cfg.h"
#include "CanSM_NetworkConfig.h"
#include "Can_GeneralTypes.h"
#include "Std_Types.h"

/* Public IDs, state slots, network order and confirmation IDs differ. */
const uint8 CanIf_ControllerIds[CANIF_CONTROLLER_COUNT] = { 0u,
                                                            TEST_SECOND_ID };
const uint8 CanIf_HohControllers[CANIF_HRH_COUNT + CANIF_HTH_COUNT] = {
    0u, TEST_SECOND_ID, TEST_SECOND_ID, 0u
};
const uint32 CanIf_RxPduCount = CANIF_RX_PDU_COUNT;
const CanIf_RxPduConfigType CanIf_RxPdus[CANIF_RX_PDU_COUNT] = {
    { .Hrh = 0u, .CanId = 0x123u, .MinLength = 1u, .LSduRId = 1u },
    { .Hrh = 1u, .CanId = 0x123u, .MinLength = 1u, .LSduRId = 0u }
};
const CanIf_TxPduConfigType CanIf_TxPdus[CANIF_TX_PDU_COUNT] = {
    { .Hth = 2u,
      .CanId = AOSAR_CAN_FD_FLAG | 0x321u,
      .Length = 12u,
      .ConfirmationId = 1u },
    { .Hth = 3u, .CanId = 0x321u, .Length = 8u, .ConfirmationId = 0u }
};

const uint8 CanSM_ControllerIds[CANSM_CONTROLLER_COUNT] = { TEST_SECOND_ID,
                                                            0u };
const CanSM_NetworkConfigType CanSM_NetworkConfigs[CANSM_NETWORK_COUNT] = {
#ifdef TEST_GROUPED
    { .Handle = 7u,
      .ControllerCount = 2u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 21u,
      .BorTimeL2Ms = 47u,
      .BorTxConfirmationPolling = TRUE }
#else
    { .Handle = 3u,
      .ControllerCount = 1u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 40u,
      .BorTimeL2Ms = 90u,
      .BorTxConfirmationPolling = TRUE },
    { .Handle = 7u,
      .ControllerCount = 1u,
      .BorCounterL1ToL2 = 2u,
      .BorTimeL1Ms = 21u,
      .BorTimeL2Ms = 47u,
      .BorTimeTxEnsuredMs = 31u }
#endif /* defined(TEST_GROUPED) */
};
