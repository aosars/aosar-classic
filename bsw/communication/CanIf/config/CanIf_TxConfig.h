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

/** @brief Static frame on the single host controller. */
typedef struct
{
    Can_HwHandleType Hth;     /**< Transmit object in the driver HOH range. */
    Can_IdType CanId;         /**< Eleven-bit ID with optional FD flag. */
    PduLengthType Length;     /**< Configured payload size in bytes. */
    PduIdType ConfirmationId; /**< LSduR callback handle. */
} CanIf_TxPduConfigType;

#if (CANIF_TX_PDU_COUNT) > 0u
#ifndef AOSAR_COUNT_ROWS
/** @brief Indexed by the CanIf transmit handle saved as swPduHandle. */
extern const CanIf_TxPduConfigType CanIf_TxPdus[CANIF_TX_PDU_COUNT];
#endif /* !defined(AOSAR_COUNT_ROWS) */

/** @brief Check the host HTH, standard identifier and configured size.
 * @param[in] frame Non-null transmit configuration.
 * @retval TRUE Supported HTH, identifier and payload size.
 * @retval FALSE Invalid HTH, identifier or payload size.
 */
static inline boolean CanIf_IsValidTxPdu(const CanIf_TxPduConfigType *frame)
{
    return (frame->Hth == (CANIF_HTH)) && (frame->Length > 0u) &&
           ((frame->CanId & AOSAR_CAN_EXTENDED_FLAG) == 0u) &&
           (frame->Length <= CanIf_FrameLengthLimit(frame->CanId));
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#endif /* CANIF_TX_CONFIG_H */
