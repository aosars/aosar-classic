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
 * @file Com_Internal.h
 * @brief Share signal storage, transmit images and diagnostics within Com.
 */

#ifndef COM_INTERNAL_H
#define COM_INTERNAL_H

#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#if (COM_DEV_ERROR_DETECT) == STD_ON
#include "Com.h"
#include "Det.h" /* IWYU pragma: export */
#endif           /* (COM_DEV_ERROR_DETECT) == STD_ON */

#include <string.h>

#if ((COM_RX_TIMEOUT_DEM) == STD_ON) || ((COM_TX_TIMEOUT_DEM) == STD_ON)
#include "Dem.h"

/** @brief Expected reporting service for Com deadlines (SWS_Dem_00183). */
typedef Std_ReturnType (*Com_DemReportType)(uint16 EventId, uint8 EventStatus);

/* SWS_Com_00670, SWS_Dem_00925, SWS_Dem_00926. Check addresses to retain
 * type qualifiers. Generic selection does not evaluate its argument. */
#define COM_DEM_TYPE_IS(expr, type) \
    (_Generic((expr), type: 1u, default: 0u) != 0u)
_Static_assert(COM_DEM_TYPE_IS(&((Dem_EventIdType){ 0u }), uint16 *) &&
                   COM_DEM_TYPE_IS(&((Dem_EventStatusType){ 0u }), uint8 *),
               "Invalid Dem event types");
_Static_assert(COM_DEM_TYPE_IS(&Dem_SetEventStatus, Com_DemReportType),
               "Invalid Dem_SetEventStatus");
_Static_assert(((DEM_EVENT_STATUS_PREPASSED) == 2u) &&
                   ((DEM_EVENT_STATUS_PREFAILED) == 3u),
               "Invalid Dem deadline statuses");

/**
 * @brief Report an optional binding outside Com exclusive areas.
 * @param[in] event Zero or a Dem ID validated at initialization.
 * @param[in] status PREFAILED on expiry, PREPASSED on success.
 * @see SWS_Com_00304, SWS_Com_00907, SWS_Com_00908, SWS_Com_00909
 */
static inline void Com_ReportTimeoutEvent(uint32 event,
                                          Dem_EventStatusType status)
{
    if (event != 0u) {
        /* MISRA C:2025 D4.7 deviation per SWS_BSW_00066 and SWS_Com_00670.
         * Ignore a rejected report and continue with the remaining events. */
        (void)Dem_SetEventStatus((Dem_EventIdType)event, status);
    }
}
#endif /* Com deadline reporting */

#if ((COM_RX_RETAINED_COUNT) > 0u) || ((COM_TX_RETAINED_COUNT) > 0u)
/** @brief One transfer at a time on an IF handle without a generation ID. */
typedef enum
{
    COM_COPY_IDLE,       /**< No outstanding result. */
    COM_COPY_PENDING,    /**< Awaiting one Tx result or one Rx copy. */
    COM_COPY_PROCESSING, /**< Rx processing or inline Tx result before return. */
    COM_COPY_STOPPED,    /**< Stopped Tx with a result but still inside PduR. */
    COM_COPY_DRAINING    /**< Discard the old result, even after a restart. */
} Com_CopyPhaseType;
#if (COM_TX_RETAINED_COUNT) > 0u
extern Com_CopyPhaseType Com_TxHolds[COM_TX_RETAINED_COUNT];
#if (COM_IPDU_GROUP_COUNT) > 0u
/** @brief Report one stopped, unconfirmed I-PDU outside TxIPdu. */
void Com_ReportTxLoss(void);
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#endif /* Retained IF buffers */

/* MISRA C:2025 D4.9 deviation for the DET-on void report. Keep one
 * call form: DET off must return from the caller without evaluating
 * diagnostics. Use side-effect-free arguments on both paths. */
#if (COM_DEV_ERROR_DETECT) == STD_ON
/* MISRA C:2025 R17.11 deviation. With DET on and no applicable groups,
 * group services and helpers can only report errors. Keep void declarations
 * consistent across configurations and public headers compatible with C99.
 * R17.10 precludes _Noreturn on the uint8 services and their helpers. */
#define COM_STOP_OR_RETURN_VOID(api, error) \
    ((void)Det_ReportError(COM_MODULE_ID, 0u, (api), (error)))
#define COM_STOP_OR_RETURN(api, error, value) \
    return Det_ReportError(COM_MODULE_ID, 0u, (api), (error))
#else
#define COM_STOP_OR_RETURN_VOID(api, error)   return
#define COM_STOP_OR_RETURN(api, error, value) return (value)
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */

/**
 * @brief Copy a validated byte range or zero-fill an omitted value.
 * @param[out] dest Writable for length bytes when length is nonzero.
 * @param[in] source Disjoint range of length readable bytes, or NULL_PTR
 *                   for an omitted initial or substitute value.
 * @param[in] length Byte count. Zero requires no backing storage.
 * @see ECUC_Com_00170, ECUC_Com_10006
 */
static inline void Com_CopyArray(uint8 *dest, const uint8 *source,
                                 PduLengthType length)
{
    if (length != 0u) {
        if (source != NULL_PTR) {
            (void)memcpy(dest, source, length);
        } else {
            (void)memset(dest, 0, length);
        }
    }
}

/**
 * @brief Compare array values including their actual lengths.
 * @param[in] left First value with Length readable bytes when nonempty.
 * @param[in] right Second value with Length readable bytes when nonempty.
 * @retval TRUE Both values are empty or contain identical byte sequences.
 * @retval FALSE The lengths or contents differ.
 */
static inline boolean Com_ArraysEqual(Com_ArrayValueType left,
                                      Com_ArrayValueType right)
{
    boolean equal = left.Length == right.Length;
    if (equal && (left.Length != 0u)) {
        equal = memcmp(left.Data, right.Data, left.Length) == 0;
    }
    return equal;
}

/**
 * @brief Copy one scalar representation without floating-point evaluation.
 * @param[out] dest Non-null destination writable for size bytes.
 * @param[in] source Non-null, disjoint source readable for size bytes.
 * @param[in] size Size of the local scalar in bytes.
 * @pre The platform maps uint8 to unsigned char for object access
 *      (C11 6.5 paragraph 7). Opaque fields need only byte alignment.
 */
static inline void Com_CopyObjectBytes(uint8 *dest, const uint8 *source,
                                       uint32 size)
{
    for (uint32 i = 0u; i < size; ++i) {
        dest[i] = source[i];
    }
}

/**
 * @brief Load a float representation in native byte order.
 * @param[in] type Validated COM_FLOAT32 or COM_FLOAT64.
 * @param[in] source Non-null float or opaque bytes of the configured width.
 * @return Unmodified bits, zero-extended for COM_FLOAT32.
 * @pre Floats and integers of equal width share byte order.
 * @see SWS_Com_00579, SWS_Com_00580
 */
static inline Com_SignalValueType Com_LoadFloatBits(Com_SignalType type,
                                                    const uint8 *source)
{
    if (type == COM_FLOAT32) {
        uint32 bits;
        Com_CopyObjectBytes((uint8 *)&bits, source, sizeof(bits));
        return bits;
    }
    uint64 bits;
    Com_CopyObjectBytes((uint8 *)&bits, source, sizeof(bits));
    return bits;
}

/**
 * @brief Store a float representation in native byte order.
 * @param[in] type Validated COM_FLOAT32 or COM_FLOAT64.
 * @param[in] value Raw bits of the configured width.
 * @param[out] dest Non-null float or opaque storage of the configured width.
 * @pre Floats and integers of equal width share byte order.
 * @see SWS_Com_00579, SWS_Com_00580
 */
static inline void Com_StoreFloatBits(Com_SignalType type,
                                      Com_SignalValueType value, uint8 *dest)
{
    if (type == COM_FLOAT32) {
        uint32 bits = (uint32)value;
        Com_CopyObjectBytes(dest, (uint8 *)&bits, sizeof(bits));
    } else {
        Com_CopyObjectBytes(dest, (uint8 *)&value, sizeof(value));
    }
}

#if (COM_IPDU_GROUP_COUNT) > 0u
/** @brief Apply one membership change while holding RxSignal. */
void Com_SetRxGroupMember(PduIdType id, boolean start, boolean initialize);

extern uint32 Com_RxActiveGroups[COM_RX_IPDU_COUNT];
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

/** @brief Validate receive tables and initialize signals and deadlines. */
boolean Com_InitRx(void);

#if (COM_RX_DM) == STD_ON
/** @brief Change a started group's contribution while holding RxSignal. */
void Com_SetGroupDM(uint32 groupId, boolean enabled);
#endif /* (COM_RX_DM) == STD_ON */

/** @brief Decode one validated scalar field, including sign extension. */
Com_SignalValueType Com_UnpackSignal(const Com_SignalConfigType *signal,
                                     const uint8 *data);

#if ((COM_TX_IPDU_COUNT) > 0u) || ((COM_RX_SIGNAL_GROUP_COUNT) > 0u)
/**
 * @brief Replace one validated scalar field without disturbing its neighbors.
 * @param[in] signal Validated signal within the I-PDU.
 * @param[in] value Value fitting the configured bit width.
 * @param[in,out] data Writable I-PDU image owned by the caller.
 */
static inline void Com_PackSignal(const Com_SignalConfigType *signal,
                                  Com_SignalValueType value, uint8 *data)
{
    if (signal->Endianness == COM_OPAQUE) {
        Com_StoreFloatBits(signal->Type, value, &data[Com_StartByte(signal)]);
        return;
    }

    const uint32 width = signal->BitSize;
    for (uint32 bit = 0u; bit < width; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint32 shift =
            (signal->Endianness == COM_BIG_ENDIAN) ? (width - 1u - bit) : bit;
        const uint8 mask = Com_BitMask(position);
        uint8 *byte = &data[position / 8u];

        if (((value >> shift) & 1u) != 0u) {
            *byte |= mask;
        } else {
            *byte &= (uint8)~mask;
        }
    }
}

/**
 * @brief Pack one field, changing the image length only for a dynamic tail.
 * @param[in,out] data Caller-owned writable image covering the validated field.
 * @param[in,out] length Non-null byte count borrowed with data for this call.
 * @param[in] signal Non-null, validated field within the image.
 * @param[in] scalar Scalar bits, ignored for arrays.
 * @param[in] array Disjoint bytes for the fixed width or actual dynamic
 *                  length. Omitted values use zero fill. Ignored for scalars.
 */
void Com_WritePackedField(uint8 *data, PduLengthType *length,
                          const Com_SignalConfigType *signal,
                          Com_SignalValueType scalar, Com_ArrayValueType array);
#endif /* ((COM_TX_IPDU_COUNT) > 0u) || ((COM_RX_SIGNAL_GROUP_COUNT) > 0u) */

#if (COM_TX_IPDU_COUNT) > 0u
/** @brief One packed I-PDU or group shadow in wire layout. */
typedef struct
{
#if (COM_TX_TP_COUNT) > 0
    uint8 *Data; /**< Com-owned live or shadow slice, bound during init. */
#else
    uint8 Data[COM_MAX_IPDU_LENGTH]; /**< Packed bytes in wire order. */
#endif                    /* (COM_TX_TP_COUNT) > 0 */
    PduLengthType Length; /**< Current payload size in bytes. */
} Com_ImageType;

/**
 * @brief Pack one field, changing the image length only for a dynamic tail.
 * @param[in,out] image Non-null I-PDU or shadow owned by the caller.
 * @param[in] signal Non-null, validated field within the image.
 * @param[in] scalar Scalar bits, ignored for arrays.
 * @param[in] array Disjoint bytes for the fixed width or actual dynamic
 *                  length. Omitted values use zero fill. Ignored for scalars.
 */
static inline void Com_WriteField(Com_ImageType *image,
                                  const Com_SignalConfigType *signal,
                                  Com_SignalValueType scalar,
                                  Com_ArrayValueType array)
{
    Com_WritePackedField(image->Data, &image->Length, signal, scalar, array);
}

/** @brief Sources that can share one transmission of the same I-PDU. */
typedef uint8 Com_TxRequestType;
#define COM_TX_REQUEST_NONE       0x00u
#define COM_TX_REQUEST_EVENT      0x01u
#define COM_TX_REQUEST_CYCLIC     0x02u
#define COM_TX_REQUEST_REPETITION 0x04u
#define COM_TX_REQUEST_EXPLICIT   0x40u
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
/* Retain the rejected source for MDT and confirmation credit without
 * treating the retry as a new event, repetition or cyclic slot. */
#define COM_TX_RETRY_CYCLIC     0x08u
#define COM_TX_RETRY_EVENT      0x10u
#define COM_TX_RETRY_REPETITION 0x20u
#define COM_TX_RETRY_EXPLICIT   0x80u
#define COM_TX_EXPLICIT_SOURCES \
    (COM_TX_REQUEST_EXPLICIT | COM_TX_RETRY_EXPLICIT)
#define COM_TX_EVENT_SOURCES (COM_TX_REQUEST_EVENT | COM_TX_RETRY_EVENT)
#define COM_TX_RETRIES \
    (COM_TX_RETRY_CYCLIC | COM_TX_RETRY_EVENT | COM_TX_RETRY_REPETITION | \
     COM_TX_RETRY_EXPLICIT)
#define COM_TX_CYCLIC_SOURCES (COM_TX_REQUEST_CYCLIC | COM_TX_RETRY_CYCLIC)
/* Mode changes preserve external requests and all outstanding retries. */
#define COM_TX_KEEP_ON_SWITCH (COM_TX_REQUEST_EXPLICIT | COM_TX_RETRIES)
#else
#define COM_TX_EXPLICIT_SOURCES COM_TX_REQUEST_EXPLICIT
#define COM_TX_KEEP_ON_SWITCH   COM_TX_REQUEST_EXPLICIT
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF
#define COM_TX_EVENT_SOURCES COM_TX_REQUEST_EVENT
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF */
#define COM_TX_CYCLIC_SOURCES COM_TX_REQUEST_CYCLIC
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
#define COM_TX_KEEP_ON_REPLACE (COM_TX_REQUEST_CYCLIC | COM_TX_KEEP_ON_SWITCH)
#define COM_TX_INDEPENDENT     (COM_TX_CYCLIC_SOURCES | COM_TX_EXPLICIT_SOURCES)

/** @brief Repetitions and confirmation credit for the current selection. */
typedef struct
{
    uint32 RepetitionTicks; /**< Ticks until due, zero when not counting. */
    uint16 Remaining;       /**< Successes needed, 1 to 256 or zero if idle. */
    Com_TxRequestType InFlight; /**< Creditable sources or NONE. */
} Com_TxSequenceType;

#if (COM_TX_TP_COUNT) > 0
/** @brief Largest image needed for a hook preview or group shadow. */
#define COM_TX_IMAGE_BYTES \
    (((COM_TX_TP_MAX_LENGTH) > COM_MAX_IPDU_LENGTH) ? (COM_TX_TP_MAX_LENGTH) \
                                                    : COM_MAX_IPDU_LENGTH)

/** @brief A stopped route drains its old result before reuse. */
typedef enum
{
    COM_TP_TX_IDLE,
    COM_TP_TX_ACTIVE,
    COM_TP_TX_DRAINING
} Com_TpTxPhaseType;

/** @brief The frozen image remains distinct from the writable live image. */
typedef struct
{
    uint8 *Data; /**< Com-owned slice with the validated maximum capacity. */
    PduLengthType Length;    /**< Logical bytes at submission. */
    PduLengthType Cursor;    /**< Next byte to provide to the transport. */
    PduLengthType Confirmed; /**< First byte still eligible for replay. */
    Com_TpTxPhaseType Phase; /**< Protected by TxIPdu, idle at init. */
} Com_TpTxSessionType;
extern Com_TpTxSessionType Com_TpTxSessions[COM_TX_TP_COUNT];
#else
#define COM_TX_IMAGE_BYTES COM_MAX_IPDU_LENGTH
#endif /* (COM_TX_TP_COUNT) > 0 */

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
/* TxIPdu protects one byte per signal, cleared at init and last stop.
 * A one-shot hardware frame can outlive a later inline result. Repeated
 * sends belong to the sequence, irrespective of the last frame's origin. */
#define COM_TX_TRIGGER_PENDING   0x01u /**< Written since the last sample. */
#define COM_TX_TRIGGER_SAMPLED   0x02u /**< Sampled, awaiting acceptance. */
#define COM_TX_TRIGGER_SUBMITTED 0x04u /**< Accepted, awaiting a result. */
#define COM_TX_TRIGGER_SEQUENCE  0x08u /**< Awaiting N+1 successes. */
extern uint8 Com_TxTriggers[COM_TX_SIGNAL_COUNT];
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

/** @brief TxIPdu protects the packed bytes, length and request sources. */
typedef struct
{
    const Com_TxModeConfigType *Mode; /**< Currently selected configuration. */
#if ((COM_TX_TP_COUNT) > 0) && ((COM_TX_TP_COUNT) < (COM_TX_IPDU_COUNT))
    uint8 Frame[COM_MAX_IPDU_LENGTH]; /**< NORMAL storage on mixed ECUs. */
#endif                                /* mixed NORMAL and TP */
    Com_ImageType Image;              /**< Packed I-PDU for transmission. */
    Com_TxSequenceType Sequence;      /**< Event sequence and pending credit. */
    uint32 TimeoutTicks; /**< Minimum set at Init, zero disables monitoring. */
    uint32 CycleTicks;   /**< Ticks until the next cyclic request. */
    uint32 DelayTicks;   /**< Remaining MDT shared across mode selections. */
#if (COM_IPDU_GROUP_COUNT) > 0u
    uint32 ActiveGroups; /**< Ungrouped I-PDUs keep one permanent owner. */
#endif                   /* (COM_IPDU_GROUP_COUNT) > 0u */
    Com_TxRequestType PendingRequests;   /**< Sources awaiting a snapshot. */
    Com_TxRequestType ScheduledRequests; /**< Revocable sources in this tick. */
    boolean CycleStarted; /**< First cyclic attempt established the phase. */
    boolean Submitting;   /**< Inline result still expected during routing. */
    Com_TxRequestType
        SubmittingRequests; /**< Creditable sources while submitting. */
    boolean ReloadDelay;    /**< Pending hardware frame may reload MDT. */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    boolean InlinePrepassed; /**< Monitored inline success, reset per call. */
#endif                       /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    /* TxIPdu protects one-shot results independently of mode credit.
     * Initial false. Last stop revokes the pending hardware result. */
    boolean InlineAck; /**< Success to publish if PduR accepts this call. */
    boolean
        AttemptSingle; /**< This request and its retries can succeed alone. */
    boolean SingleInFlight; /**< Accepted one-shot awaiting its own result. */
#endif                      /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
} Com_TxBufferType;

extern Com_TxBufferType Com_TxBuffers[COM_TX_IPDU_COUNT];

#if (COM_IPDU_GROUP_COUNT) > 0u
/**
 * @brief Check transmit eligibility under TxIPdu or during initialization.
 * @param[in] buffer Non-null Com-owned transmit buffer with initialized
 *                   group ownership, borrowed only for this call.
 * @retval TRUE The I-PDU is ungrouped or at least one owner is active.
 * @retval FALSE All groups containing this I-PDU are stopped.
 */
static inline boolean Com_TxActive(const Com_TxBufferType *buffer)
{
    return buffer->ActiveGroups != 0u;
}
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

static inline boolean Com_NoneOnly(const Com_TxIPduConfigType *ipdu)
{
    return (ipdu->ModeTrue.Mode == COM_NONE) &&
           ((ipdu->ModeFalse == NULL_PTR) ||
            (ipdu->ModeFalse->Mode == COM_NONE));
}

/** @brief Evaluate a committed signal under TxIPdu. */
void Com_UpdateCondition(uint32 index, const Com_ImageType *image);

/**
 * @brief Apply the transfer policy once per committed update under TxIPdu.
 * @param[in] index Validated local index of the first committed Tx signal.
 * @param[in] changed A field selected for change detection differs.
 * @retval E_OK The I-PDU is active, regardless of its transfer policy.
 * @retval COM_SERVICE_NOT_AVAILABLE The stopped I-PDU retains the update.
 */
uint8 Com_RequestTx(uint32 index, boolean changed);

/** @brief Select the starting mode from the committed data under TxIPdu. */
void Com_StartTxMode(PduIdType id, boolean initialize);

/** @brief TxIPdu protects the deadline independently of the queued image. */
typedef struct
{
    uint32 RemainingTicks; /**< Zero while idle or disabled. */
    boolean Started;       /**< First monitoring window already used. */
} Com_TxDeadlineType;

extern Com_TxDeadlineType Com_TxDeadlines[COM_TX_IPDU_COUNT];

/**
 * @brief Arm monitoring, restarting only for a new DIRECT sequence.
 * @param[in] id Valid local Tx I-PDU handle.
 * @param[in] restart TRUE to replace an active window.
 * @pre The caller holds TxIPdu.
 * @see SWS_Com_00878, SWS_Com_00879, SWS_Com_00739, SWS_Com_00835
 */
static inline void Com_ArmTxDeadline(PduIdType id, boolean restart)
{
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
    Com_TxDeadlineType *deadline = &Com_TxDeadlines[id];
    const boolean noneOnly = Com_NoneOnly(ipdu);
    const uint32 period = Com_TxBuffers[id].TimeoutTicks;
    if ((period != 0u) &&
        ((Com_TxBuffers[id].Mode->Mode != COM_NONE) || noneOnly) &&
        (restart || (deadline->RemainingTicks == 0u))) {
        /* NONE-only already used its first window at group start. */
        deadline->RemainingTicks =
            (deadline->Started || noneOnly) ? period : ipdu->FirstTimeoutTicks;
        deadline->Started = TRUE;
    }
}

/**
 * @brief Retire event credit without losing cyclic or explicit requests.
 * @param[in,out] buffer Non-null local Tx buffer.
 * @param[in] keep Mask of pending and scheduled sources to retain.
 * @pre The caller holds TxIPdu.
 * @see SWS_Com_00279, SWS_Com_00305, SWS_Com_00494, SWS_Com_00773
 */
static inline void Com_EndTxSequence(Com_TxBufferType *buffer,
                                     Com_TxRequestType keep)
{
    /* Frames serving the retired event lose credit even if merged with
     * a cycle. Independent explicit sends never earn credit. */
    buffer->Sequence.Remaining = 0u;
    buffer->Sequence.RepetitionTicks = 0u;
    if ((buffer->Sequence.InFlight & ~COM_TX_INDEPENDENT) != 0u) {
        buffer->Sequence.InFlight = COM_TX_REQUEST_NONE;
    }
#if ((COM_TX_TP_COUNT) > 0) || (((COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) && \
                                ((COM_TX_CALLOUT_COUNT) > 0))
    /* Inline completion or a pull hook can retire the sequence while
     * the lower call is still active. Independent MIXED cycles keep credit. */
    if (buffer->Submitting &&
        ((buffer->SubmittingRequests & ~COM_TX_INDEPENDENT) != 0u)) {
        buffer->SubmittingRequests = COM_TX_REQUEST_NONE;
    }
#endif /* TP or routed pulls with callouts */
    buffer->PendingRequests &= keep;
    buffer->ScheduledRequests &= keep;
}

#if COM_HAS_TX_METADATA
/** @brief Last committed ID per slot, protected with its image by TxIPdu. */
extern Com_MetaDataValueType Com_TxIds[COM_TX_METADATA_COUNT];
#endif /* COM_HAS_TX_METADATA */

/** @brief Built at startup and indexed by the local transmit signal index. */
extern PduIdType Com_TxOwners[COM_TX_SIGNAL_COUNT];

#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
/** @brief One-based shadow index per local Tx signal. Zero is standalone. */
extern uint16 Com_TxGroupOf[COM_TX_SIGNAL_COUNT];
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
#if (COM_TX_SHADOW_COUNT) > 0u
extern Com_ImageType Com_TxShadows[COM_TX_SHADOW_COUNT];
#endif /* (COM_TX_SHADOW_COUNT) > 0u */

#if (COM_TX_METADATA_SHADOW_COUNT) > 0
/** @brief Temporary selection for one metadata-bearing Tx shadow. */
typedef struct
{
    Com_MetaDataValueType Id; /**< Staged member metadata. */
    boolean Staged; /**< Cleared by a successful commit or initialized start. */
} Com_TxShadowIdType;

extern Com_TxShadowIdType Com_TxShadowIds[COM_TX_METADATA_SHADOW_COUNT];
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */

/**
 * @brief Clear the update bits of a validated transmit I-PDU.
 * @param[in] id Local I-PDU handle. Caller holds TxIPdu.
 */
void Com_ClearTxUpdateBits(PduIdType id);

#endif /* (COM_TX_IPDU_COUNT) > 0u */

#endif /* COM_INTERNAL_H */
