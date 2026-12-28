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
 * @file CanIf_TxConfig.h
 * @brief Bind transmit handles to CAN frames and LSduR callbacks.
 */

#ifndef CANIF_TX_CONFIG_H
#define CANIF_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Frame bound to a controller through its HTH. */
typedef struct
{
    Can_HwHandleType Hth;     /**< Transmit object in the driver HOH range. */
    Can_IdType CanId;         /**< 11-bit or 29-bit ID with IDE and FD flags. */
    PduLengthType Length;     /**< Configured payload size in bytes. */
    PduIdType ConfirmationId; /**< LSduR callback handle. */
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    boolean UseCanId32;   /**< Require a four-byte CAN_ID_32 item. */
    Can_IdType CanIdMask; /**< Bits from CanId. Zero selects the full item. */
#endif                    /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    boolean TriggerTransmit; /**< Acquire payload through the reverse path. */
} CanIf_TxPduConfigType;

#if (CANIF_TX_PDU_COUNT) > 0u
#ifndef AOSAR_COUNT_ROWS
/** @brief Indexed by the CanIf transmit handle saved as swPduHandle. */
extern const CanIf_TxPduConfigType CanIf_TxPdus[CANIF_TX_PDU_COUNT];
#endif /* !defined(AOSAR_COUNT_ROWS) */

/**
 * @brief Check a transmit index in the width of the table count.
 * @param[in] id CanIf transmit index. The last valid ID can be 65535.
 * @retval TRUE The index selects a configured frame.
 * @retval FALSE The index reaches or exceeds the exclusive upper bound.
 */
static inline boolean CanIf_IsValidTxId(uint32 id)
{
    return id < (CANIF_TX_PDU_COUNT);
}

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
    const Can_IdType value = CanIf_ReadCanId32(bytes);
    return (frame->CanId & frame->CanIdMask) | (value & ~frame->CanIdMask);
}
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

/**
 * @brief Check whether the host HTH and ID layout admit the configured size.
 * @param[in] frame Non-null caller-owned configuration borrowed until return.
 * @retval TRUE At least one legal frame format fits the configured byte count.
 * @retval FALSE Invalid HTH, fixed ID bits or payload size.
 */
static inline boolean CanIf_IsValidTxPdu(const CanIf_TxPduConfigType *frame)
{
    Can_IdType capacityId = frame->CanId;
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (frame->UseCanId32) {
        /* Only fixed bits constrain the layout. Allow extended IDs and FD
         * independently where metadata selects them. The default and each
         * write must still fit their resolved format. */
        const Can_IdType formats = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG;
        capacityId =
            (frame->CanId & frame->CanIdMask) | (formats & ~frame->CanIdMask);
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    /* Fixed identifiers ignore the mask (SWS_CANIF_00856). */
    return CanIf_IsHth(frame->Hth) && (frame->Length > 0u) &&
           (frame->Length <= (CAN_OBJECT_PAYLOAD_LENGTH)) &&
           (frame->Length <= CanIf_FrameLengthLimit(capacityId));
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#endif /* CANIF_TX_CONFIG_H */
