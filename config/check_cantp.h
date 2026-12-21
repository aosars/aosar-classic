/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_cantp.h
 * @brief Native transport configuration checks and SDU bindings.
 */
#ifndef AOSAR_CHECK_CANTP_H
#define AOSAR_CHECK_CANTP_H

#include "CanTp.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Direction of the reverse flow-control path at the peer. */
typedef enum
{
    AOSAR_TP_NO_FC, /**< Single-frame only, including functional addressing. */
    AOSAR_TP_RX_FC, /**< Receive FC for outgoing data. */
    AOSAR_TP_TX_FC  /**< Send FC for incoming data. */
} Aosar_TpFcType;

/** @brief SDU contract for configuration checks, never a frame route. */
typedef struct
{
    PduIdType CallbackId; /**< PduR callback handle selected by this N-SDU. */
    PduLengthType Length; /**< SDU byte limit. Zero requires a cleared row. */
    uint8 AddressBytes;   /**< Canonical SDU tuple width, zero for normal. */
    uint8 FrameBytes;     /**< Data frame capacity in bytes, including PCI. */
    Aosar_TpFcType FlowControl; /**< Reverse path, independent of CAN ID. */
} Aosar_TpBindingType;

/**
 * @brief Check the ISO-TP frame payload capacity.
 * @param[in] bytes Configured frame size including PCI.
 * @retval TRUE Legal Classical CAN or CAN FD size.
 * @retval FALSE Unsupported size.
 */
static inline boolean valid_tp_capacity(uint32 bytes)
{
    return (bytes == 8u) || (bytes == 12u) || (bytes == 16u) ||
           (bytes == 20u) || (bytes == 24u) || (bytes == 32u) ||
           (bytes == 48u) || (bytes == 64u);
}

/**
 * @brief Calculate the single-frame payload after addressing and PCI.
 * @param[in] bytes Validated CAN frame capacity in bytes.
 * @param[in] prefix TRUE for Extended or either Mixed format.
 * @return Maximum single-frame SDU size in bytes.
 */
static inline uint32 tp_sf_limit(uint32 bytes, boolean prefix)
{
    const uint32 pci = (bytes == 8u) ? 1u : 2u;
    return (bytes - pci) - (prefix ? 1u : 0u);
}

/**
 * @brief Validate static channels and project their PduR contracts.
 * @param[in] cfg Non-null ECU tables borrowed until return.
 * @param[out] rx Writable caller array of rxSize entries, null if empty.
 * @param[in] rxSize Lower Rx handle count including spare IDs.
 * @param[out] tx Writable caller array of txSize entries, null if empty.
 * @param[in] txSize Lower Tx handle count including spare IDs.
 * @retval TRUE Both maps are ready for the singlecast checks.
 * @retval FALSE Discard both borrowed maps, which may be partially filled.
 */
boolean Aosar_CheckCanTp(const CanTp_ConfigType *cfg, Aosar_TpBindingType *rx,
                         uint32 rxSize, Aosar_TpBindingType *tx, uint32 txSize);

#endif /* AOSAR_CHECK_CANTP_H */
