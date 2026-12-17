/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Rx.c
 * @brief Receive signals and advance shared and update-bit deadlines.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_Internal.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#if COM_RX_DM == STD_ON
#include "Com_GroupConfig.h"
#endif /* COM_RX_DM == STD_ON */
#if COM_RX_TIMEOUT_DEM == STD_ON
#include "Dem.h"
#endif /* COM_RX_TIMEOUT_DEM == STD_ON */

#if COM_RX_ACK_CALLBACK_COUNT > 0u || COM_RX_INV_CALLBACK_COUNT > 0u
#include <stdint.h>
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u || COM_RX_INV_CALLBACK_COUNT > 0u */

#define COM_SID_RECEIVE_SIGNAL 0x0Bu
#define COM_SID_RX_INDICATION  0x42u

#if COM_RX_DM == STD_ON
/** @brief Shared deadline for the signals without an update bit. */
typedef struct
{
    uint32 Owners;    /**< Started groups with monitoring enabled. */
    uint32 First;     /**< Initial delay in ticks, zero waits for Rx. */
    uint32 Period;    /**< Ticks between deadlines, zero disables. */
    uint32 Remaining; /**< Ticks to expiry, zero when idle. */
    boolean Received; /**< Permit zero-first signals after reception. */
} Com_RxDeadlineType;
#endif /* COM_RX_DM == STD_ON */

#if COM_RX_FILTER == STD_ON
/** @brief Only change detection and periodic sampling need persistent state. */
typedef union
{
    uint32 Occurrence; /**< Current sample index within the period. */
    struct
    {
        Com_SignalValueType OldValue; /**< Last accepted bits. */
        boolean TimedOut; /**< Accept the first sample after timeout. */
    } Change;             /**< State for masked change detection. */
} Com_RxFilterStateType;
#endif /* COM_RX_FILTER == STD_ON */

/* Decide every sample on arrival. Only accepted values await publication. */
typedef struct
{
    Com_SignalValueType
        Value; /**< Latest accepted sample awaiting publication. */
#if COM_RX_ACK_CALLBACK_COUNT > 0u
    uint32 Pending; /**< One acknowledgement per successful reception. */
#else
    boolean Pending; /**< A valid sample awaits publication. */
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
#if COM_RX_INV_CALLBACK_COUNT > 0u
    uint32 Invalid; /**< NOTIFY never supersedes a pending valid sample. */
#endif              /* COM_RX_INV_CALLBACK_COUNT > 0u */
} Com_DeferredSignalType;

#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static Com_SignalValueType Com_RxSignals[COM_RX_SIGNAL_COUNT];
#if COM_RX_FILTER == STD_ON
static Com_RxFilterStateType Com_FilterState[COM_RX_SIGNAL_COUNT];
#endif /* COM_RX_FILTER == STD_ON */
static Com_DeferredSignalType Com_Deferred[COM_RX_SIGNAL_COUNT];

#if COM_IPDU_GROUP_COUNT > 0u
static PduIdType Com_RxOwners[COM_RX_SIGNAL_COUNT];
#endif /* COM_IPDU_GROUP_COUNT > 0u */

#if COM_RX_DM == STD_ON
static boolean Com_GroupDM[COM_IPDU_GROUP_COUNT];
static Com_RxDeadlineType Com_RxDeadlines[COM_RX_IPDU_COUNT];
static uint32 Com_SignalTicks[COM_RX_SIGNAL_COUNT];
#endif /* COM_RX_DM == STD_ON */

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if COM_RX_DM == STD_ON
static uint32 Com_MinPositive(uint32 current, uint32 candidate)
{
    return current == 0u || (candidate != 0u && candidate < current) ? candidate
                                                                     : current;
}

static void Com_InitRxDM(void)
{
    for (uint32 i = 0u; i < COM_IPDU_GROUP_COUNT; ++i) {
        Com_GroupDM[i] = FALSE;
    }
    for (uint32 id = 0u; id < COM_RX_IPDU_COUNT; ++id) {
        const Com_IPduConfigType *ipdu = &Com_RxIPdus[id].Layout;
        Com_RxDeadlineType *timer = &Com_RxDeadlines[id];
        *timer = (Com_RxDeadlineType){ 0 };
        /* Both minima exclude disabled and independently timed signals
         * (SWS_Com_00333, SWS_Com_00291). */
        for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
            const Com_SignalIdType signal =
                Com_RxSignalRefs[ipdu->FirstRef + i];
            const Com_RxPolicyType *policy = &Com_RxPolicies[signal];
            if (!policy->HasUpdateBit && policy->TimeoutTicks != 0u) {
                timer->First =
                    Com_MinPositive(timer->First, policy->FirstTimeoutTicks);
                timer->Period =
                    Com_MinPositive(timer->Period, policy->TimeoutTicks);
            }
        }
    }
}

void Com_SetGroupDM(uint32 groupId, boolean enabled)
{
    if (Com_GroupDM[groupId] == enabled) {
        return;
    }
    Com_GroupDM[groupId] = enabled;
    const Com_IpduGroupConfigType *group = &Com_IpduGroups[groupId];
    for (uint32 i = 0u; i < group->MemberCount; ++i) {
        const PduIdType id = Com_IpduGroupMembers[group->FirstRef + i];
        Com_RxDeadlineType *timer = &Com_RxDeadlines[id];
        if (!enabled) {
            --timer->Owners;
            continue;
        }
        /* Only the first owner starts a new interval (SWS_Com_00772,
         * SWS_Com_00224, SWS_Com_00486). A disabled timer is never ticked. */
        ++timer->Owners;
        if (timer->Owners == 1u) {
            timer->Remaining = timer->First;
            timer->Received = FALSE;
            const Com_IPduConfigType *ipdu = &Com_RxIPdus[id].Layout;
            for (uint32 j = 0u; j < ipdu->SignalCount; ++j) {
                const Com_SignalIdType signal =
                    Com_RxSignalRefs[ipdu->FirstRef + j];
                const Com_RxPolicyType *policy = &Com_RxPolicies[signal];
                if (policy->HasUpdateBit && policy->TimeoutTicks != 0u) {
                    Com_SignalTicks[signal] = policy->FirstTimeoutTicks;
                }
            }
        }
    }
}

/* A short frame can contain all data bits but omit the update bit.
 * Treat that case as updated (SWS_Com_00794, SWS_Com_00802). */
static boolean Com_IsUpdated(const Com_RxPolicyType *policy,
                             const PduInfoType *pdu)
{
    const uint32 bit = policy->UpdateBitPosition;
    return !policy->HasUpdateBit || bit / 8u >= pdu->SduLength ||
           (pdu->SduDataPtr[bit / 8u] & (1u << (bit % 8u))) != 0u;
}
#endif /* COM_RX_DM == STD_ON */

/* Reset the sampling phase on every activation. Reinitialize the last
 * passing value only when data is reset (SWS_Com_00787, SWS_Com_00222). */
static void Com_StartRxSignal(Com_SignalIdType id, boolean initialize)
{
    if (initialize) {
        Com_RxSignals[id] = Com_RxSignalConfigs[id].InitialValue;
    }
#if COM_RX_FILTER == STD_ON
    const Com_FilterAlgorithmType algorithm = Com_RxFilters[id].Algorithm;
    if (algorithm == COM_FILTER_ONE_EVERY_N) {
        Com_FilterState[id].Occurrence = 0u;
    } else if (initialize &&
               algorithm == COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD) {
        Com_FilterState[id].Change.OldValue = Com_RxSignals[id];
        Com_FilterState[id].Change.TimedOut = FALSE;
    }
#endif /* COM_RX_FILTER == STD_ON */
}

boolean Com_InitRx(void)
{
    boolean assignedSignals[COM_RX_SIGNAL_COUNT] = { FALSE };
    if (Com_RxIPduCount != COM_RX_IPDU_COUNT ||
        Com_RxSignalCount != COM_RX_SIGNAL_COUNT) {
        return FALSE;
    }
    for (uint32 i = 0u; i < Com_RxIPduCount; ++i) {
        if (!Com_ValidateRxIPdu(&Com_RxIPdus[i], COM_MAX_IPDU_LENGTH,
                                assignedSignals)) {
            return FALSE;
        }
#if COM_IPDU_GROUP_COUNT > 0u
        const Com_IPduConfigType *layout = &Com_RxIPdus[i].Layout;
        for (uint32 j = 0u; j < layout->SignalCount; ++j) {
            Com_RxOwners[Com_RxSignalRefs[layout->FirstRef + j]] = (PduIdType)i;
        }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    }

    /* Do not expose any values until every signal has an owner. */
    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        if (!assignedSignals[id]) {
            return FALSE;
        }
        Com_StartRxSignal((Com_SignalIdType)id, TRUE);
        Com_Deferred[id] = (Com_DeferredSignalType){ 0 };
    }
#if COM_RX_DM == STD_ON
    Com_InitRxDM();
#endif /* COM_RX_DM == STD_ON */
    return TRUE;
}

#if COM_IPDU_GROUP_COUNT > 0u
void Com_SetRxGroupMember(PduIdType id, boolean start, boolean initialize)
{
    if (start) {
        ++Com_RxActiveGroups[id];
        if (Com_RxActiveGroups[id] != 1u) {
            return;
        }
    } else {
        --Com_RxActiveGroups[id];
        if (Com_RxActiveGroups[id] != 0u) {
            return;
        }
    }

    const Com_IPduConfigType *ipdu = &Com_RxIPdus[id].Layout;
    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType signal = Com_RxSignalRefs[ipdu->FirstRef + i];
        if (start) {
            Com_StartRxSignal(signal, initialize);
        } else {
            /* The final stop revokes unpublished data (SWS_Com_00684). */
            Com_Deferred[signal] = (Com_DeferredSignalType){ 0 };
        }
    }
}
#endif /* COM_IPDU_GROUP_COUNT > 0u */

#if COM_RX_ACK_CALLBACK_COUNT > 0u
static void Com_NotifyRxAck(Com_SignalIdType id, uint32 count)
{
    const Com_RxAckConfigType *ack = &Com_RxAcks[id];
    if (ack->Notify) {
        for (uint32 i = 0u; i < count; ++i) {
            Com_RxAckCallbacks[ack->CallbackIndex](ack->Handle);
        }
    }
}
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */

/* Opaque data keeps its byte sequence. Other floats use the integer
 * mapping of the same width (SWS_Com_00810). */
static Com_SignalValueType Com_UnpackSignal(const Com_SignalConfigType *signal,
                                            const uint8 *data)
{
    if (signal->Endianness == COM_OPAQUE) {
        return Com_LoadFloatBits(signal->Type, &data[signal->BitPosition / 8u]);
    }
    uint64 bits = 0u;

    for (uint32 bit = 0u; bit < signal->BitSize; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint64 source = data[position / 8u];
        const uint32 shift = signal->Endianness == COM_BIG_ENDIAN
                                 ? signal->BitSize - 1u - bit
                                 : bit;

        bits |= ((source >> (position % 8u)) & 1u) << shift;
    }
    /* Extend the network field before invalidation and filtering
     * (SWS_Com_00008, SWS_Com_00352). */
    return Com_FieldValue(signal, bits);
}

/* Compare the encoded value, including the sign of zero and NaN payloads. */
static Com_SignalValueType Com_DecodeRxSignal(Com_SignalIdType id,
                                              const uint8 *data)
{
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
    const Com_SignalValueType value = Com_UnpackSignal(signal, data);
#if COM_RX_INVALID == STD_ON
    /* REPLACE feeds the initial value to the filter (SWS_Com_00681). */
    const Com_RxInvalidConfigType *rule = &Com_RxInvalid[id];
    if (rule->Action == COM_INVALID_REPLACE && rule->InvalidValue == value) {
        return signal->InitialValue;
    }
#endif /* COM_RX_INVALID == STD_ON */
    return value;
}

#if COM_RX_INV_CALLBACK_COUNT > 0u
static void Com_NotifyRxInvalid(Com_SignalIdType id, uint32 count)
{
    const Com_RxInvalidConfigType *config = &Com_RxInvalid[id];
    for (uint32 i = 0u; i < count; ++i) {
        Com_RxInvCallbacks[config->CallbackIndex](config->Handle);
    }
}
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */

#if COM_RX_FILTER == STD_ON
/* Evaluate every eligible reception under RxSignal, including successive
 * deferred samples in one tick (SWS_Com_00302, SWS_Com_00303). */
static boolean Com_PassesRxFilter(Com_SignalIdType id,
                                  Com_SignalValueType value)
{
    const Com_RxFilterType *filter = &Com_RxFilters[id];
    Com_RxFilterStateType *state = &Com_FilterState[id];
    switch (filter->Algorithm) {
    case COM_FILTER_ALWAYS:
        return TRUE;
    case COM_FILTER_MASKED_NEW_EQUALS_X:
    case COM_FILTER_MASKED_NEW_DIFFERS_X: {
        /* Only the field bits participate, including for negative values
         * whose sign extension sets higher bits (SWS_Com_00866). */
        const uint64 mask = Com_FieldMask(&Com_RxSignalConfigs[id]);
        const uint64 masked = value & (uint64)filter->Params.Masked.Mask & mask;
        const boolean equal =
            masked == ((uint64)filter->Params.Masked.X & mask);
        return filter->Algorithm == COM_FILTER_MASKED_NEW_EQUALS_X ? equal
                                                                   : !equal;
    }
    case COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD: {
        const uint64 changed = (value ^ state->Change.OldValue) &
                               Com_FieldMask(&Com_RxSignalConfigs[id]);
        if (!state->Change.TimedOut &&
            (changed & (uint64)filter->Params.Masked.Mask) == 0u) {
            return FALSE;
        }
        state->Change.OldValue = value;
        state->Change.TimedOut = FALSE;
        return TRUE;
    }
    case COM_FILTER_NEW_IS_WITHIN:
    case COM_FILTER_NEW_IS_OUTSIDE: {
        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        const uint64 key = Com_FilterOrderKey(signal, value);
        const boolean within =
            Com_FilterOrderKey(signal, (uint64)filter->Params.Range.Min) <=
                key &&
            key <= Com_FilterOrderKey(signal, (uint64)filter->Params.Range.Max);
        return filter->Algorithm == COM_FILTER_NEW_IS_WITHIN ? within : !within;
    }
    case COM_FILTER_ONE_EVERY_N: {
        /* Compare before incrementing, so offset zero passes the first
         * reception. Reset before the counter can wrap (SWS_Com_00231). */
        if (state->Occurrence == filter->Params.EveryN.Period) {
            state->Occurrence = 0u;
        }
        const boolean pass = state->Occurrence == filter->Params.EveryN.Offset;
        ++state->Occurrence;
        return pass;
    }
    case COM_FILTER_NEVER:
    default:
        return FALSE;
    }
}
#endif /* COM_RX_FILTER == STD_ON */

static void Com_StageRxSignal(Com_SignalIdType id, Com_SignalValueType value)
{
    Com_DeferredSignalType *sample = &Com_Deferred[id];
    sample->Value = value;
#if COM_RX_ACK_CALLBACK_COUNT > 0u
    /* Count each successful reception of the signal (SWS_Com_00883). */
    if (sample->Pending < UINT32_MAX) {
        ++sample->Pending;
    }
#else
    sample->Pending = TRUE;
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
}

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_REPORT(COM_SID_RX_INDICATION, COM_E_UNINIT);
        return;
    }
    if (RxPduId >= Com_RxIPduCount) {
        COM_REPORT(COM_SID_RX_INDICATION, COM_E_PARAM);
        return;
    }
    if (PduInfoPtr == NULL_PTR || PduInfoPtr->SduDataPtr == NULL_PTR) {
        COM_REPORT(COM_SID_RX_INDICATION, COM_E_PARAM_POINTER);
        return;
    }

    const Com_RxIPduConfigType *config = &Com_RxIPdus[RxPduId];
    const boolean deferred = config->SignalProcessing == COM_DEFERRED;
    const Com_IPduConfigType *ipdu = &config->Layout;

#if COM_RX_DM == STD_ON
    SchM_Enter_Com_RxSignal();
    if (Com_RxActiveGroups[RxPduId] == 0u) {
        SchM_Exit_Com_RxSignal();
        return;
    }
    Com_RxDeadlineType *timer = &Com_RxDeadlines[RxPduId];
    /* Reload before checking field length, update bits or values
     * (SWS_Com_00715, SWS_Com_00396). */
    if (timer->Owners != 0u) {
        timer->Remaining = timer->Period;
        timer->Received = TRUE;
    }
    SchM_Exit_Com_RxSignal();
#endif /* COM_RX_DM == STD_ON */
    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + i];
        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        /* All packing orders advance by increasing byte address.
         * Skip incomplete signals independently (SWS_Com_00574). */
        const uint32 lastBit = Com_BitPosition(signal, signal->BitSize - 1u);
        if (lastBit / 8u >= PduInfoPtr->SduLength) {
            continue;
        }
#if COM_RX_DM == STD_ON
        const Com_RxPolicyType *policy = &Com_RxPolicies[id];
        if (!Com_IsUpdated(policy, PduInfoPtr)) {
            continue;
        }
#endif /* COM_RX_DM == STD_ON */
        const Com_SignalValueType value =
            Com_DecodeRxSignal(id, PduInfoPtr->SduDataPtr);
#if COM_RX_INV_CALLBACK_COUNT > 0u
        const Com_RxInvalidConfigType *rule = &Com_RxInvalid[id];
        const boolean invalid =
            rule->Action == COM_INVALID_NOTIFY && value == rule->InvalidValue;
#else
        const boolean invalid = FALSE;
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
        SchM_Enter_Com_RxSignal();
#if COM_IPDU_GROUP_COUNT > 0u
        if (Com_RxActiveGroups[RxPduId] == 0u) {
            SchM_Exit_Com_RxSignal();
            return;
        }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
#if COM_RX_FILTER == STD_ON
        /* NOTIFY skips the filter. A miss preserves both the independent
         * deadline and any queued sample (SWS_Com_00680, SWS_Com_00396). */
        if (!invalid && !Com_PassesRxFilter(id, value)) {
            SchM_Exit_Com_RxSignal();
            continue;
        }
#endif /* COM_RX_FILTER == STD_ON */
#if COM_RX_DM == STD_ON
        const boolean active =
            timer->Owners != 0u && policy->TimeoutTicks != 0u;
        if (active && policy->HasUpdateBit) {
            Com_SignalTicks[id] = policy->TimeoutTicks;
        }
#endif /* COM_RX_DM == STD_ON */
        if (!invalid) {
            if (deferred) {
                Com_StageRxSignal(id, value);
            } else {
                Com_RxSignals[id] = value;
            }
        }
#if COM_RX_INV_CALLBACK_COUNT > 0u
        if (deferred && invalid && Com_Deferred[id].Invalid < UINT32_MAX) {
            ++Com_Deferred[id].Invalid;
        }
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
        SchM_Exit_Com_RxSignal();
#if COM_RX_INV_CALLBACK_COUNT > 0u
        if (!deferred && invalid) {
            Com_NotifyRxInvalid(id, 1u);
        }
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
#if COM_RX_ACK_CALLBACK_COUNT > 0u
        if (!deferred && !invalid) {
            Com_NotifyRxAck(id, 1u);
        }
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
#if COM_RX_TIMEOUT_DEM == STD_ON
        if (active && policy->TimeoutEvent != 0u) {
            (void)Dem_SetEventStatus(policy->TimeoutEvent,
                                     DEM_EVENT_STATUS_PREPASSED);
        }
#endif /* COM_RX_TIMEOUT_DEM == STD_ON */
    }
}

uint8 Com_ReceiveSignal(Com_SignalIdType SignalId, void *SignalDataPtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_REPORT(COM_SID_RECEIVE_SIGNAL, COM_E_UNINIT);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    if (SignalId >= COM_RX_SIGNAL_COUNT) {
        COM_REPORT(COM_SID_RECEIVE_SIGNAL, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    if (SignalDataPtr == NULL_PTR) {
        COM_REPORT(COM_SID_RECEIVE_SIGNAL, COM_E_PARAM_POINTER);
        return COM_SERVICE_NOT_AVAILABLE;
    }

    SchM_Enter_Com_RxSignal();
    const Com_SignalValueType value = Com_RxSignals[SignalId];
#if COM_IPDU_GROUP_COUNT > 0u
    const boolean active = Com_RxActiveGroups[Com_RxOwners[SignalId]] != 0u;
#else
    const boolean active = TRUE;
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    SchM_Exit_Com_RxSignal();

    switch (Com_RxSignalConfigs[SignalId].Type) {
    case COM_FLOAT32:
    case COM_FLOAT64:
        Com_StoreFloatBits(Com_RxSignalConfigs[SignalId].Type, value,
                           SignalDataPtr);
        break;
    case COM_BOOLEAN:
        *(boolean *)SignalDataPtr = value != 0u;
        break;
    case COM_UINT8:
        *(uint8 *)SignalDataPtr = (uint8)value;
        break;
    case COM_UINT16:
        *(uint16 *)SignalDataPtr = (uint16)value;
        break;
    case COM_UINT32:
        *(uint32 *)SignalDataPtr = (uint32)value;
        break;
    case COM_UINT64:
        *(uint64 *)SignalDataPtr = value;
        break;
    case COM_SINT64:
        *(sint64 *)SignalDataPtr = Com_SignedValue(value);
        break;
    case COM_SINT32:
        *(sint32 *)SignalDataPtr = (sint32)Com_SignedValue(value);
        break;
    case COM_SINT8:
        *(sint8 *)SignalDataPtr = (sint8)Com_SignedValue(value);
        break;
    case COM_SINT16:
        *(sint16 *)SignalDataPtr = (sint16)Com_SignedValue(value);
        break;
    default:
        return COM_SERVICE_NOT_AVAILABLE;
    }
    /* Stopped reads still supply the last or initial data (Table 7.3). */
    return active ? E_OK : COM_SERVICE_NOT_AVAILABLE;
}

#if COM_RX_DM == STD_ON
/* Zero waits for reception. Expiry restarts the periodic interval even
 * when no frame arrives (SWS_Com_00716, SWS_Com_00889). */
static boolean Com_TickDeadline(uint32 *remaining, uint32 period)
{
    if (*remaining == 0u) {
        return FALSE;
    }
    --*remaining;
    if (*remaining != 0u) {
        return FALSE;
    }
    *remaining = period;
    return TRUE;
}

static void Com_ApplyTimeout(Com_SignalIdType id)
{
#if COM_RX_FILTER == STD_ON
    /* The next eligible value passes even if unchanged (SWS_Com_00793). */
    if (Com_RxFilters[id].Algorithm ==
        COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD) {
        Com_FilterState[id].Change.TimedOut = TRUE;
    }
#endif /* COM_RX_FILTER == STD_ON */
    const Com_RxPolicyType *policy = &Com_RxPolicies[id];
    if (policy->Action == COM_RX_REPLACE) {
        Com_RxSignals[id] = Com_RxSignalConfigs[id].InitialValue;
    } else if (policy->Action == COM_RX_SUBSTITUTE) {
        Com_RxSignals[id] = policy->SubstituteValue;
    }
}

#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON
static void Com_NotifyRxTimeout(Com_SignalIdType id)
{
    const Com_RxPolicyType *policy = &Com_RxPolicies[id];
#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u
    if (policy->Notify) {
        Com_RxTimeoutCallbacks[policy->CallbackIndex](policy->Handle);
    }
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u */
#if COM_RX_TIMEOUT_DEM == STD_ON
    if (policy->TimeoutEvent != 0u) {
        (void)Dem_SetEventStatus(policy->TimeoutEvent,
                                 DEM_EVENT_STATUS_PREFAILED);
    }
#endif /* COM_RX_TIMEOUT_DEM == STD_ON */
}
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON */
#endif /* COM_RX_DM == STD_ON */

/* Commit a tick before invoking users. An indication from a callback
 * belongs to the next tick (SWS_Com_00301). */
static void Com_PublishDeferredRx(void)
{
#if COM_RX_ACK_CALLBACK_COUNT > 0u
    static uint32 acknowledgements[COM_RX_SIGNAL_COUNT];
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
#if COM_RX_INV_CALLBACK_COUNT > 0u
    static uint32 invalid[COM_RX_SIGNAL_COUNT];
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
    SchM_Enter_Com_RxSignal();
    for (uint32 id = 0u; id < COM_RX_SIGNAL_COUNT; ++id) {
        Com_DeferredSignalType *sample = &Com_Deferred[id];
#if COM_RX_ACK_CALLBACK_COUNT > 0u
        acknowledgements[id] = sample->Pending;
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
#if COM_RX_INV_CALLBACK_COUNT > 0u
        invalid[id] = sample->Invalid;
        sample->Invalid = 0u;
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
        if (sample->Pending != 0u) {
            Com_RxSignals[id] = sample->Value;
            sample->Pending = 0u;
        }
    }
    SchM_Exit_Com_RxSignal();
#if COM_RX_ACK_CALLBACK_COUNT > 0u || COM_RX_INV_CALLBACK_COUNT > 0u
    for (uint32 id = 0u; id < COM_RX_SIGNAL_COUNT; ++id) {
#if COM_RX_ACK_CALLBACK_COUNT > 0u
        if (acknowledgements[id] != 0u) {
            Com_NotifyRxAck((Com_SignalIdType)id, acknowledgements[id]);
        }
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u */
#if COM_RX_INV_CALLBACK_COUNT > 0u
        if (invalid[id] != 0u) {
            Com_NotifyRxInvalid((Com_SignalIdType)id, invalid[id]);
        }
#endif /* COM_RX_INV_CALLBACK_COUNT > 0u */
    }
#endif /* COM_RX_ACK_CALLBACK_COUNT > 0u || COM_RX_INV_CALLBACK_COUNT > 0u */
}

void Com_MainFunctionRx_Host(void)
{
    if (Com_GetStatus() != COM_INIT) {
        return;
    }
    Com_PublishDeferredRx();
#if COM_RX_DM == STD_ON
#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON
    static Com_SignalIdType expired[COM_RX_SIGNAL_COUNT];
    uint32 count = 0u;
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON */
    SchM_Enter_Com_RxSignal();
    for (uint32 id = 0u; id < COM_RX_IPDU_COUNT; ++id) {
        Com_RxDeadlineType *timer = &Com_RxDeadlines[id];
        if (timer->Owners == 0u) {
            continue;
        }
        const boolean shared =
            Com_TickDeadline(&timer->Remaining, timer->Period);
        const Com_IPduConfigType *ipdu = &Com_RxIPdus[id].Layout;
        for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
            const Com_SignalIdType signal =
                Com_RxSignalRefs[ipdu->FirstRef + i];
            const Com_RxPolicyType *policy = &Com_RxPolicies[signal];
            if (policy->TimeoutTicks == 0u) {
                continue;
            }
            const boolean due =
                policy->HasUpdateBit
                    ? Com_TickDeadline(&Com_SignalTicks[signal],
                                       policy->TimeoutTicks)
                    : shared &&
                          (timer->Received || policy->FirstTimeoutTicks != 0u);
            if (due) {
                Com_ApplyTimeout(signal);
#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON
                expired[count++] = signal;
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON */
            }
        }
    }
    SchM_Exit_Com_RxSignal();
#if COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON
    /* Commit the whole tick before callbacks can read data or change
     * groups. For each signal notify the user before Dem (SWS_Com_00744). */
    for (uint32 i = 0u; i < count; ++i) {
        Com_NotifyRxTimeout(expired[i]);
    }
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT > 0u || COM_RX_TIMEOUT_DEM == STD_ON */
#endif /* COM_RX_DM == STD_ON */
}

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
