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
 * @file Com_RxConfig.h
 * @brief Describe the pre-compile mapping from Com I-PDUs to signals.
 */

#ifndef COM_RX_CONFIG_H
#define COM_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Com.h"
#include "Com_Cfg.h"
#if (COM_RX_DM) == STD_ON
#include "Com_GroupConfig.h"
#endif /* (COM_RX_DM) == STD_ON */
#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#if (COM_RX_FILTER) == STD_ON
#include "Com_FilterConfig.h" /* IWYU pragma: export */
#endif                        /* (COM_RX_FILTER) == STD_ON */

#include <stdint.h>

#if (COM_RX_TP_COUNT) > 0
_Static_assert(((COM_RX_TP_COUNT) > 0) &&
                   ((COM_RX_TP_COUNT) <= (COM_RX_IPDU_COUNT)) &&
                   ((COM_RX_TP_COUNT) <= UINT16_MAX),
               "Invalid Rx TP session count");
_Static_assert(((COM_RX_TP_MAX_LENGTH) > 0) &&
                   ((COM_RX_TP_MAX_LENGTH) <= (COM_RX_TP_BYTES)) &&
                   ((uint64)(COM_RX_TP_BYTES) <= UINT32_MAX) &&
                   ((uint64)(COM_RX_TP_BYTES) <= SIZE_MAX),
               "Invalid Rx TP buffer capacity");
#elif (COM_RX_TP_COUNT) == 0
_Static_assert((COM_RX_TP_COUNT) == 0, "Inconsistent Rx TP session count");
#else
#error "Negative Rx TP session count"
#endif /* (COM_RX_TP_COUNT) > 0 */

/* The Rx array reserves one extra byte even with a zero storage budget. */
_Static_assert(((uint64)(COM_RX_ARRAY_BYTES) < UINT32_MAX) &&
                   ((uint64)(COM_RX_ARRAY_BYTES) < SIZE_MAX),
               "Com Rx array budget must leave room for the sentinel");

#if (COM_RX_CALLOUT_COUNT) > 0
_Static_assert(((COM_RX_CALLOUT_COUNT) > 0) &&
                   ((COM_RX_CALLOUT_COUNT) <= UINT16_MAX),
               "Invalid Rx callout count");
#elif (COM_RX_CALLOUT_COUNT) == 0
_Static_assert((COM_RX_CALLOUT_COUNT) == 0, "Inconsistent Rx callout count");
#else
#error "Negative Rx callout count"
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */

#if (COM_RX_FILTER) == STD_ON
_Static_assert((COM_RX_FILTER) == STD_ON, "Invalid COM_RX_FILTER");
#elif (COM_RX_FILTER) == STD_OFF
_Static_assert((COM_RX_FILTER) == STD_OFF, "Invalid COM_RX_FILTER");
#else
#error "Invalid COM_RX_FILTER"
#endif /* (COM_RX_FILTER) == STD_ON */

#if (COM_RX_INVALID) == STD_ON
_Static_assert((COM_RX_INVALID) == STD_ON, "Invalid COM_RX_INVALID");
#elif (COM_RX_INVALID) == STD_OFF
_Static_assert((COM_RX_INVALID) == STD_OFF, "Invalid COM_RX_INVALID");
#else
#error "Invalid COM_RX_INVALID"
#endif /* (COM_RX_INVALID) == STD_ON */

#if (COM_RX_DM) == STD_ON
_Static_assert((COM_RX_DM) == STD_ON, "Invalid COM_RX_DM");
#elif (COM_RX_DM) == STD_OFF
_Static_assert((COM_RX_DM) == STD_OFF, "Invalid COM_RX_DM");
#else
#error "Invalid COM_RX_DM"
#endif /* (COM_RX_DM) == STD_ON */

#if (COM_RX_TIMEOUT_DEM) == STD_ON
_Static_assert((COM_RX_TIMEOUT_DEM) == STD_ON, "Invalid COM_RX_TIMEOUT_DEM");
#elif (COM_RX_TIMEOUT_DEM) == STD_OFF
_Static_assert((COM_RX_TIMEOUT_DEM) == STD_OFF, "Invalid COM_RX_TIMEOUT_DEM");
#else
#error "Invalid COM_RX_TIMEOUT_DEM"
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */

#if ((COM_RX_DM) == STD_ON) && ((COM_IPDU_GROUP_COUNT) == 0u)
#error "Reception monitoring requires at least one I-PDU group"
#endif /* ((COM_RX_DM) == STD_ON) && ((COM_IPDU_GROUP_COUNT) == 0u) */
#if ((COM_RX_DM) != STD_ON) && (((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || \
                                ((COM_RX_TIMEOUT_DEM) == STD_ON))
#error "Receive timeout notifications require reception monitoring"
#endif /* COM_RX_DM disabled with timeout reporting enabled */

#if ((COM_RX_INVALID) != STD_ON) && ((COM_RX_INV_CALLBACK_COUNT) > 0u)
#error "Invalid notifications require receive invalid-value handling"
#endif /* ((COM_RX_INVALID) != STD_ON) && ((COM_RX_INV_CALLBACK_COUNT) > 0u) */

/**
 * @brief ComIPduSignalProcessing for reception.
 * @see ECUC_Com_00119
 */
typedef enum
{
    COM_IMMEDIATE,
    COM_DEFERRED
} Com_SignalProcessingType;

/** @brief Select when complete signals become visible to callers. */
typedef struct
{
    Com_IPduConfigType Layout; /**< Range in Com_RxSignalRefs. */
#if (COM_RX_RETAINED_COUNT) > 0u
    Com_RetentionType Retention; /**< Local IF destination, zero by default. */
#endif                           /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_RX_TP_COUNT) > 0
    uint16 TpSlot; /**< One-based TP slot in handle order, zero for NORMAL. */
#if COM_HAS_RX_METADATA
    uint8 TpAddressLength; /**< SDU address bytes (1, 2, 4, 5), else zero. */
#endif                     /* COM_HAS_RX_METADATA */
#endif                     /* (COM_RX_TP_COUNT) > 0 */
#if (COM_META_DATA_SUPPORT) == STD_ON
    const Com_MetaDataConfigType *MetaData; /**< NULL_PTR for fixed IDs. */
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
    uint16 DeferredSlot; /**< One-based pending ID slot, zero if unused. */
#endif                   /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */
#endif                   /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (COM_RX_CALLOUT_COUNT) > 0
    uint16 CalloutSlot; /**< One-based Com_RxIpduCallouts slot, zero skips. */
#endif                  /* (COM_RX_CALLOUT_COUNT) > 0 */
    Com_SignalProcessingType SignalProcessing; /**< Publication timing. */
} Com_RxIPduConfigType;

#if (COM_RX_RETAINED_COUNT) > 0u
/**
 * @brief Start a copy on the serial integration adapter outside RxSignal.
 * @param[in] id Com IF handle with one outstanding lower buffer at most.
 * @param[in] src Lower payload valid until PduR_ComReleaseRxBuffer.
 * @param[out] dest Com storage for length bytes until completion.
 * @param[in] length Received bytes within the configured I-PDU length.
 * @param[in] finishInline TRUE for DEFERRED processing or an Rx ACK.
 * @retval E_OK With finishInline, all bytes copied before return. Otherwise
 *         accepted for exactly one completion callback, inline or later.
 * @retval E_NOT_OK Rejected. Neither pointer may be used after return.
 * @note Return the final result without a callback when finishInline is
 *       TRUE. Reject if unavailable. Handle unaligned portions and coherency.
 * @see SWS_Com_00300, SWS_Com_00301, SWS_Com_00954, SWS_BSW_00266
 */
Std_ReturnType Aosar_ComStartRxCopy(PduIdType id, const uint8 *src, uint8 *dest,
                                    PduLengthType length, boolean finishInline);

/**
 * @brief Finish one accepted copy in the serialized Com context.
 * @param[in] id Com receive handle passed to Aosar_ComStartRxCopy.
 * @param[in] result E_OK for the complete payload, E_NOT_OK on failure.
 * @pre The adapter has ceased all accesses to both buffers.
 * @note Return the source once. A stopped transfer cannot publish. Report
 *       COM_E_IPDU_LOST on failure. Ignore unknown or idle handles.
 * @see SWS_Com_00955, SWS_Com_00956
 */
void Aosar_ComRxCopyComplete(PduIdType id, Std_ReturnType result);
#endif /* (COM_RX_RETAINED_COUNT) > 0u */

#ifndef AOSAR_COUNT_ROWS
/** @brief Receive lists indexed by the Com I-PDU handle. */
extern const Com_RxIPduConfigType Com_RxIPdus[COM_RX_IPDU_COUNT];

/** @brief Signal handles grouped by I-PDU, each appearing exactly once. */
extern const Com_SignalIdType Com_RxSignalRefs[COM_RX_SIGNAL_COUNT];

/** @brief Signal definitions indexed by handle, not by reference order. */
extern const Com_SignalConfigType Com_RxSignalConfigs[COM_RX_SIGNAL_COUNT];
#endif /* !defined(AOSAR_COUNT_ROWS) */

/** @brief Number of entries in Com_RxIPdus. */
extern const uint32 Com_RxIPduCount;

#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
extern const Com_SignalGroupConfigType
    Com_RxSignalGroups[COM_RX_SIGNAL_GROUP_COUNT];
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */

#ifndef AOSAR_COUNT_ROWS
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
/** @brief One-based ID snapshot slots. Zero denotes a fixed-ID owner. */
extern const uint16 Com_RxShadowSlots[COM_RX_SHADOW_COUNT];
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
#if (COM_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Validate sparse metadata storage before receiving a frame.
 * @param[in] ipdus ECU-owned table of COM_RX_IPDU_COUNT entries, borrowed
 *                  for this call. Must not be null.
 * @retval TRUE Each configured item owns a distinct slot in handle order.
 * @retval FALSE A default is absent or the slots do not match the count.
 */
static inline boolean Com_ValidateRxMetaData(const Com_RxIPduConfigType *ipdus)
{
    uint32 next = 0u;
    uint32 deferred = 0u;
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
    uint32 shadows = 0u;
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
    for (uint32 id = 0u; id < (COM_RX_IPDU_COUNT); ++id) {
        const Com_MetaDataConfigType *item = ipdus[id].MetaData;
        if (item != NULL_PTR) {
            if ((item->DefaultValue == NULL_PTR) || (item->Slot != next)) {
                return FALSE;
            }
            ++next;
        }
        const boolean delayed =
            (item != NULL_PTR) && (ipdus[id].SignalProcessing == COM_DEFERRED);
        if (delayed) {
            ++deferred;
        }
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
        if (ipdus[id].DeferredSlot != (delayed ? deferred : 0u)) {
            return FALSE;
        }
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */
#if COM_HAS_RX_METADATA && ((COM_RX_SHADOW_COUNT) > 0u)
        /* Table validation runs before layout validation. Compare reference
         * ranges without summing unchecked counts or following references.
         * Assign slots in I-PDU order, then group order within each I-PDU. */
        const Com_IPduConfigType *layout = &ipdus[id].Layout;
        for (uint32 g = 0u; g < (COM_RX_SHADOW_COUNT); ++g) {
            const uint32 ref = Com_RxSignalGroups[g].FirstRef;
            if ((ref < layout->FirstRef) ||
                ((ref - layout->FirstRef) >= layout->SignalCount)) {
                continue;
            }
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
            uint32 expected = 0u;
            if (item != NULL_PTR) {
                ++shadows;
                expected = shadows;
            }
            if (Com_RxShadowSlots[g] != expected) {
                return FALSE;
            }
#else
            if (item != NULL_PTR) {
                return FALSE;
            }
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
        }
#endif /* Rx metadata and shadow groups */
    }
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
    if (shadows != (COM_RX_METADATA_SHADOW_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
    return (next == (COM_RX_METADATA_COUNT)) &&
           (deferred == (COM_RX_METADATA_DEFERRED_COUNT));
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#endif /* !defined(AOSAR_COUNT_ROWS) */

/** @brief Number of entries in each of the two signal tables. */
extern const uint32 Com_RxSignalCount;

#if ((COM_RX_ACK_CALLBACK_COUNT) > 0u) || \
    ((COM_RX_INV_CALLBACK_COUNT) > 0u) || \
    ((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u)
/**
 * @brief Validate an Rx notification without narrowing a full table size.
 * @param[in] notify Whether this row selects a callback.
 * @param[in] index Slot in the table for the selected service.
 * @param[in] handle Application handle independent of the slot.
 * @param[in] count Number of slots, up to 65536.
 * @retval TRUE Bound slot in range or unused fields both zero.
 * @retval FALSE Invalid slot or orphaned binding.
 * @see ECUC_Com_10034, ECUC_Com_10035
 */
static inline boolean Com_ValidRxCallback(boolean notify, uint16 index,
                                          CbkHandleIdType handle, uint32 count)
{
    return notify ? (index < count) : ((index == 0u) && (handle == 0u));
}
#endif /* Rx callbacks */

#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
/** @brief Optional COM_RX_ACK binding indexed by receive signal handle. */
typedef struct
{
    boolean Notify;         /**< Enable the configured callback. */
    uint16 CallbackIndex;   /**< Index in the callback table. */
    CbkHandleIdType Handle; /**< User callback ID, including zero. */
} Com_RxAckConfigType;

extern const Com_RxAckConfigType Com_RxAcks[COM_RX_SIGNAL_COUNT];
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */

#if (COM_RX_FILTER) == STD_ON
typedef Com_FilterType Com_RxFilterType;

extern const Com_RxFilterType Com_RxFilters[COM_RX_SIGNAL_COUNT];

/** @brief Validate a receive filter at the network field width. */
static inline boolean Com_ValidateRxFilter(const Com_SignalConfigType *signal,
                                           const Com_RxFilterType *filter)
{
    return Com_ValidateFilter(signal, filter, FALSE);
}
#endif /* (COM_RX_FILTER) == STD_ON */

#if (COM_RX_INVALID) == STD_ON
/**
 * @brief ComDataInvalidAction for a received signal.
 * @see ECUC_Com_00314
 */
typedef enum
{
    COM_INVALID_NONE,
    COM_INVALID_NOTIFY,
    COM_INVALID_REPLACE
} Com_RxInvalidActionType;

/** @brief A configured action enables comparison with InvalidValue. */
typedef struct
{
    Com_SignalValueType InvalidValue; /**< Scalar bits marking invalid data. */
    Com_RxInvalidActionType Action;   /**< Policy on invalid data. */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    uint16 CallbackIndex;   /**< Index in the callback table. */
    CbkHandleIdType Handle; /**< User callback ID, including zero. */
#endif                      /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
} Com_RxInvalidConfigType;

extern const Com_RxInvalidConfigType Com_RxInvalid[COM_RX_SIGNAL_COUNT];

#ifndef AOSAR_COUNT_ROWS
/** @brief Check the value width and NOTIFY binding after layout validation. */
static inline boolean Com_ValidateRxInvalid(Com_SignalIdType id)
{
    const Com_RxInvalidConfigType *config = &Com_RxInvalid[id];
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    if (!Com_ValidRxCallback(config->Action == COM_INVALID_NOTIFY,
                             config->CallbackIndex, config->Handle,
                             COM_RX_INV_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
    if (config->Action == COM_INVALID_NONE) {
        return config->InvalidValue == 0u;
    }
    if (!Com_InvalidValueFits(&Com_RxSignalConfigs[id], config->InvalidValue)) {
        return FALSE;
    }
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    if (config->Action == COM_INVALID_NOTIFY) {
        return TRUE;
    }
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
    return config->Action == COM_INVALID_REPLACE;
}
#endif /* !defined(AOSAR_COUNT_ROWS) */
#endif /* (COM_RX_INVALID) == STD_ON */

#if (COM_RX_DM) == STD_ON
/** @brief ComRxDataTimeoutAction for a received signal. */
typedef enum
{
    COM_RX_NONE,
    COM_RX_REPLACE,
    COM_RX_SUBSTITUTE
} Com_RxTimeoutActionType;

/** @brief Receive policy indexed by signal handle. Zero disables a timeout. */
typedef struct
{
    Com_SignalValueType
        SubstituteValue;      /**< Must fit this field. Zero for arrays. */
    uint32 FirstTimeoutTicks; /**< Zero waits for the first reception. */
    uint32 TimeoutTicks;      /**< Ignore FirstTimeoutTicks when zero. */
    Com_RxTimeoutActionType Action; /**< Policy on reception timeout. */
    uint32 UpdateBitPosition; /**< LSB-first bit index. Zero if disabled. */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    uint32 TimeoutEvent; /**< Dem ID 1..65535, zero if absent. */
#endif                   /* (COM_RX_TIMEOUT_DEM) == STD_ON */
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
    uint16 CallbackIndex;   /**< Index in the callback table. */
    CbkHandleIdType Handle; /**< Application handle, including zero. */
    boolean Notify;         /**< Enable the configured callback. */
#endif                      /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
    boolean HasUpdateBit;   /**< Use UpdateBitPosition for this signal. */
} Com_RxPolicyType;

extern const Com_RxPolicyType Com_RxPolicies[COM_RX_SIGNAL_COUNT];

#ifndef AOSAR_COUNT_ROWS
/** @brief Verify that a monitored I-PDU belongs to a validated Rx group. */
static inline boolean Com_HasRxGroup(const Com_RxIPduConfigType *ipdu)
{
    for (uint32 id = 0u; id < (COM_IPDU_GROUP_COUNT); ++id) {
        const Com_IpduGroupConfigType *group = &Com_IpduGroups[id];
        if (group->Direction == COM_GROUP_RX) {
            for (uint32 i = 0u; i < group->MemberCount; ++i) {
                const PduIdType member =
                    Com_IpduGroupMembers[group->FirstRef + i];
                if (&Com_RxIPdus[member] == ipdu) {
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

/** @brief Validate a policy after reserving its signal's data bits. */
static inline boolean
Com_ValidateRxPolicy(Com_SignalIdType id, PduLengthType length, uint8 *occupied)
{
    const Com_RxPolicyType *policy = &Com_RxPolicies[id];
    if (!Com_ReserveUpdateBit(policy->HasUpdateBit, policy->UpdateBitPosition,
                              length, occupied) ||
        !Com_ValidDeadlines(policy->FirstTimeoutTicks, policy->TimeoutTicks,
                            COM_MAIN_RX_TIME_BASE_US)) {
        return FALSE;
    }
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
    if ((policy->Notify && (policy->TimeoutTicks == 0u)) ||
        !Com_ValidRxCallback(policy->Notify, policy->CallbackIndex,
                             policy->Handle, COM_RX_TIMEOUT_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    if (!Com_ValidTimeoutEvent(policy->TimeoutEvent, policy->TimeoutTicks)) {
        return FALSE;
    }
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
    /* Each member owns its value even when the leader owns the action.
     * A validated array has zero scalar bits and stores its bytes separately. */
    return ((policy->Action == COM_RX_NONE) ||
            (policy->Action == COM_RX_REPLACE) ||
            (policy->Action == COM_RX_SUBSTITUTE)) &&
           Com_ValueFits(&Com_RxSignalConfigs[id], policy->SubstituteValue);
}
#endif /* !defined(AOSAR_COUNT_ROWS) */
#endif /* (COM_RX_DM) == STD_ON */

#ifndef AOSAR_COUNT_ROWS
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
/**
 * @brief Validate group policies after all member handles are known valid.
 * @param[in] ipdu Non-null ECU layout borrowed for this call.
 * @param[in,out] check Non-null caller-owned pass borrowed for this call.
 * Reads Occupied and rewrites the first ipdu->Length bytes of Members
 * for each local group. Both masks must cover the validated layout.
 * @retval TRUE All group bindings and byte spans are valid.
 * @retval FALSE Invalid layout or mask. Discard the scratch contents.
 */
static inline boolean Com_ValidateRxMembers(const Com_IPduConfigType *ipdu,
                                            const Com_LayoutCheckType *check)
{
    if (!Com_ValidateSignalGroups(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT,
                                  COM_RX_SIGNAL_COUNT, ipdu)) {
        return FALSE;
    }
    for (uint32 g = 0u; g < (COM_RX_SIGNAL_GROUP_COUNT); ++g) {
        const Com_SignalGroupConfigType *group = &Com_RxSignalGroups[g];
        if (group->SignalCount > (COM_RX_MAX_GROUP_SIGNALS)) {
            return FALSE;
        }
        if ((group->FirstRef < ipdu->FirstRef) ||
            (group->FirstRef >= (ipdu->FirstRef + ipdu->SignalCount))) {
            continue;
        }
#if (COM_RX_INVALID) == STD_ON
        const Com_SignalIdType first = Com_RxSignalRefs[group->FirstRef];
#endif /* (COM_RX_INVALID) == STD_ON */
        if (!Com_ResetMemberMask(check, ipdu->Length)) {
            return FALSE;
        }
        uint8 *bits = check->Members;
        for (uint32 j = 0u; j < group->SignalCount; ++j) {
            const Com_SignalIdType id = Com_RxSignalRefs[group->FirstRef + j];
            if (group->ArrayLength != 0u) {
                const Com_SignalConfigType *field = &Com_RxSignalConfigs[id];
                if (!Com_ReserveArrayMember(field, ipdu->Length, bits)) {
                    return FALSE;
                }
#if (COM_RX_FILTER) == STD_ON
                /* Range filters are excluded for arrays (SWS_Com_00848). */
                const Com_FilterAlgorithmType algorithm =
                    Com_RxFilters[id].Algorithm;
                if ((algorithm == COM_FILTER_NEW_IS_WITHIN) ||
                    (algorithm == COM_FILTER_NEW_IS_OUTSIDE)) {
                    return FALSE;
                }
#endif /* (COM_RX_FILTER) == STD_ON */
            }
            if (j == 0u) {
                continue;
            }
#if (COM_RX_DM) == STD_ON
            const Com_RxPolicyType *policy = &Com_RxPolicies[id];
            if (policy->HasUpdateBit || (policy->TimeoutTicks != 0u) ||
                (policy->FirstTimeoutTicks != 0u) ||
                (policy->Action != COM_RX_NONE)) {
                return FALSE;
            }
#endif /* (COM_RX_DM) == STD_ON */
#if (COM_RX_INVALID) == STD_ON
            if ((Com_RxInvalid[id].Action != COM_INVALID_NONE) &&
                (Com_RxInvalid[id].Action != Com_RxInvalid[first].Action)) {
                return FALSE;
            }
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
            /* A later member may detect invalid data but only the first
             * reference owns the group notification (ECUC_Com_00520). */
            if ((Com_RxInvalid[id].CallbackIndex != 0u) ||
                (Com_RxInvalid[id].Handle != 0u)) {
                return FALSE;
            }
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
#endif /* (COM_RX_INVALID) == STD_ON */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
            if (Com_RxAcks[id].Notify) {
                return FALSE;
            }
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
        }
        if (!Com_ValidateArrayLayout(group, (g + 1u) <= (COM_RX_SHADOW_COUNT),
                                     bits, check->Occupied, ipdu->Length)) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */

/** @brief Ownership and byte capacity checked across the entire ECU. */
typedef struct
{
    boolean Assigned
        [COM_RX_SIGNAL_COUNT]; /**< Signals already mapped to an I-PDU. */
    uint32 ArrayBytes;         /**< Bytes reserved by validated signals. */
} Com_RxLayoutStateType;

/**
 * @brief Charge one serialized span to its first reference, twice if deferred.
 * @param[in] ref Valid index into the ECU-owned receive reference list.
 * @param[in] processing Publication policy for the owning I-PDU.
 * @return Bytes required before checking the 32-bit storage budget.
 */
static inline uint64 Com_RxStorageBytes(uint32 ref,
                                        Com_SignalProcessingType processing)
{
    uint64 copies = 1u;
    if (processing == COM_DEFERRED) {
        copies = 2u;
    }
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
    const uint32 index =
        Com_GroupForRef(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT, ref);
    if (index > (COM_RX_SHADOW_COUNT)) {
        const Com_SignalGroupConfigType *group =
            &Com_RxSignalGroups[index - 1u];
        const uint32 length = group->ArrayLength;
        return (group->FirstRef == ref) ? (copies * length) : 0u;
    }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
    const Com_ArrayConfigType *array =
        Com_RxSignalConfigs[Com_RxSignalRefs[ref]].Array;
    return (array == NULL_PTR) ? 0u : (copies * array->Length);
}

/**
 * @brief Validate one signal list and mark the handles it owns.
 * @param[in] config Non-null ECU receive list borrowed for this call.
 * @param[in] length NORMAL route minimum in bytes, ignored for TP.
 * @param[in,out] state Non-null caller-owned state, zeroed once per Rx pass.
 * @param[in,out] check Non-null Rx masks and budget borrowed for this call.
 * @retval TRUE Valid layout and capacity.
 * @retval FALSE Invalid mapping. Discard both pass states.
 * @see SWS_Com_00574, SWS_Com_00575, SWS_Com_00794
 */
static inline boolean Com_ValidateRxLayout(const Com_RxIPduConfigType *config,
                                           PduLengthType length,
                                           Com_RxLayoutStateType *state,
                                           Com_LayoutCheckType *check)
{
    const Com_IPduConfigType *ipdu = &config->Layout;
    uint8 *occupied = check->Occupied;
    boolean hasDynamic = FALSE;
#if (COM_RX_DM) == STD_ON
    boolean monitored = FALSE;
#endif /* (COM_RX_DM) == STD_ON */

#if (COM_RX_CALLOUT_COUNT) > 0
    if (config->CalloutSlot > (COM_RX_CALLOUT_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if (COM_RX_RETAINED_COUNT) > 0u
    if (!Com_ValidRetention(&config->Retention, ipdu->Type,
                            COM_RX_RETAINED_COUNT)) {
        return FALSE;
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    /* The adapter retains only the SDU. CAN_ID_32 stays synchronous. */
    if ((config->Retention.Slot != 0u) && (config->MetaData != NULL_PTR)) {
        return FALSE;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
    if (!Com_ReserveIPdu(ipdu, check)) {
        return FALSE;
    }
#if (COM_RX_TP_COUNT) > 0
    if ((ipdu->Type == COM_TP) != (config->TpSlot != 0u)) {
        return FALSE;
    }
#endif /* (COM_RX_TP_COUNT) > 0 */
#if COM_HAS_TP_METADATA
#if ((COM_RX_TP_COUNT) > 0) && COM_HAS_RX_METADATA
    const uint8 addressBytes = config->TpAddressLength;
#else
    const uint8 addressBytes = 0u;
#endif /* ((COM_RX_TP_COUNT) > 0) && COM_HAS_RX_METADATA */
    if (!Com_ValidateTpAddress(ipdu->Type == COM_TP, config->MetaData,
                               addressBytes)) {
        return FALSE;
    }
#elif (COM_META_DATA_SUPPORT) == STD_ON
    if ((ipdu->Type == COM_TP) && (config->MetaData != NULL_PTR)) {
        return FALSE;
    }
#endif /* TP addresses or frame metadata only */
    if (((config->SignalProcessing != COM_IMMEDIATE) &&
         (config->SignalProcessing != COM_DEFERRED)) ||
        (ipdu->SignalCount == 0u) || (ipdu->FirstRef >= Com_RxSignalCount) ||
        (ipdu->SignalCount > (Com_RxSignalCount - ipdu->FirstRef))) {
        return FALSE;
    }

    /* Only NORMAL fields must fit the shortest frame. A complete TP SDU
     * may end before a configured field or the dynamic tail. */
    const PduLengthType limit =
        ((ipdu->Type == COM_NORMAL) && (length < ipdu->Length)) ? length
                                                                : ipdu->Length;
    const uint32 capacity = COM_RX_ARRAY_BYTES;

    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + i];

        if ((id >= Com_RxSignalCount) || state->Assigned[id]) {
            return FALSE;
        }

        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        if (!Com_ReserveIPduSignal(signal, limit, ipdu->Length, &hasDynamic,
                                   occupied)) {
            return FALSE;
        }
#if (COM_RX_FILTER) == STD_ON
        if (!Com_ValidateRxFilter(signal, &Com_RxFilters[id])) {
            return FALSE;
        }
#endif /* (COM_RX_FILTER) == STD_ON */
#if (COM_RX_INVALID) == STD_ON
        if (!Com_ValidateRxInvalid(id)) {
            return FALSE;
        }
#endif /* (COM_RX_INVALID) == STD_ON */
#if (COM_RX_DM) == STD_ON
        if (!Com_ValidateRxPolicy(id, ipdu->Length, occupied)) {
            return FALSE;
        }
        monitored = monitored || (Com_RxPolicies[id].TimeoutTicks != 0u);
#endif /* (COM_RX_DM) == STD_ON */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
        if (!Com_ValidRxCallback(
                Com_RxAcks[id].Notify, Com_RxAcks[id].CallbackIndex,
                Com_RxAcks[id].Handle, COM_RX_ACK_CALLBACK_COUNT)) {
            return FALSE;
        }
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
        /* One validated offset plus at most two 32-bit spans fits uint64. */
        const uint64 total =
            state->ArrayBytes +
            Com_RxStorageBytes(ipdu->FirstRef + i, config->SignalProcessing);
        if (total > capacity) {
            return FALSE;
        }
        state->ArrayBytes = (uint32)total;
        state->Assigned[id] = TRUE;
    }
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
    if (!Com_ValidateRxMembers(ipdu, check)) {
        return FALSE;
    }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
#if (COM_RX_DM) == STD_ON
    if (monitored && !Com_HasRxGroup(config)) {
        return FALSE;
    }
#endif /* (COM_RX_DM) == STD_ON */
    return TRUE;
}

/**
 * @brief Check a NORMAL route without allocating or enabling TP storage.
 * @param[in] config Non-null ECU entry borrowed for this call.
 * @param[in] length Available payload in bytes.
 * @param[in,out] state Caller-owned receive pass, zeroed once per ECU.
 * @retval TRUE Valid NORMAL layout.
 * @retval FALSE Invalid route. Discard the pass.
 */
static inline boolean Com_ValidateRxIPdu(const Com_RxIPduConfigType *config,
                                         PduLengthType length,
                                         Com_RxLayoutStateType *state)
{
    uint8 occupied[COM_MAX_IPDU_LENGTH];
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
    uint8 members[COM_MAX_IPDU_LENGTH];
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
    Com_LayoutCheckType check = {
        .Occupied = occupied,
        .MaskBytes = sizeof(occupied),
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
        .Members = members,
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
    };
    return Com_ValidateRxLayout(config, length, state, &check);
}
#endif /* !defined(AOSAR_COUNT_ROWS) */
#endif /* COM_RX_CONFIG_H */
