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
#if defined(AOSAR_CANTP_TABLES)
#include "LSduR_Cfg.h"
#include "PduR_Cfg.h"
#endif /* AOSAR_CANTP_TABLES */
#include "Std_Types.h"
#include <stdint.h>

/* CanTp.h rejects non-Boolean preprocessing values. Both the C11 module
 * and the native checker must see the same selection in C. Strict C99
 * callers can still inspect the layout without compiling C11 assertions.
 * @see ECUC_CanTp_00299, ECUC_CanTp_00300, ECUC_CanTp_00305 */
#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(((CANTP_CHANNEL_CAPACITY) > 0) &&
                   ((CANTP_CHANNEL_CAPACITY) <= 65535u),
               "Invalid CanTp channel capacity");

/* Counts include holes. A 16-bit ID can select slot 65535, so its
 * exclusive upper bound needs one more bit. Zero permits an empty side.
 * @see ECUC_CanTp_00301, ECUC_CanTp_00268 */
#if defined(CANTP_RX_NSDU_COUNT)
_Static_assert((uint64)(CANTP_RX_NSDU_COUNT) <= 65536u,
               "Invalid CanTp Rx N-SDU count");
#endif /* CANTP_RX_NSDU_COUNT */
#if defined(CANTP_TX_NSDU_COUNT)
_Static_assert((uint64)(CANTP_TX_NSDU_COUNT) <= 65536u,
               "Invalid CanTp Tx N-SDU count");
#endif /* CANTP_TX_NSDU_COUNT */

/* Callback and frame counts are independent of sparse N-SDU IDs.
 * Check the C extents before reserving storage, including for a peer
 * without the full ECU checker. An omitted direction is empty.
 * @see SWS_CanTp_00147, ECUC_CanTp_00258, ECUC_CanTp_00273,
 *      ECUC_CanTp_00286, ECUC_CanTp_00287 */
#if defined(AOSAR_CANTP_TABLES)
#if defined(PDUR_TP_RX_ROUTE_COUNT)
_Static_assert((uint64)(PDUR_TP_RX_ROUTE_COUNT) <= 65536u,
               "Invalid CanTp Rx callback count");
#endif /* PDUR_TP_RX_ROUTE_COUNT */
#if defined(PDUR_TP_TX_ROUTE_COUNT)
_Static_assert((uint64)(PDUR_TP_TX_ROUTE_COUNT) <= 65536u,
               "Invalid CanTp Tx callback count");
#endif /* PDUR_TP_TX_ROUTE_COUNT */
#if defined(LSDUR_TP_RX_ROUTE_COUNT)
_Static_assert((uint64)(LSDUR_TP_RX_ROUTE_COUNT) <= 65536u,
               "Invalid CanTp Rx frame count");
#endif /* LSDUR_TP_RX_ROUTE_COUNT */
#if defined(LSDUR_TP_TX_ROUTE_COUNT)
_Static_assert((uint64)(LSDUR_TP_TX_ROUTE_COUNT) <= 65536u,
               "Invalid CanTp Tx frame count");
#endif /* LSDUR_TP_TX_ROUTE_COUNT */
#endif /* AOSAR_CANTP_TABLES */

#if defined(CANTP_MAIN_FUNCTION_PERIOD_US)
_Static_assert(((CANTP_MAIN_FUNCTION_PERIOD_US) > 0) &&
                   ((uint64)(CANTP_MAIN_FUNCTION_PERIOD_US) <= UINT32_MAX),
               "Invalid CanTp task period");
#endif /* CANTP_MAIN_FUNCTION_PERIOD_US */

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
_Static_assert((CANTP_CHANGE_PARAMETER_API) == STD_ON,
               "Invalid CANTP_CHANGE_PARAMETER_API");
#else
_Static_assert((CANTP_CHANGE_PARAMETER_API) == STD_OFF,
               "Invalid CANTP_CHANGE_PARAMETER_API");
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

#if (CANTP_READ_PARAMETER_API) == STD_ON
_Static_assert((CANTP_READ_PARAMETER_API) == STD_ON,
               "Invalid CANTP_READ_PARAMETER_API");
#else
_Static_assert((CANTP_READ_PARAMETER_API) == STD_OFF,
               "Invalid CANTP_READ_PARAMETER_API");
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */

#if (CANTP_FLEXIBLE_DATA_RATE_SUPPORT) == STD_ON
_Static_assert((CANTP_FLEXIBLE_DATA_RATE_SUPPORT) == STD_ON,
               "Invalid CANTP_FLEXIBLE_DATA_RATE_SUPPORT");
#else
_Static_assert((CANTP_FLEXIBLE_DATA_RATE_SUPPORT) == STD_OFF,
               "Invalid CANTP_FLEXIBLE_DATA_RATE_SUPPORT");
#endif /* (CANTP_FLEXIBLE_DATA_RATE_SUPPORT) == STD_ON */
#endif /* C11 or later */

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
 * @brief Check the ISO-TP frame payload capacity.
 * @param[in] bytes Configured frame size including PCI.
 * @retval TRUE Legal Classical CAN or CAN FD size.
 * @retval FALSE Unsupported size.
 */
static inline boolean CanTp_ValidCapacity(uint32 bytes)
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
    uint16 ChannelCount;           /**< Channel count derived from Rx and Tx. */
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
 * @brief Keep an omitted ECU address distinct from explicit zero.
 * @param[in] address Non-null container borrowed for this check.
 * @retval TRUE The container is empty or holds a wire octet.
 * @retval FALSE The value is out of range or supplied without presence.
 * @see ECUC_CanTp_00254, ECUC_CanTp_00255, ECUC_CanTp_00285
 */
static inline boolean CanTp_ValidOctet(const CanTp_AddressType *address)
{
    return address->Present ? (address->Value <= 255u) : (address->Value == 0u);
}

/**
 * @brief Check each frame once, including spare callback handles.
 * @param[in] table Non-null caller-owned table with validated extent,
 * borrowed for this check.
 * @param[in] cfg Non-null ECU capability settings borrowed for this check.
 * @retval TRUE All IDs, sizes and metadata match the ECU capabilities.
 * @retval FALSE Invalid ID, LSduR slot, capacity, FDF or CAN_ID_32 binding.
 * @see SWS_Can_00416, ECUC_CanTp_00302, ECUC_CanTp_00305,
 *      SWS_CanTp_00147, SWS_CanTp_00351
 */
static inline boolean CanTp_ValidFrames(const CanTp_FrameTableType *table,
                                        const CanTp_ConfigType *cfg)
{
    for (uint32 i = 0u; i < table->Count; ++i) {
        const CanTp_FrameType *frame = &table->Items[i];
#if defined(AOSAR_CANTP_TABLES)
        /* The compiled LSduR TP suffix has one slot per local frame.
         * Its order may differ from CanTp callback order. */
        if (frame->LSduRId >= table->Count) {
            return FALSE;
        }
#endif /* AOSAR_CANTP_TABLES */
        const boolean fd = (frame->CanId & AOSAR_CAN_FD_FLAG) != 0u;
        const boolean extended = (frame->CanId & AOSAR_CAN_EXTENDED_FLAG) != 0u;
        const Can_IdType maxId =
            extended ? AOSAR_CAN_EXTENDED_ID_MAX : AOSAR_CAN_STANDARD_ID_MAX;
        const Can_IdType id =
            frame->CanId & ~(AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG);
        if ((id > maxId) || !CanTp_ValidCapacity(frame->Length) ||
            (fd ? !cfg->FlexibleDataRate : (frame->Length != 8u)) ||
            (frame->CanId32 && (!cfg->DynId || !extended))) {
            return FALSE;
        }
    }
    return TRUE;
}

/**
 * @brief Exchange the two address octets for reverse flow control.
 * @param[in] id Data CAN ID or its low 16 bits.
 * @return FC address without priority, PF or frame flags.
 * @see SWS_CanTp_00332, SWS_CanTp_00336
 */
static inline Can_IdType CanTp_ReversePair(Can_IdType id)
{
    return ((id & 0xFFu) << 8u) | ((id >> 8u) & 0xFFu);
}

/**
 * @brief Check ID width and static address octets independently of PF.
 * @param[in] link Non-null connection borrowed for this check.
 * @param[in] frame Non-null frame borrowed for this check.
 * @param[in] data Null for data, otherwise the borrowed data frame for FC.
 * @retval TRUE The format and fixed address fields agree.
 * @retval FALSE Wrong ID width, address or reverse pair.
 * @see ECUC_CanTp_00281, ECUC_CanTp_00262, ECUC_CanTp_00254, ECUC_CanTp_00255
 */
static inline boolean CanTp_ValidAddress(const CanTp_ConnectionType *link,
                                         const CanTp_FrameType *frame,
                                         const CanTp_FrameType *data)
{
    const boolean extended = (frame->CanId & AOSAR_CAN_EXTENDED_FLAG) != 0u;
    if ((link->Format != CANTP_NORMALFIXED) &&
        (link->Format != CANTP_MIXED29BIT)) {
        return (link->Format != CANTP_MIXED) || !extended;
    }
    if (!extended) {
        return FALSE;
    }
    if (frame->CanId32) {
        return TRUE;
    }
    /* Static data supplies omitted octets. FC reverses the actual ID,
     * even when no N_SA or N_TA container was provided. */
    if (data != NULL_PTR) {
        return (frame->CanId & 0xFFFFu) == CanTp_ReversePair(data->CanId);
    }
    const uint32 source = frame->CanId & 0xFFu;
    const uint32 target = (frame->CanId >> 8u) & 0xFFu;
    return (!link->NSa.Present || (link->NSa.Value == source)) &&
           (!link->NTa.Present || (link->NTa.Value == target));
}

/**
 * @brief Check frame slots, single-frame limits and address sources.
 * @param[in] link Non-null binding borrowed for this check.
 * @param[in] cfg Non-null ECU configuration borrowed for this check.
 * Both frame tables must have passed CanTp_ValidFrames.
 * @param[in] receive TRUE for an Rx N-SDU, FALSE for Tx.
 * @retval TRUE Frame slots and configured address sources agree.
 * @retval FALSE Invalid handle, binding, metadata or address container.
 * @see ECUC_CanTp_00302, ECUC_CanTp_00303, ECUC_CanTp_00139,
 *      ECUC_CanTp_00253, ECUC_CanTp_00284, ECUC_CanTp_00259,
 *      SWS_CanTp_00350
 */
static inline boolean CanTp_ValidBinding(const CanTp_ConnectionType *link,
                                         const CanTp_ConfigType *cfg,
                                         boolean receive)
{
    const CanTp_FrameTableType *data =
        receive ? &cfg->RxFrames : &cfg->TxFrames;
    const CanTp_FrameTableType *fc = receive ? &cfg->TxFrames : &cfg->RxFrames;
    const uint32 capacity = CANTP_CHANNEL_CAPACITY;
#if defined(AOSAR_CANTP_TABLES)
    /* An omitted PduR direction has no callbacks, regardless of whether
     * the PduR service headers have already supplied their zero defaults.
     * Standalone peers may omit the sparse N-SDU projection entirely.
     * @see ECUC_CanTp_00301, ECUC_CanTp_00268, SWS_CanTp_00147 */
#if defined(PDUR_TP_RX_ROUTE_COUNT)
    const uint32 rxCallbacks = PDUR_TP_RX_ROUTE_COUNT;
#else
    const uint32 rxCallbacks = 0u;
#endif /* PDUR_TP_RX_ROUTE_COUNT */
#if defined(PDUR_TP_TX_ROUTE_COUNT)
    const uint32 txCallbacks = PDUR_TP_TX_ROUTE_COUNT;
#else
    const uint32 txCallbacks = 0u;
#endif /* PDUR_TP_TX_ROUTE_COUNT */
    if (link->CallbackId >= (receive ? rxCallbacks : txCallbacks)) {
        return FALSE;
    }
#if defined(CANTP_RX_NSDU_COUNT)
    const uint32 rxIds = CANTP_RX_NSDU_COUNT;
    if (receive && (link->Id >= rxIds)) {
        return FALSE;
    }
#endif /* CANTP_RX_NSDU_COUNT */
#if defined(CANTP_TX_NSDU_COUNT)
    const uint32 txIds = CANTP_TX_NSDU_COUNT;
    if (!receive && (link->Id >= txIds)) {
        return FALSE;
    }
#endif /* CANTP_TX_NSDU_COUNT */
#endif /* AOSAR_CANTP_TABLES */
    if ((link->Length == 0u) || (link->Channel >= capacity) ||
        (link->DataFrame >= data->Count) || (link->FcSlot > fc->Count) ||
        (link->Generic && !cfg->GenericConnections) ||
        !CanTp_ValidOctet(&link->NSa) || !CanTp_ValidOctet(&link->NTa) ||
        !CanTp_ValidOctet(&link->NAe)) {
        return FALSE;
    }
    const CanTp_FrameType *frame = &data->Items[link->DataFrame];
    if (!CanTp_ValidAddress(link, frame, NULL_PTR)) {
        return FALSE;
    }
    const boolean dynamic = frame->CanId32;
    if (link->FcSlot == 0u) {
        /* Physical Rx must allow for an eight-byte FF even on CAN FD.
         * Functional Rx and local Tx can use the full SF capacity. */
        const uint32 bytes =
            (receive && !link->Functional) ? 8u : frame->Length;
        const boolean prefix = CanTp_HasPrefix(link->Format);
        if (link->Length > CanTp_SfLimit(bytes, prefix)) {
            return FALSE;
        }
    } else {
        const CanTp_FrameType *flow = &fc->Items[link->FcSlot - 1u];
        if (link->Functional || (dynamic != flow->CanId32) ||
            !CanTp_ValidAddress(link, flow, frame) ||
            ((frame->CanId & AOSAR_CAN_FD_FLAG) !=
             (flow->CanId & AOSAR_CAN_FD_FLAG))) {
            return FALSE;
        }
    }
    /* Only the 29-bit formats translate between a frame ID and two
     * 16-bit N-SDU items. A generic row may omit the remote container. */
    boolean valid;
    switch (link->Format) {
    case CANTP_STANDARD:
        valid = !dynamic && !link->Generic;
        break;
    case CANTP_EXTENDED:
        valid = !dynamic && link->NTa.Present &&
                (link->Functional || link->NSa.Present);
        break;
    case CANTP_MIXED:
        valid = !dynamic && link->NAe.Present;
        break;
    case CANTP_NORMALFIXED:
    case CANTP_MIXED29BIT:
        if ((link->Format == CANTP_MIXED29BIT) && !link->NAe.Present) {
            valid = FALSE;
        } else {
            valid = !cfg->DynId ||
                    ((!link->Generic || dynamic) &&
                     (link->NSa.Present || (link->Generic && receive)) &&
                     (link->NTa.Present || (link->Generic && !receive)));
        }
        break;
    default:
        valid = FALSE;
        break;
    }
    return valid;
}

/**
 * @brief Round both local timers up to ticks and allow jitter on each.
 * @param[in] cfg ECU tables borrowed for this check with nonzero PeriodUs.
 * @param[in] firstUs Local N_Br or N_Cs duration in microseconds.
 * @param[in] secondUs Local N_Ar or N_As duration in microseconds.
 * @param[in] peerUs Peer N_Bs or N_Cr timeout in microseconds.
 * @retval TRUE Worst case stays strictly below 90% of the peer timeout.
 * @retval FALSE Worst case reaches or exceeds 90% of the peer timeout.
 * @see ECUC_CanTp_00245, ISO 15765-2:2024 Table 22
 */
static inline boolean CanTp_WithinBudget(const CanTp_ConfigType *cfg,
                                         uint32 firstUs, uint32 secondUs,
                                         uint32 peerUs)
{
    const uint64 tickUs = cfg->PeriodUs;
    const uint64 first = ((uint64)firstUs + tickUs - 1u) / tickUs;
    const uint64 second = ((uint64)secondUs + tickUs - 1u) / tickUs;
    const uint64 worstUs =
        ((first + second) * tickUs) + (2u * (uint64)cfg->JitterUs);
    return (worstUs * 10u) < ((uint64)peerUs * 9u);
}

/** @brief Independent namespaces within one direction of the host ECU. */
typedef enum
{
    CANTP_LOCAL_NSDU,    /**< Sparse N-SDU ID selected by the caller. */
    CANTP_PDUR_CALLBACK, /**< Singlecast start, copy or confirmation route. */
    CANTP_LSDUR_ENDPOINT /**< One lower route per frame, including spares. */
} CanTp_HandleKindType;

/** @brief Number of handles covered by one temporary bitmap. */
#define CANTP_HANDLES_PER_GROUP 1024u

/**
 * @brief Check one 16-bit namespace without allocating a full ID map.
 * @param[in] cfg Non-null ECU tables with validated extents, borrowed
 * until return.
 * @param[in] receive TRUE for Rx, FALSE for Tx.
 * @param[in] kind Select the row field that must be unique.
 * @retval TRUE No two rows claim the same handle.
 * @retval FALSE Duplicate handle within this direction and namespace.
 * @note Multiple N-SDUs may still select the same data or FC frame.
 * @see SWS_CanTp_00035, SWS_CanTp_00147, SWS_CanTp_00248, SWS_CanTp_00328
 */
static inline boolean CanTp_UniqueHandles(const CanTp_ConfigType *cfg,
                                          boolean receive,
                                          CanTp_HandleKindType kind)
{
    const CanTp_FrameTableType *frames =
        receive ? &cfg->RxFrames : &cfg->TxFrames;
    const uint32 rows = receive ? cfg->Rx.Count : cfg->Tx.Count;
    const uint32 count = (kind == CANTP_LSDUR_ENDPOINT) ? frames->Count : rows;
    /* Reuse 128 bytes for each occupied group of 1024 IDs. Unsorted
     * rows need at most 64 passes. Skip empty groups between sparse IDs. */
    const uint32 groups = 65536u / CANTP_HANDLES_PER_GROUP;
    uint32 group = 0u;
    while (group < groups) {
        uint32 seen[CANTP_HANDLES_PER_GROUP / 32u] = { 0u };
        uint32 next = groups;
        for (uint32 i = 0u; i < count; ++i) {
            uint32 id;
            if (kind == CANTP_LSDUR_ENDPOINT) {
                id = frames->Items[i].LSduRId;
            } else {
                const CanTp_ConnectionType *link =
                    receive ? &cfg->Rx.Items[i].Link : &cfg->Tx.Items[i].Link;
                id = (kind == CANTP_LOCAL_NSDU) ? link->Id : link->CallbackId;
            }
            const uint32 block = id / CANTP_HANDLES_PER_GROUP;
            if (block == group) {
                const uint32 word = (id % CANTP_HANDLES_PER_GROUP) / 32u;
                const uint32 mask = (uint32)1u << (id % 32u);
                if ((seen[word] & mask) != 0u) {
                    return FALSE;
                }
                seen[word] |= mask;
            } else if ((block > group) && (block < next)) {
                next = block;
            } else {
                /* Earlier groups are complete. Later groups can wait. */
            }
        }
        group = next;
    }
    return TRUE;
}

/**
 * @brief Derive the dense channel range from both N-SDU tables.
 * @param[in] cfg ECU tables borrowed for this check. Null is rejected.
 * @pre Nonempty tables use CANTP_TABLE with complete arrays.
 * @return Number of channels, or zero for invalid or empty tables.
 * @see SWS_CanTp_00121, SWS_CanTp_00289, ECUC_CanTp_00240
 */
static inline uint16 CanTp_DeriveChannelCount(const CanTp_ConfigType *cfg)
{
    if ((cfg == NULL_PTR) || (cfg->PeriodUs == 0u)) {
        return 0u;
    }
#if defined(CANTP_MAIN_FUNCTION_PERIOD_US)
    /* Selecting another table cannot change the scheduled task period.
     * @see ECUC_CanTp_00240, SWS_CanTp_00164, SWS_CanTp_00300 */
    if (cfg->PeriodUs != (CANTP_MAIN_FUNCTION_PERIOD_US)) {
        return 0u;
    }
#endif /* CANTP_MAIN_FUNCTION_PERIOD_US */
#if (CANTP_FLEXIBLE_DATA_RATE_SUPPORT) == STD_OFF
    /* A replacement table cannot enable a disabled ECU capability.
     * @see ECUC_CanTp_00305 */
    if (cfg->FlexibleDataRate) {
        return 0u;
    }
#endif /* (CANTP_FLEXIBLE_DATA_RATE_SUPPORT) == STD_OFF */
    if ((cfg->GenericConnections && !cfg->DynId) || (cfg->Rx.Count > 65536u) ||
        (cfg->Tx.Count > 65536u) || (cfg->RxFrames.Count > 65536u) ||
        (cfg->TxFrames.Count > 65536u) ||
        ((cfg->Rx.Count == 0u) != (cfg->Rx.Items == NULL_PTR)) ||
        ((cfg->Tx.Count == 0u) != (cfg->Tx.Items == NULL_PTR)) ||
        ((cfg->RxFrames.Count == 0u) != (cfg->RxFrames.Items == NULL_PTR)) ||
        ((cfg->TxFrames.Count == 0u) != (cfg->TxFrames.Items == NULL_PTR)) ||
        !CanTp_ValidFrames(&cfg->RxFrames, cfg) ||
        !CanTp_ValidFrames(&cfg->TxFrames, cfg)) {
        return 0u;
    }
    if (!CanTp_UniqueHandles(cfg, TRUE, CANTP_LSDUR_ENDPOINT) ||
        !CanTp_UniqueHandles(cfg, FALSE, CANTP_LSDUR_ENDPOINT) ||
        !CanTp_UniqueHandles(cfg, TRUE, CANTP_LOCAL_NSDU) ||
        !CanTp_UniqueHandles(cfg, FALSE, CANTP_LOCAL_NSDU) ||
        !CanTp_UniqueHandles(cfg, TRUE, CANTP_PDUR_CALLBACK) ||
        !CanTp_UniqueHandles(cfg, FALSE, CANTP_PDUR_CALLBACK)) {
        return 0u;
    }

    /* Mark each shared channel once. Sparse N-SDU IDs are independent
     * of both the dense channel range and the array indices. */
    boolean used[CANTP_CHANNEL_CAPACITY] = { [0] = FALSE };
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_RxNSduType *sdu = &cfg->Rx.Items[i];
        const CanTp_ConnectionType *link = &sdu->Link;
        if (!CanTp_ValidBinding(link, cfg, TRUE) ||
            !CanTp_ValidSTmin(sdu, sdu->STmin)) {
            return 0u;
        }
        /* CanTpNbr includes N_Ar. Check before subtracting.
         * @see ECUC_CanTp_00245, ECUC_CanTp_00277, ECUC_CanTp_00279 */
        if ((link->FcSlot != 0u) &&
            ((sdu->NarUs == 0u) || (sdu->NbrUs <= sdu->NarUs) ||
             (sdu->NcrUs == 0u) ||
             !CanTp_WithinBudget(cfg, sdu->NbrUs - sdu->NarUs, sdu->NarUs,
                                 sdu->PeerNbsUs))) {
            return 0u;
        }
        used[link->Channel] = TRUE;
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_TxNSduType *sdu = &cfg->Tx.Items[i];
        const CanTp_ConnectionType *link = &sdu->Link;
        /* Even SF waits for CopyTxData and frame confirmation.
         * @see SWS_CanTp_00167, SWS_CanTp_00086 */
        if (!CanTp_ValidBinding(link, cfg, FALSE) || (sdu->NasUs == 0u) ||
            (sdu->NcsUs == 0u)) {
            return 0u;
        }
        if ((link->FcSlot != 0u) &&
            ((sdu->NbsUs == 0u) ||
             !CanTp_WithinBudget(cfg, sdu->NcsUs, sdu->NasUs,
                                 sdu->PeerNcrUs))) {
            return 0u;
        }
        used[link->Channel] = TRUE;
    }
    uint32 count = 0u;
    for (uint32 i = 0u; i < (CANTP_CHANNEL_CAPACITY); ++i) {
        if (used[i]) {
            if (i != count) {
                return 0u;
            }
            ++count;
        }
    }
    return (uint16)count;
}

/**
 * @brief Recheck the generated count before publishing or projecting it.
 * @param[in] cfg ECU tables borrowed for this check. Null is rejected.
 * @pre Nonempty tables use CANTP_TABLE with complete arrays.
 * @retval TRUE The nonempty routing matches the generated count.
 * @retval FALSE Invalid tables or stale channel count.
 * @see SWS_CanTp_00121, SWS_CanTp_00289
 */
static inline boolean CanTp_ValidateChannels(const CanTp_ConfigType *cfg)
{
    const uint32 capacity = CANTP_CHANNEL_CAPACITY;
    return (cfg != NULL_PTR) && (cfg->ChannelCount != 0u) &&
           (cfg->ChannelCount <= capacity) &&
           (cfg->ChannelCount == CanTp_DeriveChannelCount(cfg));
}

/**
 * @brief Pack the configured data address without the upper CAN ID bits.
 * @param[in] link Non-null validated connection borrowed until return.
 * @return N_TA in bits 15..8 and N_SA in bits 7..0.
 */
static inline Can_IdType CanTp_ConfiguredPair(const CanTp_ConnectionType *link)
{
    return ((Can_IdType)link->NTa.Value << 8u) | link->NSa.Value;
}

#endif /* CANTP_CONFIG_H */
