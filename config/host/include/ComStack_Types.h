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

/* MISRA C:2025 R2.3. Keep the standard TP types in both ECU headers
 * before callback integration. Recheck their users when enabling TP. */
/**
 * @brief Select a transport parameter independently of the N-SDU.
 * @see SWS_COMTYPE_00031
 */
typedef enum
{
    TP_STMIN = 0x00, /**< Minimum separation time. */
    TP_BS = 0x01,    /**< Block size. */
    TP_BC = 0x02     /**< Bandwidth control, reserved for FlexRay TP. */
} TPParameterType;

/**
 * @brief Result of a transport buffer request.
 * @see SWS_COMTYPE_00012
 */
typedef enum
{
    BUFREQ_OK = 0x00,       /**< Request completed. */
    BUFREQ_E_NOT_OK = 0x01, /**< Request failed. */
    BUFREQ_E_BUSY = 0x02,   /**< Retry when data becomes available. */
    BUFREQ_E_OVFL = 0x03    /**< Requested length exceeds capacity. */
} BufReq_ReturnType;

/**
 * @brief Status of previously copied transport data.
 * @see SWS_COMTYPE_00027
 */
typedef enum
{
    TP_DATACONF = 0x00,   /**< Confirm all bytes copied before this call. */
    TP_DATARETRY = 0x01,  /**< Copy previously supplied bytes again. */
    TP_CONFPENDING = 0x02 /**< Retain unconfirmed bytes. */
} TpDataStateType;

/**
 * @brief Transport data acknowledgement or replay request.
 * @see SWS_COMTYPE_00037
 */
typedef struct
{
    TpDataStateType TpDataState; /**< Disposition of earlier copies. */
    PduLengthType TxTpDataCnt;   /**< Bytes to rewind for TP_DATARETRY. */
} RetryInfoType;

#endif /* COMSTACK_TYPES_H */
