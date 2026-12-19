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
 * @file Com_FilterConfig.h
 * @brief Validate shared signal filter parameters.
 */

#ifndef COM_FILTER_CONFIG_H
#define COM_FILTER_CONFIG_H

#include "Com_Config.h"
#include "Std_Types.h"

#include <stdint.h>

/**
 * @brief Filter algorithms for reception and transmission mode selection.
 * @see ECUC_Com_00146
 */
typedef enum
{
    COM_FILTER_ALWAYS, /**< Default for an unfiltered receive signal. */
    COM_FILTER_NEVER,
    COM_FILTER_MASKED_NEW_EQUALS_X,
    COM_FILTER_MASKED_NEW_DIFFERS_X,
    COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD,
    COM_FILTER_NEW_IS_WITHIN,
    COM_FILTER_NEW_IS_OUTSIDE,
    COM_FILTER_ONE_EVERY_N
} Com_FilterAlgorithmType;

/** @brief Pre-compile parameters selected by Algorithm. */
typedef struct
{
    Com_FilterAlgorithmType Algorithm; /**< Selects the active parameters. */
    struct
    {
        struct
        {
            /* -1 and UINT32_MAX differ above bit 31. */
            sint64 Mask; /**< Bits retained for comparison. */
            sint64 X;    /**< Reference for the masked new value. */
        } Masked;        /**< Parameters for bitwise tests. */
        struct
        {
            sint64 Min; /**< Inclusive lower limit. */
            sint64 Max; /**< Inclusive upper limit. */
        } Range;        /**< Limits for interval tests. */
        struct
        {
            uint32 Period; /**< Repeating sample count, at least two. */
            uint32 Offset; /**< Zero-based sample within Period. */
        } EveryN;          /**< ONE_EVERY_N sampling phase. */
    } Params;              /**< Parameters selected by Algorithm. */
} Com_FilterType;

/**
 * @brief Validate Mask, X, Min or Max before width conversion.
 * @note The same limits apply to boolean and integer signals.
 * @see ECUC_Com_00235, ECUC_Com_00147, ECUC_Com_00318, ECUC_Com_00317
 */
static inline boolean Com_FilterParameterFits(sint64 parameter)
{
    return (parameter >= INT32_MIN) && (parameter <= (sint64)UINT32_MAX);
}

/**
 * @brief Select the comparison width for X and range parameters.
 * @note Masked change detection always compares the network field.
 * @see SWS_Com_00813, SWS_Com_00866, SWS_Com_00763
 */
static inline uint64 Com_FilterMask(const Com_SignalConfigType *signal,
                                    boolean transmit)
{
    const uint8 width =
        transmit ? Com_TypeWidth(signal->Type) : signal->BitSize;
    return Com_FieldMask(width);
}

/* Bias the sign bit to order two's-complement fields as unsigned keys. */
static inline uint64 Com_FilterOrderKey(const Com_SignalConfigType *signal,
                                        uint64 bits, uint64 mask)
{
    const uint64 sign = Com_IsSigned(signal->Type) ? ((mask >> 1u) + 1u) : 0u;
    return (bits & mask) ^ sign;
}

/** @brief Check the parameters after validating the signal width. */
static inline boolean Com_ValidateFilter(const Com_SignalConfigType *signal,
                                         const Com_FilterType *filter,
                                         boolean transmit)
{
    /* SWS_Com_CONSTR_00380 permits only value-independent filters. */
    if ((Com_IsFloat(signal->Type) || Com_IsArray(signal->Type)) &&
        (filter->Algorithm != COM_FILTER_ALWAYS) &&
        (filter->Algorithm != COM_FILTER_NEVER) &&
        (filter->Algorithm != COM_FILTER_ONE_EVERY_N)) {
        return FALSE;
    }
    /* Zero is valid for masks and limits. Reject only nonzero unused fields. */
    const boolean hasMasked =
        (filter->Params.Masked.Mask != 0) || (filter->Params.Masked.X != 0);
    const boolean hasRange =
        (filter->Params.Range.Min != 0) || (filter->Params.Range.Max != 0);
    const boolean hasSampling = (filter->Params.EveryN.Period != 0u) ||
                                (filter->Params.EveryN.Offset != 0u);
    switch (filter->Algorithm) {
    case COM_FILTER_ALWAYS:
    case COM_FILTER_NEVER:
        return !hasMasked && !hasRange && !hasSampling;
    case COM_FILTER_MASKED_NEW_EQUALS_X:
    case COM_FILTER_MASKED_NEW_DIFFERS_X:
        return !hasRange && !hasSampling &&
               Com_FilterParameterFits(filter->Params.Masked.Mask) &&
               Com_FilterParameterFits(filter->Params.Masked.X);
    case COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD:
        return !hasRange && !hasSampling && (filter->Params.Masked.X == 0) &&
               Com_FilterParameterFits(filter->Params.Masked.Mask);
    case COM_FILTER_NEW_IS_WITHIN:
    case COM_FILTER_NEW_IS_OUTSIDE: {
        /* SWS_Com_CONSTR_00439 excludes both range filters for BOOLEAN. */
        if ((signal->Type == COM_BOOLEAN) || hasMasked || hasSampling) {
            return FALSE;
        }
        const uint64 mask = Com_FilterMask(signal, transmit);
        const sint64 min = filter->Params.Range.Min;
        const sint64 max = filter->Params.Range.Max;
        return Com_FilterParameterFits(min) && Com_FilterParameterFits(max) &&
               (Com_FilterOrderKey(signal, (uint64)min, mask) <=
                Com_FilterOrderKey(signal, (uint64)max, mask));
    }
    case COM_FILTER_ONE_EVERY_N:
        /* ECUC_Com_00312, SWS_Com_CONSTR_00535. */
        return !hasMasked && !hasRange &&
               (filter->Params.EveryN.Period >= 2u) &&
               (filter->Params.EveryN.Offset < filter->Params.EveryN.Period);
    default:
        return FALSE;
    }
}

#endif /* COM_FILTER_CONFIG_H */
