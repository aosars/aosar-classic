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
 * @file CanNm.c
 * @brief Process AUTOSAR CAN NM state transitions on a serial schedule.
 */

#include "CanNm.h"
#include "Nm_Cfg.h"

#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
#include "SchM_CanNm.h"
#include "LSduR_CanNm.h"
#include "Nm.h"
#include "Nm_Config.h"
#include "NmStack_Types.h"

#include "ComStack_Types.h"
#include "Std_Types.h"
#include "Det.h"

#include <string.h>

#define CANNM_REPEAT_REQUEST 0x01u

/** @brief One serial channel. A request and an accepted write are independent. */
typedef struct
{
    Nm_StateType State; /**< Current CanNm state for this channel. */
    boolean Requested;  /**< Local network request is active. */
    boolean Pending;    /**< Tx PDU awaiting confirmation. */
    boolean Received;   /**< RxData contains a valid frame. */
    uint8 RxData[8];    /**< Last valid NM frame, including node ID and CBV. */
    uint8
        Control; /**< Local control bit vector. Never mirror a peer request. */
    uint16 Repeat;    /**< Ticks left in Repeat Message. */
    uint16 Timeout;   /**< Ticks to network timeout. */
    uint16 WaitSleep; /**< Ticks until Bus Sleep. */
    uint16 Cycle;     /**< Ticks to the next NM transmission. */
} CanNm_RuntimeType;

#define CANNM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanNm_MemMap.h" /* IWYU pragma: keep */

static CanNm_RuntimeType CanNm_Channels[NM_CHANNEL_COUNT];

#define CANNM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanNm_MemMap.h" /* IWYU pragma: keep */

#define CANNM_START_SEC_CODE
#include "CanNm_MemMap.h" /* IWYU pragma: keep */

static boolean CanNm_Available(PduIdType id)
{
    return (id < (NM_CHANNEL_COUNT)) &&
           (Nm_Channels[id].Bus == NM_BUSNM_CANNM) &&
           (CanNm_Channels[id].State != NM_STATE_UNINIT);
}

void CanNm_Init(const CanNm_ConfigType *cannmConfigPtr)
{
    if (cannmConfigPtr != NULL_PTR) {
        return;
    }
    for (uint32 i = 0u; i < (NM_CHANNEL_COUNT); ++i) {
        if ((Nm_Channels[i].Bus == NM_BUSNM_CANNM) &&
            Nm_ValidCanNmTiming(&Nm_Channels[i])) {
            CanNm_Channels[i] =
                (CanNm_RuntimeType){ .State = NM_STATE_BUS_SLEEP };
        }
    }
}

Std_ReturnType CanNm_GetState(NetworkHandleType nmChannelHandle,
                              Nm_StateType *nmStatePtr, Nm_ModeType *nmModePtr)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id) || (nmStatePtr == NULL_PTR) ||
        (nmModePtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    *nmStatePtr = CanNm_Channels[id].State;
    *nmModePtr = Nm_ModeForState(*nmStatePtr);
    return E_OK;
}

static void CanNm_EnterRepeat(PduIdType id)
{
    CanNm_RuntimeType *channel = &CanNm_Channels[id];
    const Nm_ChannelConfigType *cfg = &Nm_Channels[id];
    const boolean waking = (channel->State == NM_STATE_BUS_SLEEP) ||
                           (channel->State == NM_STATE_PREPARE_BUS_SLEEP);

    channel->State = NM_STATE_REPEAT_MESSAGE;
    channel->Repeat = cfg->Timing.Can.Repeat;
    channel->Cycle = 0u;
    if (waking) {
        channel->Timeout = cfg->Timing.Can.Timeout;
        Nm_NetworkMode(cfg->Network);
    }
}

Std_ReturnType CanNm_PassiveStartUp(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id)) {
        return E_NOT_OK;
    }
    CanNm_RuntimeType *channel = &CanNm_Channels[id];
    if ((channel->State != NM_STATE_BUS_SLEEP) &&
        (channel->State != NM_STATE_PREPARE_BUS_SLEEP)) {
        return E_NOT_OK;
    }
    CanNm_EnterRepeat(id);
    return E_OK;
}

Std_ReturnType CanNm_NetworkRequest(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id)) {
        return E_NOT_OK;
    }
    CanNm_RuntimeType *channel = &CanNm_Channels[id];
    channel->Requested = TRUE;
    if ((channel->State == NM_STATE_BUS_SLEEP) ||
        (channel->State == NM_STATE_PREPARE_BUS_SLEEP)) {
        CanNm_EnterRepeat(id);
    } else if (channel->State == NM_STATE_READY_SLEEP) {
        channel->State = NM_STATE_NORMAL_OPERATION;
        channel->Cycle = 0u;
    } else {
        /* Leave the active channel's timers unchanged. */
    }
    return E_OK;
}

Std_ReturnType CanNm_NetworkRelease(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id)) {
        return E_NOT_OK;
    }
    CanNm_RuntimeType *channel = &CanNm_Channels[id];
    channel->Requested = FALSE;
    if (channel->State == NM_STATE_NORMAL_OPERATION) {
        channel->State = NM_STATE_READY_SLEEP;
    }
    return E_OK;
}

Std_ReturnType CanNm_RepeatMessageRequest(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id)) {
        return E_NOT_OK;
    }
    CanNm_RuntimeType *channel = &CanNm_Channels[id];
    if ((channel->State != NM_STATE_NORMAL_OPERATION) &&
        (channel->State != NM_STATE_READY_SLEEP)) {
        return E_NOT_OK;
    }
    /* Only a local request sets the bit (SWS_CanNm_00113, 00121). */
    channel->Control |= CANNM_REPEAT_REQUEST;
    CanNm_EnterRepeat(id);
    return E_OK;
}

Std_ReturnType CanNm_GetPduData(NetworkHandleType nmChannelHandle,
                                uint8 *nmPduDataPtr)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id) || (nmPduDataPtr == NULL_PTR) ||
        !CanNm_Channels[id].Received) {
        return E_NOT_OK;
    }
    (void)memcpy(nmPduDataPtr, CanNm_Channels[id].RxData,
                 sizeof(CanNm_Channels[id].RxData));
    return E_OK;
}

Std_ReturnType CanNm_GetNodeIdentifier(NetworkHandleType nmChannelHandle,
                                       uint8 *nmNodeIdPtr)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id) || (nmNodeIdPtr == NULL_PTR) ||
        !CanNm_Channels[id].Received) {
        return E_NOT_OK;
    }
    *nmNodeIdPtr = CanNm_Channels[id].RxData[0];
    return E_OK;
}

Std_ReturnType CanNm_GetLocalNodeIdentifier(NetworkHandleType nmChannelHandle,
                                            uint8 *nmNodeIdPtr)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!CanNm_Available(id) || (nmNodeIdPtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    *nmNodeIdPtr = Nm_Channels[id].NodeId;
    return E_OK;
}

void CanNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (!CanNm_Available(RxPduId) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) || (PduInfoPtr->SduLength != 8u)) {
        return;
    }
    CanNm_RuntimeType *channel = &CanNm_Channels[RxPduId];
    const Nm_ChannelConfigType *cfg = &Nm_Channels[RxPduId];

    /* Publish the complete frame before any wakeup callback (SWS_CanNm_00035). */
    (void)memcpy(channel->RxData, PduInfoPtr->SduDataPtr,
                 sizeof(channel->RxData));
    channel->Received = TRUE;
    if (channel->State == NM_STATE_BUS_SLEEP) {
        /* The upper layer decides whether to wake (SWS_CanNm_00127). */
        Nm_NetworkStartIndication(cfg->Network);
        (void)Det_ReportRuntimeError(CANNM_MODULE_ID, 0u, 0x42u,
                                     CANNM_E_NET_START_IND);
    } else if (channel->State == NM_STATE_PREPARE_BUS_SLEEP) {
        CanNm_EnterRepeat(RxPduId);
    } else {
        channel->Timeout = cfg->Timing.Can.Timeout;
        /* Node detection enabled, CBV in byte one (SWS_CanNm_00119). */
        if ((channel->State != NM_STATE_REPEAT_MESSAGE) &&
            ((channel->RxData[1] & CANNM_REPEAT_REQUEST) != 0u)) {
            CanNm_EnterRepeat(RxPduId);
        }
    }
}

void CanNm_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (!CanNm_Available(TxPduId)) {
        return;
    }
    CanNm_RuntimeType *channel = &CanNm_Channels[TxPduId];
    if (!channel->Pending) {
        return;
    }
    channel->Pending = FALSE;
    if (result != E_OK) {
        /* A negative confirmation is distinct from a rejected request. */
        Nm_TxTimeoutException(Nm_Channels[TxPduId].Network);
    } else if ((channel->State != NM_STATE_BUS_SLEEP) &&
               (channel->State != NM_STATE_PREPARE_BUS_SLEEP)) {
        channel->Timeout = Nm_Channels[TxPduId].Timing.Can.Timeout;
    } else {
        /* A late confirmation must not rearm the timeout during sleep. */
    }
}

static void CanNm_Tick(PduIdType id)
{
    CanNm_RuntimeType *channel = &CanNm_Channels[id];
    const Nm_ChannelConfigType *cfg = &Nm_Channels[id];

    if (channel->State == NM_STATE_BUS_SLEEP) {
        return;
    }
    if (channel->State == NM_STATE_PREPARE_BUS_SLEEP) {
        --channel->WaitSleep;
        if (channel->WaitSleep == 0u) {
            channel->State = NM_STATE_BUS_SLEEP;
            Nm_BusSleepMode(cfg->Network);
        }
        return;
    }

    /* A quiet network permits sleep only after release (SWS_CanNm_00109). */
    --channel->Timeout;
    if (channel->Timeout == 0u) {
        if (channel->State == NM_STATE_READY_SLEEP) {
            channel->State = NM_STATE_PREPARE_BUS_SLEEP;
            channel->WaitSleep = cfg->Timing.Can.WaitSleep;
            Nm_PrepareBusSleepMode(cfg->Network);
            return;
        }
        channel->Timeout = cfg->Timing.Can.Timeout;
        (void)Det_ReportRuntimeError(CANNM_MODULE_ID, 0u, 0x13u,
                                     CANNM_E_NETWORK_TIMEOUT);
    }
    if (channel->State == NM_STATE_READY_SLEEP) {
        return;
    }

    /* Send before closing the last repeat tick, even for one-tick cycles. */
    if (channel->Cycle != 0u) {
        --channel->Cycle;
    }
    if (channel->Cycle == 0u) {
        channel->Cycle = cfg->Timing.Can.Cycle;
        if (!channel->Pending) {
            uint8 bytes[8] = { cfg->NodeId, channel->Control,
                               0xFFu,       0xFFu,
                               0xFFu,       0xFFu,
                               0xFFu,       0xFFu };
            const PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
            /* Passive CanIf may confirm inside the transmit call. */
            channel->Pending = TRUE;
            if (LSduR_CanNmTransmit(id, &pdu) != E_OK) {
                channel->Pending = FALSE;
            }
        }
    }
    if (channel->State == NM_STATE_REPEAT_MESSAGE) {
        --channel->Repeat;
        if (channel->Repeat == 0u) {
            channel->Control = 0u;
            channel->State = channel->Requested ? NM_STATE_NORMAL_OPERATION
                                                : NM_STATE_READY_SLEEP;
        }
    }
}

void CanNm_MainFunction(void)
{
    const PduIdType channelCount = NM_CHANNEL_COUNT;
    for (PduIdType id = 0u; id < channelCount; ++id) {
        if (CanNm_Available(id)) {
            CanNm_Tick(id);
        }
    }
}

#define CANNM_STOP_SEC_CODE
#include "CanNm_MemMap.h" /* IWYU pragma: keep */
#endif                    /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
