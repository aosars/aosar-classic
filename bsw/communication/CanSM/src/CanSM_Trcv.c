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
 * @file CanSM_Trcv.c
 * @brief Match CanIf transceiver indications to the pending network step.
 */

#include "CanSM_Cfg.h"
#include "Std_Types.h"

#if (CANSM_TRCV_SUPPORT) == STD_ON
#include "CanSM_CanIf.h"
#include "CanSM_Internal.h"
#include "CanSM_NetworkConfig.h"
#include "Can_GeneralTypes.h"
#include "CanSM.h"
#ifdef CANSM_TRCV_HEADER
#include CANSM_TRCV_HEADER
#else
#include "CanNm.h"
#endif /* defined(CANSM_TRCV_HEADER) */

#if (CANSM_DEV_ERROR_DETECT) == STD_ON
#define CANSM_SID_CONFIRM_PN 0x06u
#define CANSM_SID_CLEAR_WUF  0x08u
#define CANSM_SID_TRCV_MODE  0x09u
#define CANSM_SID_CHECK_WUF  0x0Au
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_ON */

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

/**
 * @brief Find the network without terminating the calling service.
 * @param[in] id CanIf transceiver identifier.
 * @param[out] net Non-null output, written only on success.
 * @return Zero on success, otherwise the development error ID.
 */
static uint8 CanSM_FindTransceiver(uint8 id, CanSM_NetworkType **net)
{
    if (CanSM_Networks[0].Phase == CANSM_UNINITIALIZED) {
        return CANSM_E_UNINIT;
    }
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        const CanSM_TransceiverConfigType *trcv =
            CanSM_NetworkConfigs[i].Transceiver;
        if ((trcv != NULL_PTR) && (trcv->Id == id)) {
            *net = &CanSM_Networks[i];
            return 0u;
        }
    }
    return CANSM_E_PARAM_TRANSCEIVER;
}

void CanSM_TransceiverModeIndication(uint8 TransceiverId,
                                     CanTrcv_TrcvModeType TransceiverMode)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindTransceiver(TransceiverId, &net);
    if (error == 0u) {
        if (net->TrcvRequest.Attempts == 0u) {
            return;
        }
        if (((TransceiverMode == CANTRCV_TRCVMODE_NORMAL) &&
             ((net->Phase == CANSM_UP_NORMAL) ||
              (net->Phase == CANSM_DOWN_NORMAL))) ||
            ((TransceiverMode == CANTRCV_TRCVMODE_STANDBY) &&
             (net->Phase == CANSM_DOWN_STANDBY))) {
            net->TrcvIndicated = TRUE;
        }
    } else {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_TRCV_MODE, error);
    }
}

void CanSM_ClearTrcvWufFlagIndication(uint8 Transceiver)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindTransceiver(Transceiver, &net);
    if (error == 0u) {
        if ((net->Phase == CANSM_CLEAR_WUF) &&
            (net->TrcvRequest.Attempts != 0u)) {
            net->TrcvIndicated = TRUE;
        }
    } else {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_CLEAR_WUF, error);
    }
}

void CanSM_CheckTransceiverWakeFlagIndication(uint8 Transceiver)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindTransceiver(Transceiver, &net);
    if (error == 0u) {
        if ((net->TrcvRequest.Attempts != 0u) &&
            ((net->Phase == CANSM_CHECK_SLEEP) ||
             (net->Phase == CANSM_CHECK_TIMEOUT))) {
            net->TrcvIndicated = TRUE;
        }
    } else {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_CHECK_WUF, error);
    }
}

void CanSM_ConfirmPnAvailability(uint8 TransceiverId)
{
    CanSM_NetworkType *net;
    const uint8 error = CanSM_FindTransceiver(TransceiverId, &net);
    if (error == 0u) {
        CanNm_ConfirmPnAvailability(net->Config->Handle);
    } else {
        CANSM_STOP_OR_RETURN_VOID(CANSM_SID_CONFIRM_PN, error);
    }
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
#endif                    /* (CANSM_TRCV_SUPPORT) == STD_ON */
