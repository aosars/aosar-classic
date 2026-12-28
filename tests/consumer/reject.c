/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file reject.c
 * @brief Check initialization with a single missing application binding.
 */

#include "receiver.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Std_Types.h"

#include <stdlib.h>

int main(void)
{
    uint8 value = 0xA5u;
    if ((receiver_start() == 0) || (Com_GetStatus() != COM_UNINIT) ||
        (Com_ReceiveSignal(ComConf_ComSignal_StatusByte, &value) !=
         COM_SERVICE_NOT_AVAILABLE) ||
        (value != 0xA5u)) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
