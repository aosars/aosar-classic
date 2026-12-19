/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_TxConfig.h
 * @brief Bind transmit handles to standard frames and LSduR callbacks.
 */

#ifndef CANIF_TX_CONFIG_H
#define CANIF_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#if (CANIF_META_DATA_SUPPORT) == STD_ON
#include "Platform_Types.h"
_Static_assert((CANIF_META_DATA_SUPPORT) == STD_ON,
               "Invalid CANIF_META_DATA_SUPPORT");
#elif (CANIF_META_DATA_SUPPORT) == STD_OFF
_Static_assert((CANIF_META_DATA_SUPPORT) == STD_OFF,
               "Invalid CANIF_META_DATA_SUPPORT");
#else
#error "Invalid CANIF_META_DATA_SUPPORT"
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

/** @brief Frame on the single host controller. */
typedef struct
{
    Can_HwHandleType Hth;     /**< Transmit object in the driver HOH range. */
    Can_IdType CanId;         /**< Eleven-bit ID with optional FD flag. */
    PduLengthType Length;     /**< Configured payload size in bytes. */
    PduIdType ConfirmationId; /**< LSduR callback handle. */
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    boolean UseCanId32;   /**< Require a four-byte CAN_ID_32 item. */
    Can_IdType CanIdMask; /**< Bits from CanId. Zero selects the full item. */
#endif                    /* (CANIF_META_DATA_SUPPORT) == STD_ON */
} CanIf_TxPduConfigType;

#if (CANIF_TX_PDU_COUNT) > 0u
#ifndef AOSAR_COUNT_ROWS
/** @brief Indexed by the CanIf transmit handle saved as swPduHandle. */
extern const CanIf_TxPduConfigType CanIf_TxPdus[CANIF_TX_PDU_COUNT];
#endif /* !defined(AOSAR_COUNT_ROWS) */

#if (CANIF_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Compose the identifier including frame format flags.
 * @param[in] frame Non-null configured CAN_ID_32 route borrowed for this call.
 * @param[in] bytes Four caller-owned bytes borrowed until return. No alignment
 *                  beyond byte alignment is required.
 * @return Encoded CAN identifier, subject to host format and length checks.
 * @see SWS_CANIF_00854, SWS_CANIF_00855, SWS_COMTYPE_00011
 */
static inline Can_IdType CanIf_ResolveTxId(const CanIf_TxPduConfigType *frame,
                                           const uint8 *bytes)
{
    Can_IdType value = 0u;
    for (uint32 i = 0u; i < 4u; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        value |= (Can_IdType)bytes[i] << (8u * i);
#else
        value = (value << 8u) | (Can_IdType)bytes[i];
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    }
    return (frame->CanId & frame->CanIdMask) | (value & ~frame->CanIdMask);
}
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

/** @brief Check the host HTH, standard identifier and configured size.
 * @param[in] frame Non-null transmit configuration.
 * @retval TRUE Supported HTH, identifier and payload size.
 * @retval FALSE Invalid HTH, identifier or payload size.
 */
static inline boolean CanIf_IsValidTxPdu(const CanIf_TxPduConfigType *frame)
{
    Can_IdType maxLengthCanId = frame->CanId;
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (frame->UseCanId32) {
        /* Check fixed bits here. A variable format bit permits up to 64
         * bytes, subject to the actual ID on each write (SWS_CANIF_00854). */
        maxLengthCanId = (frame->CanId & frame->CanIdMask) |
                         (AOSAR_CAN_FD_FLAG & ~frame->CanIdMask);
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    /* Fixed identifiers ignore the mask (SWS_CANIF_00856). */
    return (frame->Hth == (CANIF_HTH)) && (frame->Length > 0u) &&
           ((maxLengthCanId & AOSAR_CAN_EXTENDED_FLAG) == 0u) &&
           (frame->Length <= CanIf_FrameLengthLimit(maxLengthCanId));
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#endif /* CANIF_TX_CONFIG_H */
