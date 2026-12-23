/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file derive_cantp.c
 * @brief Derive the channel count from the native ECU table objects.
 * @see SWS_CanTp_00289
 */
#include "CanTp.h"
#include "CanTp_Config.h"
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#include "Std_Types.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    /* Only the probe sees a zero placeholder. Never accept a literal
     * channel count in place of the generated value. */
    uint16 count = 0u;
    if ((CanTp_Config.ChannelCount == 0u) &&
        (CanTp_Config.Rx.Count <= (PDUR_TP_RX_ROUTE_COUNT)) &&
        (CanTp_Config.Tx.Count <= (PDUR_TP_TX_ROUTE_COUNT)) &&
        (CanTp_Config.RxFrames.Count == (LSDUR_TP_RX_ROUTE_COUNT)) &&
        (CanTp_Config.TxFrames.Count == (LSDUR_TP_TX_ROUTE_COUNT))) {
        count = CanTp_DeriveChannelCount(&CanTp_Config);
    }
    if ((printf("%u\n", (unsigned int)count) < 0) || (fflush(stdout) != 0)) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
