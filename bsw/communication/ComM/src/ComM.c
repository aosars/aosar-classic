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
 * @file ComM.c
 * @brief Arbitrate direct requests and coordinate CAN network sleep.
 */

#include "ComM.h"
#include "ComM_BswM.h"
#include "ComM_Cfg.h"
#include "ComM_Config.h"
#include "CanSM.h"
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"
#include "SchM_ComM.h"
#include "Std_Types.h"
#ifdef AOSAR_COMM_NM_FULL
#include "ComM_Nm.h"
#include "Nm.h"
#include "NmStack_Types.h"
#endif /* defined(AOSAR_COMM_NM_FULL) */
#if (COMM_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"
#endif /* (COMM_DEV_ERROR_DETECT) == STD_ON */

#include <stddef.h>

/* SWS_ComM_00418. Check the public header against this implementation. */
#if (COMM_AR_RELEASE_MAJOR_VERSION != 4u) || \
    (COMM_AR_RELEASE_MINOR_VERSION != 12u) || \
    (COMM_AR_RELEASE_REVISION_VERSION != 0u) || \
    (COMM_SW_MAJOR_VERSION != 0u) || (COMM_SW_MINOR_VERSION != 0u) || \
    (COMM_SW_PATCH_VERSION != 0u)
#error "Inconsistent ComM version"
#endif /* ComM header and source versions */

/* Each logical channel owns its own vote and sleep transition. The physical
 * anchor alone records the last accepted target and actual CanSM indication. */
typedef struct
{
    ComM_ModeType Target;   /**< Logical mode, initially No. */
    ComM_ModeType Accepted; /**< Last successful CanSM request, initially No. */
    ComM_ModeType Actual;   /**< Physical mode from CanSM, initially No. */
    ComM_ModeType Visible;  /**< Last published logical mode. */
    boolean Allowed; /**< Open only for pending starts, initially FALSE. */
    boolean Minimum; /**< LIGHT minimum phase, including sustained demand. */
#ifdef AOSAR_COMM_NM_FULL
    boolean Requested;  /**< Nm accepted an active network request. */
    boolean ReleaseDue; /**< Startup or Ready Sleep entry needs a release. */
    boolean Wake;       /**< Pending passive startup. */
    ComM_ModeType NmTarget; /**< Nm mode to retain on a cancelled start. */
    boolean FullConfirmed;  /**< Physical Full for the current start. */
    boolean Sleep; /**< Commit a late Bus Sleep before reconsidering votes. */
#endif             /* defined(AOSAR_COMM_NM_FULL) */
    uint32 Remaining; /**< LIGHT minimum or sleep ticks, zero when expired. */
} ComM_RuntimeType;

typedef struct
{
    ComM_ModeType Lowest;   /**< Minimum over the current channel snapshot. */
    ComM_ModeType Reported; /**< Last user indication, initially No. */
} ComM_UserModeType;

#define COMM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "ComM_MemMap.h" /* IWYU pragma: keep */

/* Serialized by the integrator. Only user requests and queries can run
 * inside mode notifications. No pointers to caller-owned data survive. */
static ComM_InitStatusType ComM_Status;
static ComM_ConfigType ComM_Notify;
static ComM_RuntimeType ComM_Channels[COMM_CHANNELS];
static boolean ComM_Votes[AOSAR_COMM_USER_COUNT];
static ComM_UserModeType ComM_Modes[AOSAR_COMM_USER_COUNT];

#define COMM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "ComM_MemMap.h" /* IWYU pragma: keep */

#define COMM_START_SEC_CODE
#include "ComM_MemMap.h" /* IWYU pragma: keep */

/* MISRA C:2025 R17.11 deviation. Det_ReportError stops with DET on.
 * Keep the same private helper when DET is off and callers must return. */
static void ComM_Error(uint8 api, uint8 error)
{
#if (COMM_DEV_ERROR_DETECT) == STD_ON
    (void)Det_ReportError(COMM_MODULE_ID, 0u, api, error);
#else
    (void)api;
    (void)error;
#endif /* (COMM_DEV_ERROR_DETECT) == STD_ON */
}

static boolean ComM_Ready(uint8 api)
{
    if (ComM_Status != COMM_INIT) {
        ComM_Error(api, COMM_E_UNINIT);
        return FALSE;
    }
    return TRUE;
}

void ComM_Init(const ComM_ConfigType *ConfigPtr)
{
    ComM_Status = COMM_UNINIT;
    if (!ComM_ValidConfig(ComM_Votes)) {
        ComM_Error(0x01u, COMM_E_INIT_FAILED);
        return;
    }
    ComM_Notify =
        (ConfigPtr == NULL_PTR) ? (ComM_ConfigType){ NULL, NULL } : *ConfigPtr;
    for (uint32 i = 0u; i < (AOSAR_COMM_USER_COUNT); ++i) {
        ComM_Votes[i] = FALSE;
        ComM_Modes[i].Reported = COMM_NO_COMMUNICATION;
    }
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        ComM_Channels[i] = (ComM_RuntimeType){ 0 };
    }
    ComM_Status = COMM_INIT;
}

void ComM_DeInit(void)
{
    if (!ComM_Ready(0x02u)) {
        return;
    }
    for (uint32 i = 0u; i < (AOSAR_COMM_USER_COUNT); ++i) {
        if (ComM_Votes[i]) {
            return;
        }
    }
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_RuntimeType *state = &ComM_Channels[i];
        if ((state->Target != COMM_NO_COMMUNICATION) ||
            (state->Accepted != COMM_NO_COMMUNICATION) ||
            (state->Actual != COMM_NO_COMMUNICATION)) {
            return;
        }
#ifdef AOSAR_COMM_NM_FULL
        if (state->Wake || state->Sleep || state->ReleaseDue) {
            return;
        }
#endif /* defined(AOSAR_COMM_NM_FULL) */
    }
    ComM_Status = COMM_UNINIT;
}

Std_ReturnType ComM_GetStatus(ComM_InitStatusType *Status)
{
    if (Status == NULL_PTR) {
        ComM_Error(0x03u, COMM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Status = ComM_Status;
    return E_OK;
}

static uint16 ComM_FindUser(ComM_UserHandleType user, uint8 api)
{
    if (ComM_Ready(api)) {
        for (uint32 i = 0u; i < (AOSAR_COMM_USER_COUNT); ++i) {
            if (ComM_User((uint16)i) == user) {
                return (uint16)i;
            }
        }
        ComM_Error(api, COMM_E_WRONG_PARAMETERS);
    }
    return COMM_NOT_USED_USER_ID;
}

Std_ReturnType ComM_RequestComMode(ComM_UserHandleType User,
                                   ComM_ModeType ComMode)
{
    const uint16 slot = ComM_FindUser(User, 0x05u);
    if (slot == COMM_NOT_USED_USER_ID) {
        return E_NOT_OK;
    }
    if ((ComMode != COMM_NO_COMMUNICATION) &&
        (ComMode != COMM_FULL_COMMUNICATION)) {
        ComM_Error(0x05u, COMM_E_WRONG_PARAMETERS);
        return E_NOT_OK;
    }
    ComM_Votes[slot] = ComMode == COMM_FULL_COMMUNICATION;
    return E_OK;
}

Std_ReturnType ComM_GetRequestedComMode(ComM_UserHandleType User,
                                        ComM_ModeType *ComMode)
{
    const uint16 slot = ComM_FindUser(User, 0x07u);
    if (slot == COMM_NOT_USED_USER_ID) {
        return E_NOT_OK;
    }
    if (ComMode == NULL_PTR) {
        ComM_Error(0x07u, COMM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *ComMode =
        ComM_Votes[slot] ? COMM_FULL_COMMUNICATION : COMM_NO_COMMUNICATION;
    return E_OK;
}

static boolean ComM_Contains(const ComM_ChannelType *cfg, uint16 slot)
{
    for (uint16 j = 0u; j < cfg->MemberCount; ++j) {
        if (ComM_Member((uint16)(cfg->FirstMember + j)) == slot) {
            return TRUE;
        }
    }
    return FALSE;
}

/* A physical bus shared by logical networks can stay online while one
 * logical channel sleeps. Dedicated networks always expose CanSM directly. */
static ComM_ModeType ComM_Effective(uint16 slot, ComM_ModeType bus)
{
    const ComM_ModeType target = ComM_Channels[slot].Target;
    return (ComM_SharedBus() && (target < bus)) ? target : bus;
}

Std_ReturnType ComM_GetCurrentComMode(ComM_UserHandleType User,
                                      ComM_ModeType *ComMode)
{
    const uint16 slot = ComM_FindUser(User, 0x08u);
    if (slot == COMM_NOT_USED_USER_ID) {
        return E_NOT_OK;
    }
    if (ComMode == NULL_PTR) {
        ComM_Error(0x08u, COMM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    ComM_ModeType lowest = COMM_FULL_COMMUNICATION;
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_ChannelType cfg = ComM_Channel(i);
        if (ComM_Contains(&cfg, slot)) {
            ComM_ModeType bus;
            if (CanSM_GetCurrentComMode(ComM_Bus(cfg.Channel), &bus) != E_OK) {
                return E_NOT_OK;
            }
            const ComM_ModeType current = ComM_Effective(i, bus);
            if (current < lowest) {
                lowest = current;
            }
        }
    }
    *ComMode = lowest;
    return E_OK;
}

/* Snapshot every affected channel before notifying shared users. */
static void ComM_Publish(NetworkHandleType bus, ComM_ModeType actual)
{
    boolean changed = FALSE;
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const NetworkHandleType channel = ComM_Channel(i).Channel;
        if (ComM_Bus(channel) == bus) {
            const ComM_ModeType mode = ComM_Effective(i, actual);
            if (ComM_Channels[i].Visible != mode) {
                changed = TRUE;
                ComM_Channels[i].Visible = mode;
                if (ComM_Notify.ChannelMode != NULL) {
                    ComM_Notify.ChannelMode(channel, mode);
                }
            }
        }
    }
    if (!changed || (ComM_Notify.UserMode == NULL)) {
        return;
    }

    /* Visit each membership once, even for a large sparse user table. */
    for (uint32 user = 0u; user < (AOSAR_COMM_USER_COUNT); ++user) {
        ComM_Modes[user].Lowest = COMM_FULL_COMMUNICATION;
    }
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_ChannelType cfg = ComM_Channel(i);
        for (uint16 j = 0u; j < cfg.MemberCount; ++j) {
            const uint16 slot = ComM_Member((uint16)(cfg.FirstMember + j));
            if (ComM_Channels[i].Visible < ComM_Modes[slot].Lowest) {
                ComM_Modes[slot].Lowest = ComM_Channels[i].Visible;
            }
        }
    }
    for (uint32 user = 0u; user < (AOSAR_COMM_USER_COUNT); ++user) {
        if (ComM_Modes[user].Reported != ComM_Modes[user].Lowest) {
            ComM_Modes[user].Reported = ComM_Modes[user].Lowest;
            ComM_Notify.UserMode(ComM_User((uint16)user),
                                 ComM_Modes[user].Lowest);
        }
    }
}

static uint16 ComM_Lookup(NetworkHandleType handle, uint8 api, boolean physical)
{
    if (ComM_Ready(api)) {
        const uint16 slot = ComM_FindChannel(handle);
        if ((slot < COMM_CHANNELS) &&
            (!physical || (ComM_Bus(handle) == handle))) {
            return slot;
        }
        ComM_Error(api, COMM_E_WRONG_PARAMETERS);
    }
    return COMM_CHANNELS;
}

void ComM_CommunicationAllowed(NetworkHandleType Channel, boolean Allowed)
{
    const uint16 slot = ComM_Lookup(Channel, 0x35u, FALSE);
    if (slot < COMM_CHANNELS) {
        ComM_Channels[slot].Allowed = Allowed;
    }
}

#ifdef AOSAR_COMM_NM_FULL
static ComM_RuntimeType *ComM_NmChannel(NetworkHandleType channel, uint8 api)
{
    const uint16 slot = ComM_Lookup(channel, api, FALSE);
    if (slot < COMM_CHANNELS) {
        if (ComM_Channel(slot).FullNm) {
            return &ComM_Channels[slot];
        }
        ComM_Error(api, COMM_E_WRONG_PARAMETERS);
    }
    return NULL_PTR;
}

static void ComM_Wake(NetworkHandleType channel, uint8 api)
{
    ComM_RuntimeType *state = ComM_NmChannel(channel, api);
    if ((state != NULL_PTR) && (state->NmTarget != COMM_FULL_COMMUNICATION)) {
        state->Wake = TRUE;
    }
}

void ComM_Nm_NetworkStartIndication(NetworkHandleType Channel)
{
    ComM_Wake(Channel, 0x15u);
}

void ComM_Nm_RestartIndication(NetworkHandleType Channel)
{
    ComM_Wake(Channel, 0x1Bu);
}

void ComM_Nm_NetworkMode(NetworkHandleType Channel)
{
    ComM_RuntimeType *state = ComM_NmChannel(Channel, 0x18u);
    if ((state != NULL_PTR) && !state->Sleep) {
        /* SWS_ComM_00296. Re-entering Ready Sleep needs its own release.
         * A repeated Network Mode indication does not create a new entry. */
        if (state->NmTarget == COMM_SILENT_COMMUNICATION) {
            state->ReleaseDue = TRUE;
        }
        state->NmTarget = COMM_FULL_COMMUNICATION;
        state->Wake = FALSE;
        if (state->Target == COMM_SILENT_COMMUNICATION) {
            state->Target = COMM_FULL_COMMUNICATION;
        }
    }
}

void ComM_Nm_PrepareBusSleepMode(NetworkHandleType Channel)
{
    ComM_RuntimeType *state = ComM_NmChannel(Channel, 0x19u);
    if ((state != NULL_PTR) && (state->Target == COMM_FULL_COMMUNICATION)) {
        state->Target = COMM_SILENT_COMMUNICATION;
        state->NmTarget = COMM_SILENT_COMMUNICATION;
    }
}

void ComM_Nm_BusSleepMode(NetworkHandleType Channel)
{
    ComM_RuntimeType *state = ComM_NmChannel(Channel, 0x1Au);
    if ((state != NULL_PTR) && (state->Target != COMM_NO_COMMUNICATION)) {
        /* SWS_ComM_00637. A late vote cannot undo a committed shutdown. */
        state->Target = COMM_NO_COMMUNICATION;
        state->Sleep = TRUE;
        state->NmTarget = COMM_NO_COMMUNICATION;
        state->Wake = FALSE;
    }
}

static void ComM_NmMode(NetworkHandleType network, Nm_ModeType mode)
{
    switch (mode) {
    case NM_MODE_NETWORK:
        ComM_Nm_NetworkMode(network);
        break;
    case NM_MODE_PREPARE_BUS_SLEEP:
        ComM_Nm_PrepareBusSleepMode(network);
        break;
    case NM_MODE_BUS_SLEEP:
        ComM_Nm_BusSleepMode(network);
        break;
    default:
        /* Synchronize has no corresponding CAN channel transition. */
        break;
    }
}

/* A passive wake and a user vote can arrive together. Start passively
 * first while Nm is asleep, then assert the user request. Nm can deliver
 * a mode indication inline, including a committed Bus Sleep. */
static void ComM_StartNm(ComM_RuntimeType *state, NetworkHandleType channel,
                         boolean vote)
{
    boolean started = FALSE;
    if (state->Wake) {
        started = Nm_PassiveStartUp(channel) == E_OK;
    }
    if (vote && (state->Target == COMM_FULL_COMMUNICATION)) {
        if (Nm_NetworkRequest(channel) == E_OK) {
            state->Requested = TRUE;
            started = TRUE;
        }
    }
    if (started) {
        state->Wake = FALSE;
        state->ReleaseDue = TRUE;
        state->NmTarget = state->Target;
    }
}

static void ComM_Full(ComM_RuntimeType *state, NetworkHandleType channel,
                      boolean vote, boolean online)
{
    /* SWS_ComM_00133 and SWS_ComM_00288. Both startup paths need one
     * release. A refusal must not postpone the physical No request. */
    if (state->ReleaseDue && (!vote || state->Sleep)) {
        if (Nm_NetworkRelease(channel) != E_OK) {
            return;
        }
        state->ReleaseDue = FALSE;
        state->Requested = FALSE;
    }
    if (state->Sleep) {
        return;
    }
    if (vote || state->Wake) {
        state->Target = COMM_FULL_COMMUNICATION;
        if (online && !state->Requested) {
            ComM_StartNm(state, channel, vote);
        }
    } else if (state->Target == COMM_FULL_COMMUNICATION) {
        /* Cancel only the pending start. During Prepare Bus Sleep the
         * receive path stays open until Nm indicates Bus Sleep. */
        state->Target = state->NmTarget;
    } else {
        /* Keep the current Silent or No mode. */
    }
}
#endif /* defined(AOSAR_COMM_NM_FULL) */

static void ComM_Light(ComM_RuntimeType *state, const ComM_ChannelType *cfg,
                       boolean vote, ComM_ModeType accepted)
{
    if ((accepted == COMM_FULL_COMMUNICATION) && (state->Remaining > 0u)) {
        --state->Remaining;
    }
    if (vote && !state->Minimum) {
        state->Target = COMM_FULL_COMMUNICATION;
        state->Minimum = TRUE;
        state->Remaining = cfg->MinFullTicks;
    } else if (!vote && (state->Remaining == 0u)) {
        if (state->Minimum) {
            state->Minimum = FALSE;
            state->Remaining = cfg->LightTimeoutTicks;
        } else {
            state->Target = COMM_NO_COMMUNICATION;
        }
    } else {
        /* Preserve the running timer or an active vote. */
    }
}

static boolean ComM_Demand(const ComM_ChannelType *cfg)
{
    for (uint16 j = 0u; j < cfg->MemberCount; ++j) {
        if (ComM_Votes[ComM_Member((uint16)(cfg->FirstMember + j))]) {
            return TRUE;
        }
    }
    return FALSE;
}

#ifdef AOSAR_COMM_NM_FULL
/* A Prepare Bus Sleep timer can expire in the next BusNm step, before
 * another ComM tick. Resume only after acceptance and an actual Full.
 * Recheck the vote after notification so a withdrawal still wins. */
static void ComM_Resume(NetworkHandleType network)
{
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        ComM_RuntimeType *state = &ComM_Channels[i];
        if ((state->NmTarget == COMM_SILENT_COMMUNICATION) &&
            (state->Target == COMM_FULL_COMMUNICATION) && !state->Requested) {
            const ComM_ChannelType cfg = ComM_Channel(i);
            if (ComM_Bus(cfg.Channel) == network) {
                ComM_StartNm(state, cfg.Channel, ComM_Demand(&cfg));
            }
        }
    }
}
#endif /* defined(AOSAR_COMM_NM_FULL) */

void ComM_CanSM_ModeIndication(NetworkHandleType Channel, ComM_ModeType ComMode)
{
    const uint16 slot = ComM_Lookup(Channel, 0x33u, TRUE);
    if (slot < COMM_CHANNELS) {
        if (ComMode > COMM_FULL_COMMUNICATION) {
            ComM_Error(0x33u, COMM_E_WRONG_PARAMETERS);
            return;
        }
        ComM_Channels[slot].Actual = ComMode;
#ifdef AOSAR_COMM_NM_FULL
        ComM_Channels[slot].FullConfirmed = ComMode == COMM_FULL_COMMUNICATION;
#endif /* defined(AOSAR_COMM_NM_FULL) */
        ComM_Publish(Channel, ComMode);
#ifdef AOSAR_COMM_NM_FULL
        if ((ComMode == COMM_FULL_COMMUNICATION) &&
            (ComM_Channels[slot].Accepted == COMM_FULL_COMMUNICATION)) {
            ComM_Resume(Channel);
        }
#endif /* defined(AOSAR_COMM_NM_FULL) */
    }
}

/* Undo only unaccepted starts. A sibling can already be in Silent. */
static void ComM_RejectStart(NetworkHandleType network)
{
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_ChannelType cfg = ComM_Channel(i);
        ComM_RuntimeType *state = &ComM_Channels[i];
        if ((ComM_Bus(cfg.Channel) == network) &&
            (state->Target == COMM_FULL_COMMUNICATION)) {
#ifdef AOSAR_COMM_NM_FULL
            if (cfg.FullNm) {
                state->Target = state->NmTarget;
            } else
#endif /* defined(AOSAR_COMM_NM_FULL) */
            {
                state->Target = COMM_NO_COMMUNICATION;
                state->Minimum = FALSE;
                state->Remaining = 0u;
            }
        }
    }
}

void Aosar_ComMMainFunction(NetworkHandleType network)
{
    const uint16 slot = ComM_Lookup(network, 0x60u, TRUE);
    if (slot >= COMM_CHANNELS) {
        return;
    }
    ComM_RuntimeType *bus = &ComM_Channels[slot];
    ComM_ModeType target = COMM_NO_COMMUNICATION;
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_ChannelType cfg = ComM_Channel(i);
        if (ComM_Bus(cfg.Channel) == network) {
            ComM_RuntimeType *state = &ComM_Channels[i];
            const boolean enabled =
                state->Allowed || (state->Target != COMM_NO_COMMUNICATION);
#ifdef AOSAR_COMM_NM_FULL
            if (cfg.FullNm) {
                /* Permission gates starts only. The previous physical Full
                 * indication can outlive a newly accepted No request. */
                if (enabled || state->Sleep) {
                    const boolean online =
                        (bus->Accepted == COMM_FULL_COMMUNICATION) &&
                        bus->FullConfirmed;
                    ComM_Full(state, cfg.Channel, ComM_Demand(&cfg), online);
                }
            } else
#endif /* defined(AOSAR_COMM_NM_FULL) */
            {
                if (enabled) {
                    ComM_Light(state, &cfg, ComM_Demand(&cfg), bus->Accepted);
                }
            }
            if (state->Target > target) {
                target = state->Target;
            }
        }
    }
    if (target != bus->Accepted) {
#ifdef AOSAR_COMM_NM_FULL
        /* Require a fresh Full when leaving physical No. Clear the latch
         * before the request so an inline indication remains valid. */
        if (bus->Accepted == COMM_NO_COMMUNICATION) {
            bus->FullConfirmed = FALSE;
        }
#endif /* defined(AOSAR_COMM_NM_FULL) */
        if (CanSM_RequestComMode(network, target) != E_OK) {
            if (target == COMM_FULL_COMMUNICATION) {
                ComM_RejectStart(network);
            }
            return;
        }
        bus->Accepted = target;
#ifdef AOSAR_COMM_NM_FULL
        /* An inline indication preceded acceptance of this request. */
        if ((target == COMM_FULL_COMMUNICATION) && bus->FullConfirmed) {
            ComM_Resume(network);
        }
#endif /* defined(AOSAR_COMM_NM_FULL) */
    }
#ifdef AOSAR_COMM_NM_FULL
    /* Retire each shutdown only after both peers accepted it. A sibling
     * may still keep this physical bus awake. */
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        if (ComM_Channels[i].Sleep && !ComM_Channels[i].ReleaseDue &&
            (ComM_Bus(ComM_Channel(i).Channel) == network)) {
            ComM_Channels[i].Sleep = FALSE;
        }
    }
#endif /* defined(AOSAR_COMM_NM_FULL) */
    /* A logical change need not induce a physical bus indication. */
    if (ComM_SharedBus()) {
        ComM_Publish(network, bus->Actual);
    }
}

#define COMM_STOP_SEC_CODE
#include "ComM_MemMap.h" /* IWYU pragma: keep */

#ifdef AOSAR_COMM_NM_FULL
#define COMM_START_SEC_CONST_UNSPECIFIED
#include "ComM_MemMap.h" /* IWYU pragma: keep */

const Nm_ConfigType Aosar_ComMNmCallbacks = {
    .NetworkStart = &ComM_Nm_NetworkStartIndication, .ModeChanged = &ComM_NmMode
};

#define COMM_STOP_SEC_CONST_UNSPECIFIED
#include "ComM_MemMap.h" /* IWYU pragma: keep */
#endif                   /* defined(AOSAR_COMM_NM_FULL) */
