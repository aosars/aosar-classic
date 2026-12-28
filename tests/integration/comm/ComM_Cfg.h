/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ComM_Cfg.h
 * @brief Share one user across a LIGHT and a FULL channel.
 */

#ifndef TEST_COMM_CFG_H
#define TEST_COMM_CFG_H

#include "ComStack_Types.h"
#include "Std_Types.h"

#define AOSAR_COMM_CHANNEL_COUNT  2u
#define AOSAR_COMM_USER_COUNT     3u
#define AOSAR_COMM_MEMBER_COUNT   4u
#define AOSAR_COMM_MAIN_PERIOD_US 10000u
#define AOSAR_COMM_NM_FULL        1u

#if defined(TEST_GROUPED) || defined(TEST_BOTH_FULL)
#define AOSAR_COMM_BUS_HANDLE 7u
#endif /* Shared CanSM network */

typedef struct
{
    NetworkHandleType Channel; /**< Logical network handle. */
    boolean FullNm;            /**< TRUE selects Nm instead of LIGHT. */
    uint32 MinFullTicks;       /**< LIGHT minimum, zero for FULL. */
    uint32 LightTimeoutTicks;  /**< LIGHT hold, zero for FULL. */
    uint16 FirstMember;        /**< Offset into the user slot list. */
    uint16 MemberCount;        /**< Number of direct users, 1 to 255. */
} Aosar_ComMChannelType;

extern const Aosar_ComMChannelType Aosar_ComMChannels[AOSAR_COMM_CHANNEL_COUNT];
extern const uint16 Aosar_ComMUsers[AOSAR_COMM_USER_COUNT];
extern const uint16 Aosar_ComMMembers[AOSAR_COMM_MEMBER_COUNT];

#endif /* TEST_COMM_CFG_H */
