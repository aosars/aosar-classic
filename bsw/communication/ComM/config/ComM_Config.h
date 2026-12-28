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
 * @file ComM_Config.h
 * @brief Validate direct memberships in the single and indexed ECU layouts.
 */

#ifndef COMM_CONFIG_H
#define COMM_CONFIG_H

#include "ComM_Cfg.h"
#include "CanSM_Cfg.h"
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

#if defined(AOSAR_COMM_PNC_COUNT) || defined(AOSAR_COMM_INHIBITION)
#error "Native ComM requires direct users without PNC or inhibition"
#endif /* Unsupported ComM policies */

_Static_assert(((AOSAR_COMM_USER_COUNT) > 0u) &&
                   ((AOSAR_COMM_USER_COUNT) <= 65535u) &&
                   ((AOSAR_COMM_MAIN_PERIOD_US) > 0u) &&
                   ((AOSAR_COMM_MAIN_PERIOD_US) <= 4294967295ULL),
               "Invalid ComM user count or period");
#ifdef AOSAR_COMM_NM_FULL
_Static_assert((AOSAR_COMM_NM_FULL) == 1u, "Invalid ComM FULL selection");
#endif /* defined(AOSAR_COMM_NM_FULL) */

#ifdef AOSAR_COMM_CHANNEL_COUNT
#define COMM_CHANNELS (AOSAR_COMM_CHANNEL_COUNT)
#define COMM_MEMBERS  (AOSAR_COMM_MEMBER_COUNT)
typedef Aosar_ComMChannelType ComM_ChannelType;
_Static_assert((COMM_CHANNELS > 0u) && (COMM_CHANNELS <= 256u) &&
                   (COMM_MEMBERS > 0u) && (COMM_MEMBERS <= 65535u),
               "Invalid ComM channel or member count");
_Static_assert((sizeof(Aosar_ComMChannels) / sizeof(Aosar_ComMChannels[0]) ==
                COMM_CHANNELS) &&
                   (sizeof(Aosar_ComMUsers) / sizeof(Aosar_ComMUsers[0]) ==
                    (AOSAR_COMM_USER_COUNT)) &&
                   (sizeof(Aosar_ComMMembers) / sizeof(Aosar_ComMMembers[0]) ==
                    COMM_MEMBERS),
               "Invalid ComM table size");

static inline ComM_ChannelType ComM_Channel(uint16 slot)
{
    return Aosar_ComMChannels[slot];
}

static inline uint16 ComM_User(uint16 slot)
{
    return Aosar_ComMUsers[slot];
}

static inline uint16 ComM_Member(uint16 entry)
{
    return Aosar_ComMMembers[entry];
}
#else
/* The single-channel generator stores the user IDs in the channel itself. */
#define COMM_CHANNELS 1u
#define COMM_MEMBERS  (AOSAR_COMM_USER_COUNT)
_Static_assert((COMM_MEMBERS <= 255u) &&
                   (sizeof(Aosar_ComMChannel.Users) /
                        sizeof(Aosar_ComMChannel.Users[0]) ==
                    COMM_MEMBERS),
               "Invalid ComM user list");

typedef struct
{
    NetworkHandleType
        Channel;         /**< Logical handle, equal to the CanSM handle. */
    boolean FullNm;      /**< TRUE for FULL and FALSE for LIGHT. */
    uint32 MinFullTicks; /**< Minimum LIGHT request duration, zero for FULL. */
    uint32 LightTimeoutTicks; /**< LIGHT sleep delay, zero for FULL. */
    uint16 FirstMember;       /**< Zero for the single embedded list. */
    uint16 MemberCount;       /**< Direct users, 1 to 255. */
} ComM_ChannelType;

static inline ComM_ChannelType ComM_Channel(uint16 slot)
{
    (void)slot;
    return (ComM_ChannelType){ .Channel = Aosar_ComMChannel.Channel,
#ifdef AOSAR_COMM_NM_FULL
                               .FullNm = TRUE,
#endif /* defined(AOSAR_COMM_NM_FULL) */
                               .MinFullTicks = Aosar_ComMChannel.MinFullTicks,
                               .LightTimeoutTicks =
                                   Aosar_ComMChannel.LightTimeoutTicks,
                               .MemberCount = COMM_MEMBERS };
}

static inline uint16 ComM_User(uint16 slot)
{
    return Aosar_ComMChannel.Users[slot];
}

static inline uint16 ComM_Member(uint16 entry)
{
    return entry;
}
#endif /* defined(AOSAR_COMM_CHANNEL_COUNT) */

/* Shared logical channels are a serial host extension. With separate
 * networks retain each channel's own physical CanSM handle. */
static inline boolean ComM_SharedBus(void)
{
#ifdef AOSAR_COMM_BUS_HANDLE
    return ((CANSM_NETWORK_COUNT) == 1u) && (COMM_CHANNELS > 1u);
#else
    return FALSE;
#endif /* defined(AOSAR_COMM_BUS_HANDLE) */
}

static inline NetworkHandleType ComM_Bus(NetworkHandleType channel)
{
#ifdef AOSAR_COMM_BUS_HANDLE
    _Static_assert((AOSAR_COMM_BUS_HANDLE) <= 255ULL, "Invalid ComM bus");
    (void)channel; /* A single physical bus uses only the anchor. */
    return ((CANSM_NETWORK_COUNT) == 1u) ? (AOSAR_COMM_BUS_HANDLE) : channel;
#else
    return channel;
#endif /* defined(AOSAR_COMM_BUS_HANDLE) */
}

static inline uint16 ComM_FindChannel(NetworkHandleType channel)
{
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        if (ComM_Channel(i).Channel == channel) {
            return i;
        }
    }
    return COMM_CHANNELS;
}

/* Round each nonzero duration independently without overflowing uint32. */
static inline uint32 ComM_Ticks(uint32 us)
{
    return 1u + ((us - 1u) / (AOSAR_COMM_MAIN_PERIOD_US));
}

static inline boolean ComM_ValidTiming(const ComM_ChannelType *cfg)
{
    if (cfg->FullNm) {
#ifdef AOSAR_COMM_NM_FULL
        return (cfg->MinFullTicks == 0u) && (cfg->LightTimeoutTicks == 0u);
#else
        return FALSE;
#endif /* defined(AOSAR_COMM_NM_FULL) */
    }
#ifndef AOSAR_COMM_CHANNEL_COUNT
    return ((AOSAR_COMM_MIN_FULL_US) >= 1000u) &&
           ((AOSAR_COMM_MIN_FULL_US) <= 65000000u) &&
           ((AOSAR_COMM_LIGHT_TIMEOUT_US) > 0u) &&
           ((AOSAR_COMM_LIGHT_TIMEOUT_US) <= 255000000u) &&
           (cfg->MinFullTicks == ComM_Ticks(AOSAR_COMM_MIN_FULL_US)) &&
           (cfg->LightTimeoutTicks == ComM_Ticks(AOSAR_COMM_LIGHT_TIMEOUT_US));
#else
    return (cfg->MinFullTicks >= ComM_Ticks(1000u)) &&
           (cfg->MinFullTicks <= ComM_Ticks(65000000u)) &&
           (cfg->LightTimeoutTicks > 0u) &&
           (cfg->LightTimeoutTicks <= ComM_Ticks(255000000u));
#endif /* !defined(AOSAR_COMM_CHANNEL_COUNT) */
}

/**
 * @brief Validate static tables before starting any user or channel.
 * @param[out] seen Scratch for AOSAR_COMM_USER_COUNT flags. Non-null.
 * @retval TRUE Unique handles, complete ordered slices and valid policies.
 * @retval FALSE Invalid layout or binding. No channel may start.
 */
static inline boolean ComM_ValidConfig(boolean *seen)
{
    const uint32 users = (AOSAR_COMM_USER_COUNT);
    for (uint32 i = 0u; i < users; ++i) {
        const uint16 id = ComM_User((uint16)i);
        if ((id == COMM_NOT_USED_USER_ID) ||
            ((i > 0u) && (id <= ComM_User((uint16)(i - 1u))))) {
            return FALSE;
        }
        seen[i] = FALSE;
    }
    uint32 offset = 0u;
    uint32 minimum = 0u;
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_ChannelType cfg = ComM_Channel(i);
        if ((ComM_FindChannel(cfg.Channel) != i) ||
            (ComM_FindChannel(ComM_Bus(cfg.Channel)) >= COMM_CHANNELS) ||
            (cfg.FirstMember != offset) || (cfg.MemberCount == 0u) ||
            (cfg.MemberCount > 255u) ||
            (cfg.MemberCount > (COMM_MEMBERS - offset)) ||
            !ComM_ValidTiming(&cfg)) {
            return FALSE;
        }
        if (!cfg.FullNm) {
            if ((minimum != 0u) && (cfg.MinFullTicks != minimum)) {
                return FALSE;
            }
            minimum = cfg.MinFullTicks;
        }
        uint16 previous = 0u;
        for (uint16 j = 0u; j < cfg.MemberCount; ++j) {
            const uint16 slot = ComM_Member((uint16)offset);
            if ((slot >= users) || ((j > 0u) && (slot <= previous))) {
                return FALSE;
            }
            previous = slot;
            seen[slot] = TRUE;
            ++offset;
        }
    }
    for (uint32 i = 0u; i < users; ++i) {
        if (!seen[i]) {
            return FALSE;
        }
    }
    return offset == COMM_MEMBERS;
}

#endif /* COMM_CONFIG_H */
