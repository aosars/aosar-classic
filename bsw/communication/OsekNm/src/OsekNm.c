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
 * @file OsekNm.c
 * @brief Process direct OSEK NM state transitions on a serial schedule.
 */

#include "OsekNm.h"
#include "Nm_Cfg.h"

#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
#include "SchM_OsekNm.h"
#include "LSduR_OsekNm.h"
#include "Nm.h"
#include "Nm_Config.h"
#include "NmStack_Types.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include <string.h>

/** @name Direct NM opcode fields. The CAN identifier supplies the source.
 * @{ */
#define OSEKNM_ALIVE     0x01u
#define OSEKNM_RING      0x02u
#define OSEKNM_LIMP_HOME 0x04u
#define OSEKNM_SLEEP_IND 0x10u
#define OSEKNM_SLEEP_ACK 0x20u
/** @} */

/** @brief One serial channel. A request and an accepted write are independent. */
typedef struct
{
    Nm_StateType State; /**< Current direct NM state. */
    boolean Requested;  /**< Local network request is active. */
    boolean Pending;    /**< Tx PDU awaiting confirmation. */
    uint8 InFlight;     /**< Opcode of the accepted frame only. */
    uint8 Next; /**< Alive, Ring, LimpHome or zero while waiting for a token. */
    uint8 Misses;         /**< Consecutive missed ring responses. */
    boolean PeerReady;    /**< Peer has signalled sleep readiness. */
    boolean SleepOffered; /**< Local sleep offer has been sent. */
    uint16 Delay;         /**< Ticks until the next protocol action. */
    uint8 RingData[6];    /**< Six application bytes of the ring PDU. */
} OsekNm_RuntimeType;

#define OSEKNM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "OsekNm_MemMap.h" /* IWYU pragma: keep */

static OsekNm_RuntimeType OsekNm_Channels[NM_CHANNEL_COUNT];

#define OSEKNM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "OsekNm_MemMap.h" /* IWYU pragma: keep */

#define OSEKNM_START_SEC_CODE
#include "OsekNm_MemMap.h" /* IWYU pragma: keep */

static boolean OsekNm_Available(PduIdType id)
{
    return (id < (NM_CHANNEL_COUNT)) &&
           (Nm_Channels[id].Bus == NM_BUSNM_GENERICNM) &&
           (OsekNm_Channels[id].State != NM_STATE_UNINIT);
}

void OsekNm_Init(void)
{
    for (uint32 i = 0u; i < (NM_CHANNEL_COUNT); ++i) {
        if ((Nm_Channels[i].Bus == NM_BUSNM_GENERICNM) &&
            Nm_ValidOsekNmParameters(&Nm_Channels[i])) {
            OsekNm_Channels[i] =
                (OsekNm_RuntimeType){ .State = NM_STATE_BUS_SLEEP };
        }
    }
}

Std_ReturnType OsekNm_GetState(NetworkHandleType nmChannelHandle,
                               Nm_StateType *nmStatePtr, Nm_ModeType *nmModePtr)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!OsekNm_Available(id) || (nmStatePtr == NULL_PTR) ||
        (nmModePtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    *nmStatePtr = OsekNm_Channels[id].State;
    *nmModePtr = Nm_ModeForState(*nmStatePtr);
    return E_OK;
}

/* An awake request supersedes even an accepted but unconfirmed sleep
 * offer. Keep the frame kind so a failed write can still be retried. */
static void OsekNm_CancelSleep(PduIdType id)
{
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];

    if ((channel->State == NM_STATE_OFFLINE) && channel->SleepOffered) {
        channel->Delay = Nm_Channels[id].Timing.Osek.Error;
    }
    channel->SleepOffered = FALSE;
    channel->PeerReady = FALSE;
    channel->InFlight &= 0x07u;
}

static void OsekNm_Join(PduIdType id)
{
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];
    const boolean waking = (channel->State == NM_STATE_BUS_SLEEP) ||
                           (channel->State == NM_STATE_PREPARE_BUS_SLEEP);

    channel->State =
        channel->Requested ? NM_STATE_NORMAL_OPERATION : NM_STATE_READY_SLEEP;
    channel->Misses = 0u;
    channel->Next = OSEKNM_ALIVE;
    channel->Delay = 0u;
    channel->PeerReady = FALSE;
    channel->SleepOffered = FALSE;
    channel->InFlight = 0u;
    if (waking) {
        (void)memset(channel->RingData, 0, sizeof(channel->RingData));
        Nm_NetworkMode(Nm_Channels[id].Network);
    }
}

static void OsekNm_Prepare(PduIdType id)
{
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];

    channel->State = NM_STATE_PREPARE_BUS_SLEEP;
    channel->Delay = Nm_Channels[id].Timing.Osek.WaitSleep;
    channel->Next = 0u;
    channel->InFlight = 0u;
    Nm_PrepareBusSleepMode(Nm_Channels[id].Network);
}

Std_ReturnType OsekNm_PassiveStartUp(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!OsekNm_Available(id)) {
        return E_NOT_OK;
    }
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];
    if ((channel->State != NM_STATE_BUS_SLEEP) &&
        (channel->State != NM_STATE_PREPARE_BUS_SLEEP)) {
        return E_NOT_OK;
    }
    OsekNm_Join(id);
    return E_OK;
}

Std_ReturnType OsekNm_NetworkRequest(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!OsekNm_Available(id)) {
        return E_NOT_OK;
    }
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];
    channel->Requested = TRUE;
    OsekNm_CancelSleep(id);
    if ((channel->State == NM_STATE_BUS_SLEEP) ||
        (channel->State == NM_STATE_PREPARE_BUS_SLEEP)) {
        OsekNm_Join(id);
    } else if (channel->State == NM_STATE_READY_SLEEP) {
        channel->State = NM_STATE_NORMAL_OPERATION;
    } else {
        /* Keep the schedule in effect after cancelling sleep. */
    }
    return E_OK;
}

Std_ReturnType OsekNm_NetworkRelease(NetworkHandleType nmChannelHandle)
{
    const PduIdType id = Nm_FindChannel(nmChannelHandle);
    if (!OsekNm_Available(id)) {
        return E_NOT_OK;
    }
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];
    channel->Requested = FALSE;
    if (channel->State == NM_STATE_NORMAL_OPERATION) {
        channel->State = NM_STATE_READY_SLEEP;
    }
    return E_OK;
}

void OsekNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (!OsekNm_Available(RxPduId) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) || (PduInfoPtr->SduLength != 8u)) {
        return;
    }
    const uint8 *data = PduInfoPtr->SduDataPtr;
    const uint8 kind = data[1] & 0x07u;
    const boolean sleep = (data[1] & OSEKNM_SLEEP_IND) != 0u;
    const boolean ack = (data[1] & OSEKNM_SLEEP_ACK) != 0u;
    const Nm_ChannelConfigType *cfg = &Nm_Channels[RxPduId];
    OsekNm_RuntimeType *channel = &OsekNm_Channels[RxPduId];

    if (((kind != OSEKNM_ALIVE) && (kind != OSEKNM_RING) &&
         (kind != OSEKNM_LIMP_HOME)) ||
        (ack && (kind != OSEKNM_RING)) ||
        ((kind == OSEKNM_RING) && (data[0] != cfg->NodeId) &&
         (data[0] != cfg->Timing.Osek.PeerId))) {
        return;
    }
    if (channel->State == NM_STATE_BUS_SLEEP) {
        Nm_NetworkStartIndication(cfg->Network);
        return;
    }
    if (channel->State == NM_STATE_PREPARE_BUS_SLEEP) {
        if (!sleep && !ack) {
            OsekNm_Join(RxPduId);
        }
        return;
    }
    if (!sleep) {
        OsekNm_CancelSleep(RxPduId);
    }
    if ((kind == OSEKNM_LIMP_HOME) ||
        ((channel->State == NM_STATE_OFFLINE) && channel->SleepOffered)) {
        return;
    }
    if (channel->State == NM_STATE_OFFLINE) {
        OsekNm_Join(RxPduId);
    }
    channel->Misses = 0u;
    if (kind == OSEKNM_ALIVE) {
        channel->PeerReady = FALSE;
        return;
    }

    if (ack && !channel->Requested && channel->SleepOffered) {
        OsekNm_Prepare(RxPduId);
        return;
    }
    channel->PeerReady = sleep;
    (void)memcpy(channel->RingData, &data[2], sizeof(channel->RingData));
    channel->Next = OSEKNM_RING;
    channel->Delay = cfg->Timing.Osek.Typical;
}

void OsekNm_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (!OsekNm_Available(TxPduId)) {
        return;
    }
    OsekNm_RuntimeType *channel = &OsekNm_Channels[TxPduId];
    if (!channel->Pending) {
        return;
    }
    channel->Pending = FALSE;
    const uint8 sent = channel->InFlight;
    channel->InFlight = 0u;
    if (sent == 0u) {
        return;
    }
    if (result != E_OK) {
        channel->Next = sent & 0x07u;
        channel->Delay = 1u;
    } else if (!channel->Requested && ((sent & OSEKNM_SLEEP_IND) != 0u)) {
        if ((sent & OSEKNM_LIMP_HOME) != 0u) {
            /* Listen for a veto during TMax before starting TWaitBusSleep. */
            channel->SleepOffered = TRUE;
            channel->Delay = Nm_Channels[TxPduId].Timing.Osek.Maximum;
        } else if ((sent & OSEKNM_SLEEP_ACK) != 0u) {
            OsekNm_Prepare(TxPduId);
        } else if ((sent & OSEKNM_RING) != 0u) {
            channel->SleepOffered = TRUE;
        } else {
            /* Other opcodes cannot advance sleep negotiation. */
        }
    } else {
        /* Normal traffic and cancelled sleep offers need no handshake. */
    }
}

static void OsekNm_SendNext(PduIdType id)
{
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];
    const Nm_ChannelConfigType *cfg = &Nm_Channels[id];

    const uint8 kind = channel->Next;
    uint8 data[8] = { 0u };
    data[1] = kind;
    if (kind == OSEKNM_RING) {
        data[0] = cfg->Timing.Osek.PeerId;
        (void)memcpy(&data[2], channel->RingData, sizeof(channel->RingData));
        if (!channel->Requested && channel->PeerReady &&
            channel->SleepOffered) {
            data[1] |= OSEKNM_SLEEP_ACK;
        }
    }
    /* NMReset always announces the node with Sleep.ind clear. */
    if ((kind != OSEKNM_ALIVE) && !channel->Requested) {
        data[1] |= OSEKNM_SLEEP_IND;
    }
    const PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    /* An inline confirmation may advance sleep negotiation and replace
     * the next delay. Publish the accepted state before calling out. */
    channel->Pending = TRUE;
    channel->InFlight = data[1];
    if (kind == OSEKNM_ALIVE) {
        channel->Next = OSEKNM_RING;
        channel->Delay = cfg->Timing.Osek.Typical;
    } else if (kind == OSEKNM_RING) {
        channel->Next = 0u;
        channel->Delay = cfg->Timing.Osek.Maximum;
    } else {
        channel->Delay = cfg->Timing.Osek.Error;
    }
    if (LSduR_OsekNmTransmit(id, &pdu) != E_OK) {
        channel->Pending = FALSE;
        channel->InFlight = 0u;
        channel->Next = kind;
        channel->Delay = 0u;
    }
}

static void OsekNm_Tick(PduIdType id)
{
    OsekNm_RuntimeType *channel = &OsekNm_Channels[id];
    const Nm_ChannelConfigType *cfg = &Nm_Channels[id];

    if ((channel->State != NM_STATE_BUS_SLEEP) && (channel->Delay != 0u)) {
        --channel->Delay;
    }
    if ((channel->State == NM_STATE_BUS_SLEEP) || (channel->Delay != 0u)) {
        /* The channel is asleep or its timer is still running. */
    } else if (channel->State == NM_STATE_PREPARE_BUS_SLEEP) {
        channel->State = NM_STATE_BUS_SLEEP;
        Nm_BusSleepMode(cfg->Network);
    } else if (channel->Pending) {
        /* Wait for confirmation before advancing the ring. */
    } else if ((channel->State == NM_STATE_OFFLINE) && channel->SleepOffered) {
        OsekNm_Prepare(id);
    } else if (channel->Next != 0u) {
        OsekNm_SendNext(id);
    } else {
        /* A missed token invalidates the previous sleep negotiation. */
        OsekNm_CancelSleep(id);
        ++channel->Misses;
        if (channel->Misses >= cfg->Timing.Osek.RetryLimit) {
            channel->State = NM_STATE_OFFLINE;
            channel->Next = OSEKNM_LIMP_HOME;
            channel->Delay = cfg->Timing.Osek.Error;
        } else {
            channel->Next = OSEKNM_ALIVE;
            OsekNm_SendNext(id);
        }
    }
}

void OsekNm_MainFunction(void)
{
    const PduIdType channelCount = NM_CHANNEL_COUNT;
    for (PduIdType id = 0u; id < channelCount; ++id) {
        if (OsekNm_Available(id)) {
            OsekNm_Tick(id);
        }
    }
}

#define OSEKNM_STOP_SEC_CODE
#include "OsekNm_MemMap.h" /* IWYU pragma: keep */
#endif                     /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
