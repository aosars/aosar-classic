/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_com.c
 * @brief Read the recovered Com object built with the host ABI.
 */

#include "Com_RxConfig.h"
#include "Com_TxConfig.h"

#include <stdlib.h>

/**
 * @brief Check the selected ECU independently of its table initializers.
 * @retval EXIT_SUCCESS The selected ECU layout and fill bytes match.
 * @retval EXIT_FAILURE A count, reference, layout or fill byte is stale.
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
#if EXPECTED_LENGTH == 2u
    _Static_assert(COM_TX_IPDU_COUNT == 2u, "Expected both Tx I-PDUs");
    if ((Com_TxIPdus[0].UnusedAreasDefault != 0u) ||
        (Com_TxIPdus[1].UnusedAreasDefault != 255u)) {
        return EXIT_FAILURE;
    }
#else
    _Static_assert(COM_TX_IPDU_COUNT == 0u, "Expected a receive-only ECU");
#endif /* EXPECTED_LENGTH == 2u */
    return EXIT_SUCCESS;
}
