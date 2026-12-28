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
 * @file Com_TxConfig.h
 * @brief Describe transmission modes and deadline monitoring.
 */

#ifndef COM_TX_CONFIG_H
#define COM_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Com_Cfg.h"

#if (COM_TX_IPDU_COUNT) > 0u
#include "Com.h"
#include "Com_Config.h"
#include "Com_FilterConfig.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "Std_Types.h"
#if COM_HAS_TP_METADATA
#include "Platform_Types.h"
#endif /* COM_HAS_TP_METADATA */

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
#include <stddef.h>
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
#if ((COM_TX_TP_COUNT) > 0) || ((COM_TX_CALLOUT_COUNT) > 0)
#include <stdint.h>
#endif /* TP or Tx callouts */

#if (COM_TX_TP_COUNT) > 0
_Static_assert(((COM_TX_TP_COUNT) > 0) &&
                   ((COM_TX_TP_COUNT) <= (COM_TX_IPDU_COUNT)) &&
                   ((COM_TX_TP_COUNT) <= UINT16_MAX),
               "Invalid Tx TP session count");
_Static_assert(((COM_TX_TP_MAX_LENGTH) > 0) &&
                   ((COM_TX_TP_MAX_LENGTH) <= (COM_TX_TP_BYTES)) &&
                   ((uint64)(COM_TX_TP_BYTES) <= UINT32_MAX) &&
                   ((uint64)(COM_TX_TP_BYTES) <= SIZE_MAX),
               "Invalid Tx TP buffer capacity");
#elif (COM_TX_TP_COUNT) == 0
_Static_assert((COM_TX_TP_COUNT) == 0, "Inconsistent Tx TP count");
#else
#error "Negative Tx TP count"
#endif /* (COM_TX_TP_COUNT) > 0 */

#if (COM_TX_CALLOUT_COUNT) > 0
_Static_assert(((COM_TX_CALLOUT_COUNT) > 0) &&
                   ((COM_TX_CALLOUT_COUNT) <= UINT16_MAX),
               "Invalid Tx callout count");
#elif (COM_TX_CALLOUT_COUNT) == 0
_Static_assert((COM_TX_CALLOUT_COUNT) == 0, "Inconsistent Tx callout count");
#else
#error "Negative Tx callout count"
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */

/**
 * @brief Signal update policy for DIRECT and the event part of MIXED.
 * @see ECUC_Com_00232, SWS_Com_00734, SWS_Com_00767, SWS_Com_00768
 */
typedef enum
{
    COM_PENDING,             /**< Update without an event. */
    COM_TRIGGERED,           /**< Request the configured sequence. */
    COM_TRIGGERED_ON_CHANGE, /**< Request the sequence on a new value or size. */
    COM_TRIGGERED_WITHOUT_REPETITION,          /**< Request one transmission. */
    COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION /**< Once on change. */
} Com_TransferPropertyType;

#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
/**
 * @brief Optional selection for a TRIGGERED_ON_CHANGE group.
 * @see ECUC_Com_00560, SWS_Com_00742, SWS_Com_00743
 */
typedef enum
{
    COM_GROUP_INHERIT, /**< Default for every member. Compare all members. */
    COM_GROUP_PENDING, /**< Commit this member without comparing it. */
    COM_GROUP_TRIGGERED_ON_CHANGE /**< Compare this member at group commit. */
} Com_GroupSignalTransferPropertyType;
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */

/**
 * @brief ComTxIPduClearUpdateBit policy for a normal I-PDU.
 * @see ECUC_Com_00576
 */
typedef enum
{
    COM_NO_UPDATE_BITS,
    COM_CLEAR_ON_TRANSMIT,
    COM_CLEAR_ON_CONFIRMATION,
    COM_CLEAR_ON_TRIGGER_TRANSMIT
} Com_TxClearUpdateBitType;

/**
 * @brief One synchronous COM_TX_ACK or COM_TX_TOUT binding.
 * @see SWS_Com_91016, SWS_Com_91018
 */
typedef struct
{
    uint16 CallbackIndex;   /**< Index into the ECU callback table. */
    CbkHandleIdType Handle; /**< User-defined ID, including zero. */
} Com_TxNotificationType;

/** @brief Keep the original type name for existing ECU timeout bindings. */
typedef Com_TxNotificationType Com_TxTimeoutNotificationType;

/**
 * @brief Transmission mode of a transmit I-PDU.
 * @see ECUC_Com_00137
 */
typedef enum
{
    COM_DIRECT,   /**< Event-driven only. */
    COM_PERIODIC, /**< Cyclic only. */
    COM_MIXED,    /**< Independent event and cyclic requests. */
    COM_NONE      /**< Allow pulls and explicit requests only. */
} Com_TxModeType;

/**
 * @brief Scheduling parameters in Com_MainFunctionTx_Host ticks.
 * @see ECUC_Com_00178, ECUC_Com_00180, ECUC_Com_00281, ECUC_Com_00282
 */
typedef struct
{
    Com_TxModeType Mode; /**< Scheduling policy for this selection. */
    uint32 PeriodTicks;  /**< Positive for PERIODIC and MIXED only. */
    uint32 OffsetTicks;  /**< Initial cyclic delay, zero means next tick. */
    uint32 RepetitionPeriodTicks; /**< Spacing between event transmissions. */
    uint8 NumberOfRepetitions; /**< Additional confirmations after the first. */
} Com_TxModeConfigType;

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
/**
 * @brief Notify a user of an unconfirmed trigger on last group stop.
 * @param[in] ComUserCbkHandleId Configured signal or group handle.
 * @note Called synchronously outside TxIPdu. Serialize the same group.
 * @see SWS_Com_00479, SWS_Com_91017
 */
typedef void (*Com_TxErrorCallbackType)(CbkHandleIdType ComUserCbkHandleId);
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

/** @brief Signal packing, trigger policy and optional user notifications. */
typedef struct
{
    Com_SignalConfigType Layout; /**< Field and initial value. */
    Com_SignalValueType
        InvalidValue; /**< Scalar invalid value. Zero if disabled or array. */
    const Com_TxTimeoutNotificationType
        *TimeoutNotification; /**< Optional callback or NULL_PTR. */
    const Com_FilterType
        *Filter; /**< NULL_PTR excludes this signal from TMS. */
    Com_TransferPropertyType TransferProperty; /**< Effect of each update. */
    uint32 UpdateBitPosition; /**< LSB-first bit index. Zero if disabled. */
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
    Com_TxErrorCallbackType ErrorCallback; /**< Optional last-stop callback. */
    CbkHandleIdType ErrorHandle; /**< Application handle for ErrorCallback. */
#endif                           /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
    boolean HasInvalidValue;     /**< Allow invalidation of this signal. */
    boolean HasUpdateBit;        /**< Set the update bit on write. */
    uint32 TimeoutTicks; /**< Signal or group leader period, zero disables. */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    const Com_TxNotificationType
        *AckNotification; /**< Success binding or NULL_PTR to omit. */
#endif                    /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
    Com_GroupSignalTransferPropertyType
        GroupTransferProperty; /**< All members explicit or all inherit. */
#endif                         /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    uint32 TimeoutEvent; /**< Dem ID 1..65535, zero if absent. */
#endif                   /* (COM_TX_TIMEOUT_DEM) == STD_ON */
} Com_TxSignalConfigType;

/**
 * @brief Transmit I-PDU with precomputed intervals in scheduler ticks.
 * @note Both slots index Com_TxIpduCallouts independently. Zero skips a hook.
 * @see ECUC_Com_00017, ECUC_Com_00181, ECUC_Com_00387, ECUC_Com_00765
 * @see SWS_Com_00395
 */
typedef struct
{
    Com_IPduConfigType Layout; /**< Range in Com_TxSignalRefs. */
    boolean TriggerTransmit;   /**< Acquire payload through the reverse path. */
    PduIdType PduRId;          /**< PduR transmit source handle. */
#if (COM_TX_RETAINED_COUNT) > 0u
    Com_RetentionType Retention; /**< Direct IF snapshot, zero by default. */
#endif                           /* (COM_TX_RETAINED_COUNT) > 0u */
#if (COM_TX_CALLOUT_COUNT) > 0
    uint16 CalloutSlot; /**< One-based service and dispatch hook. */
    uint16 TriggerTransmitCalloutSlot; /**< One-based pull hook. */
#endif                                 /* (COM_TX_CALLOUT_COUNT) > 0 */
#if (COM_TX_TP_COUNT) > 0
    uint16 TpSlot; /**< One-based in TP handle order, zero for NORMAL. */
    boolean CancelOnTimeout; /**< Ask PduR to cancel on deadline expiry. */
#if COM_HAS_TX_METADATA
    uint8 TpAddressLength;    /**< SDU address bytes (1, 2, 4, 5), else zero. */
#endif                        /* COM_HAS_TX_METADATA */
#endif                        /* (COM_TX_TP_COUNT) > 0 */
    uint32 FirstTimeoutTicks; /**< Common first interval if monitored. */
    uint32 MinimumDelayTicks; /**< Shared by both modes, zero disables MDT. */
    Com_TxClearUpdateBitType ClearUpdateBit; /**< Bit clearing policy. */
    Com_TxModeConfigType ModeTrue;           /**< Default is DIRECT. */
    uint32 UnusedAreasDefault; /**< Initial byte, 0..255, zero if omitted. */
    const Com_TxModeConfigType *ModeFalse; /**< Optional alternate mode. */
#if (COM_META_DATA_SUPPORT) == STD_ON
    const Com_MetaDataConfigType *MetaData; /**< NULL_PTR for fixed IDs. */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
} Com_TxIPduConfigType;

/**
 * @brief Map a global signal handle to the transmit table.
 * @param[in] id Global signal handle in the shared Rx and Tx ID space.
 * @pre The handle is at or above the first transmit signal.
 * @return Zero-based Tx index. The caller must ensure it is in range before
 *         accessing the table.
 */
static inline uint32 Com_TxSignalIndex(uint32 id)
{
    return id - (COM_RX_SIGNAL_COUNT);
}

/* A derived switch can evaluate differently in #if and in C. Check the
 * selected branch before compiling the scheduler or the ECU validator. */
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
_Static_assert((COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON,
               "Invalid ComEnableMDTForCyclicTransmission");
#elif (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF
_Static_assert((COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF,
               "Invalid ComEnableMDTForCyclicTransmission");
#else
#error "Invalid ComEnableMDTForCyclicTransmission"
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
_Static_assert((COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON,
               "Invalid ComRetryFailedTransmitRequests");
#elif (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
_Static_assert((COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF,
               "Invalid ComRetryFailedTransmitRequests");
#else
#error "Invalid ComRetryFailedTransmitRequests"
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */

#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
extern const Com_SignalGroupConfigType
    Com_TxSignalGroups[COM_TX_SIGNAL_GROUP_COUNT];
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */

#ifndef AOSAR_COUNT_ROWS
/** @brief Indexed by the Com transmit confirmation handle. */
extern const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT];

/**
 * @brief Check that each Tx source identifies exactly one I-PDU.
 * @param[in] ipdus Non-null table of COM_TX_IPDU_COUNT validated layouts.
 * @param[in] normalCount Number of NORMAL sources preceding TP sources.
 * @param[in,out] assigned Non-null cleared flags, one per Tx source.
 *     Scratch contents are unspecified on failure. Neither pointer is kept.
 * @retval TRUE Sources form a permutation within each transport type.
 * @retval FALSE A source is out of range, duplicated or of the wrong type.
 * @see SWS_Com_00432, ECUC_Com_00761
 */
static inline boolean Com_ValidateTxSources(const Com_TxIPduConfigType *ipdus,
                                            uint32 normalCount,
                                            boolean *assigned)
{
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        const uint32 source = ipdus[id].PduRId;
        if ((source >= (COM_TX_IPDU_COUNT)) ||
            ((source >= normalCount) != (ipdus[id].Layout.Type == COM_TP)) ||
            assigned[source]) {
            return FALSE;
        }
        assigned[source] = TRUE;
    }
    return TRUE;
}

#if (COM_TX_METADATA_SHADOW_COUNT) > 0
/** @brief One-based staging slot per Tx shadow. Zero means a fixed route. */
extern const uint16 Com_TxShadowSlots[COM_TX_SHADOW_COUNT];
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */

#if (COM_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Validate sparse metadata storage before any request can use it.
 * @param[in] ipdus ECU-owned table of COM_TX_IPDU_COUNT entries, borrowed
 *                  for this call. Must not be null.
 * @retval TRUE I-PDU IDs and staged shadow IDs have separate dense slots.
 * @retval FALSE A default is absent or either slot map is inconsistent.
 */
static inline boolean Com_ValidateTxMetaData(const Com_TxIPduConfigType *ipdus)
{
    uint32 next = 0u;
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
    uint32 staged = 0u;
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        const Com_MetaDataConfigType *item = ipdus[id].MetaData;
        if (item != NULL_PTR) {
            if ((item->DefaultValue == NULL_PTR) || (item->Slot != next)) {
                return FALSE;
            }
            ++next;
        }
#if COM_HAS_TX_METADATA && ((COM_TX_SHADOW_COUNT) > 0u)
        /* Table validation runs before layout validation. Compare reference
         * ranges without summing unchecked counts or following references.
         * Assign slots in I-PDU order, then group order within each I-PDU. */
        const Com_IPduConfigType *layout = &ipdus[id].Layout;
        for (uint32 g = 0u; g < (COM_TX_SHADOW_COUNT); ++g) {
            const uint32 ref = Com_TxSignalGroups[g].FirstRef;
            if ((ref < layout->FirstRef) ||
                ((ref - layout->FirstRef) >= layout->SignalCount)) {
                continue;
            }
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
            uint32 expected = 0u;
            if (item != NULL_PTR) {
                ++staged;
                expected = staged;
            }
            if (Com_TxShadowSlots[g] != expected) {
                return FALSE;
            }
#else
            if (item != NULL_PTR) {
                return FALSE;
            }
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */
        }
#endif /* Tx metadata and shadow groups */
    }
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
    if (staged != (COM_TX_METADATA_SHADOW_COUNT)) {
        return FALSE;
    }
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */
    return next == (COM_TX_METADATA_COUNT);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/** @brief Application signal handles grouped by transmit I-PDU. */
extern const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT];

/** @brief Indexed by signal handle minus COM_RX_SIGNAL_COUNT. */
extern const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT];

#if COM_HAS_TP_METADATA
/**
 * @brief Check the item sequence and the CAN TP sender's default address.
 * @param[in] ipdu Non-null ECU row borrowed for this check.
 * @retval TRUE The binding is valid and each transmitted address fits.
 * @retval FALSE A default is missing, malformed or too wide for CAN TP.
 * @see ECUC_Com_10023, ECUC_Com_10024, SWS_CanTp_00334
 * @see ECUC_CanTp_00254, ECUC_CanTp_00255
 */
static inline boolean Com_ValidateTxAddress(const Com_TxIPduConfigType *ipdu)
{
#if ((COM_TX_TP_COUNT) > 0) && COM_HAS_TX_METADATA
    const uint8 width = ipdu->TpAddressLength;
    const Com_MetaDataConfigType *item = ipdu->MetaData;
    if (!Com_ValidateTpAddress(ipdu->Layout.Type == COM_TP, item, width)) {
        return FALSE;
    }
    /* Fixed and NORMAL routes use no TP address bytes. Mixed 11 only
     * carries N_AE. Extended has one 16-bit item, the 29-bit formats two. */
    if (width <= 1u) {
        return TRUE;
    }
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
    const uint32 high = 1u;
#else
    const uint32 high = 0u;
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    const uint8 *bytes = item->DefaultValue->Bytes;
    return (bytes[high] == 0u) && ((width == 2u) || (bytes[high + 2u] == 0u));
#else
    /* Only the receiver can bind an N-SDU address in this profile. */
    return Com_ValidateTpAddress(ipdu->Layout.Type == COM_TP, ipdu->MetaData,
                                 0u);
#endif /* ((COM_TX_TP_COUNT) > 0) && COM_HAS_TX_METADATA */
}
#endif /* COM_HAS_TP_METADATA */

/**
 * @brief Check cyclic timing and event repetitions for one selection.
 * @see ECUC_Com_00281, ECUC_Com_00282, SWS_Com_CONSTR_00310
 */
static inline boolean Com_ValidateTxMode(const Com_TxModeConfigType *mode,
                                         boolean hasUpdateBits)
{
    /* Host tables use zero for unused intervals and at least one tick
     * between repetitions. Update bits belong to the entire I-PDU. */
    if (mode->NumberOfRepetitions != 0u) {
        if (hasUpdateBits || (mode->RepetitionPeriodTicks == 0u) ||
            ((mode->Mode != COM_DIRECT) && (mode->Mode != COM_MIXED))) {
            return FALSE;
        }
    } else if (mode->RepetitionPeriodTicks != 0u) {
        return FALSE;
    } else {
        /* With repetitions disabled, only base mode timing remains. */
    }

    switch (mode->Mode) {
    case COM_PERIODIC:
    case COM_MIXED:
        return mode->PeriodTicks != 0u;
    case COM_DIRECT:
    case COM_NONE:
        return (mode->PeriodTicks == 0u) && (mode->OffsetTicks == 0u);
    default:
        return FALSE;
    }
}

/**
 * @brief Identify transfer properties that compare committed values.
 * @param[in] property Signal or group policy from the ECU table.
 * @retval TRUE Compare length and value before overwriting the field.
 * @retval FALSE Scheduling does not depend on the previous value.
 */
static inline boolean Com_TxOnChange(Com_TransferPropertyType property)
{
    return (property == COM_TRIGGERED_ON_CHANGE) ||
           (property == COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION);
}

/**
 * @brief Identify writes that can request the configured repetitions.
 * @param[in] property Validated signal or group transfer property.
 * @retval TRUE A triggering write requests N+1 transmissions.
 * @retval FALSE The write either triggers once or stays pending.
 */
static inline boolean Com_TxRepeats(Com_TransferPropertyType property)
{
    return (property == COM_TRIGGERED) || (property == COM_TRIGGERED_ON_CHANGE);
}

/**
 * @brief Check a field against its own or its group's transfer policy.
 * @param[in] signal Non-null Tx row with a validated layout.
 * @param[in] property Transfer property of the signal or group.
 * @retval TRUE Supported property and a comparable field if required.
 * @retval FALSE Unknown property or change detection on an empty field.
 * @see ECUC_Com_00232, SWS_Com_CONSTR_00762
 */
static inline boolean Com_ValidTxTransfer(const Com_TxSignalConfigType *signal,
                                          Com_TransferPropertyType property)
{
    if (Com_TxOnChange(property)) {
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
        /* Even the first reference can opt out of the group's comparison.
         * The group pass below checks selector consistency separately. */
        if (signal->GroupTransferProperty == COM_GROUP_PENDING) {
            return TRUE;
        }
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
        const Com_SignalConfigType *field = &signal->Layout;
        /* Arrays use a byte capacity instead of ComBitSize. An empty
         * sample is valid for a nonempty dynamic configuration. */
        return (field->Array == NULL_PTR) ? (field->BitSize != 0u)
                                          : (field->Array->Length != 0u);
    }
    return (property == COM_PENDING) || (property == COM_TRIGGERED) ||
           (property == COM_TRIGGERED_WITHOUT_REPETITION);
}

/**
 * @brief Validate one transmit I-PDU and its signal bindings.
 * @param[in] ipdu Non-null ECU transmit list borrowed for this call.
 * @param[in,out] assigned Non-null caller-owned flags, one per Tx signal,
 * zeroed once per ECU. Assigned signals are marked during validation.
 * @param[in,out] check Non-null Tx masks and budget borrowed for this call.
 * @param[out] timeoutTicks Non-null destination for the shortest enabled
 *              interval in ticks, zero when disabled. Valid only on success.
 * @retval TRUE Valid configuration. Signals are assigned.
 * @retval FALSE Invalid input. Discard assignment flags and pass state.
 */
static inline boolean Com_ValidateTxLayout(const Com_TxIPduConfigType *ipdu,
                                           boolean *assigned,
                                           Com_LayoutCheckType *check,
                                           uint32 *timeoutTicks)
{
    const Com_IPduConfigType *layout = &ipdu->Layout;
    uint8 *occupied = check->Occupied;
    boolean hasDynamic = FALSE;
    boolean filtered = FALSE;
    boolean always = FALSE;
    boolean hasUpdateBits = FALSE;

#if (COM_TX_CALLOUT_COUNT) > 0
    if ((ipdu->CalloutSlot > (COM_TX_CALLOUT_COUNT)) ||
        (ipdu->TriggerTransmitCalloutSlot > (COM_TX_CALLOUT_COUNT))) {
        return FALSE;
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */

    /* Keep the configured value wide until this check. A byte field
     * could silently turn an out-of-range pattern into valid data. */
    if (ipdu->UnusedAreasDefault > 255u) {
        return FALSE;
    }
    if ((ipdu->ClearUpdateBit != COM_NO_UPDATE_BITS) &&
        (ipdu->ClearUpdateBit != COM_CLEAR_ON_TRANSMIT) &&
        (ipdu->ClearUpdateBit != COM_CLEAR_ON_CONFIRMATION) &&
        (ipdu->ClearUpdateBit != COM_CLEAR_ON_TRIGGER_TRANSMIT)) {
        return FALSE;
    }

#if (COM_TX_RETAINED_COUNT) > 0u
    if (!Com_ValidRetention(&ipdu->Retention, layout->Type,
                            COM_TX_RETAINED_COUNT) ||
        ((ipdu->Retention.Slot != 0u) && ipdu->TriggerTransmit)) {
        return FALSE;
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    if ((ipdu->Retention.Slot != 0u) && (ipdu->MetaData != NULL_PTR)) {
        return FALSE;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
    if (!Com_ReserveIPdu(layout, check)) {
        return FALSE;
    }
#if (COM_TX_TP_COUNT) > 0
    if ((layout->Type == COM_TP) != (ipdu->TpSlot != 0u)) {
        return FALSE;
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if COM_HAS_TP_METADATA
    if (!Com_ValidateTxAddress(ipdu)) {
        return FALSE;
    }
#elif ((COM_META_DATA_SUPPORT) == STD_ON) && ((COM_TX_TP_COUNT) == 0)
    if ((layout->Type == COM_TP) && (ipdu->MetaData != NULL_PTR)) {
        return FALSE;
    }
#endif /* TP addresses or frame metadata only */
    if (layout->Type == COM_TP) {
        if (ipdu->TriggerTransmit ||
            (ipdu->ClearUpdateBit == COM_CLEAR_ON_TRIGGER_TRANSMIT)) {
            return FALSE;
        }
#if (COM_TX_CALLOUT_COUNT) > 0
        if (ipdu->TriggerTransmitCalloutSlot != 0u) {
            return FALSE;
        }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
    }
    if ((layout->SignalCount == 0u) ||
        (layout->FirstRef >= (COM_TX_SIGNAL_COUNT)) ||
        (layout->SignalCount > ((COM_TX_SIGNAL_COUNT)-layout->FirstRef))) {
        return FALSE;
    }

#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
    uint32 configuredMembers = 0u;
    uint32 groupedMembers = 0u;
    if (!Com_ValidateSignalGroups(Com_TxSignalGroups, COM_TX_SIGNAL_GROUP_COUNT,
                                  COM_TX_SIGNAL_COUNT, layout)) {
        return FALSE;
    }
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
    uint32 minimum = 0u;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 id = Com_TxSignalRefs[layout->FirstRef + i];

        if (id < (COM_RX_SIGNAL_COUNT)) {
            return FALSE;
        }
        const uint32 index = Com_TxSignalIndex(id);
        if ((index >= (COM_TX_SIGNAL_COUNT)) || assigned[index]) {
            return FALSE;
        }

        const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
        const Com_TxTimeoutNotificationType *notification =
            signal->TimeoutNotification;
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
        if ((signal->ErrorCallback == NULL)
                ? (signal->ErrorHandle != 0u)
                : (signal->TransferProperty == COM_PENDING)) {
            return FALSE;
        }
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
#if ((COM_TX_ACK_CALLBACK_COUNT) > 0u) && ((COM_TX_ACK_CALLBACK_COUNT) < 65536u)
        if ((signal->AckNotification != NULL_PTR) &&
            (signal->AckNotification->CallbackIndex >=
             (COM_TX_ACK_CALLBACK_COUNT))) {
            return FALSE;
        }
#endif /* Partial Com Tx acknowledgement table */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
        if (!Com_ValidTimeoutEvent(signal->TimeoutEvent,
                                   signal->TimeoutTicks)) {
            return FALSE;
        }
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
        if (notification != NULL_PTR) {
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
            if (signal->TimeoutTicks == 0u) {
                return FALSE;
            }
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) < 65536u
            if (notification->CallbackIndex >=
                (COM_TX_TIMEOUT_CALLBACK_COUNT)) {
                return FALSE;
            }
#endif /* Partial Com Tx timeout table */
#else
            return FALSE;
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
        }
        if (!Com_ReserveIPduSignal(&signal->Layout, layout->Length,
                                   layout->Length, &hasDynamic, occupied)) {
            return FALSE;
        }
        if (signal->HasInvalidValue
                ? !Com_InvalidValueFits(&signal->Layout, signal->InvalidValue)
                : (signal->InvalidValue != 0u)) {
            return FALSE;
        }
        if (!Com_ReserveUpdateBit(signal->HasUpdateBit,
                                  signal->UpdateBitPosition, layout->Length,
                                  occupied) ||
            !Com_ValidDeadlines(ipdu->FirstTimeoutTicks, signal->TimeoutTicks,
                                COM_MAIN_TX_TIME_BASE_US)) {
            return FALSE;
        }
        hasUpdateBits = hasUpdateBits || signal->HasUpdateBit;
        if (signal->Filter != NULL_PTR) {
            if (!Com_ValidateFilter(&signal->Layout, signal->Filter, TRUE)) {
                return FALSE;
            }
            filtered = TRUE;
            always = always || (signal->Filter->Algorithm == COM_FILTER_ALWAYS);
        }
        if (!Com_ValidTxTransfer(signal, signal->TransferProperty)) {
            return FALSE;
        }
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
        if (signal->GroupTransferProperty != COM_GROUP_INHERIT) {
            ++configuredMembers;
        }
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
        /* SWS_Com_00445, SWS_Com_00481. Include every transfer property,
         * whether or not this entry has a notification. */
        minimum = Com_MinPositive(minimum, signal->TimeoutTicks);
        assigned[index] = TRUE;
    }
    if ((minimum != 0u) && (ipdu->FirstTimeoutTicks == 0u)) {
        return FALSE;
    }
#if (COM_TX_TP_COUNT) > 0
#if (COM_CANCELLATION_SUPPORT) == STD_ON
    if (ipdu->CancelOnTimeout &&
        ((layout->Type != COM_TP) || (minimum == 0u))) {
        return FALSE;
    }
#else
    if (ipdu->CancelOnTimeout) {
        return FALSE;
    }
#endif /* (COM_CANCELLATION_SUPPORT) == STD_ON */
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
    /* Transfer, update bit and notifications belong to the group (Table 7.5). */
    for (uint32 g = 0u; g < (COM_TX_SIGNAL_GROUP_COUNT); ++g) {
        const Com_SignalGroupConfigType *group = &Com_TxSignalGroups[g];
        if ((group->FirstRef < layout->FirstRef) ||
            (group->FirstRef >= (layout->FirstRef + layout->SignalCount))) {
            continue;
        }
        if (!Com_ResetMemberMask(check, layout->Length)) {
            return FALSE;
        }
        uint8 *bits = check->Members;
        const uint32 first =
            Com_TxSignalIndex(Com_TxSignalRefs[group->FirstRef]);
        const Com_TxSignalConfigType *leader = &Com_TxSignalConfigs[first];
        const boolean inherit =
            leader->GroupTransferProperty == COM_GROUP_INHERIT;
        if (!inherit) {
            if (leader->TransferProperty != COM_TRIGGERED_ON_CHANGE) {
                return FALSE;
            }
            groupedMembers += group->SignalCount;
        }
        for (uint32 j = 0u; j < group->SignalCount; ++j) {
            const uint32 id = Com_TxSignalRefs[group->FirstRef + j];
            const Com_TxSignalConfigType *member =
                &Com_TxSignalConfigs[Com_TxSignalIndex(id)];
            /* ECUC_Com_00560. All members opt in together, including
             * the first reference carrying the group's own policy. */
            const Com_GroupSignalTransferPropertyType policy =
                member->GroupTransferProperty;
            if (inherit ? (policy != COM_GROUP_INHERIT)
                        : ((policy != COM_GROUP_PENDING) &&
                           (policy != COM_GROUP_TRIGGERED_ON_CHANGE))) {
                return FALSE;
            }
            if (group->ArrayLength != 0u) {
                const Com_SignalConfigType *field = &member->Layout;
                /* Serialized groups exclude range tests (SWS_Com_00848). */
                if ((member->Filter != NULL_PTR) &&
                    ((member->Filter->Algorithm == COM_FILTER_NEW_IS_WITHIN) ||
                     (member->Filter->Algorithm ==
                      COM_FILTER_NEW_IS_OUTSIDE))) {
                    return FALSE;
                }
                if (!Com_ReserveArrayMember(field, layout->Length, bits)) {
                    return FALSE;
                }
            }
            if (j == 0u) {
                continue;
            }
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
            if (member->AckNotification != NULL_PTR) {
                return FALSE;
            }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
            if (member->HasUpdateBit || (member->TimeoutTicks != 0u) ||
                (member->TimeoutNotification != NULL_PTR) ||
                (member->TransferProperty != COM_PENDING) ||
                !Com_ValidTxTransfer(member, leader->TransferProperty)) {
                return FALSE;
            }
        }
        if (!Com_ValidateArrayLayout(group, (g + 1u) <= (COM_TX_SHADOW_COUNT),
                                     bits, occupied, layout->Length)) {
            return FALSE;
        }
    }
    /* Groups are disjoint. Any extra selection belongs to a standalone. */
    if (configuredMembers != groupedMembers) {
        return FALSE;
    }
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
    *timeoutTicks = minimum;
    /* Supply every reachable selection (SWS_Com_CONSTR_00465). */
    return Com_ValidateTxMode(&ipdu->ModeTrue, hasUpdateBits) &&
           ((ipdu->ModeFalse == NULL_PTR) ||
            Com_ValidateTxMode(ipdu->ModeFalse, hasUpdateBits)) &&
           (!filtered || always || (ipdu->ModeFalse != NULL_PTR)) &&
           (hasUpdateBits == (ipdu->ClearUpdateBit != COM_NO_UPDATE_BITS));
}

/**
 * @brief Check a NORMAL route without allocating or enabling TP storage.
 * @param[in] ipdu Non-null ECU entry borrowed for this call.
 * @param[in,out] assigned Caller-owned flags, one per Tx signal, initially clear.
 * @param[out] timeoutTicks Non-null output for the minimum in ticks on
 *              success. Zero disables deadline monitoring.
 * @retval TRUE Valid NORMAL layout.
 * @retval FALSE Invalid route. Discard the pass.
 */
static inline boolean Com_ValidateTxIPdu(const Com_TxIPduConfigType *ipdu,
                                         boolean *assigned,
                                         uint32 *timeoutTicks)
{
    uint8 occupied[COM_MAX_IPDU_LENGTH];
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
    uint8 members[COM_MAX_IPDU_LENGTH];
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
    Com_LayoutCheckType check = {
        .Occupied = occupied,
        .MaskBytes = sizeof(occupied),
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
        .Members = members,
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
    };
    return Com_ValidateTxLayout(ipdu, assigned, &check, timeoutTicks);
}
#endif /* !defined(AOSAR_COUNT_ROWS) */
#endif /* (COM_TX_IPDU_COUNT) > 0u */

#endif /* COM_TX_CONFIG_H */
