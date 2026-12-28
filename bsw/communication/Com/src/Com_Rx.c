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
 * @file Com_Rx.c
 * @brief Receive signals and advance shared and update-bit deadlines.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#if (COM_RX_FILTER) == STD_ON
#include "Com_Filter.h"
#endif /* (COM_RX_FILTER) == STD_ON */
#include "Com_Internal.h"
#if (COM_META_DATA_SUPPORT) == STD_ON
#include "Com_MetaData.h"
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#if (COM_RX_RETAINED_COUNT) > 0u
#include "Det.h"
#include "PduR_Com.h"
#endif /* (COM_RX_RETAINED_COUNT) > 0u */

#if (COM_RX_DM) == STD_ON
#include "Com_GroupConfig.h"
#endif /* (COM_RX_DM) == STD_ON */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
#include "Dem.h"
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */

#if (COM_RX_CALLOUT_COUNT) > 0
#include <stddef.h>
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#include <string.h>
#if ((COM_RX_ACK_CALLBACK_COUNT) > 0u) || ((COM_RX_INV_CALLBACK_COUNT) > 0u)
#include <stdint.h>
#endif /* Rx acknowledgement or invalidation callbacks */

/** @name Service IDs for signal type checks and development reports
 * @{ */
#define COM_SID_RECEIVE_SIGNAL     0x0Bu
#define COM_SID_RECEIVE_DYN_SIGNAL 0x22u
#if ((COM_DEV_ERROR_DETECT) == STD_ON) || ((COM_RX_RETAINED_COUNT) > 0u)
#define COM_SID_RX_INDICATION 0x42u
#endif /* Development reports or retained receptions */
#if (COM_RX_TP_COUNT) > 0
#define COM_SID_TP_START      0x46u
#define COM_SID_TP_COPY       0x44u
#define COM_SID_TP_INDICATION 0x45u
#endif /* (COM_RX_TP_COUNT) > 0 */
#define COM_SID_RECEIVE_SIGNAL_GROUP 0x0Eu
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
#define COM_SID_RECEIVE_SIGNAL_GROUP_ARRAY 0x24u
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
/** @} */

/* A byte budget may contain enum constants. Only an explicit switch
 * permits the preprocessor to omit array storage operations. */
#ifndef COM_RX_ARRAY_STORAGE
#define COM_RX_ARRAY_STORAGE STD_ON
#endif /* !defined(COM_RX_ARRAY_STORAGE) */
#if (COM_RX_ARRAY_STORAGE) == STD_ON
_Static_assert((COM_RX_ARRAY_STORAGE) == STD_ON,
               "Invalid COM_RX_ARRAY_STORAGE");
#elif (COM_RX_ARRAY_STORAGE) == STD_OFF
_Static_assert((COM_RX_ARRAY_STORAGE) == STD_OFF,
               "Invalid COM_RX_ARRAY_STORAGE");
_Static_assert((COM_RX_ARRAY_BYTES) == 0u,
               "Disabled Com Rx storage requires zero bytes");
#else
#error "Invalid COM_RX_ARRAY_STORAGE"
#endif /* (COM_RX_ARRAY_STORAGE) == STD_ON */

#if (COM_RX_DM) == STD_ON
/** @brief Shared deadline for the signals without an update bit. */
typedef struct
{
    uint32 Owners;    /**< Started groups with monitoring enabled. */
    uint32 First;     /**< Initial delay in ticks, zero waits for Rx. */
    uint32 Period;    /**< Ticks between deadlines, zero disables. */
    uint32 Remaining; /**< Ticks to expiry, zero when idle. */
    boolean Received; /**< Permit zero-first signals after reception. */
} Com_RxDeadlineType;
#endif /* (COM_RX_DM) == STD_ON */

/* Deadline monitoring also requires a group. */
#define COM_RX_ADMISSION \
    (((COM_IPDU_GROUP_COUNT) > 0u) || ((COM_RX_CALLOUT_COUNT) > 0))

/* Record callbacks and Dem work in reference order. Each indication owns
 * only its I-PDU's signals. Reentry requires a different I-PDU. */
#define COM_RX_BATCH (COM_HAS_RX_METADATA || ((COM_RX_TP_COUNT) > 0))
#define COM_RX_HAS_NOTICES \
    (((COM_RX_ACK_CALLBACK_COUNT) > 0u) || \
     ((COM_RX_INV_CALLBACK_COUNT) > 0u) || ((COM_RX_TIMEOUT_DEM) == STD_ON))
#if COM_RX_HAS_NOTICES
typedef struct
{
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
    boolean Ack; /**< Immediate accepted value. */
#endif           /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    boolean Invalid; /**< Immediate NOTIFY action. */
#endif               /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    boolean Prepassed; /**< Reception while deadline monitoring was active. */
#endif                 /* (COM_RX_TIMEOUT_DEM) == STD_ON */
} Com_RxNoticeType;
#endif /* COM_RX_HAS_NOTICES */

/* Array storage belongs to Com. A deferred array keeps its unpublished
 * bytes directly after the published value. */
typedef struct
{
    Com_SignalValueType Scalar; /**< Published scalar bits. */
    struct
    {
        uint32 Offset; /**< First byte in Com_RxArrays. */
        uint32 Length; /**< Published array size in bytes. */
    } Array;           /**< Location and size of the published array. */
} Com_RxStorageType;

/* Bytes are borrowed only during the indication. Scalar filters use
 * Scalar, while array filters never inspect the value. */
typedef struct
{
    Com_SignalValueType Scalar; /**< Decoded bits for scalar filters. */
    Com_ArrayValueType Array;   /**< Borrowed bytes of this sample. */
} Com_RxSampleType;

/* Decide every sample on arrival. Only accepted values await publication. */
typedef struct
{
    Com_SignalValueType Scalar; /**< Scalar bits awaiting publication. */
    uint32 LengthBytes;         /**< Array bytes awaiting publication. */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
    uint32 Pending; /**< One acknowledgement per successful reception. */
#else
    boolean Pending; /**< A valid sample awaits publication. */
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    uint32 Invalid; /**< NOTIFY never supersedes a pending valid sample. */
#endif              /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
} Com_DeferredSignalType;

#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
/** @brief Rx group images cover validated fields without growing Tx frames. */
typedef struct
{
#if (COM_RX_TP_COUNT) > 0
    uint8 Data[((COM_RX_TP_MAX_LENGTH) > COM_MAX_IPDU_LENGTH)
                   ? (COM_RX_TP_MAX_LENGTH)
                   : COM_MAX_IPDU_LENGTH]; /**< NORMAL or TP wire bytes. */
#else
    uint8 Data[COM_MAX_IPDU_LENGTH]; /**< Wire bytes up to the CAN FD limit. */
#endif                    /* (COM_RX_TP_COUNT) > 0 */
    PduLengthType Length; /**< End of a dynamic member in bytes. */
} Com_RxImageType;
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */

#if (COM_RX_TP_COUNT) > 0
/** @brief A finishing session owns its bytes across the unlocked hook. */
typedef enum
{
    COM_TP_IDLE,
    COM_TP_RECEIVING,
    COM_TP_FINISHING,
#if (COM_IPDU_GROUP_COUNT) > 0u
    COM_TP_CANCELLED
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
} Com_TpRxPhaseType;

/** @brief One slot per TP receive I-PDU, protected by RxSignal. */
typedef struct
{
    PduLengthType Offset;    /**< First byte in the reassembly pool. */
    PduLengthType Expected;  /**< Declared SDU bytes, zero if unknown. */
    PduLengthType Received;  /**< Bytes committed by successful copies. */
    Com_TpRxPhaseType Phase; /**< Idle after init, abort or completion. */
#if COM_HAS_RX_METADATA
    Com_MetaDataValueType Address; /**< SDU address saved at start. */
#endif                             /* COM_HAS_RX_METADATA */
} Com_TpRxSessionType;
#endif /* (COM_RX_TP_COUNT) > 0 */

#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
/** @brief Last I-PDU indication, independent of accepted signal samples. */
typedef struct
{
    Com_MetaDataValueType Value; /**< Frame ID or SDU address at indication. */
    uint32 Target; /**< One-based publication slot, zero when idle. */
} Com_DeferredIdType;
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */

#if (COM_RX_RETAINED_COUNT) > 0u
#if !defined(PDUR_COM_RELEASE_RX_BUFFER) || \
    ((PDUR_COM_RELEASE_RX_BUFFER) != STD_ON)
#error "Retained reception requires PduR_ComReleaseRxBuffer"
#else
_Static_assert((PDUR_COM_RELEASE_RX_BUFFER) == STD_ON,
               "Retained reception requires PduR_ComReleaseRxBuffer");
#endif /* PduR release binding */

/**
 * @brief One aligned destination per retained IF route.
 * @see SWS_BSW_00265
 */
typedef struct
{
    _Alignas(8) uint8 Data[COM_MAX_IPDU_LENGTH + 7u]; /**< SDU and slack. */
    PduLengthType Received;  /**< Wire length, including any surplus bytes. */
    Com_CopyPhaseType Phase; /**< RxSignal protects ownership and final stop. */
#if (COM_RX_DM) == STD_ON
    boolean SharedExpired;    /**< Shared deadline elapsed since admission. */
    boolean ZeroFirstExpired; /**< Expiry also covered zero-first fields. */
#endif                        /* (COM_RX_DM) == STD_ON */
    boolean FinishInline; /**< Stage or acknowledge within the indication. */
    boolean Releasing;    /**< PduR release in progress on this handle. */
    boolean ReturnDue;    /**< Next source finished inside that release. */
} Com_RxCopyType;
#endif /* (COM_RX_RETAINED_COUNT) > 0u */

#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if (COM_RX_TP_COUNT) > 0
/* Com_InitRx assigns disjoint slices before enabling service access.
 * Only the received prefix can be published. No borrowed pointer survives. */
static Com_TpRxSessionType Com_TpSessions[COM_RX_TP_COUNT];
static uint8 Com_TpBytes[COM_RX_TP_BYTES];
#endif /* (COM_RX_TP_COUNT) > 0 */
#if (COM_RX_RETAINED_COUNT) > 0u
static Com_RxCopyType Com_RxCopies[COM_RX_RETAINED_COUNT];
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
static Com_RxStorageType Com_RxSignals[COM_RX_SIGNAL_COUNT];
/* One byte outside the validated budget keeps the C array valid even
 * for an ECU with zero capacity and empty fixed arrays. */
static uint8 Com_RxArrays[(COM_RX_ARRAY_BYTES) + 1u];
static Com_DeferredSignalType Com_DeferredSamples[COM_RX_SIGNAL_COUNT];
#if COM_RX_BATCH && COM_RX_HAS_NOTICES
/* MISRA C:2025 R8.9 deviation. File scope permits section mapping
 * outside Com_PublishRxIPdu (SWS_MemMap_00023). Each batched indication
 * clears its lead entries before checking the fields and dispatches them
 * after leaving RxSignal. The cyclic task never uses this table. */
static Com_RxNoticeType Com_RxNotices[COM_RX_SIGNAL_COUNT];
#endif /* COM_RX_BATCH && COM_RX_HAS_NOTICES */

#if COM_HAS_RX_METADATA
/* RxSignal protects the published, pending and shadow IDs with their data.
 * Initialization resets all three before enabling any reader. */
static Com_MetaDataValueType Com_RxIds[COM_RX_METADATA_COUNT];
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
static Com_DeferredIdType Com_PendingIds[COM_RX_METADATA_DEFERRED_COUNT];
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
static Com_MetaDataValueType Com_ShadowIds[COM_RX_METADATA_SHADOW_COUNT];
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
#endif /* COM_HAS_RX_METADATA */

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static uint16 Com_RxGroupOf[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */

#if (COM_RX_SHADOW_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static Com_RxImageType Com_RxShadows[COM_RX_SHADOW_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_RX_SHADOW_COUNT) > 0u */

#if (COM_RX_FILTER) == STD_ON
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static Com_FilterStateType Com_FilterState[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_RX_FILTER) == STD_ON */

/* Both stopped reads and metadata checks need the signal's parent. */
#define COM_RX_NEEDS_OWNERS \
    (((COM_IPDU_GROUP_COUNT) > 0u) || COM_HAS_RX_METADATA)
#if COM_RX_NEEDS_OWNERS
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static PduIdType Com_RxOwners[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* COM_RX_NEEDS_OWNERS */

#if (COM_RX_DM) == STD_ON
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static boolean Com_GroupDM[COM_IPDU_GROUP_COUNT];
static Com_RxDeadlineType Com_RxDeadlines[COM_RX_IPDU_COUNT];
static uint32 Com_SignalTicks[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_RX_DM) == STD_ON */

/* MISRA C:2025 R8.9 deviation. Map the serial Rx tick's snapshots outside
 * the functions (SWS_MemMap_00023). Each publication replaces all counts
 * before callbacks. Only the current tick's expired ID prefix is read. */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static uint32 Com_RxAckCounts[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */

#if (COM_RX_INV_CALLBACK_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static uint32 Com_RxInvalidCounts[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_RX_INV_CALLBACK_COUNT) > 0u */

#if ((COM_RX_DM) == STD_ON) && (((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || \
                                ((COM_RX_TIMEOUT_DEM) == STD_ON))
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static Com_SignalIdType Com_RxExpiredIds[COM_RX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif /* Rx deadline monitoring with timeout callbacks or Dem reporting */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if (COM_RX_DM) == STD_ON
static void Com_InitRxDM(void)
{
    for (uint32 i = 0u; i < (COM_IPDU_GROUP_COUNT); ++i) {
        Com_GroupDM[i] = FALSE;
    }
    for (uint32 id = 0u; id < (COM_RX_IPDU_COUNT); ++id) {
        const Com_IPduConfigType *ipdu = &Com_RxIPdus[id].Layout;
        Com_RxDeadlineType *timer = &Com_RxDeadlines[id];
        *timer = (Com_RxDeadlineType){ 0 };
        /* Both minima exclude disabled and independently timed signals
         * (SWS_Com_00333, SWS_Com_00291). */
        for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
            const Com_SignalIdType signal =
                Com_RxSignalRefs[ipdu->FirstRef + i];
            const Com_RxPolicyType *policy = &Com_RxPolicies[signal];
            if (!policy->HasUpdateBit && (policy->TimeoutTicks != 0u)) {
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
                if (policy->HasUpdateBit && (policy->TimeoutTicks != 0u)) {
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
    return !policy->HasUpdateBit || ((bit / 8u) >= pdu->SduLength) ||
           ((pdu->SduDataPtr[bit / 8u] & Com_BitMask(bit)) != 0u);
}
#endif /* (COM_RX_DM) == STD_ON */

/* Omitted fixed values default to zeros, dynamic values to length zero. */
static void Com_SetRxValue(uint32 id, Com_SignalValueType scalar,
                           Com_ArrayValueType value)
{
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
    Com_RxStorageType *dest = &Com_RxSignals[id];
    if (signal->Array == NULL_PTR) {
        dest->Scalar = scalar;
    } else {
        dest->Array.Length = (signal->Type == COM_UINT8_DYN)
                                 ? value.Length
                                 : signal->Array->Length;
        Com_CopyArray(&Com_RxArrays[dest->Array.Offset], value.Data,
                      dest->Array.Length);
    }
}

/* Use the same defaults for initialization, invalid data and timeouts. */
static Com_RxSampleType Com_ConfiguredRxValue(Com_SignalIdType id,
                                              boolean substitute)
{
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
    Com_RxSampleType value = { .Scalar = signal->InitialValue };
#if (COM_RX_DM) == STD_ON
    if (substitute) {
        value.Scalar = Com_RxPolicies[id].SubstituteValue;
    }
#else
    (void)substitute;
#endif /* (COM_RX_DM) == STD_ON */
    const Com_ArrayConfigType *array = signal->Array;
    if (array != NULL_PTR) {
#if (COM_RX_DM) == STD_ON
        value.Array = substitute ? array->Substitute : array->Initial;
#else
        value.Array = array->Initial;
#endif /* (COM_RX_DM) == STD_ON */
        if (signal->Type == COM_UINT8_N) {
            value.Array.Length = array->Length;
        }
    }
    return value;
}

#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
static const Com_SignalGroupConfigType *Com_RxArrayGroup(uint32 id)
{
    const uint16 index = Com_RxGroupOf[id];
    return (index > (COM_RX_SHADOW_COUNT)) ? &Com_RxSignalGroups[index - 1u]
                                           : NULL_PTR;
}

/* Only the first reference owns storage. The pending copy follows the
 * published bytes for DEFERRED I-PDUs (SWS_Com_00842, SWS_Com_00849). */
static uint8 *Com_RxGroupData(const Com_SignalGroupConfigType *group,
                              boolean pending)
{
    const Com_SignalIdType first = Com_RxSignalRefs[group->FirstRef];
    const uint32 offset = Com_RxSignals[first].Array.Offset;
    return &Com_RxArrays[pending ? (offset + group->ArrayLength) : offset];
}

/* Build configured values in wire order. Initialize gaps to zero only
 * when replacing the entire image (SWS_Com_00850). */
static void Com_LoadRxGroup(const Com_SignalGroupConfigType *group, uint8 *dest,
                            boolean substitute)
{
    Com_RxImageType image = { 0 };
    for (uint32 i = 0u; i < group->SignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[group->FirstRef + i];
        const Com_RxSampleType value = Com_ConfiguredRxValue(id, substitute);
        Com_WritePackedField(image.Data, &image.Length,
                             &Com_RxSignalConfigs[id], value.Scalar,
                             value.Array);
    }
    (void)memcpy(dest, &image.Data[group->ArrayStart], group->ArrayLength);
}
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */

static void Com_ResetRxValue(Com_SignalIdType id, boolean substitute)
{
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
    const Com_SignalGroupConfigType *group = Com_RxArrayGroup(id);
    if (group != NULL_PTR) {
        if (id == Com_RxSignalRefs[group->FirstRef]) {
            Com_LoadRxGroup(group, Com_RxGroupData(group, FALSE), substitute);
        }
        return;
    }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
    const Com_RxSampleType value = Com_ConfiguredRxValue(id, substitute);
    Com_SetRxValue(id, value.Scalar, value.Array);
}

#if (COM_RX_SHADOW_COUNT) > 0u
/* Copy the published value, never the pending or borrowed bytes. */
static void Com_SnapshotMember(Com_RxImageType *shadow, Com_SignalIdType id)
{
    const Com_RxStorageType *source = &Com_RxSignals[id];
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
    if (signal->Array == NULL_PTR) {
        Com_PackSignal(signal, source->Scalar, shadow->Data);
    } else {
        const Com_ArrayValueType array = { &Com_RxArrays[source->Array.Offset],
                                           source->Array.Length };
        Com_WritePackedField(shadow->Data, &shadow->Length, signal, 0u, array);
    }
}
#endif /* (COM_RX_SHADOW_COUNT) > 0u */

/* Only called for the first reference of a group or a standalone field. */
static uint32 Com_RxMemberCount(Com_SignalIdType id)
{
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
    const uint16 group = Com_RxGroupOf[id];
    if (group != 0u) {
        return Com_RxSignalGroups[group - 1u].SignalCount;
    }
#else
    (void)id;
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
    return 1u;
}

#if (COM_RX_METADATA_SHADOW_COUNT) > 0
/* Called during initialization or under RxSignal. The validated map
 * reserves a snapshot only for groups with a metadata-bearing owner. */
static void Com_SnapshotRxId(uint32 groupId, Com_SignalIdType member)
{
    const uint16 slot = Com_RxShadowSlots[groupId];
    if (slot != 0u) {
        const Com_RxIPduConfigType *owner = &Com_RxIPdus[Com_RxOwners[member]];
        Com_ShadowIds[slot - 1u] = Com_RxIds[owner->MetaData->Slot];
    }
}
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */

/* Reset the sampling phase on every activation. Reinitialize the last
 * passing value only when data is reset (SWS_Com_00787, SWS_Com_00222). */
static void Com_StartRxSignal(Com_SignalIdType id, boolean initialize)
{
#if (COM_RX_FILTER) == STD_ON
    const Com_FilterAlgorithmType algorithm = Com_RxFilters[id].Algorithm;
    if (algorithm == COM_FILTER_ONE_EVERY_N) {
        Com_FilterState[id].Occurrence = 0u;
    }
#endif /* (COM_RX_FILTER) == STD_ON */
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (!initialize) {
        return;
    }
#else
    (void)initialize;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    Com_ResetRxValue(id, FALSE);
#if (COM_RX_SHADOW_COUNT) > 0u
    const uint32 group = Com_RxGroupOf[id];
    if ((group != 0u) && (group <= (COM_RX_SHADOW_COUNT))) {
        Com_SnapshotMember(&Com_RxShadows[group - 1u], id);
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
        Com_SnapshotRxId(group - 1u, id);
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
    }
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
#if (COM_RX_FILTER) == STD_ON
    if (algorithm == COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD) {
        Com_FilterState[id].OldValue = Com_RxSignalConfigs[id].InitialValue;
        Com_FilterState[id].TimedOut = FALSE;
    }
#endif /* (COM_RX_FILTER) == STD_ON */
}

#if COM_HAS_RX_METADATA
/* Initialization and the last stop discard unpublished IDs. Only an
 * initializing start restores the default (SWS_Com_00893). */
static void Com_ResetRxId(const Com_RxIPduConfigType *config,
                          boolean initialize)
{
    const Com_MetaDataConfigType *item = config->MetaData;
    if (initialize && (item != NULL_PTR)) {
        Com_RxIds[item->Slot] = *item->DefaultValue;
    }
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
    if (config->DeferredSlot != 0u) {
        Com_PendingIds[config->DeferredSlot - 1u].Target = 0u;
    }
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */
}
#endif /* COM_HAS_RX_METADATA */

boolean Com_InitRx(void)
{
    Com_RxLayoutStateType state = { 0 };
#if (COM_RX_RETAINED_COUNT) > 0u
    uint32 retained = 0u;
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_RX_TP_COUNT) > 0
    /* Reuse the idle pool as validation scratch before any starts. */
    uint32 slots = 0u;
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
    uint8 members[COM_RX_TP_MAX_LENGTH];
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
    Com_LayoutCheckType check = {
        .Occupied = Com_TpBytes,
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
        .Members = members,
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
        .MaskBytes = COM_RX_TP_MAX_LENGTH,
        .TpCapacity = sizeof(Com_TpBytes),
    };
#endif /* (COM_RX_TP_COUNT) > 0 */
#if (COM_RX_CALLOUT_COUNT) > 0
    /* Only the final application links these bindings. */
    for (uint32 slot = 0u; slot < (COM_RX_CALLOUT_COUNT); ++slot) {
        if (Com_RxIpduCallouts[slot] == NULL) {
            return FALSE;
        }
    }
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
    if ((Com_RxIPduCount != (COM_RX_IPDU_COUNT)) ||
        (Com_RxSignalCount != (COM_RX_SIGNAL_COUNT))) {
        return FALSE;
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (!Com_ValidateRxMetaData(Com_RxIPdus)) {
        return FALSE;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    for (uint32 i = 0u; i < Com_RxIPduCount; ++i) {
#if (COM_RX_RETAINED_COUNT) > 0u
        if (Com_RxIPdus[i].Retention.Slot != 0u) {
            ++retained;
            if (Com_RxIPdus[i].Retention.Slot != retained) {
                return FALSE;
            }
        }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_RX_ARRAY_STORAGE) == STD_ON
        uint32 offset = state.ArrayBytes;
#endif /* (COM_RX_ARRAY_STORAGE) == STD_ON */
#if COM_HAS_RX_METADATA
        Com_ResetRxId(&Com_RxIPdus[i], TRUE);
#endif /* COM_HAS_RX_METADATA */
#if (COM_RX_TP_COUNT) > 0
        if (Com_RxIPdus[i].Layout.Type == COM_TP) {
            const PduLengthType start = check.TpBytes;
            if ((slots >= (COM_RX_TP_COUNT)) ||
                (Com_RxIPdus[i].TpSlot != (slots + 1u))) {
                return FALSE;
            }
            if (!Com_ValidateRxLayout(&Com_RxIPdus[i], 0u, &state, &check)) {
                return FALSE;
            }
            Com_TpSessions[slots] = (Com_TpRxSessionType){ .Offset = start };
            ++slots;
        } else
#endif /* (COM_RX_TP_COUNT) > 0 */
        {
            if (!Com_ValidateRxIPdu(&Com_RxIPdus[i], COM_MAX_IPDU_LENGTH,
                                    &state)) {
                return FALSE;
            }
        }
#if (COM_RX_RETAINED_COUNT) > 0u
        const uint32 held = Com_RxIPdus[i].Retention.Slot;
        if (held != 0u) {
            Com_RxCopies[held - 1u] = (Com_RxCopyType){
                .FinishInline = Com_RxIPdus[i].SignalProcessing == COM_DEFERRED
            };
        }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if COM_RX_NEEDS_OWNERS || ((COM_RX_ARRAY_STORAGE) == STD_ON) || \
    ((COM_RX_SIGNAL_GROUP_COUNT) > 0u) || \
    (((COM_RX_RETAINED_COUNT) > 0u) && ((COM_RX_ACK_CALLBACK_COUNT) > 0u))
        const Com_IPduConfigType *layout = &Com_RxIPdus[i].Layout;
        for (uint32 j = 0u; j < layout->SignalCount; ++j) {
            const Com_SignalIdType id = Com_RxSignalRefs[layout->FirstRef + j];
#if ((COM_RX_RETAINED_COUNT) > 0u) && ((COM_RX_ACK_CALLBACK_COUNT) > 0u)
            if ((held != 0u) && Com_RxAcks[id].Notify) {
                Com_RxCopies[held - 1u].FinishInline = TRUE;
            }
#endif /* Retention and Rx ACK */
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
            Com_RxGroupOf[id] =
                Com_GroupForRef(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT,
                                layout->FirstRef + j);
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
#if COM_RX_NEEDS_OWNERS
            Com_RxOwners[id] = (PduIdType)i;
#endif /* COM_RX_NEEDS_OWNERS */
#if (COM_RX_ARRAY_STORAGE) == STD_ON
            /* The layout pass checked the full deferred size before narrowing. */
            const uint32 bytes = (uint32)Com_RxStorageBytes(
                layout->FirstRef + j, Com_RxIPdus[i].SignalProcessing);
            if (bytes != 0u) {
                Com_RxSignals[id].Array.Offset = offset;
                offset += bytes;
            }
#endif /* (COM_RX_ARRAY_STORAGE) == STD_ON */
        }
#endif /* Rx owner map, array storage, groups or retained Rx ACK */
    }

#if (COM_RX_TP_COUNT) > 0
    if (slots != (COM_RX_TP_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_TP_COUNT) > 0 */
    /* Do not expose any values until every signal has an owner. */
    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        if (!state.Assigned[id]) {
            return FALSE;
        }
        Com_StartRxSignal((Com_SignalIdType)id, TRUE);
        Com_DeferredSamples[id] = (Com_DeferredSignalType){ 0 };
    }
#if (COM_RX_RETAINED_COUNT) > 0u
    if (retained != (COM_RX_RETAINED_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_RX_DM) == STD_ON
    Com_InitRxDM();
#endif /* (COM_RX_DM) == STD_ON */
    return TRUE;
}

#if (COM_IPDU_GROUP_COUNT) > 0u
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

#if (COM_RX_RETAINED_COUNT) > 0u
    const uint32 held = Com_RxIPdus[id].Retention.Slot;
    if (!start && (held != 0u) &&
        (Com_RxCopies[held - 1u].Phase != COM_COPY_IDLE)) {
        /* Revoke the indication even if its hook has not yet returned. */
        Com_RxCopies[held - 1u].Phase = COM_COPY_DRAINING;
    }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if COM_HAS_RX_METADATA
    Com_ResetRxId(&Com_RxIPdus[id], start && initialize);
#endif /* COM_HAS_RX_METADATA */
#if (COM_RX_TP_COUNT) > 0
    const uint16 slot = Com_RxIPdus[id].TpSlot;
    if (!start && (slot != 0u)) {
        Com_TpRxSessionType *session = &Com_TpSessions[slot - 1u];
        if (session->Phase == COM_TP_RECEIVING) {
            session->Phase = COM_TP_IDLE;
        } else if (session->Phase == COM_TP_FINISHING) {
            session->Phase = COM_TP_CANCELLED;
        } else {
            /* A cancelled hook retains its slice until it returns. */
        }
    }
#endif /* (COM_RX_TP_COUNT) > 0 */
    const Com_IPduConfigType *ipdu = &Com_RxIPdus[id].Layout;
    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType signal = Com_RxSignalRefs[ipdu->FirstRef + i];
        if (start) {
            Com_StartRxSignal(signal, initialize);
        } else {
            /* The final stop revokes unpublished data (SWS_Com_00684). */
            Com_DeferredSamples[signal] = (Com_DeferredSignalType){ 0 };
        }
    }
}
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
static void Com_NotifyRxAck(Com_SignalIdType id, uint32 count)
{
    const Com_RxAckConfigType *ack = &Com_RxAcks[id];
    if (ack->Notify) {
        for (uint32 i = 0u; i < count; ++i) {
            Com_RxAckCallbacks[ack->CallbackIndex](ack->Handle);
        }
    }
}
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */

static Com_RxSampleType Com_DecodeRxSignal(Com_SignalIdType id,
                                           const PduInfoType *pdu,
                                           boolean *invalid)
{
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
    const Com_ArrayConfigType *array = signal->Array;
    Com_RxSampleType sample = { 0 };
    if (array != NULL_PTR) {
        const uint32 start = Com_StartByte(signal);
        sample.Array.Length = (signal->Type == COM_UINT8_DYN)
                                  ? (pdu->SduLength - start)
                                  : array->Length;
        if (sample.Array.Length != 0u) {
            sample.Array.Data = &pdu->SduDataPtr[start];
        }
    } else {
        sample.Scalar = Com_UnpackSignal(signal, pdu->SduDataPtr);
    }
#if (COM_RX_INVALID) == STD_ON
    const Com_RxInvalidConfigType *rule = &Com_RxInvalid[id];
    if (rule->Action != COM_INVALID_NONE) {
        const boolean match =
            (array != NULL_PTR) ? Com_ArraysEqual(array->Invalid, sample.Array)
                                : (rule->InvalidValue == sample.Scalar);
        *invalid = *invalid || match;
    }
#else
    (void)invalid;
#endif /* (COM_RX_INVALID) == STD_ON */
    return sample;
}

#if (COM_RX_INV_CALLBACK_COUNT) > 0u
static void Com_NotifyRxInvalid(Com_SignalIdType id, uint32 count)
{
    const Com_RxInvalidConfigType *config = &Com_RxInvalid[id];
    for (uint32 i = 0u; i < count; ++i) {
        Com_RxInvCallbacks[config->CallbackIndex](config->Handle);
    }
}
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */

#if (COM_RX_FILTER) == STD_ON
/* Evaluate all members under RxSignal, even after a miss or another
 * deferred sample in this tick (SWS_Com_00302, SWS_Com_00303). */
static boolean Com_PassesRxFilters(const Com_SignalIdType *members,
                                   uint32 count, const Com_RxSampleType *values,
                                   boolean invalid)
{
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    /* NOTIFY skips filtering but refreshes the deadline (SWS_Com_00680). */
    if (invalid) {
        return TRUE;
    }
#else
    (void)invalid;
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
    boolean accepted = TRUE;
    for (uint32 i = 0u; i < count; ++i) {
        const Com_SignalIdType id = members[i];
        if (!Com_EvaluateFilter(&Com_RxSignalConfigs[id], &Com_RxFilters[id],
                                &Com_FilterState[id], values[i].Scalar,
                                FALSE)) {
            accepted = FALSE;
        }
    }
    return accepted;
}
#endif /* (COM_RX_FILTER) == STD_ON */

static void Com_MarkRxPending(Com_DeferredSignalType *sample)
{
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
    /* Count each successful reception of the signal (SWS_Com_00883). */
    if (sample->Pending < UINT32_MAX) {
        ++sample->Pending;
    }
#else
    sample->Pending = TRUE;
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
}

static void Com_StageRxSignal(Com_SignalIdType id,
                              const Com_RxSampleType *value)
{
    Com_DeferredSignalType *sample = &Com_DeferredSamples[id];
    const Com_ArrayConfigType *array = Com_RxSignalConfigs[id].Array;
    if (array == NULL_PTR) {
        sample->Scalar = value->Scalar;
    } else {
        const uint32 offset = Com_RxSignals[id].Array.Offset + array->Length;
        sample->LengthBytes = value->Array.Length;
        Com_CopyArray(&Com_RxArrays[offset], value->Array.Data,
                      value->Array.Length);
    }
    Com_MarkRxPending(sample);
}

/* SWS_Com_00574, SWS_Com_00870, SWS_Com_00758. Check the prefix
 * before subtraction. Never truncate an oversize dynamic value. */
static boolean Com_RxFieldFits(const Com_SignalConfigType *signal,
                               PduLengthType received)
{
    if (signal->Array == NULL_PTR) {
        const uint32 width = signal->BitSize;
        return (Com_BitPosition(signal, width - 1u) / 8u) < received;
    }
    const uint32 start = Com_StartByte(signal);
    if (received < start) {
        return FALSE;
    }
    const uint32 size = received - start;
    return (signal->Type == COM_UINT8_DYN) ? (size <= signal->Array->Length)
                                           : (size >= signal->Array->Length);
}

/* A group is eligible only when all members fit (SWS_Com_00575).
 * The caller owns the PDU until this indication returns. A failed TP
 * session supplies NULL_PTR to select the invalid handling below. */
static boolean Com_DecodeMembers(const Com_SignalIdType *members, uint32 count,
                                 const PduInfoType *pdu, PduLengthType received,
                                 Com_RxSampleType *values, boolean *invalid,
                                 boolean *replace)
{
    *replace = FALSE;
#if ((COM_RX_TP_COUNT) > 0) && ((COM_RX_INVALID) == STD_ON)
    if (pdu == NULL_PTR) {
        /* Failure or veto invalidates even absent fields, with no payload
         * to decode (SWS_Com_00838, SWS_Com_00839). */
        if (Com_RxInvalid[members[0]].Action == COM_INVALID_NONE) {
            return FALSE;
        }
        *invalid = TRUE;
    } else
#endif /* TP Rx and invalid actions */
    {
        for (uint32 i = 0u; i < count; ++i) {
            if (!Com_RxFieldFits(&Com_RxSignalConfigs[members[i]], received)) {
                return FALSE;
            }
        }
        *invalid = FALSE;
        for (uint32 i = 0u; i < count; ++i) {
            values[i] = Com_DecodeRxSignal(members[i], pdu, invalid);
        }
    }
#if (COM_RX_INVALID) == STD_ON
    /* One invalid member selects the action for the whole group
     * (SWS_Com_00682, SWS_Com_00683, SWS_Com_00718). */
    if (*invalid && (Com_RxInvalid[members[0]].Action == COM_INVALID_REPLACE)) {
        for (uint32 i = 0u; i < count; ++i) {
            values[i] = Com_ConfiguredRxValue(members[i], FALSE);
        }
        *invalid = FALSE;
        *replace = TRUE;
    }
#endif /* (COM_RX_INVALID) == STD_ON */
    return TRUE;
}

/* Called under RxSignal after the entire group passes validation. */
static void Com_StoreRxMembers(const Com_SignalIdType *members, uint32 count,
                               const Com_RxSampleType *values,
                               const PduInfoType *pdu, boolean deferred,
                               boolean invalid, boolean replace)
{
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    /* REPLACE already supplied the initial values. Only NOTIFY suppresses
     * storage, preserving any pending valid sample (SWS_Com_00680). */
    if (invalid) {
        Com_DeferredSignalType *sample = &Com_DeferredSamples[members[0]];
        if (deferred && (sample->Invalid < UINT32_MAX)) {
            ++sample->Invalid;
        }
        return;
    }
#else
    (void)invalid;
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
    const Com_SignalIdType id = members[0];
    const Com_SignalGroupConfigType *array = Com_RxArrayGroup(id);
    if (array != NULL_PTR) {
        uint8 *dest = Com_RxGroupData(array, deferred);
        if (deferred) {
            Com_MarkRxPending(&Com_DeferredSamples[id]);
        }
#if (COM_RX_INVALID) == STD_ON
        if (replace) {
            Com_LoadRxGroup(array, dest, FALSE);
            return;
        }
#else
        (void)replace;
#endif /* (COM_RX_INVALID) == STD_ON */
        (void)memcpy(dest, &pdu->SduDataPtr[array->ArrayStart],
                     array->ArrayLength);
        return;
    }
#else
    (void)replace;
    (void)pdu;
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
    /* No partial publication on a filter miss (SWS_Com_00836). */
    for (uint32 j = 0u; j < count; ++j) {
        if (deferred) {
            Com_StageRxSignal(members[j], &values[j]);
        } else {
            Com_SetRxValue(members[j], values[j].Scalar, values[j].Array);
        }
    }
}

#if COM_RX_HAS_NOTICES
/* Only called outside RxSignal. Borrow the indication's results until
 * all selected callbacks for this lead signal have returned. */
static void Com_DispatchRxNotice(Com_SignalIdType id,
                                 const Com_RxNoticeType *notice)
{
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    if (notice->Invalid) {
        Com_NotifyRxInvalid(id, 1u);
    }
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
    if (notice->Ack) {
        Com_NotifyRxAck(id, 1u);
    }
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    if (notice->Prepassed) {
        Com_ReportTimeoutEvent(Com_RxPolicies[id].TimeoutEvent,
                               DEM_EVENT_STATUS_PREPASSED);
    }
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
}
#endif /* COM_RX_HAS_NOTICES */

#if COM_HAS_RX_METADATA
/* NORMAL carries a complete CAN_ID_32. TP carries only its address tuple. */
static PduLengthType Com_RxMetaBytes(const Com_RxIPduConfigType *config)
{
#if (COM_RX_TP_COUNT) > 0
    if (config->Layout.Type == COM_TP) {
        return config->TpAddressLength;
    }
#else
    (void)config;
#endif /* (COM_RX_TP_COUNT) > 0 */
    return sizeof(uint32);
}
#endif /* COM_HAS_RX_METADATA */

#if (COM_IPDU_GROUP_COUNT) > 0u
/* Check under RxSignal before refreshing a deadline or publishing after
 * the hook. A stop followed by a restart cannot revive the old session. */
static boolean Com_RxStillActive(PduIdType id)
{
#if (COM_RX_RETAINED_COUNT) > 0u
    const uint32 held = Com_RxIPdus[id].Retention.Slot;
    if ((held != 0u) && (Com_RxCopies[held - 1u].Phase == COM_COPY_DRAINING)) {
        return FALSE;
    }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_RX_TP_COUNT) > 0
    const uint16 slot = Com_RxIPdus[id].TpSlot;
    if ((slot != 0u) && (Com_TpSessions[slot - 1u].Phase != COM_TP_FINISHING)) {
        return FALSE;
    }
#endif /* (COM_RX_TP_COUNT) > 0 */
    return Com_RxActiveGroups[id] != 0u;
}
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

/**
 * @brief Publish accepted fields, or apply invalid actions on TP failure.
 * @param[in] rxPduId Valid receive I-PDU index.
 * @param[in] pdu Borrowed complete payload and metadata, NULL_PTR for a
 * failed TP session. No upper callback runs inside RxSignal.
 */
static void Com_PublishRxIPdu(PduIdType rxPduId, const PduInfoType *pdu)
{
    const Com_RxIPduConfigType *config = &Com_RxIPdus[rxPduId];
    const boolean deferred = config->SignalProcessing == COM_DEFERRED;
    const Com_IPduConfigType *ipdu = &config->Layout;
#if ((COM_RX_TP_COUNT) > 0) && ((COM_RX_INVALID) == STD_OFF)
    if (pdu == NULL_PTR) {
        return;
    }
#endif /* TP Rx without invalid actions */
#if ((COM_RX_TP_COUNT) > 0) && ((COM_RX_INVALID) == STD_ON)
    PduLengthType received = (pdu != NULL_PTR) ? pdu->SduLength : 0u;
#else
    PduLengthType received = pdu->SduLength;
#endif /* TP Rx with invalid actions */
#if (COM_RX_RETAINED_COUNT) > 0u
    /* A bounded copy must not turn an oversized dynamic signal into a
     * shorter valid one. Only the eligibility check needs the wire length. */
    if (config->Retention.Slot != 0u) {
        received = Com_RxCopies[config->Retention.Slot - 1u].Received;
    }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_RX_DM) == STD_ON
    const Com_RxDeadlineType *timer = &Com_RxDeadlines[rxPduId];
#endif /* (COM_RX_DM) == STD_ON */
#if COM_RX_BATCH
    /* Keep a complete TP session or an addressed frame atomic. */
    const boolean batch =
#if COM_HAS_RX_METADATA && ((COM_RX_TP_COUNT) > 0)
        (config->MetaData != NULL_PTR) || (ipdu->Type == COM_TP);
#elif COM_HAS_RX_METADATA
        config->MetaData != NULL_PTR;
#else
        ipdu->Type == COM_TP;
#endif /* Rx metadata or TP */
    if (batch) {
        SchM_Enter_Com_RxSignal();
#if (COM_IPDU_GROUP_COUNT) > 0u
        if (!Com_RxStillActive(rxPduId)) {
            SchM_Exit_Com_RxSignal();
            return;
        }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    }
#endif /* COM_RX_BATCH */
#if COM_HAS_RX_METADATA
    if ((config->MetaData != NULL_PTR) && (pdu != NULL_PTR)) {
        /* SWS_Com_00888 applies to the complete I-PDU. */
        const uint16 slot = config->MetaData->Slot;
        Com_MetaDataValueType *dest = &Com_RxIds[slot];
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
        if (deferred) {
            Com_DeferredIdType *pending =
                &Com_PendingIds[config->DeferredSlot - 1u];
            pending->Target = (uint32)slot + 1u;
            dest = &pending->Value;
        }
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */
        (void)memcpy(dest->Bytes, pdu->MetaDataPtr, Com_RxMetaBytes(config));
    }
#endif /* COM_HAS_RX_METADATA */
    uint32 offset = 0u;
    while (offset < ipdu->SignalCount) {
        const Com_SignalIdType *members =
            &Com_RxSignalRefs[ipdu->FirstRef + offset];
        const Com_SignalIdType id = members[0];
        const uint32 count = Com_RxMemberCount(id);
#if COM_RX_BATCH && COM_RX_HAS_NOTICES
        if (batch) {
            Com_RxNotices[id] = (Com_RxNoticeType){ 0 };
        }
#endif /* COM_RX_BATCH && COM_RX_HAS_NOTICES */
        /* A skipped group still consumes all its signal references. */
        offset += count;
#if (COM_RX_DM) == STD_ON
        const Com_RxPolicyType *policy = &Com_RxPolicies[id];
        if ((pdu != NULL_PTR) && !Com_IsUpdated(policy, pdu)) {
            continue;
        }
#endif /* (COM_RX_DM) == STD_ON */
        Com_RxSampleType values[COM_RX_MAX_GROUP_SIGNALS];
        boolean invalid;
        boolean replace;
        if (!Com_DecodeMembers(members, count, pdu, received, values, &invalid,
                               &replace)) {
            continue;
        }
#if COM_RX_BATCH
        if (!batch)
#endif /* COM_RX_BATCH */
        {
            SchM_Enter_Com_RxSignal();
#if (COM_IPDU_GROUP_COUNT) > 0u
            if (!Com_RxStillActive(rxPduId)) {
                SchM_Exit_Com_RxSignal();
                return;
            }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if ((COM_RX_RETAINED_COUNT) > 0u) && ((COM_RX_DM) == STD_ON)
            /* A late copy must preserve the timeout action and report.
             * Unmonitored fields in the same frame remain eligible. */
            const uint32 held = config->Retention.Slot;
            if ((held != 0u) && !policy->HasUpdateBit &&
                (policy->TimeoutTicks != 0u)) {
                const Com_RxCopyType *copy = &Com_RxCopies[held - 1u];
                const boolean expired = (policy->FirstTimeoutTicks == 0u)
                                            ? copy->ZeroFirstExpired
                                            : copy->SharedExpired;
                if (expired) {
                    SchM_Exit_Com_RxSignal();
                    continue;
                }
            }
#endif /* Retained Rx with deadline monitoring */
        }
#if (COM_RX_FILTER) == STD_ON
        /* A miss preserves the deadline and queued sample (SWS_Com_00396). */
        if (!Com_PassesRxFilters(members, count, values, invalid)) {
#if COM_RX_BATCH
            if (!batch)
#endif /* COM_RX_BATCH */
            {
                SchM_Exit_Com_RxSignal();
            }
            continue;
        }
#endif /* (COM_RX_FILTER) == STD_ON */
#if (COM_RX_DM) == STD_ON
        /* A new monitoring interval cannot inherit a pending reception
         * from the previous one (SWS_Com_00908). */
        const boolean active = (pdu != NULL_PTR) && (timer->Owners != 0u) &&
                               timer->Received && (policy->TimeoutTicks != 0u);
        if (active && policy->HasUpdateBit) {
            Com_SignalTicks[id] = policy->TimeoutTicks;
        }
#endif /* (COM_RX_DM) == STD_ON */
        Com_StoreRxMembers(members, count, values, pdu, deferred, invalid,
                           replace);
#if COM_RX_HAS_NOTICES
        const Com_RxNoticeType notice = {
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
            .Invalid = !deferred && invalid,
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
            .Ack = !deferred && !invalid,
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
            .Prepassed = active && (policy->TimeoutEvent != 0u),
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
        };
#endif /* COM_RX_HAS_NOTICES */
#if COM_RX_BATCH
        if (batch) {
#if COM_RX_HAS_NOTICES
            Com_RxNotices[id] = notice;
#endif /* COM_RX_HAS_NOTICES */
            continue;
        }
#endif /* COM_RX_BATCH */
        SchM_Exit_Com_RxSignal();
#if COM_RX_HAS_NOTICES
        Com_DispatchRxNotice(id, &notice);
#endif /* COM_RX_HAS_NOTICES */
    }
#if COM_RX_BATCH
    if (batch) {
        SchM_Exit_Com_RxSignal();
#if COM_RX_HAS_NOTICES
        /* A callback may read any signal, including later fields. */
        uint32 ref = 0u;
        while (ref < ipdu->SignalCount) {
            const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + ref];
            Com_DispatchRxNotice(id, &Com_RxNotices[id]);
            ref += Com_RxMemberCount(id);
        }
#endif /* COM_RX_HAS_NOTICES */
    }
#endif /* COM_RX_BATCH */
}

#if COM_RX_ADMISSION
/**
 * @brief Refresh the shared deadline and run the hook at indication.
 * @param[in] rxPduId Validated handle of a complete IF or TP reception.
 * @param[in] pdu Non-null descriptor borrowed for this call.
 * @retval TRUE The I-PDU can be processed or copied.
 * @retval FALSE Inactive or vetoed. A veto still refreshes the deadline.
 */
static boolean Com_AcceptRxIPdu(PduIdType rxPduId, const PduInfoType *pdu)
{
#if ((COM_RX_DM) == STD_ON) || ((COM_IPDU_GROUP_COUNT) > 0u)
    SchM_Enter_Com_RxSignal();
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (!Com_RxStillActive(rxPduId)) {
        SchM_Exit_Com_RxSignal();
        return FALSE;
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if (COM_RX_DM) == STD_ON
    /* Figure 7.3 places only the shared deadline before the callout
     * (SWS_Com_00715, SWS_Com_00396). */
    Com_RxDeadlineType *timer = &Com_RxDeadlines[rxPduId];
#if (COM_RX_RETAINED_COUNT) > 0u
    const uint32 held = Com_RxIPdus[rxPduId].Retention.Slot;
    if (held != 0u) {
        Com_RxCopies[held - 1u].SharedExpired = FALSE;
        Com_RxCopies[held - 1u].ZeroFirstExpired = FALSE;
    }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
    if (timer->Owners != 0u) {
        timer->Remaining = timer->Period;
        timer->Received = TRUE;
    }
#endif /* (COM_RX_DM) == STD_ON */
    SchM_Exit_Com_RxSignal();
#endif /* Rx deadline monitoring or I-PDU groups */

#if (COM_RX_CALLOUT_COUNT) > 0
    const Com_RxIPduConfigType *config = &Com_RxIPdus[rxPduId];
    /* SWS_Com_00700, SWS_Com_00816. The validated slot selects the
     * application hook before any field or metadata is modified. */
    if (config->CalloutSlot != 0u) {
        const Com_RxIpduCalloutType callout =
            Com_RxIpduCallouts[config->CalloutSlot - 1u];
        if (!callout(rxPduId, pdu)) {
#if (COM_RX_TP_COUNT) > 0
            if (config->Layout.Type == COM_TP) {
                Com_PublishRxIPdu(rxPduId, NULL_PTR);
            }
#endif /* (COM_RX_TP_COUNT) > 0 */
            return FALSE;
        }
    }
#else
    (void)pdu;
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
    return TRUE;
}
#endif /* COM_RX_ADMISSION */

static void Com_ProcessRxIPdu(PduIdType rxPduId, const PduInfoType *pdu)
{
#if COM_RX_ADMISSION
    if (!Com_AcceptRxIPdu(rxPduId, pdu)) {
        return;
    }
#endif /* COM_RX_ADMISSION */
    Com_PublishRxIPdu(rxPduId, pdu);
}

#if (COM_RX_TP_COUNT) > 0
/* Keep Det's standard return type out of the buffer result enumeration.
 * Never index the slot table until initialization and direction are known. */
static Std_ReturnType Com_CheckTpRx(PduIdType id, uint8 service,
                                    const PduInfoType *info,
                                    const PduLengthType *bufferSizePtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(service, COM_E_UNINIT, E_NOT_OK);
    }
    if ((id >= Com_RxIPduCount) || (Com_RxIPdus[id].Layout.Type != COM_TP)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, E_NOT_OK);
    }
    if (service != COM_SID_TP_INDICATION) {
        if ((bufferSizePtr == NULL_PTR) ||
            ((service == COM_SID_TP_COPY) && (info == NULL_PTR)) ||
            ((info != NULL_PTR) && (info->SduLength != 0u) &&
             (info->SduDataPtr == NULL_PTR))) {
            COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER, E_NOT_OK);
        }
#if COM_HAS_RX_METADATA
        if ((service == COM_SID_TP_START) &&
            (Com_RxIPdus[id].MetaData != NULL_PTR) &&
            ((info == NULL_PTR) || (info->MetaDataPtr == NULL_PTR))) {
            COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER, E_NOT_OK);
        }
#endif /* COM_HAS_RX_METADATA */
    }
    return E_OK;
}

BufReq_ReturnType Com_StartOfReception(PduIdType id, const PduInfoType *info,
                                       PduLengthType TpSduLength,
                                       PduLengthType *bufferSizePtr)
{
    if (Com_CheckTpRx(id, COM_SID_TP_START, info, bufferSizePtr) != E_OK) {
        return BUFREQ_E_NOT_OK;
    }
    const Com_RxIPduConfigType *config = &Com_RxIPdus[id];
    Com_TpRxSessionType *session = &Com_TpSessions[config->TpSlot - 1u];
    const PduLengthType capacity = config->Layout.Length;
    BufReq_ReturnType result = BUFREQ_E_NOT_OK;
    SchM_Enter_Com_RxSignal();
    boolean available = session->Phase == COM_TP_IDLE;
#if (COM_IPDU_GROUP_COUNT) > 0u
    available = available && (Com_RxActiveGroups[id] != 0u);
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    if (available) {
        if (TpSduLength > capacity) {
            result = BUFREQ_E_OVFL;
        } else if ((info == NULL_PTR) || ((info->SduLength <= capacity) &&
                                          ((TpSduLength == 0u) ||
                                           (info->SduLength <= TpSduLength)))) {
            /* Only CopyRxData consumes bytes, including SF and FF data. */
            session->Expected = TpSduLength;
            session->Received = 0u;
#if COM_HAS_RX_METADATA
            if ((info != NULL_PTR) && (config->MetaData != NULL_PTR)) {
                (void)memcpy(session->Address.Bytes, info->MetaDataPtr,
                             config->TpAddressLength);
            }
#endif /* COM_HAS_RX_METADATA */
            session->Phase = COM_TP_RECEIVING;
            *bufferSizePtr = capacity;
            result = BUFREQ_OK;
        } else {
            /* Inconsistent preview. Leave the slot and output untouched. */
        }
    }
    SchM_Exit_Com_RxSignal();
    return result;
}

BufReq_ReturnType Com_CopyRxData(PduIdType id, const PduInfoType *info,
                                 PduLengthType *bufferSizePtr)
{
    if (Com_CheckTpRx(id, COM_SID_TP_COPY, info, bufferSizePtr) != E_OK) {
        return BUFREQ_E_NOT_OK;
    }
    const Com_RxIPduConfigType *config = &Com_RxIPdus[id];
    Com_TpRxSessionType *session = &Com_TpSessions[config->TpSlot - 1u];
    BufReq_ReturnType result = BUFREQ_E_NOT_OK;
    SchM_Enter_Com_RxSignal();
    /* Start bounds Expected by capacity. Only successful copies advance
     * Received, so neither remaining-length subtraction can wrap. */
    if (session->Phase == COM_TP_RECEIVING) {
        const PduLengthType size = info->SduLength;
        const PduLengthType remaining =
            config->Layout.Length - session->Received;
        if ((size <= remaining) &&
            ((session->Expected == 0u) ||
             (size <= (session->Expected - session->Received)))) {
            if (size != 0u) {
                (void)memcpy(&Com_TpBytes[session->Offset + session->Received],
                             info->SduDataPtr, size);
                session->Received += size;
            }
            *bufferSizePtr = remaining - size;
            result = BUFREQ_OK;
        }
    }
    SchM_Exit_Com_RxSignal();
    return result;
}

void Com_TpRxIndication(PduIdType id, Std_ReturnType result)
{
    if (Com_CheckTpRx(id, COM_SID_TP_INDICATION, NULL_PTR, NULL_PTR) != E_OK) {
        return;
    }
    if ((result != E_OK) && (result != E_NOT_OK)) {
        COM_STOP_OR_RETURN_VOID(COM_SID_TP_INDICATION, COM_E_PARAM);
    }
    const Com_RxIPduConfigType *config = &Com_RxIPdus[id];
    Com_TpRxSessionType *session = &Com_TpSessions[config->TpSlot - 1u];
    SchM_Enter_Com_RxSignal();
    if (session->Phase != COM_TP_RECEIVING) {
        SchM_Exit_Com_RxSignal();
        return;
    }
    session->Phase = COM_TP_FINISHING;
    const boolean complete =
        (result == E_OK) &&
        ((session->Expected == 0u) || (session->Received == session->Expected));
    const PduInfoType pdu = {
        .SduDataPtr = &Com_TpBytes[session->Offset],
        .SduLength = session->Received,
#if COM_HAS_RX_METADATA
        .MetaDataPtr =
            (config->MetaData != NULL_PTR) ? session->Address.Bytes : NULL_PTR,
#endif /* COM_HAS_RX_METADATA */
    };
    SchM_Exit_Com_RxSignal();

    if (complete) {
        Com_ProcessRxIPdu(id, &pdu);
    } else {
        Com_PublishRxIPdu(id, NULL_PTR);
    }

    SchM_Enter_Com_RxSignal();
    session->Phase = COM_TP_IDLE;
    SchM_Exit_Com_RxSignal();
}
#endif /* (COM_RX_TP_COUNT) > 0 */

#if (COM_RX_RETAINED_COUNT) > 0u
/* Ignore surplus bytes beyond the last possible configured field. */
static PduLengthType Com_RxCopyBytes(PduIdType id, PduLengthType received)
{
    const PduLengthType limit = Com_RxIPdus[id].Layout.Length;
    return (received < limit) ? received : limit;
}

/* A release can deliver the next source. Finish its release after the
 * current call returns, even on immediate rejection (SWS_PduR_91002). */
static void Com_ReturnRxBuffer(PduIdType id, Com_RxCopyType *copy)
{
    SchM_Enter_Com_RxSignal();
    if (copy->Releasing) {
        copy->ReturnDue = TRUE;
        SchM_Exit_Com_RxSignal();
        return;
    }
    copy->Releasing = TRUE;
    do {
        copy->ReturnDue = FALSE;
        copy->Phase = COM_COPY_IDLE;
        SchM_Exit_Com_RxSignal();
        PduR_ComReleaseRxBuffer(id);
        SchM_Enter_Com_RxSignal();
    } while (copy->ReturnDue);
    copy->Releasing = FALSE;
    SchM_Exit_Com_RxSignal();
}

void Aosar_ComRxCopyComplete(PduIdType id, Std_ReturnType result)
{
    if ((Com_GetStatus() != COM_INIT) || (id >= Com_RxIPduCount)) {
        return;
    }
    const uint32 slot = Com_RxIPdus[id].Retention.Slot;
    if ((slot == 0u) || (slot > (COM_RX_RETAINED_COUNT))) {
        return;
    }
    Com_RxCopyType *copy = &Com_RxCopies[slot - 1u];
    SchM_Enter_Com_RxSignal();
    if ((copy->Phase != COM_COPY_PENDING) &&
        (copy->Phase != COM_COPY_DRAINING)) {
        SchM_Exit_Com_RxSignal();
        return;
    }
    const boolean publish = copy->Phase == COM_COPY_PENDING;
    copy->Phase = COM_COPY_PROCESSING;
    SchM_Exit_Com_RxSignal();
    if (publish && (result == E_OK)) {
        const PduLengthType bytes = Com_RxCopyBytes(id, copy->Received);
        const PduInfoType pdu = { copy->Data, NULL_PTR, bytes };
        Com_PublishRxIPdu(id, &pdu);
    }
    Com_ReturnRxBuffer(id, copy);
    if (result != E_OK) {
        (void)Det_ReportRuntimeError(COM_MODULE_ID, 0u, COM_SID_RX_INDICATION,
                                     COM_E_IPDU_LOST);
    }
}

/**
 * @brief Borrow the descriptor only for this call.
 * @param[in] id Validated retained IF handle with one lower source at a time.
 * @param[in] pdu Non-null descriptor with readable payload until release.
 * @see SWS_Com_00954, SWS_Com_00574, SWS_Com_00816
 */
static void Com_ReceiveRetained(PduIdType id, const PduInfoType *pdu)
{
    const Com_RxIPduConfigType *config = &Com_RxIPdus[id];
    Com_RxCopyType *copy = &Com_RxCopies[config->Retention.Slot - 1u];
    SchM_Enter_Com_RxSignal();
    if (copy->Phase != COM_COPY_IDLE) {
        /* The single outstanding source cannot be returned twice. */
        SchM_Exit_Com_RxSignal();
        return;
    }
    copy->Phase = COM_COPY_PROCESSING;
    copy->Received = pdu->SduLength;
    SchM_Exit_Com_RxSignal();
#if COM_RX_ADMISSION
    if (!Com_AcceptRxIPdu(id, pdu)) {
        Com_ReturnRxBuffer(id, copy);
        return;
    }
#endif /* COM_RX_ADMISSION */
    if (pdu->SduLength <= (COM_DMA_THRESHOLD)) {
        Com_PublishRxIPdu(id, pdu);
        Com_ReturnRxBuffer(id, copy);
        return;
    }
    SchM_Enter_Com_RxSignal();
#if (COM_IPDU_GROUP_COUNT) > 0u
    /* The hook may stop and restart the last owner (SWS_Com_00684). */
    if (!Com_RxStillActive(id)) {
        SchM_Exit_Com_RxSignal();
        Com_ReturnRxBuffer(id, copy);
        return;
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    copy->Phase = COM_COPY_PENDING;
    SchM_Exit_Com_RxSignal();
    /* Only the configured prefix is needed. Keep the received length for
     * field checks so an oversized dynamic value is never truncated. */
    const PduLengthType bytes = Com_RxCopyBytes(id, pdu->SduLength);
    const boolean finishInline = copy->FinishInline;
    const Std_ReturnType result = Aosar_ComStartRxCopy(
        id, pdu->SduDataPtr, copy->Data, bytes, finishInline);
    if (finishInline || (result != E_OK)) {
        Aosar_ComRxCopyComplete(id, result);
    }
}
#endif /* (COM_RX_RETAINED_COUNT) > 0u */

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(COM_SID_RX_INDICATION, COM_E_UNINIT);
    } else if ((RxPduId >= Com_RxIPduCount) ||
               (Com_RxIPdus[RxPduId].Layout.Type != COM_NORMAL)) {
        COM_STOP_OR_RETURN_VOID(COM_SID_RX_INDICATION, COM_E_PARAM);
    } else if ((PduInfoPtr == NULL_PTR) ||
               (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        COM_STOP_OR_RETURN_VOID(COM_SID_RX_INDICATION, COM_E_PARAM_POINTER);
#if COM_HAS_RX_METADATA
    } else if ((Com_RxIPdus[RxPduId].MetaData != NULL_PTR) &&
               (PduInfoPtr->MetaDataPtr == NULL_PTR)) {
        COM_STOP_OR_RETURN_VOID(COM_SID_RX_INDICATION, COM_E_PARAM_POINTER);
#endif /* COM_HAS_RX_METADATA */
#if (COM_RX_RETAINED_COUNT) > 0u
    } else if (Com_RxIPdus[RxPduId].Retention.Slot != 0u) {
        Com_ReceiveRetained(RxPduId, PduInfoPtr);
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
    } else {
        Com_ProcessRxIPdu(RxPduId, PduInfoPtr);
    }
}

/* Capture the service result under RxSignal, even for a stopped read. */
static uint8 Com_RxStatus(Com_SignalIdType id)
{
#if (COM_IPDU_GROUP_COUNT) > 0u
    return (Com_RxActiveGroups[Com_RxOwners[id]] != 0u)
               ? E_OK
               : COM_SERVICE_NOT_AVAILABLE;
#else
    (void)id;
    return E_OK;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* Check the metadata output after validating the signal and before taking
 * RxSignal. Fixed routes reject the call even when DET is off. */
static uint8 Com_CheckRxId(uint8 service, Com_SignalIdType id,
                           const uint8 *metaData)
{
    if (metaData == NULL_PTR) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER,
                           COM_SERVICE_NOT_AVAILABLE);
    }
#if COM_HAS_RX_METADATA
    if (Com_RxIPdus[Com_RxOwners[id]].MetaData != NULL_PTR) {
        return E_OK;
    }
#else
    (void)id;
#endif /* COM_HAS_RX_METADATA */
    (void)service;
    COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#if COM_HAS_RX_METADATA
/* Caller holds RxSignal and has validated the slot. A non-null output
 * must hold the configured frame ID or TP address. Group refresh copies
 * the metadata into the shadow before reading it back. */
static void Com_CopyRxId(Com_SignalIdType id, uint8 *metaData)
{
    if (metaData != NULL_PTR) {
        const Com_MetaDataValueType *source =
            &Com_RxIds[Com_RxIPdus[Com_RxOwners[id]].MetaData->Slot];
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
        const uint32 group = Com_RxGroupOf[id];
        if ((group != 0u) && (group <= (COM_RX_SHADOW_COUNT))) {
            source = &Com_ShadowIds[Com_RxShadowSlots[group - 1u] - 1u];
        }
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
        (void)memcpy(metaData, source->Bytes,
                     Com_RxMetaBytes(&Com_RxIPdus[Com_RxOwners[id]]));
    }
}
#endif /* COM_HAS_RX_METADATA */

static uint8 Com_ReadGroup(Com_SignalGroupIdType groupId, uint8 *metaData,
                           uint8 service)
{
    (void)service;
    (void)metaData;
#if ((COM_RX_SHADOW_COUNT) > 0u) || ((COM_DEV_ERROR_DETECT) == STD_ON)
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(service, COM_E_UNINIT, COM_SERVICE_NOT_AVAILABLE);
    }
#endif /* Rx shadow groups or DET */
#if (COM_RX_SHADOW_COUNT) > 0u
    if (groupId < (COM_RX_SHADOW_COUNT)) {
        const Com_SignalGroupConfigType *group = &Com_RxSignalGroups[groupId];
        const Com_SignalIdType *members = &Com_RxSignalRefs[group->FirstRef];

        /* Stopped groups also refresh the snapshot (SWS_Com_00461). */
#if (COM_META_DATA_SUPPORT) == STD_ON
        if (service == COM_SID_RX_GROUP_METADATA) {
            if (Com_CheckRxId(service, members[0], metaData) != E_OK) {
                return COM_SERVICE_NOT_AVAILABLE;
            }
        }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        SchM_Enter_Com_RxSignal();
        const uint8 status = Com_RxStatus(members[0]);
        for (uint32 i = 0u; i < group->SignalCount; ++i) {
            Com_SnapshotMember(&Com_RxShadows[groupId], members[i]);
        }
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
        Com_SnapshotRxId(groupId, members[0]);
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */
#if COM_HAS_RX_METADATA
        Com_CopyRxId(members[0], metaData);
#endif /* COM_HAS_RX_METADATA */
        SchM_Exit_Com_RxSignal();
        return status;
    }
#else
    (void)groupId;
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
    COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
}

uint8 Com_ReceiveSignalGroup(Com_SignalGroupIdType SignalGroupId)
{
    return Com_ReadGroup(SignalGroupId, NULL_PTR, COM_SID_RECEIVE_SIGNAL_GROUP);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
uint8 Com_ReceiveSignalGroupWithMetaData(Com_SignalGroupIdType SignalGroupId,
                                         uint8 *MetaDataPtr)
{
    return Com_ReadGroup(SignalGroupId, MetaDataPtr, COM_SID_RX_GROUP_METADATA);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
static uint8 Com_ReadGroupArray(Com_SignalGroupIdType groupId, uint8 *bytes,
                                uint8 *metaData, uint8 service)
{
    (void)service;
    (void)metaData;
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(service, COM_E_UNINIT, COM_SERVICE_NOT_AVAILABLE);
    }
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
    if ((groupId < (COM_RX_SIGNAL_GROUP_COUNT)) &&
        (Com_RxSignalGroups[groupId].ArrayLength != 0u)) {
        if (bytes == NULL_PTR) {
            COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER,
                               COM_SERVICE_NOT_AVAILABLE);
        }
        const Com_SignalGroupConfigType *group = &Com_RxSignalGroups[groupId];
        const Com_SignalIdType *members = &Com_RxSignalRefs[group->FirstRef];
#if (COM_META_DATA_SUPPORT) == STD_ON
        if (service == COM_SID_RX_ARRAY_METADATA) {
            if (Com_CheckRxId(service, members[0], metaData) != E_OK) {
                return COM_SERVICE_NOT_AVAILABLE;
            }
        }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        SchM_Enter_Com_RxSignal();
        const uint8 status = Com_RxStatus(members[0]);
        (void)memcpy(bytes, Com_RxGroupData(group, FALSE), group->ArrayLength);
#if COM_HAS_RX_METADATA
        Com_CopyRxId(members[0], metaData);
#endif /* COM_HAS_RX_METADATA */
        SchM_Exit_Com_RxSignal();
        return status;
    }
#else
    (void)groupId;
    (void)bytes;
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
    COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
}

uint8 Com_ReceiveSignalGroupArray(Com_SignalGroupIdType SignalGroupId,
                                  uint8 *SignalGroupArrayPtr)
{
    return Com_ReadGroupArray(SignalGroupId, SignalGroupArrayPtr, NULL_PTR,
                              COM_SID_RECEIVE_SIGNAL_GROUP_ARRAY);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
uint8 Com_ReceiveSignalGroupArrayWithMetaData(
    Com_SignalGroupIdType SignalGroupId, uint8 *SignalGroupArrayPtr,
    uint8 *MetaDataPtr)
{
    return Com_ReadGroupArray(SignalGroupId, SignalGroupArrayPtr, MetaDataPtr,
                              COM_SID_RX_ARRAY_METADATA);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */

/* Validate the signal domain before indexing its owner or array storage. */
static boolean Com_ValidRxSignal(Com_SignalIdType id, boolean dynamic)
{
    /* A receive-only ECU can use all 65536 signal handles. */
    const uint32 index = id;
    if ((index >= (COM_RX_SIGNAL_COUNT)) ||
        ((Com_RxSignalConfigs[index].Type == COM_UINT8_DYN) != dynamic)) {
        return FALSE;
    }
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
    if (Com_RxArrayGroup(id) != NULL_PTR) {
        return FALSE;
    }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
    return TRUE;
}

static uint8 Com_ReadSignal(Com_SignalIdType id, void *data, uint32 *length,
                            uint8 *metaData, uint8 service)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(service, COM_E_UNINIT, COM_SERVICE_NOT_AVAILABLE);
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    const boolean dynamic = (service == COM_SID_RECEIVE_DYN_SIGNAL) ||
                            (service == COM_SID_RX_DYN_METADATA);
#else
    (void)metaData;
    const boolean dynamic = service == COM_SID_RECEIVE_DYN_SIGNAL;
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    if (!Com_ValidRxSignal(id, dynamic)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
    }
    if ((data == NULL_PTR) || (dynamic && (length == NULL_PTR))) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER,
                           COM_SERVICE_NOT_AVAILABLE);
    }

#if (COM_META_DATA_SUPPORT) == STD_ON
    if ((service == COM_SID_RX_SIGNAL_METADATA) ||
        (service == COM_SID_RX_DYN_METADATA)) {
        if (Com_CheckRxId(service, id, metaData) != E_OK) {
            return COM_SERVICE_NOT_AVAILABLE;
        }
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

    /* MISRA C:2025 R11.5 deviation. The generic signal API supplies
     * writable storage for the configured object. Its uint8 character
     * view preserves the representation without a typed dereference. */
    uint8 *dest = data;
    SchM_Enter_Com_RxSignal();
    const uint8 status = Com_RxStatus(id);
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
#if (COM_RX_SHADOW_COUNT) > 0u
    const uint16 group = Com_RxGroupOf[id];
    const Com_RxImageType *shadow =
        (group == 0u) ? NULL_PTR : &Com_RxShadows[group - 1u];
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
    if (signal->Array != NULL_PTR) {
        const Com_RxStorageType *source = &Com_RxSignals[id];
#if (COM_RX_SHADOW_COUNT) > 0u
        const uint32 start = Com_StartByte(signal);
        const uint32 size =
            (shadow == NULL_PTR)
                ? source->Array.Length
                : (dynamic ? (shadow->Length - start) : signal->Array->Length);
#else
        const uint32 size = source->Array.Length;
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
        if (dynamic) {
            const uint32 capacity = *length;
            *length = size;
            if (capacity < size) {
                SchM_Exit_Com_RxSignal();
                return E_NOT_OK;
            }
        }
        if (size != 0u) {
#if (COM_RX_SHADOW_COUNT) > 0u
            const uint8 *bytes = (shadow == NULL_PTR)
                                     ? &Com_RxArrays[source->Array.Offset]
                                     : &shadow->Data[start];
#else
            const uint8 *bytes = &Com_RxArrays[source->Array.Offset];
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
            (void)memcpy(dest, bytes, size);
        }
#if COM_HAS_RX_METADATA
        Com_CopyRxId(id, metaData);
#endif /* COM_HAS_RX_METADATA */
        SchM_Exit_Com_RxSignal();
        return status;
    }
#if (COM_RX_SHADOW_COUNT) > 0u
    const Com_SignalValueType value =
        (shadow == NULL_PTR) ? Com_RxSignals[id].Scalar
                             : Com_UnpackSignal(signal, shadow->Data);
#else
    const Com_SignalValueType value = Com_RxSignals[id].Scalar;
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
#if COM_HAS_RX_METADATA
    Com_CopyRxId(id, metaData);
#endif /* COM_HAS_RX_METADATA */
    SchM_Exit_Com_RxSignal();

    switch (Com_RxSignalConfigs[id].Type) {
    case COM_FLOAT32:
    case COM_FLOAT64:
        Com_StoreFloatBits(Com_RxSignalConfigs[id].Type, value, dest);
        break;
    case COM_BOOLEAN: {
        boolean sample = value != 0u;
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_UINT8:
        *dest = (uint8)value;
        break;
    case COM_UINT16: {
        uint16 sample = (uint16)value;
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_UINT32: {
        uint32 sample = (uint32)value;
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_UINT64: {
        uint64 sample = value;
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_SINT8: {
        sint8 sample = (sint8)Com_SignedValue(value);
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_SINT16: {
        sint16 sample = (sint16)Com_SignedValue(value);
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_SINT32: {
        sint32 sample = (sint32)Com_SignedValue(value);
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    case COM_SINT64: {
        sint64 sample = Com_SignedValue(value);
        Com_CopyObjectBytes(dest, (uint8 *)&sample, sizeof(sample));
        break;
    }
    default:
        return COM_SERVICE_NOT_AVAILABLE;
    }
    /* Stopped reads still supply the last or initial data (Table 7.3). */
    return status;
}

uint8 Com_ReceiveSignal(Com_SignalIdType SignalId, void *SignalDataPtr)
{
    return Com_ReadSignal(SignalId, SignalDataPtr, NULL_PTR, NULL_PTR,
                          COM_SID_RECEIVE_SIGNAL);
}

uint8 Com_ReceiveDynSignal(Com_SignalIdType SignalId, void *SignalDataPtr,
                           uint32 *Length)
{
    return Com_ReadSignal(SignalId, SignalDataPtr, Length, NULL_PTR,
                          COM_SID_RECEIVE_DYN_SIGNAL);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
uint8 Com_ReceiveSignalWithMetaData(Com_SignalIdType SignalId,
                                    void *SignalDataPtr, uint8 *MetaDataPtr)
{
    return Com_ReadSignal(SignalId, SignalDataPtr, NULL_PTR, MetaDataPtr,
                          COM_SID_RX_SIGNAL_METADATA);
}

uint8 Com_ReceiveDynSignalWithMetaData(Com_SignalIdType SignalId,
                                       void *SignalDataPtr, uint32 *Length,
                                       uint8 *MetaDataPtr)
{
    return Com_ReadSignal(SignalId, SignalDataPtr, Length, MetaDataPtr,
                          COM_SID_RX_DYN_METADATA);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#if (COM_RX_DM) == STD_ON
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

static void Com_ApplyTimeout(Com_SignalIdType id,
                             Com_RxTimeoutActionType action)
{
#if (COM_RX_FILTER) == STD_ON
    /* The next eligible value passes even if unchanged (SWS_Com_00793). */
    if (Com_RxFilters[id].Algorithm ==
        COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD) {
        Com_FilterState[id].TimedOut = TRUE;
    }
#endif /* (COM_RX_FILTER) == STD_ON */
    if (action != COM_RX_NONE) {
        Com_ResetRxValue(id, action == COM_RX_SUBSTITUTE);
    }
}

#if ((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || ((COM_RX_TIMEOUT_DEM) == STD_ON)
static void Com_NotifyRxTimeout(Com_SignalIdType id)
{
    const Com_RxPolicyType *policy = &Com_RxPolicies[id];
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
    if (policy->Notify) {
        Com_RxTimeoutCallbacks[policy->CallbackIndex](policy->Handle);
    }
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    Com_ReportTimeoutEvent(policy->TimeoutEvent, DEM_EVENT_STATUS_PREFAILED);
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
}
#endif /* Rx timeout callbacks or Dem reporting */
#endif /* (COM_RX_DM) == STD_ON */

/* Commit a tick before invoking users. An indication from a callback
 * belongs to the next tick (SWS_Com_00301). */
static void Com_PublishDeferredRx(void)
{
    SchM_Enter_Com_RxSignal();
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
    for (uint32 i = 0u; i < (COM_RX_METADATA_DEFERRED_COUNT); ++i) {
        Com_DeferredIdType *pending = &Com_PendingIds[i];
        if (pending->Target != 0u) {
            Com_RxIds[pending->Target - 1u] = pending->Value;
            pending->Target = 0u;
        }
    }
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */
    for (uint32 id = 0u; id < (COM_RX_SIGNAL_COUNT); ++id) {
        Com_DeferredSignalType *sample = &Com_DeferredSamples[id];
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
        Com_RxAckCounts[id] = sample->Pending;
        const boolean pending = sample->Pending != 0u;
        sample->Pending = 0u;
#else
        const boolean pending = sample->Pending;
        sample->Pending = FALSE;
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
        Com_RxInvalidCounts[id] = sample->Invalid;
        sample->Invalid = 0u;
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
        if (pending) {
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
            const Com_SignalGroupConfigType *group = Com_RxArrayGroup(id);
            if (group != NULL_PTR) {
                (void)memcpy(Com_RxGroupData(group, FALSE),
                             Com_RxGroupData(group, TRUE), group->ArrayLength);
                continue;
            }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
            const Com_ArrayConfigType *array = Com_RxSignalConfigs[id].Array;
            if (array == NULL_PTR) {
                Com_RxSignals[id].Scalar = sample->Scalar;
            }
#if (COM_RX_ARRAY_STORAGE) == STD_ON
            else {
                /* The staged bytes follow the full published slot, even
                 * when the new dynamic value occupies only part of it. */
                const uint32 offset = Com_RxSignals[id].Array.Offset;
                const uint32 length = sample->LengthBytes;
                if (length != 0u) {
                    (void)memmove(&Com_RxArrays[offset],
                                  &Com_RxArrays[offset + array->Length],
                                  length);
                }
                Com_RxSignals[id].Array.Length = length;
            }
#endif /* (COM_RX_ARRAY_STORAGE) == STD_ON */
        }
    }
    SchM_Exit_Com_RxSignal();
#if ((COM_RX_ACK_CALLBACK_COUNT) > 0u) || ((COM_RX_INV_CALLBACK_COUNT) > 0u)
    for (uint32 id = 0u; id < (COM_RX_SIGNAL_COUNT); ++id) {
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
        if (Com_RxAckCounts[id] != 0u) {
            Com_NotifyRxAck((Com_SignalIdType)id, Com_RxAckCounts[id]);
        }
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
        if (Com_RxInvalidCounts[id] != 0u) {
            Com_NotifyRxInvalid((Com_SignalIdType)id, Com_RxInvalidCounts[id]);
        }
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
    }
#endif /* Rx acknowledgement or invalidation callbacks */
}

void Com_MainFunctionRx_Host(void)
{
    if (Com_GetStatus() != COM_INIT) {
        return;
    }
    Com_PublishDeferredRx();
#if (COM_RX_DM) == STD_ON
#if ((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || ((COM_RX_TIMEOUT_DEM) == STD_ON)
    uint32 count = 0u;
#endif /* Rx timeout callbacks or Dem reporting */
    SchM_Enter_Com_RxSignal();
    for (uint32 id = 0u; id < (COM_RX_IPDU_COUNT); ++id) {
        Com_RxDeadlineType *timer = &Com_RxDeadlines[id];
        if (timer->Owners == 0u) {
            continue;
        }
        const boolean shared =
            Com_TickDeadline(&timer->Remaining, timer->Period);
#if (COM_RX_RETAINED_COUNT) > 0u
        const uint32 held = Com_RxIPdus[id].Retention.Slot;
        if (shared && (held != 0u)) {
            Com_RxCopyType *copy = &Com_RxCopies[held - 1u];
            copy->SharedExpired = TRUE;
            /* SWS_Com_00716. Record eligibility at expiry. Restarting
             * monitoring clears Received but cannot undo an earlier expiry. */
            if (timer->Received) {
                copy->ZeroFirstExpired = TRUE;
            }
        }
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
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
                    : (shared &&
                       (timer->Received || (policy->FirstTimeoutTicks != 0u)));
            if (due) {
                const uint32 members = Com_RxMemberCount(signal);
                for (uint32 j = 0u; j < members; ++j) {
                    Com_ApplyTimeout(Com_RxSignalRefs[ipdu->FirstRef + i + j],
                                     policy->Action);
                }
#if ((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || ((COM_RX_TIMEOUT_DEM) == STD_ON)
                Com_RxExpiredIds[count] = signal;
                ++count;
#endif /* Rx timeout callbacks or Dem reporting */
            }
        }
    }
    SchM_Exit_Com_RxSignal();
#if ((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || ((COM_RX_TIMEOUT_DEM) == STD_ON)
    /* Commit the whole tick before callbacks can read data or change
     * groups. For each signal notify the user before Dem (SWS_Com_00744). */
    for (uint32 i = 0u; i < count; ++i) {
        Com_NotifyRxTimeout(Com_RxExpiredIds[i]);
    }
#endif /* Rx timeout callbacks or Dem reporting */
#endif /* (COM_RX_DM) == STD_ON */
}

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
