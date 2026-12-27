/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_com.c
 * @brief Read the recovered Com object built with the host ABI.
 */

#include "Com_Cfg.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"

#include <stdlib.h>

/**
 * @brief Check the selected ECU independently of its table initializers.
 * @retval EXIT_SUCCESS The selected layout, fill bytes and intervals match.
 * @retval EXIT_FAILURE The object has stale counts, layout or Tx configuration.
 */
int main(void)
{
    if ((Com_RxIPduCount != 2u) || (Com_RxSignalCount != 2u) ||
        (Com_RxIPdus[0].Layout.Length != 4u) ||
        (Com_RxIPdus[1].Layout.Length != EXPECTED_LENGTH) ||
        (Com_RxIPdus[1].Layout.FirstRef != 1u) ||
        (Com_RxIPdus[1].Layout.SignalCount != 1u) ||
        (Com_RxSignalRefs[1] != 1u) ||
        (Com_RxSignalConfigs[1].BitPosition != EXPECTED_POSITION) ||
        (Com_RxSignalConfigs[1].BitSize != 8u)) {
        return EXIT_FAILURE;
    }
    _Static_assert(COM_TX_IPDU_COUNT == EXPECTED_TX_COUNT,
                   "Unexpected number of Tx I-PDUs");
#if EXPECTED_TX_COUNT > 0u
    _Static_assert(EXPECTED_TX_COUNT == 2u, "Expected both Tx I-PDUs");
    if ((Com_TxIPdus[0].UnusedAreasDefault != 0u) ||
        (Com_TxIPdus[1].UnusedAreasDefault != 255u) ||
        (Com_TxIPdus[0].FirstTimeoutTicks != 5u) ||
        (Com_TxSignalConfigs[0].TimeoutTicks != 3u) ||
        (Com_TxSignalConfigs[1].TimeoutTicks != 0u) ||
        (Com_TxSignalConfigs[2].TimeoutTicks != 7u)) {
        return EXIT_FAILURE;
    }
#endif /* EXPECTED_TX_COUNT > 0u */
    return EXIT_SUCCESS;
}
