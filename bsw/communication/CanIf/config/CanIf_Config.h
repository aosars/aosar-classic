/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Config.h
 * @brief Check the CAN frame format for reception and transmission.
 */

#ifndef CANIF_CONFIG_H
#define CANIF_CONFIG_H

#include "Can_GeneralTypes.h"
#include "Std_Types.h"

/**
 * @brief Select the payload limit by format, including short FD frames.
 * @param[in] id Encoded CAN identifier.
 * @return Maximum payload bytes, or zero for an unsupported identifier.
 */
static inline uint8 CanIf_FrameLengthLimit(Can_IdType id)
{
    const Can_IdType maxId = (id & AOSAR_CAN_EXTENDED_FLAG) != 0u
                                 ? AOSAR_CAN_EXTENDED_ID_MAX
                                 : AOSAR_CAN_STANDARD_ID_MAX;
    if ((id & ~(AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG)) > maxId) {
        return 0u;
    }
    return (id & AOSAR_CAN_FD_FLAG) != 0u ? AOSAR_CAN_FD_MAX_LEN
                                          : AOSAR_CAN_CLASSIC_MAX_LEN;
}

#endif /* CANIF_CONFIG_H */
