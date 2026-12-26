/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_com.c
 * @brief Read the recovered Com object built with the host ABI.
 */

#include "Com_RxConfig.h"

#include <stdlib.h>

/**
 * @brief Check the selected ECU independently of its table initializers.
 * @retval EXIT_SUCCESS The last byte matches the selected ECU layout.
 * @retval EXIT_FAILURE A count, reference or signal layout is stale.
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
    return EXIT_SUCCESS;
}
