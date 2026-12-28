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
 * @file CanIf_Config.h
 * @brief Check the CAN frame format for reception and transmission.
 */

#ifndef CANIF_CONFIG_H
#define CANIF_CONFIG_H

#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Platform_Types.h"
#include "Std_Types.h"

/* Legacy ECUs may select a single nonzero controller. Multiple
 * controllers use compact state slots and a global HOH space, HRHs first.
 * @see ECUC_CanIf_00647, ECUC_CanIf_00631, ECUC_CanIf_00625 */
#ifndef CANIF_CONTROLLER_COUNT
#define CANIF_CONTROLLER_COUNT 1u
#endif /* !defined(CANIF_CONTROLLER_COUNT) */
#if (CANIF_CONTROLLER_COUNT) > 1
_Static_assert(((CANIF_CONTROLLER_ID) >= 0) && ((CANIF_CONTROLLER_ID) <= 255u),
               "Invalid default controller");
_Static_assert(((CANIF_CONTROLLER_COUNT) > 1) &&
                   ((CANIF_CONTROLLER_COUNT) <= 255u),
               "Invalid CANIF_CONTROLLER_COUNT");
_Static_assert(((CANIF_HRH_COUNT) > 0) && ((CANIF_HRH_COUNT) <= 255u) &&
                   ((CANIF_HTH_COUNT) >= 0) && ((CANIF_HTH_COUNT) <= 255u) &&
                   (((CANIF_HRH_COUNT) + (CANIF_HTH_COUNT)) <= 255u) &&
                   (((CANIF_TX_PDU_COUNT) > 0) == ((CANIF_HTH_COUNT) > 0)),
               "Invalid CanIf hardware partition");
#ifndef AOSAR_COUNT_ROWS
/** @brief Distinct public IDs in controller state slot order. */
extern const uint8 CanIf_ControllerIds[CANIF_CONTROLLER_COUNT];
/** @brief Controller ID of each HRH followed by each HTH. */
extern const uint8 CanIf_HohControllers[(CANIF_HRH_COUNT) + (CANIF_HTH_COUNT)];
#endif /* !defined(AOSAR_COUNT_ROWS) */
#else
_Static_assert(((CANIF_CONTROLLER_COUNT) == 1u) &&
                   ((CANIF_CONTROLLER_ID) >= 0) &&
                   ((CANIF_CONTROLLER_ID) <= 255u),
               "Invalid single CanIf controller");
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */

#ifndef AOSAR_COUNT_ROWS
/**
 * @brief Map a public controller ID to a compact state slot.
 * @param[in] id Physical controller ID to look up.
 * @return Zero-based slot or CANIF_CONTROLLER_COUNT if absent.
 */
static inline uint32 CanIf_ControllerIndex(uint8 id)
{
#if (CANIF_CONTROLLER_COUNT) > 1
    uint32 slot = 0u;
    while ((slot < (CANIF_CONTROLLER_COUNT)) &&
           (CanIf_ControllerIds[slot] != id)) {
        ++slot;
    }
    return slot;
#else
    return (id == (CANIF_CONTROLLER_ID)) ? 0u : 1u;
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
}

#endif /* !defined(AOSAR_COUNT_ROWS) */

#if (CANIF_TX_PDU_COUNT) > 0u
/**
 * @brief Check a driver handle before resolving its controller.
 * @param[in] hth Global hardware object handle.
 * @retval TRUE A configured transmit object.
 * @retval FALSE A receive object or an unassigned handle.
 */
static inline boolean CanIf_IsHth(Can_HwHandleType hth)
{
#if (CANIF_CONTROLLER_COUNT) > 1
    return (hth >= (CANIF_HRH_COUNT)) &&
           (hth < ((CANIF_HRH_COUNT) + (CANIF_HTH_COUNT)));
#else
    return hth == (CANIF_HTH);
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#ifndef AOSAR_COUNT_ROWS
/**
 * @brief Resolve a validated global hardware handle.
 * @param[in] hoh HRH below CANIF_HRH_COUNT or an HTH checked by CanIf_IsHth.
 * @return CanIf controller ID, identical to the single driver's ID.
 */
static inline uint8 CanIf_HohController(Can_HwHandleType hoh)
{
#if (CANIF_CONTROLLER_COUNT) > 1
    return CanIf_HohControllers[hoh];
#else
    (void)hoh;
    return CANIF_CONTROLLER_ID;
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
}

#if (CANIF_CONTROLLER_COUNT) > 1
/**
 * @brief Check the pre-compile hardware object owners and default ID.
 * @retval TRUE All IDs resolve and each controller owns at least one object.
 * @retval FALSE Duplicate ID, unknown owner or unused controller.
 */
static inline boolean CanIf_ValidOwners(void)
{
    if (CanIf_ControllerIndex(CANIF_CONTROLLER_ID) >=
        (CANIF_CONTROLLER_COUNT)) {
        return FALSE;
    }
    /* A repeated ID also leaves its later slot unreachable. */
    boolean used[CANIF_CONTROLLER_COUNT] = { [0] = FALSE };
    for (uint32 i = 0u; i < ((CANIF_HRH_COUNT) + (CANIF_HTH_COUNT)); ++i) {
        const uint32 owner = CanIf_ControllerIndex(CanIf_HohControllers[i]);
        if (owner >= (CANIF_CONTROLLER_COUNT)) {
            return FALSE;
        }
        used[owner] = TRUE;
    }
    for (uint32 i = 0u; i < (CANIF_CONTROLLER_COUNT); ++i) {
        if (!used[i]) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
#endif /* !defined(AOSAR_COUNT_ROWS) */

#if (CANIF_SET_BAUDRATE_API) == STD_ON
_Static_assert((CANIF_SET_BAUDRATE_API) == STD_ON,
               "Invalid CANIF_SET_BAUDRATE_API");
#elif (CANIF_SET_BAUDRATE_API) == STD_OFF
_Static_assert((CANIF_SET_BAUDRATE_API) == STD_OFF,
               "Invalid CANIF_SET_BAUDRATE_API");
#else
#error "Invalid CANIF_SET_BAUDRATE_API"
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */

#if (CANIF_META_DATA_SUPPORT) == STD_ON
_Static_assert((CANIF_META_DATA_SUPPORT) == STD_ON,
               "Invalid CANIF_META_DATA_SUPPORT");

/**
 * @brief Decode a CAN_ID_32 item without assuming alignment.
 * @param[in] bytes Four readable bytes borrowed from the caller until return.
 * @return Encoded identifier including the IDE and FD flags.
 * @see SWS_COMTYPE_00011
 */
static inline Can_IdType CanIf_ReadCanId32(const uint8 *bytes)
{
    Can_IdType value = 0u;
    for (uint32 i = 0u; i < 4u; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        value |= (Can_IdType)bytes[i] << (8u * i);
#else
        value = (value << 8u) | (Can_IdType)bytes[i];
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    }
    return value;
}
#elif (CANIF_META_DATA_SUPPORT) == STD_OFF
_Static_assert((CANIF_META_DATA_SUPPORT) == STD_OFF,
               "Invalid CANIF_META_DATA_SUPPORT");
#else
#error "Invalid CANIF_META_DATA_SUPPORT"
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
_Static_assert((CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON,
               "Invalid CANIF_TX_OFFLINE_ACTIVE_SUPPORT");
#elif (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_OFF
_Static_assert((CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_OFF,
               "Invalid CANIF_TX_OFFLINE_ACTIVE_SUPPORT");
#else
#error "Invalid CANIF_TX_OFFLINE_ACTIVE_SUPPORT"
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
_Static_assert((CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON,
               "Invalid CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT");
#elif (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF
_Static_assert((CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF,
               "Invalid CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT");
#else
#error "Invalid CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT"
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */

/**
 * @brief Select the payload limit by format, including short FD frames.
 * @param[in] id Encoded CAN identifier.
 * @return Maximum payload bytes, or zero for an unsupported identifier.
 */
static inline uint8 CanIf_FrameLengthLimit(Can_IdType id)
{
    const Can_IdType maxId = ((id & AOSAR_CAN_EXTENDED_FLAG) != 0u)
                                 ? AOSAR_CAN_EXTENDED_ID_MAX
                                 : AOSAR_CAN_STANDARD_ID_MAX;
    if ((id & ~(AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG)) > maxId) {
        return 0u;
    }
    return ((id & AOSAR_CAN_FD_FLAG) != 0u) ? AOSAR_CAN_FD_MAX_LEN
                                            : AOSAR_CAN_CLASSIC_MAX_LEN;
}

#endif /* CANIF_CONFIG_H */
