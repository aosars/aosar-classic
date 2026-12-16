/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Trcv.c
 * @brief Match CanIf transceiver indications to the pending network step.
 */

#include "CanSM_Cfg.h"
#include "Std_Types.h"

#if CANSM_TRCV_SUPPORT == STD_ON
#include "CanSM_CanIf.h"
#include "CanSM_Internal.h"
#include "CanSM_NetworkConfig.h"
#include "Can_GeneralTypes.h"
#if CANSM_DEV_ERROR_DETECT == STD_ON
#include "CanSM.h"
#endif /* CANSM_DEV_ERROR_DETECT == STD_ON */
#ifdef CANSM_TRCV_HEADER
#include CANSM_TRCV_HEADER
#else
#include "CanNm.h"
#endif /* defined(CANSM_TRCV_HEADER) */

#define CANSM_SID_CONFIRM_PN 0x06u
#define CANSM_SID_CLEAR_WUF  0x08u
#define CANSM_SID_TRCV_MODE  0x09u
#define CANSM_SID_CHECK_WUF  0x0Au

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

static CanSM_NetworkType *CanSM_FindTransceiver(uint8 id, uint8 serviceId)
{
#if CANSM_DEV_ERROR_DETECT != STD_ON
    (void)serviceId;
#endif /* CANSM_DEV_ERROR_DETECT != STD_ON */
    if (CanSM_Networks[0].Phase == CANSM_UNINITIALIZED) {
        CANSM_REPORT(serviceId, CANSM_E_UNINIT);
        return NULL_PTR;
    }
    for (uint32 i = 0u; i < CANSM_NETWORK_COUNT; ++i) {
        const CanSM_TransceiverConfigType *trcv =
            CanSM_NetworkConfigs[i].Transceiver;
        if (trcv != NULL_PTR && trcv->Id == id) {
            return &CanSM_Networks[i];
        }
    }
    CANSM_REPORT(serviceId, CANSM_E_PARAM_TRANSCEIVER);
    return NULL_PTR;
}

void CanSM_TransceiverModeIndication(uint8 TransceiverId,
                                     CanTrcv_TrcvModeType TransceiverMode)
{
    CanSM_NetworkType *net =
        CanSM_FindTransceiver(TransceiverId, CANSM_SID_TRCV_MODE);
    if (net == NULL_PTR || net->TrcvRequest.Attempts == 0u) {
        return;
    }
    if ((TransceiverMode == CANTRCV_TRCVMODE_NORMAL &&
         (net->Phase == CANSM_UP_NORMAL || net->Phase == CANSM_DOWN_NORMAL)) ||
        (TransceiverMode == CANTRCV_TRCVMODE_STANDBY &&
         net->Phase == CANSM_DOWN_STANDBY)) {
        net->TrcvIndicated = TRUE;
    }
}

void CanSM_ClearTrcvWufFlagIndication(uint8 Transceiver)
{
    CanSM_NetworkType *net =
        CanSM_FindTransceiver(Transceiver, CANSM_SID_CLEAR_WUF);
    if (net != NULL_PTR && net->Phase == CANSM_CLEAR_WUF &&
        net->TrcvRequest.Attempts != 0u) {
        net->TrcvIndicated = TRUE;
    }
}

void CanSM_CheckTransceiverWakeFlagIndication(uint8 Transceiver)
{
    CanSM_NetworkType *net =
        CanSM_FindTransceiver(Transceiver, CANSM_SID_CHECK_WUF);
    if (net != NULL_PTR && net->TrcvRequest.Attempts != 0u &&
        (net->Phase == CANSM_CHECK_SLEEP ||
         net->Phase == CANSM_CHECK_TIMEOUT)) {
        net->TrcvIndicated = TRUE;
    }
}

void CanSM_ConfirmPnAvailability(uint8 TransceiverId)
{
    const CanSM_NetworkType *net =
        CanSM_FindTransceiver(TransceiverId, CANSM_SID_CONFIRM_PN);
    if (net != NULL_PTR) {
        CanNm_ConfirmPnAvailability(net->Config->Handle);
    }
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
#endif                    /* CANSM_TRCV_SUPPORT == STD_ON */
