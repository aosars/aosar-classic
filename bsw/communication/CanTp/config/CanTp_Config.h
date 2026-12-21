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

#include "CanTp.h"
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

/** @brief N-PDU indexed by local indication or confirmation handle. */
typedef struct
{
    PduIdType LSduRId; /**< Peer frame handle in this direction. */
    Can_IdType CanId;  /**< Encoded ID including extended and FD flags. */
    uint8 Length;      /**< Frame capacity in bytes, including PCI. */
    boolean CanId32;   /**< Carry a dynamic CAN_ID_32 metadata item. */
} CanTp_FrameType;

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
    uint16 Source;           /**< Fixed data source, also Extended FC target. */
    uint16 Target;           /**< Fixed data target. */
    uint16 Extension;        /**< Fixed Mixed address extension. */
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

/** @brief Sender parameters in microseconds. */
typedef struct
{
    CanTp_ConnectionType Link; /**< Outgoing data and incoming FC. */
    boolean Tc;                /**< Allow CanTp_CancelTransmit. */
    uint32 NasUs;              /**< Data frame confirmation timeout. */
    uint32 NbsUs;              /**< FC reception timeout. */
    uint32 NcsUs;              /**< Upper-layer copy deadline. */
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

#if defined(AOSAR_CANTP_TABLES)
/** @brief ECU-owned pre-compile tables for native checks. */
extern const CanTp_ConfigType CanTp_Config;
#endif /* AOSAR_CANTP_TABLES */

#endif /* CANTP_CONFIG_H */
