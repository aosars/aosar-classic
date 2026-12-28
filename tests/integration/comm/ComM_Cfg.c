/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ComM_Cfg.c
 * @brief Reverse the CanSM order and use a sparse end user ID.
 */

#include "ComM_Cfg.h"
#include "Std_Types.h"

const uint16 Aosar_ComMUsers[AOSAR_COMM_USER_COUNT] = { 0u, 42u, 65534u };
const uint16 Aosar_ComMMembers[AOSAR_COMM_MEMBER_COUNT] = { 0u, 1u, 0u, 2u };
const Aosar_ComMChannelType Aosar_ComMChannels[AOSAR_COMM_CHANNEL_COUNT] = {
    { .Channel = 7u,
#ifdef TEST_BOTH_FULL
      .FullNm = TRUE,
#else
      .MinFullTicks = 3u,
      .LightTimeoutTicks = 2u,
#endif /* defined(TEST_BOTH_FULL) */
      .FirstMember = 0u,
      .MemberCount = 2u },
    { .Channel = 3u, .FullNm = TRUE, .FirstMember = 2u, .MemberCount = 2u }
};
