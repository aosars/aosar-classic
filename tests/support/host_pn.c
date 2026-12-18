/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_pn.c
 * @brief Complete simulated PN requests inline on the serial host task.
 */

#include "CanSM_Cfg.h"
#include "Std_Types.h"

#if (CANSM_TRCV_SUPPORT) == STD_ON
#include "host_pn.h"
#include "Aosar_HostCanPn.h"
#include "CanSM_CanIf.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"

static boolean available;

boolean host_pn_available(void)
{
    return available;
}

Std_ReturnType CanIf_SetTrcvMode(uint8 TransceiverId,
                                 CanTrcv_TrcvModeType TransceiverMode)
{
    if (TransceiverId != CANSM_TRCV_ID) {
        return E_NOT_OK;
    }
    CanSM_TransceiverModeIndication(TransceiverId, TransceiverMode);
    if (TransceiverMode == CANTRCV_TRCVMODE_NORMAL) {
        CanSM_ConfirmPnAvailability(TransceiverId);
    }
    return E_OK;
}

Std_ReturnType CanIf_ClearTrcvWufFlag(uint8 TransceiverId)
{
    if (TransceiverId != CANSM_TRCV_ID) {
        return E_NOT_OK;
    }
    CanSM_ClearTrcvWufFlagIndication(TransceiverId);
    return E_OK;
}

Std_ReturnType CanIf_CheckTrcvWakeFlag(uint8 TransceiverId)
{
    if (TransceiverId != CANSM_TRCV_ID) {
        return E_NOT_OK;
    }
    CanSM_CheckTransceiverWakeFlagIndication(TransceiverId);
    return E_OK;
}

void CanNm_ConfirmPnAvailability(NetworkHandleType nmChannelHandle)
{
    available = nmChannelHandle == CANSM_NETWORK_HANDLE;
}
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
