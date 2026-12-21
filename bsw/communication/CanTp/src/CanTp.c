/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file CanTp.c
 * @brief Own the lifetime of a serial CanTp instance.
 */

#include "CanTp.h"
#include "CanTp_Cfg.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "Std_Types.h"
#if defined(AOSAR_CANTP_TABLES)
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#endif /* AOSAR_CANTP_TABLES */
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"

/** @name Service IDs for lifecycle development errors
 * @see SWS_CanTp_00208, SWS_CanTp_00211
 * @{ */
#define CANTP_SID_INIT     0x01u
#define CANTP_SID_SHUTDOWN 0x02u
/** @} */

_Static_assert((CANTP_DEV_ERROR_DETECT) == STD_ON,
               "Invalid CANTP_DEV_ERROR_DETECT");
#elif (CANTP_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((CANTP_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid CANTP_DEV_ERROR_DETECT");
#else
#error "Invalid CANTP_DEV_ERROR_DETECT"
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

_Static_assert(((CANTP_CHANNEL_CAPACITY) > 0) &&
                   ((CANTP_CHANNEL_CAPACITY) <= 65535u),
               "Invalid CanTp channel capacity");

#define CANTP_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

CanTp_RuntimeType CanTp_Runtime;

#define CANTP_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

/* Clear the entire pool even when the next configuration is smaller.
 * No pending direction survives or notifies PduR during a reset.
 * @see SWS_CanTp_00030, SWS_CanTp_00200, SWS_CanTp_00202, SWS_CanTp_00273 */
static void CanTp_ResetChannels(void)
{
    const CanTp_ChannelType idle = { 0 };
    for (uint32 i = 0u; i < (CANTP_CHANNEL_CAPACITY); ++i) {
        CanTp_Runtime.Channels[i] = idle;
    }
#if defined(AOSAR_CANTP_TABLES) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
    for (uint32 i = 0u; i < (LSDUR_TP_TX_ROUTE_COUNT); ++i) {
        CanTp_Runtime.Frames[i] = CANTP_FRAME_FREE;
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
        CanTp_Runtime.OverflowUs[i] = 0u;
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    }
#endif /* Configured Tx frames */
}

void CanTp_Init(const CanTp_ConfigType *CfgPtr)
{
    /* The ECU checker owns wire and peer validation. Check scheduling
     * bounds before releasing any live configuration.
     * @see SWS_CanTp_00111, SWS_CanTp_00170, SWS_CanTp_00293 */
    boolean valid = CanTp_ValidateChannels(CfgPtr);
#if defined(AOSAR_CANTP_TABLES)
    if (valid) {
        valid = (CfgPtr->RxFrames.Count == (LSDUR_TP_RX_ROUTE_COUNT)) &&
                (CfgPtr->TxFrames.Count == (LSDUR_TP_TX_ROUTE_COUNT));
    }
#endif /* AOSAR_CANTP_TABLES */
    if (valid) {
        CanTp_ResetChannels();
        CanTp_Runtime.Config = CfgPtr;
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
        /* Reset connections before the non-returning development stop.
         * @see SWS_CanTp_00111, SWS_CanTp_00273, SWS_BSW_00264 */
        if (CanTp_Runtime.State == CANTP_ON) {
            (void)Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_INIT,
                                  CANTP_E_ALREADY_INITIALIZED);
        }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
        CanTp_Runtime.State = CANTP_ON;
    }
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    else {
        (void)Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_INIT,
                              CANTP_E_INIT_FAILED);
    }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}

void CanTp_Shutdown(void)
{
    if (CanTp_Runtime.State == CANTP_ON) {
        CanTp_ResetChannels();
        CanTp_Runtime.Config = NULL_PTR;
        CanTp_Runtime.State = CANTP_OFF;
    }
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    else {
        (void)Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_SHUTDOWN,
                              CANTP_E_UNINIT);
    }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */
