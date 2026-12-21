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
 * @file CanTp_Internal.h
 * @brief Share transport channel ownership with the periodic task.
 */

#ifndef CANTP_INTERNAL_H
#define CANTP_INTERNAL_H

#include "CanTp.h"
#include "CanTp_Cfg.h"
#include "Std_Types.h"
#if defined(AOSAR_CANTP_TABLES)
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "LSduR_CanTp.h"
#include "Det.h"
#include "Platform_Types.h"
#include "PduR_CanTp.h"
#endif /* AOSAR_CANTP_TABLES */

/** @brief Cleared storage must select the off state at power-up.
 * @see SWS_CanTp_00027, SWS_CanTp_00161, SWS_CanTp_00168
 */
typedef enum
{
    CANTP_OFF = 0, /**< No configuration or pending work. */
    CANTP_ON       /**< Initialized, including idle channels. */
} CanTp_StateType;

/** @brief The two directions never share a running deadline. */
typedef struct
{
    boolean Active; /**< FALSE denotes Rx or Tx WAIT, independent of expiry. */
    uint32 RemainingUs; /**< Microseconds left, zero when idle or expired. */
} CanTp_DirectionType;

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
/** @brief The active phase determines the receive deadline. */
typedef enum
{
    CANTP_RX_DELIVER,  /**< Synchronous upper call, including SF delivery. */
    CANTP_RX_BUFFER,   /**< Polling capacity until CTS or WAIT (N_Br). */
    CANTP_RX_OVERFLOW, /**< Refused FF waiting to submit OVFLW. */
    CANTP_RX_CONFIRM,  /**< FC accepted or being submitted (N_Ar). */
    CANTP_RX_DATA      /**< Waiting for a consecutive frame (N_Cr). */
} CanTp_RxPhaseType;

/** @brief One receiver borrows the ECU row and owns only protocol state. */
typedef struct
{
    const CanTp_RxNSduType *Sdu; /**< Active connection or null when idle. */
    CanTp_RxPhaseType Phase;     /**< Current deadline and expected event. */
    uint32 RemainingBytes;       /**< Upper payload still missing. */
    uint32 CfBytes;   /**< Maximum CF payload derived from the FF CAN_DL. */
    uint16 WaitCount; /**< Consecutive WAIT frames since the last CTS. */
    uint8 Sequence;   /**< Expected four-bit sequence, first CF is one. */
    uint8 BlockLeft;  /**< Remaining CFs under this CTS, zero for unlimited. */
    uint8 Flow;       /**< Low nibble of the queued or submitted FC. */
    uint8 Prefix;     /**< Incoming N_TA or N_AE, zero for normal formats. */
    Can_IdType Address; /**< Source and target octets of a dynamic CAN ID. */
    boolean Due;        /**< Work present at the start of the scheduler tick. */
} CanTp_ReceptionType;
#endif /* Configured Rx N-SDUs */

/** @brief Independent state for the N-SDUs assigned to one channel. */
typedef struct
{
    CanTp_DirectionType Rx; /**< Incoming data and outgoing FC. */
    CanTp_DirectionType Tx; /**< Outgoing data and incoming FC. */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
    CanTp_ReceptionType Receiver; /**< Cleared when reception ends. */
#endif                            /* Configured Rx N-SDUs */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
    const CanTp_TxNSduType *Sender; /**< Borrowed ECU row until completion. */
    PduLengthType PayloadBytes;     /**< Excludes addressing and PCI. */
    Can_IdType CanId;  /**< Frozen frame ID across busy copy attempts. */
    uint8 Prefix;      /**< Frozen target or address extension if present. */
    boolean Due;       /**< Already active at entry to this scheduler tick. */
    boolean Submitted; /**< Waiting for N_As rather than N_Cs. */
#endif                 /* Configured Tx N-SDUs */
} CanTp_ChannelType;

#if defined(AOSAR_CANTP_TABLES) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
/** @brief Frame ownership survives termination until lower confirmation. */
typedef enum
{
    CANTP_FRAME_FREE, /**< Available to either direction. */
    CANTP_FRAME_BUSY, /**< Data frame or regular FC. */
    CANTP_FRAME_OVFL  /**< Report successful OVFLW even after restart. */
} CanTp_FrameStateType;
#endif /* Configured Tx frames */

/** @brief Module-owned state accessed only by the serial task. */
typedef struct
{
    CanTp_StateType State; /**< ON only after successful initialization. */
    const CanTp_ConfigType *Config; /**< Immutable ECU tables, null when off. */
    CanTp_ChannelType
        Channels[CANTP_CHANNEL_CAPACITY]; /**< Indexed by Link.Channel. */
#if defined(AOSAR_CANTP_TABLES) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
    CanTp_FrameStateType
        Frames[LSDUR_TP_TX_ROUTE_COUNT]; /**< Includes late confirmations. */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    uint32 OverflowUs
        [LSDUR_TP_TX_ROUTE_COUNT]; /**< OVFLW N_Ar, zero if idle or expired. */
#endif                             /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#endif                             /* Configured Tx frames */
} CanTp_RuntimeType;

/** @brief Cleared on power-up, shutdown and successful initialization. */
extern CanTp_RuntimeType CanTp_Runtime;

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
/**
 * @brief Retry a busy copy or expire the current single frame.
 * @param[in,out] channel Non-null active channel borrowed from the pool
 * for this tick. Completion releases ownership before notifying PduR.
 */
void CanTp_ServiceTx(CanTp_ChannelType *channel);
#endif /* Configured Tx N-SDUs */

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
/**
 * @brief Poll capacity or expire a receive deadline on the serial task.
 * @param[in,out] channel Non-null live receiver borrowed for this tick.
 * @note Submit CTS or WAIT as needed. Report timeouts at runtime.
 * Terminal failures notify PduR once for an accepted reception.
 */
void CanTp_ServiceRx(CanTp_ChannelType *channel);
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Process the one matching FC confirmation after releasing its slot.
 * @param[in,out] channel Non-null submitting receiver borrowed for this call.
 * @param[in] result E_OK on success or E_NOT_OK on transmission failure.
 * @note CTS opens a block and WAIT resumes capacity polling. A failed
 * FC reports a runtime error and ends the upper reception with E_NOT_OK.
 */
void CanTp_ConfirmFlow(CanTp_ChannelType *channel, Std_ReturnType result);
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* Configured Rx N-SDUs */

#if defined(AOSAR_CANTP_TABLES)
/* Shared service IDs for transport diagnostics.
 * @see SWS_CanTp_00213, SWS_CanTp_00215 */
#define CANTP_SID_MAIN    0x06u
#define CANTP_SID_CONFIRM 0x40u

/**
 * @brief Reject a service error even when development checks are off.
 * @param[in] invalid Failed precondition.
 * @param[in] service Calling CanTp service ID.
 * @param[in] error Development error ID.
 * @retval TRUE Invalid request with DET disabled. DET otherwise stops.
 * @retval FALSE Valid request.
 */
static inline boolean CanTp_Invalid(boolean invalid, uint8 service, uint8 error)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (invalid) {
        (void)Det_ReportError(CANTP_MODULE_ID, 0u, service, error);
    }
#else
    (void)service;
    (void)error;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    return invalid;
}

/**
 * @brief Report a runtime error on the serial task regardless of DET.
 * @param[in] service Calling CanTp service ID.
 * @param[in] error Runtime error ID.
 */
static inline void CanTp_Report(uint8 service, uint8 error)
{
    (void)Det_ReportRuntimeError(CANTP_MODULE_ID, 0u, service, error);
}

/**
 * @brief Read a potentially unaligned metadata item in platform order.
 * @param[in] bytes Non-null caller storage borrowed for width bytes.
 * @param[in] width Two or four bytes.
 * @return Zero-extended unsigned item.
 * @see SWS_COMTYPE_00011 */
static inline uint32 CanTp_ReadItem(const uint8 *bytes, uint32 width)
{
    uint32 value = 0u;
    for (uint32 i = 0u; i < width; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        value |= (uint32)bytes[i] << (8u * i);
#else
        value = (value << 8u) | (uint32)bytes[i];
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    }
    return value;
}

/**
 * @brief Store an address item in platform order without alignment assumptions.
 * @param[out] bytes Non-null caller storage borrowed for width writable bytes.
 * @param[in] width Two or four bytes.
 * @param[in] value Unsigned value that fits the selected width.
 * @see SWS_COMTYPE_00011
 */
static inline void CanTp_WriteItem(uint8 *bytes, uint32 width, uint32 value)
{
    for (uint32 i = 0u; i < width; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        bytes[i] = (uint8)(value >> (8u * i));
#else
        bytes[(width - 1u) - i] = (uint8)(value >> (8u * i));
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    }
}

/**
 * @brief Round to the next legal CAN data length.
 * @param[in] used Occupied frame bytes, at most 64.
 * @return Wire bytes before optional padding to eight.
 * @see SWS_CanTp_00351
 */
static inline uint32 CanTp_WireBytes(uint32 used)
{
    if (used <= 8u) {
        return used;
    }
    if (used <= 24u) {
        return ((used + 3u) / 4u) * 4u;
    }
    return ((used + 15u) / 16u) * 16u;
}
#endif /* AOSAR_CANTP_TABLES */

#endif /* CANTP_INTERNAL_H */
