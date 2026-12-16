/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Config.h
 * @brief Define the signal and I-PDU layouts shared by both directions.
 */

#ifndef COM_CONFIG_H
#define COM_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Maximum receive I-PDU size in bytes for the host subset. */
#define COM_MAX_IPDU_LENGTH 8u

/** @brief Application data type, independent of the encoded bit width. */
typedef enum
{
    COM_UINT8,
    COM_UINT16
} Com_SignalType;

/** @brief Network byte order, independent of the CPU byte order. */
typedef enum
{
    COM_LITTLE_ENDIAN,
    COM_BIG_ENDIAN
} Com_SignalEndiannessType;

/** @brief One ungrouped, unsigned signal. */
typedef struct
{
    uint16 BitPosition; /**< LSB for little endian, MSB for big endian. */
    uint8 BitSize;      /**< Nonzero width within the configured type. */
    Com_SignalEndiannessType Endianness; /**< Packing order in the I-PDU. */
    Com_SignalType Type; /**< Type used by the signal services. */
    uint16 InitialValue; /**< Value at initialization. */
} Com_SignalConfigType;

/**
 * @brief Range in the directional reference list.
 * @see ECUC_Com_00518
 */
typedef struct
{
    PduLengthType Length; /**< Configured I-PDU length in bytes. */
    uint32 FirstRef;      /**< Index of the first signal reference. */
    uint32 SignalCount;   /**< Number of references owned by this I-PDU. */
} Com_IPduConfigType;

/**
 * @brief Map a field offset to the LSB-zero bit number in the payload.
 * @param[in] signal Non-null signal definition with a valid byte order.
 * @param[in] offset Bit offset from the start in network order.
 * @return Physical bit position, possibly beyond the I-PDU during validation.
 */
static inline uint32 Com_BitPosition(const Com_SignalConfigType *signal,
                                     uint32 offset)
{
    /* Reverse the low three bits before and after advancing to follow
     * big-endian sawtooth numbering (System Template section 6.2.2). */
    const uint32 reverse = signal->Endianness == COM_BIG_ENDIAN ? 7u : 0u;

    return ((signal->BitPosition ^ reverse) + offset) ^ reverse;
}

/**
 * @brief Check an unsigned field and reserve its bits in the I-PDU.
 * @param[in] signal Non-null signal definition.
 * @param[in] limit Available bytes in both the I-PDU and occupied array.
 * @param[in,out] occupied Byte masks cleared once per I-PDU.
 * @return FALSE on invalid layout. Discard the masks on failure.
 */
static inline boolean Com_ReserveSignal(const Com_SignalConfigType *signal,
                                        PduLengthType limit, uint8 *occupied)
{
    /* Bound the width before testing the initial value or shifting
     * a payload bit (SWS_Com_CONSTR_00785). */
    if ((signal->Type != COM_UINT8 && signal->Type != COM_UINT16) ||
        (signal->Endianness != COM_LITTLE_ENDIAN &&
         signal->Endianness != COM_BIG_ENDIAN) ||
        signal->BitSize == 0u || signal->BitSize > 16u ||
        (signal->Type == COM_UINT8 && signal->BitSize > 8u) ||
        ((uint32)signal->InitialValue >> signal->BitSize) != 0u) {
        return FALSE;
    }

    /* Check physical bits, including fields crossing a byte boundary
     * in opposite directions (SWS_Com_CONSTR_00102). */
    for (uint32 bit = 0u; bit < signal->BitSize; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint32 byte = position / 8u;
        const uint8 mask = (uint8)(1u << (position % 8u));

        if (byte >= limit || (occupied[byte] & mask) != 0u) {
            return FALSE;
        }
        occupied[byte] |= mask;
    }
    return TRUE;
}

#endif /* COM_CONFIG_H */
