/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_RxConfig.h
 * @brief Define the pre-compile receive filters for one CAN controller.
 */

#ifndef CANIF_RX_CONFIG_H
#define CANIF_RX_CONFIG_H

#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @name Standard Classical CAN limits used at setup and reception
 * @{ */
#define CANIF_STANDARD_ID_MAX 0x7FFu
#define CANIF_CLASSIC_MAX_LEN 8u
/** @} */

/** @brief Exact receive key and length threshold for one standard frame. */
typedef struct
{
    Can_HwHandleType Hrh;    /**< Index below CANIF_HRH_COUNT. */
    Can_IdType CanId;        /**< Standard Classical CAN ID, 0 to 0x7FF. */
    PduLengthType MinLength; /**< Minimum payload size, 1 to 8 bytes. */
    PduIdType LSduRId;       /**< Target LSduR input handle. */
} CanIf_RxPduConfigType;

/** @brief Filters indexed by the local CanIf receive handle. */
extern const CanIf_RxPduConfigType CanIf_RxPdus[];

/** @brief Number of entries in CanIf_RxPdus. */
extern const uint32 CanIf_RxPduCount;

/**
 * @brief Check the local CAN fields shared by startup and host validation.
 * @param[in] filter Non-null filter from the selected ECU.
 * @return TRUE if the controller, HRH, identifier and length are valid.
 */
static inline boolean CanIf_IsValidRxFilter(const CanIf_RxPduConfigType *filter)
{
    return filter->Hrh < CANIF_HRH_COUNT &&
           filter->CanId <= CANIF_STANDARD_ID_MAX && filter->MinLength > 0u &&
           filter->MinLength <= CANIF_CLASSIC_MAX_LEN;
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
