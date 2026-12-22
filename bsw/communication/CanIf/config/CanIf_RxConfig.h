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

/** @brief Select one identifier, a masked set or a closed interval. */
typedef enum
{
    CANIF_RX_EXACT, /**< Match the complete encoded identifier. */
    CANIF_RX_MASK,  /**< Compare selected bits of both encoded identifiers. */
    CANIF_RX_RANGE  /**< Match arbitration IDs of the configured format. */
} CanIf_RxMatchType;

/** @brief Receive filter and length threshold on one HRH. */
typedef struct
{
    Can_IdType CanId;        /**< Encoded ID, mask base or range lower bound. */
    Can_IdType MaskOrUpper;  /**< Mask, raw upper ID or zero for exact. */
    CanIf_RxMatchType Match; /**< Defaults to an exact filter. */
    PduLengthType MinLength; /**< Minimum bytes, 1-8 or 1-64 for FD. */
    PduIdType LSduRId;       /**< Target LSduR input handle. */
    Can_HwHandleType Hrh;    /**< Index below CANIF_HRH_COUNT. */
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    boolean UseCanId32; /**< Dynamic L-SDU with a single CAN_ID_32 item. */
#endif                  /* (CANIF_META_DATA_SUPPORT) == STD_ON */
} CanIf_RxPduConfigType;

/** @brief Number of entries in CanIf_RxPdus. */
extern const uint32 CanIf_RxPduCount;

/**
 * @brief Limit mixed Classical and FD filters to the shorter format.
 * @param[in] filter Receive filter with an encoded base identifier.
 * @return Payload limit in bytes, or zero for an invalid identifier.
 */
static inline uint8 CanIf_RxLengthLimit(const CanIf_RxPduConfigType *filter)
{
    Can_IdType id = filter->CanId;
    if ((filter->Match == CANIF_RX_MASK) &&
        ((filter->MaskOrUpper & AOSAR_CAN_FD_FLAG) == 0u)) {
        id &= ~AOSAR_CAN_FD_FLAG;
    }
    return CanIf_FrameLengthLimit(id);
}

/**
 * @brief Check the local CAN fields shared by startup and host validation.
 * @param[in] filter Non-null filter from the selected ECU.
 * @retval TRUE Supported HRH, encoded identifier and minimum length.
 * @retval FALSE Invalid HRH, identifier or minimum length.
 */
static inline boolean CanIf_IsValidRxFilter(const CanIf_RxPduConfigType *filter)
{
    if ((filter->Hrh >= (CANIF_HRH_COUNT)) || (filter->MinLength == 0u) ||
        (filter->MinLength > CanIf_RxLengthLimit(filter))) {
        return FALSE;
    }

    const Can_IdType bound = filter->MaskOrUpper;
    switch (filter->Match) {
    case CANIF_RX_EXACT:
#if (CANIF_META_DATA_SUPPORT) == STD_ON
        /* Dynamic L-SDUs require software filtering (SWS_CANIF_00847). */
        return !filter->UseCanId32 && (bound == 0u);
#else
        return bound == 0u;
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    case CANIF_RX_MASK:
        /* A mask may ignore IDE or FDF but bit 29 is reserved. */
        return (bound & ~(AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG |
                          AOSAR_CAN_EXTENDED_ID_MAX)) == 0u;
    case CANIF_RX_RANGE:
        return ((filter->CanId & AOSAR_CAN_EXTENDED_ID_MAX) <= bound) &&
               (bound <= (((filter->CanId & AOSAR_CAN_EXTENDED_FLAG) != 0u)
                              ? AOSAR_CAN_EXTENDED_ID_MAX
                              : AOSAR_CAN_STANDARD_ID_MAX));
    default:
        return FALSE;
    }
}

#ifndef AOSAR_COUNT_ROWS
/** @brief Filters indexed by the local CanIf receive handle. */
extern const CanIf_RxPduConfigType CanIf_RxPdus[CANIF_RX_PDU_COUNT];

/**
 * @brief Count choices for unconstrained bits in a CAN ID.
 * @param[in] bits Variable arbitration bits, at most 29.
 * @return Number of possible arbitration IDs.
 */
static inline uint32 CanIf_CountCombinations(Can_IdType bits)
{
    Can_IdType remainingBits = bits;
    uint32 count = 1u;
    while (remainingBits != 0u) {
        remainingBits &= remainingBits - 1u;
        count *= 2u;
    }
    return count;
}

/**
 * @brief Count legal wire IDs across both identifier widths.
 * @param[in] base Encoded identifier including IDE and FDF.
 * @param[in] mask Bits constrained by the filter.
 * @return Number of matching identifiers including frame formats.
 */
static inline uint32 CanIf_MaskSize(Can_IdType base, Can_IdType mask)
{
    const Can_IdType fixed = base & mask;
    uint32 size = 0u;

    if ((fixed & ~(AOSAR_CAN_STANDARD_ID_MAX | AOSAR_CAN_FD_FLAG)) == 0u) {
        size = CanIf_CountCombinations(AOSAR_CAN_STANDARD_ID_MAX & ~mask);
    }
    if (((mask & AOSAR_CAN_EXTENDED_FLAG) == 0u) ||
        ((fixed & AOSAR_CAN_EXTENDED_FLAG) != 0u)) {
        size += CanIf_CountCombinations(AOSAR_CAN_EXTENDED_ID_MAX & ~mask);
    }
    return ((mask & AOSAR_CAN_FD_FLAG) == 0u) ? (2u * size) : size;
}

/**
 * @brief Select the exact ID or smallest matching set, in handle order.
 * @param[in] filters Non-null table of CanIf_RxPduCount rows borrowed
 *                    until return.
 * @param[in] hrh Hardware receive handle on this controller.
 * @param[in] id Encoded frame ID including IDE and FDF.
 * @return Borrowed row in filters, or NULL_PTR when no filter matches.
 * @see SWS_CANIF_00852, SWS_CANIF_00877
 */
static inline const CanIf_RxPduConfigType *
CanIf_FindRxPdu(const CanIf_RxPduConfigType *filters, Can_HwHandleType hrh,
                Can_IdType id)
{
    const CanIf_RxPduConfigType *best = NULL_PTR;
    uint32 bestSize = 0u;

    for (uint32 i = 0u; i < CanIf_RxPduCount; ++i) {
        const CanIf_RxPduConfigType *filter = &filters[i];
        if (filter->Hrh != hrh) {
            continue;
        }

        const Can_IdType base = filter->CanId;
        const Can_IdType bound = filter->MaskOrUpper;
        uint32 size;
        if (filter->Match == CANIF_RX_EXACT) {
            if (id == base) {
                return filter;
            }
            continue;
        }
        if (filter->Match == CANIF_RX_MASK) {
            if (((id ^ base) & bound) != 0u) {
                continue;
            }
            size = CanIf_MaskSize(base, bound);
        } else {
            const Can_IdType upper =
                (base & ~AOSAR_CAN_EXTENDED_ID_MAX) | bound;
            if ((id < base) || (id > upper)) {
                continue;
            }
            size = upper - base + 1u;
        }
        if ((best == NULL_PTR) || (size < bestSize)) {
            best = filter;
            bestSize = size;
        }
    }
    return best;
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

        if (filter->LSduRId == other->LSduRId) {
            return prior;
        }
        if ((filter->Hrh != other->Hrh) || (filter->Match != other->Match) ||
            (filter->MaskOrUpper != other->MaskOrUpper)) {
            continue;
        }
        /* Differences outside a mask do not make a second key. */
        const Can_IdType diff = filter->CanId ^ other->CanId;
        if ((diff == 0u) || ((filter->Match == CANIF_RX_MASK) &&
                             ((diff & filter->MaskOrUpper) == 0u))) {
            return prior;
        }
    }
    return rxId;
}
#endif /* !defined(AOSAR_COUNT_ROWS) */
#endif /* CANIF_RX_CONFIG_H */
