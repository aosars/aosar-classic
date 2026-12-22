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
#if defined(AOSAR_CANTP_TABLES) || ((CANTP_DEV_ERROR_DETECT) == STD_ON)
#include "Det.h"
#endif /* Transport or development diagnostics */
#if defined(AOSAR_CANTP_TABLES)
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "LSduR_CanTp.h"
#include "Platform_Types.h"
#include "PduR_CanTp.h"
#endif /* AOSAR_CANTP_TABLES */

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/* One dense slot per unicast route, independent of the sparse local ID.
 * Standalone lifecycle builds have no PduR table. */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
#define CANTP_PARAMETER_CAPACITY (PDUR_TP_RX_ROUTE_COUNT)
#else
#define CANTP_PARAMETER_CAPACITY (CANTP_CHANNEL_CAPACITY)
#endif /* Configured Rx N-SDUs */
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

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
    CANTP_RX_DELIVER, /**< Synchronous upper call, including SF delivery. */
    CANTP_RX_BUFFER,  /**< Polling capacity until CTS or WAIT (N_Br). */
    CANTP_RX_CONFIRM, /**< FC accepted or being submitted (N_Ar). */
    CANTP_RX_DATA     /**< Waiting for a consecutive frame (N_Cr). */
} CanTp_RxPhaseType;

/** @brief One receiver borrows the ECU row and owns only protocol state. */
typedef struct
{
    const CanTp_RxNSduType *Sdu; /**< Active connection or null when idle. */
    CanTp_RxPhaseType Phase;     /**< Current deadline and expected event. */
    uint32 RemainingBytes;       /**< Upper payload still missing. */
    uint32 CfBytes;   /**< Maximum CF payload derived from the FF CAN_DL. */
    uint16 WaitCount; /**< WAITs confirmed since Rx start or last CTS. */
    uint8 Sequence;   /**< Expected four-bit sequence, first CF is one. */
    uint8 Bs;         /**< CFs per CTS, zero grants all remaining CFs. */
    uint8 STmin;      /**< Local separation code for every FC. */
    uint8 BlockLeft;  /**< Remaining CFs under this CTS, zero for unlimited. */
    uint8 Flow;       /**< CTS or WAIT while awaiting FC confirmation. */
    uint8 Prefix;     /**< Incoming N_TA or N_AE, zero for normal formats. */
    Can_IdType Address; /**< Source and target octets of a dynamic CAN ID. */
    boolean Due;        /**< Work present at the start of the scheduler tick. */
    uint8 PendingTimeout; /**< N_Ar or N_Cr report due this tick, else zero. */
} CanTp_ReceptionType;

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/** @brief Only the address and FC parameters survive a refused FF. */
typedef struct
{
    const CanTp_RxNSduType *Sdu; /**< Non-null ECU row borrowed while live. */
    Can_IdType Address; /**< Original source and target for the reverse ID. */
    uint8 Prefix;       /**< Received N_TA or N_AE, zero without a prefix. */
    uint8 Bs;           /**< CFs per block at FF arrival, zero for unlimited. */
    uint8 STmin;        /**< Encoded separation at FF arrival, zero for none. */
    uint8 Status;       /**< Flow status nibble. Only OVFLW can outlive Rx. */
} CanTp_FlowType;

/* Reserve two unsent replies per channel unless the ECU specifies its
 * burst bound. One FIFO preserves arrival order on shared Tx handles.
 * @see SWS_CanTp_00122, SWS_CanTp_00248, SWS_CanTp_00318 */
#ifndef AOSAR_CANTP_OVFLW_QUEUE_DEPTH
#define AOSAR_CANTP_OVFLW_QUEUE_DEPTH 2u
#endif /* AOSAR_CANTP_OVFLW_QUEUE_DEPTH */

/* Both factors fit in 16 bits. Widen before multiplying. */
_Static_assert(((AOSAR_CANTP_OVFLW_QUEUE_DEPTH) > 0) &&
                   ((AOSAR_CANTP_OVFLW_QUEUE_DEPTH) <= 65535u),
               "Invalid CanTp OVFLW queue depth");
#define CANTP_OVERFLOW_CAPACITY \
    ((uint32)(AOSAR_CANTP_OVFLW_QUEUE_DEPTH) * (uint32)(CANTP_CHANNEL_CAPACITY))

/** @brief One refused FF awaiting its own FC transmission request. */
typedef struct
{
    CanTp_FlowType Flow; /**< Original reply, no borrowed frame bytes. */
    uint32 RemainingUs;  /**< N_Br in us, zero permits one final attempt. */
} CanTp_OverflowType;

/** @brief Compact arrival order. Only the first Count entries are live. */
typedef struct
{
    CanTp_OverflowType Items[CANTP_OVERFLOW_CAPACITY]; /**< Oldest first. */
    uint32 Count; /**< Pending replies, zero when empty, at most capacity. */
    uint32 Due;   /**< Leading entries aged this tick, zero to Count. */
} CanTp_OverflowQueueType;
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* Configured Rx N-SDUs */

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
/** @brief Values copied at admission. The payload remains with the caller. */
typedef struct
{
    PduLengthType Length; /**< Full logical length in bytes. */
    Can_IdType CanId;     /**< Data frame identifier including format bits. */
    uint8 Prefix; /**< Encoded address before PCI, ignored without a prefix. */
} CanTp_TxRequestType;

#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
/** @brief One entry per unicast row. Only linked entries are live. */
typedef struct
{
    CanTp_TxRequestType Request; /**< Immutable until removed from the FIFO. */
    uint32 Next;                 /**< Next Tx row plus one, zero at the tail. */
} CanTp_PendingType;
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */

/** @brief The phase selects the Tx deadline and the frame owner. */
typedef enum
{
    CANTP_TX_COPY, /**< Own the slot while fetching or retrying under N_Cs. */
    CANTP_TX_CONFIRM, /**< Submitted frame waiting for confirmation (N_As). */
    CANTP_TX_DRAINED, /**< Late result consumed, N_As abort still due. */
    CANTP_TX_FLOW,    /**< Waiting for the peer's next FC (N_Bs). */
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    CANTP_TX_PROMOTED, /**< Dequeued, awaiting first copy under N_Cs. */
#endif                 /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    CANTP_TX_GAP,      /**< First attempt deferred to Main or until STmin. */
    CANTP_TX_SLOT      /**< Waiting for a shared frame slot (N_Cs). */
} CanTp_TxPhaseType;

/** @brief One serial transmit session, with payload retained by PduR's caller. */
typedef struct
{
    const CanTp_TxNSduType *Sdu;  /**< Borrowed ECU row, null while idle. */
    CanTp_TxPhaseType Phase;      /**< Current deadline or separation wait. */
    PduLengthType RemainingBytes; /**< SDU bytes not yet copied. */
    Can_IdType CanId;             /**< Encoded data ID frozen at acceptance. */
    uint32 SeparationUs;   /**< Effective gap including reserved fallback. */
    uint32 AgeUs;          /**< Elapsed since CF, 127 ms cap or no prior CF. */
    uint8 Prefix;          /**< Frozen target or extension before PCI. */
    uint8 Sequence;        /**< Next CF sequence number modulo 16. */
    uint8 BlockLeft;       /**< CTS credit, zero grants all when sending. */
    boolean Consecutive;   /**< FF confirmed, subsequent data frames are CFs. */
    boolean ReservedStmin; /**< Keep 127 ms until this SDU ends. */
    boolean Due;           /**< Active at the start of the current tick. */
} CanTp_TransmissionType;
#endif /* Configured Tx N-SDUs */

/** @brief Independent state for the N-SDUs assigned to one channel. */
typedef struct
{
    CanTp_DirectionType Rx; /**< Incoming data and outgoing FC. */
    CanTp_DirectionType Tx; /**< Outgoing data and incoming FC. */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
    CanTp_ReceptionType Receiver; /**< Only PendingTimeout survives Rx end. */
#endif                            /* Configured Rx N-SDUs */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
    CanTp_TransmissionType Sender; /**< Only the active SDU owns timers. */
    boolean Dispatching; /**< Outer dispatch owns in-progress frame copies. */
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    uint32 First; /**< Oldest pending Tx row plus one, zero if empty. */
#endif            /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
#endif            /* Configured Tx N-SDUs */
} CanTp_ChannelType;

#if defined(AOSAR_CANTP_TABLES) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
/** @brief Frame ownership survives termination until lower confirmation. */
typedef enum
{
    CANTP_FRAME_FREE,      /**< No lower owner. Pending OVFLW has priority. */
    CANTP_FRAME_BUSY,      /**< Data frame or regular FC. */
    CANTP_FRAME_OVFL,      /**< Report successful OVFLW even after restart. */
    CANTP_FRAME_CONFIRMING /**< This handle is still inside its callback. */
} CanTp_FrameStateType;
#endif /* Configured Tx frames */

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/** @brief Mutable defaults shared by all addresses of one Rx N-SDU. */
typedef struct
{
    uint8 Bs;    /**< CFs per block, zero for unlimited. */
    uint8 STmin; /**< Encoded minimum CF separation. */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
    boolean Restarting; /**< New frame owns this row during old callbacks. */
#endif                  /* Configured Rx N-SDUs */
} CanTp_ParametersType;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

/** @brief Module-owned state accessed only by the serial task. */
typedef struct
{
    CanTp_StateType State; /**< ON only after successful initialization. */
    const CanTp_ConfigType *Config; /**< Immutable ECU tables, null when off. */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    CanTp_ParametersType
        Parameters[CANTP_PARAMETER_CAPACITY]; /**< Indexed by Rx table row. */
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0) && \
    ((CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON)
    CanTp_PendingType Pending[PDUR_TP_TX_ROUTE_COUNT]; /**< Dense Tx rows. */
#endif /* Pending Tx with configured senders */
    CanTp_ChannelType
        Channels[CANTP_CHANNEL_CAPACITY]; /**< Indexed by Link.Channel. */
#if defined(AOSAR_CANTP_TABLES) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
    CanTp_FrameStateType
        Frames[LSDUR_TP_TX_ROUTE_COUNT]; /**< Includes late confirmations. */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    CanTp_OverflowQueueType Overflow; /**< Unsent replies across channels. */
    uint32 OverflowUs
        [LSDUR_TP_TX_ROUTE_COUNT]; /**< OVFLW N_Ar, zero if idle or expired. */
#endif                             /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#endif                             /* Configured Tx frames */
} CanTp_RuntimeType;

/** @brief Zero-initialized at power-up. Shutdown releases all channels.
 * Only a successful Init makes the newly loaded parameter rows accessible.
 */
extern CanTp_RuntimeType CanTp_Runtime;

#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
/** @brief Protocol decisions, independent of Det codes and IdsM IDs.
 * @see SWS_CanTp_00371, ECUC_CanTp_00319
 */
typedef enum
{
    CANTP_SEV_WFT_OVRN,      /**< Local WAIT limit reached. */
    CANTP_SEV_TIMEOUT_A,     /**< N_Ar expired. */
    CANTP_SEV_TIMEOUT_CR,    /**< N_Cr expired. */
    CANTP_SEV_WRONG_SN,      /**< Unexpected CF sequence number. */
    CANTP_SEV_NO_BUFFER,     /**< Peer sent OVFLW. */
    CANTP_SEV_INVALID_FS,    /**< Reserved flow status received. */
    CANTP_SEV_TIMEOUT_BS,    /**< N_Bs expired. */
    CANTP_SEV_UNEXP_PDU,     /**< New SF or FF during segmented Rx. */
    CANTP_SEV_PADDING,       /**< Short SF or final CF. */
    CANTP_SEV_INVALID_TATYPE /**< Functional multi-frame Rx. */
} CanTp_SecurityEventType;

/**
 * @brief Report one configured occurrence synchronously without context.
 * @param[in] event CanTp decision captured before releasing the session.
 * Unbound events leave IdsM untouched.
 * @see SWS_CanTp_00372, SWS_BSW_00258, SWS_IdsM_91038
 */
void CanTp_ReportSecurityEvent(CanTp_SecurityEventType event);
#endif /* Enabled security event references */

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
/**
 * @brief Service a due segment, retry a busy copy or expire a Tx deadline.
 * @param[in,out] channel Non-null active channel borrowed from the pool
 * for this serial tick. On timeout release the SDU, report the timer
 * and Tx error, then confirm failure once. N_Bs expiry also reports
 * the configured IdsM event before confirmation. A submitted frame
 * stays reserved until the lower result arrives.
 * @see SWS_CanTp_00379
 */
void CanTp_ServiceTx(CanTp_ChannelType *channel);

/**
 * @brief Dispatch a reverse FC to its matching active sender.
 * @param[in] rxFrameId Validated local Rx frame handle.
 * @param[in] pdu Non-null frame and required metadata borrowed from LSduR
 * for this call. The data length is a validated CAN or CAN FD wire length.
 * @note Serial task only. CTS may copy, submit and complete a CF
 * inline. WAIT renews N_Bs only before expiry.
 * Invalid status, overflow or missing padding cause a runtime diagnostic
 * and a negative upper confirmation. For a complete matching FC,
 * report both missing padding and overflow if applicable. Report
 * configured status events after Det and before the confirmation.
 * Ignore unrelated or unexpected FC.
 * @see SWS_CanTp_00349, SWS_CanTp_00369, SWS_CanTp_00377, SWS_CanTp_00378
 */
void CanTp_ReceiveFlow(PduIdType rxFrameId, const PduInfoType *pdu);
#endif /* Configured Tx N-SDUs */

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
/**
 * @brief Service a live receiver on the serial task.
 * @param[in,out] channel Non-null module channel borrowed for this tick.
 * @note Submit CTS or WAIT as needed. Terminal failures notify PduR once
 * for an accepted reception. Main reports N_Ar and N_Cr after this call.
 */
void CanTp_ServiceRx(CanTp_ChannelType *channel);
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Submit pending replies in arrival order per Tx handle.
 * @param[in] channelIndex Valid zero-based channel in the active ECU.
 * @param[in] finalPass TRUE after all channels have run. FALSE before
 * servicing the channel that received the refused FF.
 * @note On the serial task, retain blocked replies until the final pass
 * at N_Br expiry. Then discard with the timeout and CANTP_E_RX_COM.
 * Lower rejection frees the slot, stops N_Ar and reports CANTP_E_COM
 * without retry. Neither failure notifies PduR. Synchronous hooks can
 * append work for the next tick.
 * @see SWS_CanTp_00318, SWS_CanTp_00248, SWS_CanTp_00364
 */
void CanTp_ServiceOverflow(uint32 channelIndex, boolean finalPass);

/**
 * @brief Submit aged OVFLW replies on one free handle in FIFO order.
 * @param[in] frame Valid local Tx N-PDU index in the active ECU.
 * @note Only on the serial task. A lower rejection discards the reply
 * with CANTP_E_COM. An asynchronous submission blocks further replies.
 * Recheck the caller's session after synchronous callbacks.
 * @see SWS_CanTp_00318, SWS_CanTp_00248
 */
void CanTp_DrainOverflow(uint32 frame);

/**
 * @brief Process a matching FC confirmation while its slot is reserved.
 * @param[in,out] channel Non-null submitting receiver borrowed for this call.
 * @param[in] result E_OK on success or E_NOT_OK on transmission failure.
 * @note CTS resets the WAIT count and opens a block. A confirmed WAIT
 * resumes polling only below the limit. Reaching it or failing either
 * frame ends Rx with E_NOT_OK and CANTP_E_COM. Only reaching the limit
 * qualifies for WFT_OVRN.
 * @see SWS_CanTp_00223, SWS_CanTp_00341, SWS_CanTp_00373
 */
void CanTp_ConfirmFlow(CanTp_ChannelType *channel, Std_ReturnType result);
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* Configured Rx N-SDUs */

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

/* Keep the same service IDs when a direction has no linked routes.
 * @see SWS_CanTp_00212, SWS_CanTp_00246, SWS_CanTp_00257,
 * SWS_CanTp_00214, SWS_CanTp_00215 */
#define CANTP_SID_TX        0x49u
#define CANTP_SID_CANCEL    0x4Au
#define CANTP_SID_CANCEL_RX 0x4Cu
#if defined(AOSAR_CANTP_TABLES) || ((CANTP_DEV_ERROR_DETECT) == STD_ON)
#define CANTP_SID_RX      0x42u
#define CANTP_SID_CONFIRM 0x40u
#endif /* Linked frames or development diagnostics */

#if defined(AOSAR_CANTP_TABLES)
/* Scheduler service ID. @see SWS_CanTp_00213 */
#define CANTP_SID_MAIN 0x06u

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/**
 * @brief Locate the oldest unsent OVFLW for a shared handle.
 * @param[in] frame Valid local Tx N-PDU index in the active ECU table.
 * @return Queue index or the current Count if no reply is pending.
 */
static inline uint32 CanTp_FirstOverflow(uint32 frame)
{
    const CanTp_OverflowQueueType *queue = &CanTp_Runtime.Overflow;
    uint32 i = 0u;
    while ((i < queue->Count) &&
           (queue->Items[i].Flow.Sdu->Link.FcSlot != (frame + 1u))) {
        ++i;
    }
    return i;
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

/**
 * @brief Check whether data or regular FC can acquire a Tx frame.
 * @param[in] frame Valid local Tx N-PDU index from the active ECU table.
 * @retval TRUE Free and no channel owes an OVFLW on this handle.
 * @retval FALSE Reserved, submitted, confirming or awaiting OVFLW.
 * @note On the serial task, a confirmation may free the handle between
 * ticks. Preserve the refused FF's final N_Br opportunity until Main.
 * @see SWS_CanTp_00318, SWS_CanTp_00248
 */
static inline boolean CanTp_FrameAvailable(uint32 frame)
{
    if (CanTp_Runtime.Frames[frame] != CANTP_FRAME_FREE) {
        return FALSE;
    }
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    return CanTp_FirstOverflow(frame) == CanTp_Runtime.Overflow.Count;
#else
    return TRUE;
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
}
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */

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
