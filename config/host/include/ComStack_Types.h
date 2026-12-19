/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ComStack_Types.h
 * @brief Define communication stack handles and PDU descriptors.
 */

#ifndef COMSTACK_TYPES_H
#define COMSTACK_TYPES_H

#include "Std_Types.h"

/**
 * @brief PDU handle in a module-local, zero-based range.
 * @see SWS_COMTYPE_00005, SWS_Comtype_00007
 */
typedef uint16 PduIdType;

/** @brief Communication network handle, independent of controller IDs. */
typedef uint8 NetworkHandleType;

/**
 * @brief User callback handle, independent of PDU IDs.
 * @see SWS_COMTYPE_91001
 */
typedef uint16 CbkHandleIdType;

/**
 * @brief Payload size in bytes, independent of CAN DLC.
 * @see SWS_COMTYPE_00008, SWS_Comtype_00010
 */
typedef uint32 PduLengthType;

/**
 * @brief Payload and optional metadata for one PDU.
 *
 * The synchronous receive path borrows the descriptor and buffers until
 * the callback returns. Receivers must neither modify nor retain them.
 * @see SWS_COMTYPE_00011
 */
typedef struct
{
    uint8 *SduDataPtr;       /**< First payload byte. */
    uint8 *MetaDataPtr;      /**< Platform-order items, NULL_PTR if absent. */
    PduLengthType SduLength; /**< Payload bytes, excluding metadata. */
} PduInfoType;

#endif /* COMSTACK_TYPES_H */
