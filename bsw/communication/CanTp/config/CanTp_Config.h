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
 * @file CanTp_Config.h
 * @brief Read-only N-SDUs and independent frame routes for one ECU.
 */

#ifndef CANTP_CONFIG_H
#define CANTP_CONFIG_H

#include "CanTp.h" /* IWYU pragma: export */
#include "CanTp_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Network addressing independent of the CAN FD flag.
 * @see ECUC_CanTp_00281, ECUC_CanTp_00262
 */
typedef enum
{
    CANTP_STANDARD,    /**< Normal with no address byte. */
    CANTP_EXTENDED,    /**< Target before PCI. */
    CANTP_MIXED,       /**< Mixed 11 with address extension. */
    CANTP_NORMALFIXED, /**< Source and target in the extended CAN ID. */
    CANTP_MIXED29BIT   /**< Normal Fixed plus address extension. */
} CanTp_FormatType;

/**
 * @brief Calculate the single-frame payload after addressing and PCI.
 * @param[in] bytes Validated CAN frame capacity in bytes.
 * @param[in] prefix TRUE for Extended or either Mixed format.
 * @return Maximum single-frame SDU size in bytes.
 */
static inline uint32 CanTp_SfLimit(uint32 bytes, boolean prefix)
{
    const uint32 pci = (bytes == 8u) ? 1u : 2u;
    return (bytes - pci) - (prefix ? 1u : 0u);
}

/**
 * @brief Identify the one-byte address before PCI.
 * @param[in] format Configured data addressing format.
 * @retval TRUE Extended or either Mixed format.
 * @retval FALSE Normal or Normal Fixed.
 */
static inline boolean CanTp_HasPrefix(CanTp_FormatType format)
{
    return (format == CANTP_EXTENDED) || (format == CANTP_MIXED) ||
           (format == CANTP_MIXED29BIT);
}

#define CANTP_MAX_STMIN_US 127000u

/**
 * @brief Decode the minimum time between consecutive frames.
 * @param[in] code Encoded STmin from a configured or received FC.
 * @return Microseconds, or a value above CANTP_MAX_STMIN_US for a
 * reserved code. Reject it in configuration and clamp it on reception.
 */
static inline uint32 CanTp_SeparationUs(uint32 code)
{
    uint32 delayUs;
    if (code <= 0x7Fu) {
        delayUs = code * 1000u;
    } else if ((code >= 0xF1u) && (code <= 0xF9u)) {
        delayUs = (code - 0xF0u) * 100u;
    } else {
        delayUs = CANTP_MAX_STMIN_US + 1u;
    }
    return delayUs;
}

/** @brief N-PDU indexed by local indication or confirmation handle. */
typedef struct
{
    PduIdType LSduRId; /**< Peer frame handle in this direction. */
    Can_IdType CanId;  /**< Encoded ID including extended and FD flags. */
    uint8 Length;      /**< Frame capacity in bytes, including PCI. */
    boolean CanId32;   /**< Carry a dynamic CAN_ID_32 metadata item. */
} CanTp_FrameType;

/**
 * @brief Optional ECUC address container. Zero is a valid wire value.
 * @note Keep Value first. Brace elision must never turn a nonzero
 * address into a presence flag with a zero-initialized value.
 * @see ECUC_CanTp_00139, ECUC_CanTp_00253, ECUC_CanTp_00284
 */
typedef struct
{
    uint16 Value;    /**< 0..255 before narrowing, zero when absent. */
    boolean Present; /**< TRUE when the ECU supplies this container. */
} CanTp_AddressType;

/** @brief N-SDU binding. Address fields follow the data direction. */
typedef struct
{
    PduIdType Id;         /**< Local N-SDU handle, possibly sparse. */
    PduIdType CallbackId; /**< PduR start/copy or copy/confirmation ID. */
    PduLengthType Length; /**< Maximum payload bytes, excluding metadata. */
    uint16 Channel;       /**< Zero-based connection channel. */
    PduIdType DataFrame;  /**< Local data N-PDU handle. */
    uint32 FcSlot;        /**< Reverse frame handle plus one, zero if absent. */
    CanTp_FormatType Format; /**< Address and metadata layout. */
    boolean Generic;         /**< Take address items from N-SDU metadata. */
    boolean Functional;      /**< Single-frame functional communication. */
    boolean Padding;         /**< Pad short frames to eight bytes. */
    CanTp_AddressType NSa;   /**< N_SA, also the Extended FC target. */
    CanTp_AddressType NTa;   /**< N_TA in the data direction. */
    CanTp_AddressType NAe;   /**< N_AE for either Mixed format. */
} CanTp_ConnectionType;

/** @brief Receiver parameters in wire units and microseconds. */
typedef struct
{
    CanTp_ConnectionType Link; /**< Incoming data and outgoing FC. */
    uint8 Bs;                  /**< CFs per block, zero for all remaining. */
    uint8 STmin;               /**< Encoded separation time in outgoing FC. */
    uint16 WftMax;             /**< Maximum consecutive WAIT frames. */
    uint32 NarUs;              /**< FC confirmation timeout. */
    uint32 NbrUs;              /**< Combined N_Br and N_Ar budget. */
    uint32 NcrUs;              /**< Consecutive frame timeout. */
    uint32 PeerNbsUs;          /**< Sender FC timeout for budget validation. */
} CanTp_RxNSduType;

/**
 * @brief Check a local FC gap before narrowing it to a wire byte.
 * @param[in] rx Non-null receive row borrowed for this check.
 * @param[in] code Encoded STmin from the ECU table or parameter service.
 * @retval TRUE Valid encoding within the local receiver's timing limit.
 * @retval FALSE Reserved code or gap consuming at least 90% of N_Cr
 *               when two CFs may follow.
 * @see SWS_CanTp_00305, SWS_CanTp_00312, SWS_CanTp_00350, ECUC_CanTp_00252
 */
static inline boolean CanTp_ValidSTmin(const CanTp_RxNSduType *rx, uint32 code)
{
    const uint32 gapUs = CanTp_SeparationUs(code);
    /* Even with BS=1 the next CTS may precede the end of STmin.
     * Assume the shortest FF (8 bytes), including on CAN FD. The gap
     * alone must leave room for the peer's copy and transmission time.
     * @see ISO 15765-2:2024 Table 22 */
    const uint32 payload = CanTp_HasPrefix(rx->Link.Format) ? 7u : 8u;
    return (gapUs <= CANTP_MAX_STMIN_US) &&
           ((rx->Link.FcSlot == 0u) ||
            (rx->Link.Length <= ((2u * payload) - 3u)) ||
            (((uint64)gapUs * 10u) < ((uint64)rx->NcrUs * 9u)));
}

/** @brief Sender parameters in microseconds. */
typedef struct
{
    CanTp_ConnectionType Link; /**< Outgoing data and incoming FC. */
    boolean Tc;                /**< Allow CanTp_CancelTransmit. */
    uint32 NasUs;              /**< Data frame confirmation timeout. */
    uint32 NbsUs;              /**< FC reception timeout. */
    uint32 NcsUs;              /**< Copy budget including residual STmin. */
    uint32 PeerNcrUs; /**< Receiver CF timeout for budget validation. */
} CanTp_TxNSduType;

/**
 * @brief Bind an entire ECU array and derive its extent before decay.
 * @param[in] rows Complete, dense array with configuration lifetime.
 * @note Omit an unused table from the designated configuration initializer.
 */
#define CANTP_TABLE(rows) \
    { .Items = (rows), .Count = sizeof(rows) / sizeof((rows)[0]) }

/** @brief Local N-PDUs in handle order. */
typedef struct
{
    const CanTp_FrameType *Items; /**< Frame descriptors, null if empty. */
    uint32 Count;                 /**< Number of frames. */
} CanTp_FrameTableType;

/** @brief Active receivers independent of the sparse N-SDU handle range. */
typedef struct
{
    const CanTp_RxNSduType *Items; /**< Receive bindings, null if empty. */
    uint32 Count;                  /**< Number of receivers. */
} CanTp_RxTableType;

/** @brief Active senders independent of the sparse N-SDU handle range. */
typedef struct
{
    const CanTp_TxNSduType *Items; /**< Transmit bindings, null if empty. */
    uint32 Count;                  /**< Number of senders. */
} CanTp_TxTableType;

/**
 * @brief Tables remain immutable for the entire ECU configuration lifetime.
 * @see SWS_CanTp_00340
 */
struct CanTp_ConfigType
{
    uint32 PeriodUs;               /**< Main function period. */
    uint32 JitterUs;               /**< Maximum delay per scheduled timer. */
    uint16 ChannelCount;           /**< Independent connection channels. */
    uint8 PaddingByte;             /**< Fill value for CAN and FD padding. */
    boolean FlexibleDataRate;      /**< Permit FD frames, even at DLC 8. */
    boolean DynId;                 /**< Allow frame metadata. */
    boolean GenericConnections;    /**< Allow N-SDU metadata. */
    CanTp_FrameTableType RxFrames; /**< Data and FC indications. */
    CanTp_FrameTableType TxFrames; /**< Data and FC confirmations. */
    CanTp_RxTableType Rx;          /**< Dense array of Rx N-SDUs. */
    CanTp_TxTableType Tx;          /**< Dense array of Tx N-SDUs. */
};

/**
 * @brief Check a channel binding against the directional frame tables.
 * @param[in] link Non-null ECU binding borrowed for this check.
 * @param[in] channels Number of configured channels.
 * @param[in] dataCount Data frame handles in the SDU direction.
 * @param[in] fcCount Reverse frame handles, zero when absent.
 * @retval TRUE All indices fit and the SDU has nonzero capacity.
 * @retval FALSE Invalid length, channel or frame reference.
 */
static inline boolean CanTp_ValidBinding(const CanTp_ConnectionType *link,
                                         uint16 channels, uint32 dataCount,
                                         uint32 fcCount)
{
    return (link->Length != 0u) && (link->Channel < channels) &&
           (link->DataFrame < dataCount) && (link->FcSlot <= fcCount);
}

/**
 * @brief Check the scheduling domain before publishing or projecting it.
 * @param[in] cfg ECU tables borrowed for this check. Null is rejected.
 * @pre Nonempty tables use CANTP_TABLE with complete arrays.
 * @retval TRUE Each configured channel owns at least one valid binding.
 * @retval FALSE Missing tables, invalid period, capacity or channel map.
 * @see SWS_CanTp_00121, SWS_CanTp_00289, ECUC_CanTp_00240
 */
static inline boolean CanTp_ValidateChannels(const CanTp_ConfigType *cfg)
{
    /* Keep the comparison valid even for the full uint16 count range. */
    const uint32 capacity = CANTP_CHANNEL_CAPACITY;
    if ((cfg == NULL_PTR) || (cfg->PeriodUs == 0u) ||
        (cfg->ChannelCount == 0u) || (cfg->ChannelCount > capacity) ||
        (cfg->GenericConnections && !cfg->DynId) || (cfg->Rx.Count > 65536u) ||
        (cfg->Tx.Count > 65536u) || (cfg->RxFrames.Count > 65536u) ||
        (cfg->TxFrames.Count > 65536u) ||
        ((cfg->Rx.Count == 0u) != (cfg->Rx.Items == NULL_PTR)) ||
        ((cfg->Tx.Count == 0u) != (cfg->Tx.Items == NULL_PTR)) ||
        ((cfg->RxFrames.Count == 0u) != (cfg->RxFrames.Items == NULL_PTR)) ||
        ((cfg->TxFrames.Count == 0u) != (cfg->TxFrames.Items == NULL_PTR))) {
        return FALSE;
    }

    /* Mark each shared channel once. Sparse N-SDU IDs are independent
     * of both the dense channel range and the array indices. */
    boolean used[CANTP_CHANNEL_CAPACITY] = { [0] = FALSE };
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if (!CanTp_ValidBinding(link, cfg->ChannelCount, cfg->RxFrames.Count,
                                cfg->TxFrames.Count)) {
            return FALSE;
        }
        used[link->Channel] = TRUE;
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Tx.Items[i].Link;
        if (!CanTp_ValidBinding(link, cfg->ChannelCount, cfg->TxFrames.Count,
                                cfg->RxFrames.Count)) {
            return FALSE;
        }
        used[link->Channel] = TRUE;
    }
    for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
        if (!used[i]) {
            return FALSE;
        }
    }
    return TRUE;
}

/**
 * @brief Keep specific dynamic IDs out of the current frame handlers.
 * @param[in] cfg Non-null ECU tables borrowed until return.
 * @pre CanTp_ValidateChannels has proved all frame indices.
 * @retval TRUE Every dynamic 29-bit address pair comes from metadata.
 * @retval FALSE A specific pair needs runtime matching or encoding.
 */
static inline boolean CanTp_SupportsAddressing(const CanTp_ConfigType *cfg)
{
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if (!link->Generic && cfg->RxFrames.Items[link->DataFrame].CanId32) {
            return FALSE;
        }
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Tx.Items[i].Link;
        if (!link->Generic && cfg->TxFrames.Items[link->DataFrame].CanId32) {
            return FALSE;
        }
    }
    return TRUE;
}

#endif /* CANTP_CONFIG_H */
