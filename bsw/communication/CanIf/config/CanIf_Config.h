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
