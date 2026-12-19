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
 * @file Com_GroupConfig.h
 * @brief Define directional I-PDU groups and validate their references.
 */

#ifndef COM_GROUPCONFIG_H
#define COM_GROUPCONFIG_H

#include "Com_Cfg.h"

#if (COM_IPDU_GROUP_COUNT) > 0u
#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief A group uses a single handle space.
 * @see SWS_Com_CONSTR_00871
 */
typedef enum
{
    COM_GROUP_RX,
    COM_GROUP_TX
} Com_GroupDirectionType;

/** @brief Members occupy a slice of Com_IpduGroupMembers. */
typedef struct
{
    Com_GroupDirectionType Direction; /**< Selects the Rx or Tx table. */
    uint32 FirstRef;                  /**< First member index. */
    uint32 MemberCount; /**< Number of distinct I-PDUs in this group. */
} Com_IpduGroupConfigType;

#ifndef AOSAR_COUNT_ROWS
/** @brief Indexed by Com_IpduGroupIdType. */
extern const Com_IpduGroupConfigType Com_IpduGroups[COM_IPDU_GROUP_COUNT];

/** @brief Each group selects the direction for its member handles. */
extern const PduIdType Com_IpduGroupMembers[COM_IPDU_GROUP_REF_COUNT];

_Static_assert((COM_IPDU_GROUP_COUNT) <= 65536u,
               "Group handles must fit uint16");

/**
 * @brief Validate membership before accessing any directional I-PDU.
 * @retval TRUE All slices, directions and member handles are valid.
 * @retval FALSE Invalid configuration or a duplicate within one group.
 */
static inline boolean Com_ValidateGroups(void)
{
    for (uint32 id = 0u; id < (COM_IPDU_GROUP_COUNT); ++id) {
        const Com_IpduGroupConfigType *group = &Com_IpduGroups[id];
        if (((group->Direction != COM_GROUP_RX) &&
             (group->Direction != COM_GROUP_TX)) ||
            (group->MemberCount == 0u) ||
            (group->FirstRef >= (COM_IPDU_GROUP_REF_COUNT)) ||
            (group->MemberCount >
             ((COM_IPDU_GROUP_REF_COUNT)-group->FirstRef))) {
            return FALSE;
        }
        uint32 limit = COM_RX_IPDU_COUNT;
        if (group->Direction == COM_GROUP_TX) {
            limit = COM_TX_IPDU_COUNT;
        }
        const PduIdType *members = &Com_IpduGroupMembers[group->FirstRef];
        for (uint32 i = 0u; i < group->MemberCount; ++i) {
            if (members[i] >= limit) {
                return FALSE;
            }
            for (uint32 j = 0u; j < i; ++j) {
                if (members[i] == members[j]) {
                    return FALSE;
                }
            }
        }
    }
    return TRUE;
}
#endif /* !defined(AOSAR_COUNT_ROWS) */
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

#endif /* COM_GROUPCONFIG_H */
