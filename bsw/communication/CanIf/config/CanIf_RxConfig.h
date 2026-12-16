/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_RxConfig.h
 * @brief Define the pre-compile receive filters for one CAN controller.
 */

#ifndef CANIF_RX_CONFIG_H
#define CANIF_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Exact receive key and length threshold for one standard frame. */
typedef struct
{
    Can_HwHandleType Hrh;    /**< Index below CANIF_HRH_COUNT. */
    Can_IdType CanId;        /**< Eleven-bit ID with optional FD flag. */
    PduLengthType MinLength; /**< Minimum bytes, 1-8 or 1-64 for FD. */
    PduIdType LSduRId;       /**< Target LSduR input handle. */
} CanIf_RxPduConfigType;

/** @brief Filters indexed by the local CanIf receive handle. */
extern const CanIf_RxPduConfigType CanIf_RxPdus[];

/** @brief Number of entries in CanIf_RxPdus. */
extern const uint32 CanIf_RxPduCount;

/**
 * @brief Check the local CAN fields shared by startup and host validation.
 * @param[in] filter Non-null filter from the selected ECU.
 * @retval TRUE Supported HRH, encoded identifier and minimum length.
 * @retval FALSE Invalid HRH, identifier or minimum length.
 */
static inline boolean CanIf_IsValidRxFilter(const CanIf_RxPduConfigType *filter)
{
    return filter->Hrh < CANIF_HRH_COUNT && filter->MinLength > 0u &&
           filter->MinLength <= CanIf_FrameLengthLimit(filter->CanId);
}

/**
 * @brief Locate conflicting keys or destinations in the one-to-one mapping.
 * @param[in] rxId Filter index below CanIf_RxPduCount.
 * @return First conflicting index, or rxId if the filter is unique.
 */
static inline uint32 CanIf_FirstRxConflict(uint32 rxId)
{
    const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[rxId];

    for (uint32 prior = 0u; prior < rxId; ++prior) {
        const CanIf_RxPduConfigType *other = &CanIf_RxPdus[prior];

        if (filter->LSduRId == other->LSduRId ||
            (filter->Hrh == other->Hrh && filter->CanId == other->CanId)) {
            return prior;
        }
    }
    return rxId;
}

#endif /* CANIF_RX_CONFIG_H */
