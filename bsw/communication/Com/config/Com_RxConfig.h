/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_RxConfig.h
 * @brief Describe the pre-compile mapping from Com I-PDUs to signals.
 */

#ifndef COM_RX_CONFIG_H
#define COM_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Com.h"
#include "Com_Cfg.h"
#if COM_RX_DM == STD_ON
#include "Com_GroupConfig.h"
#endif /* COM_RX_DM == STD_ON */
#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#if COM_RX_FILTER == STD_ON
#include <stdint.h>
#endif /* COM_RX_FILTER == STD_ON */

#if COM_RX_DM == STD_ON && COM_IPDU_GROUP_COUNT == 0u
#error "Reception monitoring requires at least one I-PDU group"
#endif /* COM_RX_DM == STD_ON && COM_IPDU_GROUP_COUNT == 0u */
#if COM_RX_DM != STD_ON && \
    (COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON)
#error "Receive timeout notifications require reception monitoring"
#endif /* COM_RX_DM disabled with timeout reporting enabled */

#if COM_RX_INVALID != STD_ON && COM_RX_INV_CALLBACK_COUNT > 0u
#error "Invalid notifications require receive invalid-value handling"
#endif /* COM_RX_INVALID != STD_ON && COM_RX_INV_CALLBACK_COUNT > 0u */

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
    Com_SignalProcessingType SignalProcessing; /**< Publication timing. */
} Com_RxIPduConfigType;

/** @brief Receive lists indexed by the Com I-PDU handle. */
extern const Com_RxIPduConfigType Com_RxIPdus[];

/** @brief Number of entries in Com_RxIPdus. */
extern const uint32 Com_RxIPduCount;

/** @brief Signal handles grouped by I-PDU, each appearing exactly once. */
extern const Com_SignalIdType Com_RxSignalRefs[];

_Static_assert(COM_RX_SHADOW_COUNT <= COM_RX_SIGNAL_GROUP_COUNT &&
                   (COM_ENABLE_SIGNAL_GROUP_ARRAY_API == STD_ON ||
                    COM_RX_SHADOW_COUNT == COM_RX_SIGNAL_GROUP_COUNT),
               "Invalid RX group access modes");
#if COM_RX_SIGNAL_GROUP_COUNT > 0u
extern const Com_SignalGroupConfigType
    Com_RxSignalGroups[COM_RX_SIGNAL_GROUP_COUNT];
#endif /* COM_RX_SIGNAL_GROUP_COUNT > 0u */

/** @brief Signal definitions indexed by handle, not by reference order. */
extern const Com_SignalConfigType Com_RxSignalConfigs[];

/** @brief Number of entries in each of the two signal tables. */
extern const uint32 Com_RxSignalCount;

#if COM_RX_ACK_CALLBACK_COUNT > 0u
/** @brief Optional COM_RX_ACK binding indexed by receive signal handle. */
typedef struct
{
    boolean Notify;         /**< Enable the configured callback. */
    uint16 CallbackIndex;   /**< Index in the callback table. */
    CbkHandleIdType Handle; /**< User callback ID, including zero. */
} Com_RxAckConfigType;

extern const Com_RxAckConfigType Com_RxAcks[COM_RX_SIGNAL_COUNT];
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */

#if COM_RX_FILTER == STD_ON
/**
 * @brief Reception filter algorithms.
 * @see ECUC_Com_00146
 */
typedef enum
{
    COM_FILTER_ALWAYS, /**< Also the default for an unfiltered signal. */
    COM_FILTER_NEVER,
    COM_FILTER_MASKED_NEW_EQUALS_X,
    COM_FILTER_MASKED_NEW_DIFFERS_X,
    COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD,
    COM_FILTER_NEW_IS_WITHIN,
    COM_FILTER_NEW_IS_OUTSIDE,
    COM_FILTER_ONE_EVERY_N
} Com_FilterAlgorithmType;

/** @brief Pre-compile parameters selected by Algorithm. */
typedef struct
{
    Com_FilterAlgorithmType Algorithm; /**< Selects the active parameters. */
    union
    {
        struct
        {
            /* -1 and UINT32_MAX differ above bit 31. */
            sint64 Mask; /**< Bits retained for comparison. */
            sint64 X;    /**< Reference for the masked new value. */
        } Masked;        /**< Parameters for bitwise tests. */
        struct
        {
            sint64 Min; /**< Inclusive lower limit. */
            sint64 Max; /**< Inclusive upper limit. */
        } Range;        /**< Limits for interval tests. */
        struct
        {
            uint32 Period; /**< Repeating sample count, at least one. */
            uint32 Offset; /**< Zero-based sample within Period. */
        } EveryN;          /**< ONE_EVERY_N sampling phase. */
    } Params;              /**< Parameters selected by Algorithm. */
} Com_RxFilterType;

extern const Com_RxFilterType Com_RxFilters[COM_RX_SIGNAL_COUNT];

/**
 * @brief Validate Mask, X, Min or Max before truncating to ComBitSize.
 * @note The same limits apply to boolean and integer signals.
 * @see ECUC_Com_00235, ECUC_Com_00147, ECUC_Com_00318, ECUC_Com_00317
 */
static inline boolean Com_FilterParameterFits(sint64 parameter)
{
    return parameter >= INT32_MIN && parameter <= (sint64)UINT32_MAX;
}

/* Bias the sign bit to order two's-complement fields as unsigned keys.
 * Apply the same truncation to limits and samples (SWS_Com_00866). */
static inline uint64 Com_FilterOrderKey(const Com_SignalConfigType *signal,
                                        uint64 bits)
{
    const uint64 mask = Com_FieldMask(signal);
    const uint64 sign = Com_IsSigned(signal->Type) ? ((mask >> 1u) + 1u) : 0u;
    return (bits & mask) ^ sign;
}

/** @brief Check the parameters after validating the signal width. */
static inline boolean Com_ValidateRxFilter(const Com_SignalConfigType *signal,
                                           const Com_RxFilterType *filter)
{
    /* SWS_Com_CONSTR_00380 permits only value-independent filters. */
    if ((Com_IsFloat(signal->Type) || Com_IsArray(signal->Type)) &&
        filter->Algorithm != COM_FILTER_ALWAYS &&
        filter->Algorithm != COM_FILTER_NEVER &&
        filter->Algorithm != COM_FILTER_ONE_EVERY_N) {
        return FALSE;
    }
    switch (filter->Algorithm) {
    case COM_FILTER_ALWAYS:
    case COM_FILTER_NEVER:
        return TRUE;
    case COM_FILTER_MASKED_NEW_EQUALS_X:
    case COM_FILTER_MASKED_NEW_DIFFERS_X:
        return Com_FilterParameterFits(filter->Params.Masked.Mask) &&
               Com_FilterParameterFits(filter->Params.Masked.X);
    case COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD:
        return Com_FilterParameterFits(filter->Params.Masked.Mask);
    case COM_FILTER_NEW_IS_WITHIN:
    case COM_FILTER_NEW_IS_OUTSIDE: {
        /* SWS_Com_CONSTR_00439 excludes both range filters for BOOLEAN. */
        if (signal->Type == COM_BOOLEAN) {
            return FALSE;
        }
        const sint64 min = filter->Params.Range.Min;
        const sint64 max = filter->Params.Range.Max;
        return Com_FilterParameterFits(min) && Com_FilterParameterFits(max) &&
               Com_FilterOrderKey(signal, (uint64)min) <=
                   Com_FilterOrderKey(signal, (uint64)max);
    }
    case COM_FILTER_ONE_EVERY_N:
        /* ECUC_Com_00312, SWS_Com_CONSTR_00535. */
        return filter->Params.EveryN.Period >= 2u &&
               filter->Params.EveryN.Offset < filter->Params.EveryN.Period;
    default:
        return FALSE;
    }
}
#endif /* COM_RX_FILTER == STD_ON */

#if COM_RX_INVALID == STD_ON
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
    Com_RxInvalidActionType Action;   /**< Policy on invalid data. */
    Com_SignalValueType InvalidValue; /**< Scalar bits marking invalid data. */
#if COM_RX_INV_CALLBACK_COUNT > 0u
    uint16 CallbackIndex;   /**< Index in the callback table. */
    CbkHandleIdType Handle; /**< User callback ID, including zero. */
#endif                      /* COM_RX_INV_CALLBACK_COUNT > 0u */
} Com_RxInvalidConfigType;

extern const Com_RxInvalidConfigType Com_RxInvalid[COM_RX_SIGNAL_COUNT];

/** @brief Check the value width and NOTIFY binding after layout validation. */
static inline boolean Com_ValidateRxInvalid(Com_SignalIdType id)
{
    const Com_RxInvalidConfigType *config = &Com_RxInvalid[id];
    if (config->Action == COM_INVALID_NONE) {
        return config->InvalidValue == 0u;
    }
    if (!Com_InvalidValueFits(&Com_RxSignalConfigs[id], config->InvalidValue)) {
        return FALSE;
    }
#if COM_RX_INV_CALLBACK_COUNT > 0u
    if (config->Action == COM_INVALID_NOTIFY) {
        return config->CallbackIndex < COM_RX_INV_CALLBACK_COUNT;
    }
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
    return config->Action == COM_INVALID_REPLACE;
}
#endif /* COM_RX_INVALID == STD_ON */

#if COM_RX_DM == STD_ON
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
    uint32 FirstTimeoutTicks;       /**< Zero waits for the first reception. */
    uint32 TimeoutTicks;            /**< Ignore FirstTimeoutTicks when zero. */
    Com_RxTimeoutActionType Action; /**< Policy on reception timeout. */
    Com_SignalValueType SubstituteValue; /**< Scalar bits for substitution. */
    boolean HasUpdateBit;     /**< Use UpdateBitPosition for this signal. */
    uint16 UpdateBitPosition; /**< Absolute LSB-first bit index. */
#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u
    boolean Notify;         /**< Enable the configured callback. */
    uint16 CallbackIndex;   /**< Index in the callback table. */
    CbkHandleIdType Handle; /**< Application handle, including zero. */
#endif                      /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u */
#if COM_RX_TIMEOUT_DEM == STD_ON
    uint16 TimeoutEvent; /**< COM_E_TIMEOUT event. Zero omits the binding. */
#endif                   /* COM_RX_TIMEOUT_DEM == STD_ON */
} Com_RxPolicyType;

extern const Com_RxPolicyType Com_RxPolicies[];

/** @brief Verify that a monitored I-PDU belongs to a validated Rx group. */
static inline boolean Com_HasRxGroup(const Com_RxIPduConfigType *ipdu)
{
    for (uint32 id = 0u; id < COM_IPDU_GROUP_COUNT; ++id) {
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
    if (policy->HasUpdateBit &&
        !Com_ReserveBit(policy->UpdateBitPosition, length, occupied)) {
        return FALSE;
    }
#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u
    if (policy->Notify &&
        (policy->TimeoutTicks == 0u ||
         policy->CallbackIndex >= COM_RX_TIMEOUT_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u */
#if COM_RX_TIMEOUT_DEM == STD_ON
    if (policy->TimeoutEvent != 0u && policy->TimeoutTicks == 0u) {
        return FALSE;
    }
#endif /* COM_RX_TIMEOUT_DEM == STD_ON */
    if (policy->Action == COM_RX_SUBSTITUTE) {
        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        return Com_IsArray(signal->Type)
                   ? policy->SubstituteValue == 0u
                   : Com_ValueFits(signal, policy->SubstituteValue);
    }
    return policy->Action == COM_RX_NONE || policy->Action == COM_RX_REPLACE;
}
#endif /* COM_RX_DM == STD_ON */

#if COM_RX_SIGNAL_GROUP_COUNT > 0u
/** @brief Validate group policies after all member handles are known valid. */
static inline boolean Com_ValidateRxMembers(const Com_IPduConfigType *ipdu,
                                            const uint8 *occupied)
{
    if (!Com_ValidateSignalGroups(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT,
                                  COM_RX_SIGNAL_COUNT, ipdu)) {
        return FALSE;
    }
    for (uint32 g = 0u; g < COM_RX_SIGNAL_GROUP_COUNT; ++g) {
        const Com_SignalGroupConfigType *group = &Com_RxSignalGroups[g];
        if (group->SignalCount > COM_RX_MAX_GROUP_SIGNALS) {
            return FALSE;
        }
        if (group->FirstRef < ipdu->FirstRef ||
            group->FirstRef >= ipdu->FirstRef + ipdu->SignalCount) {
            continue;
        }
#if COM_RX_DM == STD_ON || COM_RX_INVALID == STD_ON
        const Com_SignalIdType first = Com_RxSignalRefs[group->FirstRef];
#endif /* COM_RX_DM == STD_ON || COM_RX_INVALID == STD_ON */
        uint8 bits[COM_MAX_IPDU_LENGTH] = { 0u };
        for (uint32 j = 0u; j < group->SignalCount; ++j) {
            const Com_SignalIdType id = Com_RxSignalRefs[group->FirstRef + j];
            if (group->ArrayLength != 0u) {
                const Com_SignalConfigType *field = &Com_RxSignalConfigs[id];
                if (!Com_ReserveArrayMember(field, ipdu->Length, bits)) {
                    return FALSE;
                }
#if COM_RX_FILTER == STD_ON
                /* Range filters are excluded for arrays (SWS_Com_00848). */
                const Com_FilterAlgorithmType algorithm =
                    Com_RxFilters[id].Algorithm;
                if (algorithm == COM_FILTER_NEW_IS_WITHIN ||
                    algorithm == COM_FILTER_NEW_IS_OUTSIDE) {
                    return FALSE;
                }
#endif /* COM_RX_FILTER == STD_ON */
            }
            if (j == 0u) {
                continue;
            }
#if COM_RX_DM == STD_ON
            const Com_RxPolicyType *policy = &Com_RxPolicies[id];
            if (policy->HasUpdateBit || policy->TimeoutTicks != 0u ||
                policy->FirstTimeoutTicks != 0u ||
                policy->Action != COM_RX_NONE) {
                return FALSE;
            }
            if (Com_RxPolicies[first].Action == COM_RX_SUBSTITUTE) {
                const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
                if (signal->Array != NULL_PTR
                        ? policy->SubstituteValue != 0u
                        : !Com_ValueFits(signal, policy->SubstituteValue)) {
                    return FALSE;
                }
            }
#endif /* COM_RX_DM == STD_ON */
#if COM_RX_INVALID == STD_ON
            if (Com_RxInvalid[id].Action != COM_INVALID_NONE &&
                Com_RxInvalid[id].Action != Com_RxInvalid[first].Action) {
                return FALSE;
            }
#endif /* COM_RX_INVALID == STD_ON */
#if COM_RX_ACK_CALLBACK_COUNT > 0u
            if (Com_RxAcks[id].Notify) {
                return FALSE;
            }
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
        }
        if (!Com_ValidateArrayLayout(group, g + 1u <= COM_RX_SHADOW_COUNT, bits,
                                     occupied, ipdu->Length)) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* COM_RX_SIGNAL_GROUP_COUNT > 0u */

/** @brief Ownership and byte capacity checked across the entire ECU. */
typedef struct
{
    boolean Assigned
        [COM_RX_SIGNAL_COUNT]; /**< Signals already mapped to an I-PDU. */
    uint32 ArrayBytes;         /**< Bytes reserved by validated signals. */
} Com_RxLayoutStateType;

/** @brief Charge one serialized span to its first reference, twice if deferred. */
static inline uint32 Com_RxStorageBytes(uint32 ref,
                                        Com_SignalProcessingType processing)
{
    const uint32 copies = processing == COM_DEFERRED ? 2u : 1u;
#if COM_RX_SIGNAL_GROUP_COUNT > 0u
    const uint16 index =
        Com_GroupForRef(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT, ref);
    if (index > COM_RX_SHADOW_COUNT) {
        const Com_SignalGroupConfigType *group =
            &Com_RxSignalGroups[index - 1u];
        return group->FirstRef == ref ? copies * group->ArrayLength : 0u;
    }
#endif /* COM_RX_SIGNAL_GROUP_COUNT > 0u */
    const Com_ArrayConfigType *array =
        Com_RxSignalConfigs[Com_RxSignalRefs[ref]].Array;
    return array == NULL_PTR ? 0u : copies * array->Length;
}

/**
 * @brief Validate one signal list and mark the handles it owns.
 * @param[in] config Non-null receive list from the selected configuration.
 * @param[in] length Available bytes at startup or the route minimum at build.
 * @param[in,out] state Zeroed once before validating all receive I-PDUs.
 * @return FALSE on the first invalid mapping. Discard the state on failure.
 */
static inline boolean Com_ValidateRxIPdu(const Com_RxIPduConfigType *config,
                                         PduLengthType length,
                                         Com_RxLayoutStateType *state)
{
    const Com_IPduConfigType *ipdu = &config->Layout;
    uint8 occupied[COM_MAX_IPDU_LENGTH] = { 0u };
    boolean hasDynamic = FALSE;
#if COM_RX_DM == STD_ON
    boolean monitored = FALSE;
#endif /* COM_RX_DM == STD_ON */

    if ((config->SignalProcessing != COM_IMMEDIATE &&
         config->SignalProcessing != COM_DEFERRED) ||
        ipdu->Length == 0u || ipdu->Length > COM_MAX_IPDU_LENGTH ||
        ipdu->SignalCount == 0u || ipdu->FirstRef >= Com_RxSignalCount ||
        ipdu->SignalCount > Com_RxSignalCount - ipdu->FirstRef) {
        return FALSE;
    }

    const PduLengthType limit = length < ipdu->Length ? length : ipdu->Length;

    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + i];

        if (id >= Com_RxSignalCount || state->Assigned[id]) {
            return FALSE;
        }

        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        if (!Com_ReserveIPduSignal(signal, limit, ipdu->Length, &hasDynamic,
                                   occupied)) {
            return FALSE;
        }
#if COM_RX_FILTER == STD_ON
        if (!Com_ValidateRxFilter(signal, &Com_RxFilters[id])) {
            return FALSE;
        }
#endif /* COM_RX_FILTER == STD_ON */
#if COM_RX_INVALID == STD_ON
        if (!Com_ValidateRxInvalid(id)) {
            return FALSE;
        }
#endif /* COM_RX_INVALID == STD_ON */
#if COM_RX_DM == STD_ON
        if (!Com_ValidateRxPolicy(id, ipdu->Length, occupied)) {
            return FALSE;
        }
        monitored = monitored || Com_RxPolicies[id].TimeoutTicks != 0u;
#endif /* COM_RX_DM == STD_ON */
#if COM_RX_ACK_CALLBACK_COUNT > 0u
        if (Com_RxAcks[id].Notify &&
            Com_RxAcks[id].CallbackIndex >= COM_RX_ACK_CALLBACK_COUNT) {
            return FALSE;
        }
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
        const uint32 bytes =
            Com_RxStorageBytes(ipdu->FirstRef + i, config->SignalProcessing);
        if (bytes > COM_RX_ARRAY_BYTES - state->ArrayBytes) {
            return FALSE;
        }
        state->ArrayBytes += bytes;
        state->Assigned[id] = TRUE;
    }
#if COM_RX_SIGNAL_GROUP_COUNT > 0u
    if (!Com_ValidateRxMembers(ipdu, occupied)) {
        return FALSE;
    }
#endif /* COM_RX_SIGNAL_GROUP_COUNT > 0u */
#if COM_RX_DM == STD_ON
    if (monitored && !Com_HasRxGroup(config)) {
        return FALSE;
    }
#endif /* COM_RX_DM == STD_ON */
    return TRUE;
}

#endif /* COM_RX_CONFIG_H */
