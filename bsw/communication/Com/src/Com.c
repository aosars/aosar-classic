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
 * @file Com.c
 * @brief Initialize Com and control I-PDU groups.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#if ((COM_RX_FILTER) == STD_ON) || ((COM_TX_IPDU_COUNT) > 0u)
#include "Com_Filter.h"
#include "Com_FilterConfig.h"
#endif /* ((COM_RX_FILTER) == STD_ON) || ((COM_TX_IPDU_COUNT) > 0u) */
#include "Com_Internal.h"
#if (COM_IPDU_GROUP_COUNT) > 0u
#include "Com_GroupConfig.h"
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#include "Com_TxConfig.h"
#if (COM_TX_RETAINED_COUNT) > 0u
#include "Det.h"
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#if (COM_TX_TP_COUNT) > 0
#include "PduR_Com.h"
#endif /* (COM_TX_TP_COUNT) > 0 */
#include "PduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "SchM_Com.h"

#include <string.h>
#if (COM_TX_CALLOUT_COUNT) > 0
#include <stddef.h>
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */

#if (COM_TX_IPDU_COUNT) == 0u
_Static_assert((COM_TX_CALLOUT_COUNT) == 0, "Tx callouts require Tx I-PDUs");
_Static_assert((COM_TX_TP_COUNT) == 0, "Tx TP requires Tx I-PDUs");
#elif (COM_TX_TP_COUNT) > 0
_Static_assert((COM_TX_TP_COUNT) == (PDUR_TP_TX_ROUTE_COUNT),
               "Each TP transmission requires a singlecast source");
#endif /* (COM_TX_IPDU_COUNT) == 0u */

_Static_assert((sizeof(float32) == sizeof(uint32)) &&
                   (sizeof(float64) == sizeof(uint64)),
               "Com requires binary32 and binary64 storage");

#if (COM_DEV_ERROR_DETECT) == STD_ON
/** @name Service IDs used in Com development reports
 * @{ */
#define COM_SID_INIT                 0x01u
#define COM_SID_DEINIT               0x02u
#define COM_SID_IPDU_GROUP_START     0x03u
#define COM_SID_DISABLE_RECEPTION_DM 0x05u
#define COM_SID_ENABLE_RECEPTION_DM  0x06u
/** @} */
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */
#if ((COM_DEV_ERROR_DETECT) == STD_ON) || \
    (((COM_TX_RETAINED_COUNT) > 0u) && ((COM_IPDU_GROUP_COUNT) > 0u))
#define COM_SID_IPDU_GROUP_STOP 0x04u
#endif /* Development reports or retained Tx groups */

#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Only the serial lifecycle owner changes readiness, with no active users. */
static Com_StatusType Com_Status;

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if (COM_IPDU_GROUP_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static boolean Com_GroupStarted[COM_IPDU_GROUP_COUNT];
uint32 Com_RxActiveGroups[COM_RX_IPDU_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_IPDU_GROUP_COUNT) > 0u */

#if (COM_TX_IPDU_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if COM_HAS_TX_METADATA
/* Restore defaults only with the payload. A preserving restart keeps both. */
Com_MetaDataValueType Com_TxIds[COM_TX_METADATA_COUNT];
#endif /* COM_HAS_TX_METADATA */
#if (COM_TX_TP_COUNT) > 0
/* MISRA C:2025 R8.9. Com_InitTx binds both pools and optional shadow
 * storage here for MemMap placement (SWS_MemMap_00023). Writes never target the
 * frozen slice, even while the lower layer is copying (SWS_Com_00662). */
static uint8 Com_TpLive[COM_TX_TP_BYTES];
static uint8 Com_TpFrozen[COM_TX_TP_BYTES];
Com_TpTxSessionType Com_TpTxSessions[COM_TX_TP_COUNT];
#if (COM_TX_SHADOW_COUNT) > 0u
static uint8 Com_TxShadowBytes[COM_TX_SHADOW_COUNT][COM_TX_IMAGE_BYTES];
#endif /* (COM_TX_SHADOW_COUNT) > 0u */
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
uint8 Com_TxTriggers[COM_TX_SIGNAL_COUNT];
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
Com_TxBufferType Com_TxBuffers[COM_TX_IPDU_COUNT];
#if (COM_TX_RETAINED_COUNT) > 0u
/* TxIPdu protects the confirmation debt independently of group restarts. */
Com_CopyPhaseType Com_TxHolds[COM_TX_RETAINED_COUNT];
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
Com_TxDeadlineType Com_TxDeadlines[COM_TX_IPDU_COUNT];
PduIdType Com_TxOwners[COM_TX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

uint16 Com_TxGroupOf[COM_TX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */

#if (COM_TX_SHADOW_COUNT) > 0u
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Each shadow belongs to one group. TxIPdu serializes staging and commit.
 * Startup and initialized restarts reload member values and drop staged IDs. */
Com_ImageType Com_TxShadows[COM_TX_SHADOW_COUNT];
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
Com_TxShadowIdType Com_TxShadowIds[COM_TX_METADATA_SHADOW_COUNT];
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_TX_SHADOW_COUNT) > 0u */
#endif                  /* (COM_TX_IPDU_COUNT) > 0u */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if ((COM_RX_FILTER) == STD_ON) || ((COM_TX_IPDU_COUNT) > 0u)
boolean Com_EvaluateFilter(const Com_SignalConfigType *signal,
                           const Com_FilterType *filter,
                           Com_FilterStateType *state,
                           Com_SignalValueType value, boolean transmit)
{
    switch (filter->Algorithm) {
    case COM_FILTER_ALWAYS:
        return TRUE;
    case COM_FILTER_MASKED_NEW_EQUALS_X:
    case COM_FILTER_MASKED_NEW_DIFFERS_X: {
        const uint64 mask = Com_FilterMask(signal, transmit);
        const uint64 masked = value & (uint64)filter->Params.Masked.Mask & mask;
        const boolean equal =
            masked == ((uint64)filter->Params.Masked.X & mask);
        return (filter->Algorithm == COM_FILTER_MASKED_NEW_EQUALS_X) ? equal
                                                                     : !equal;
    }
    case COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD: {
        const uint64 changed =
            (value ^ state->OldValue) & Com_FieldMask(signal->BitSize);
        if (!state->TimedOut &&
            ((changed & (uint64)filter->Params.Masked.Mask) == 0u)) {
            return FALSE;
        }
        state->OldValue = value;
        state->TimedOut = FALSE;
        return TRUE;
    }
    case COM_FILTER_NEW_IS_WITHIN:
    case COM_FILTER_NEW_IS_OUTSIDE: {
        const uint64 mask = Com_FilterMask(signal, transmit);
        const uint64 key = Com_FilterOrderKey(signal, value, mask);
        const boolean within =
            (Com_FilterOrderKey(signal, (uint64)filter->Params.Range.Min,
                                mask) <= key) &&
            (key <= Com_FilterOrderKey(signal, (uint64)filter->Params.Range.Max,
                                       mask));
        return (filter->Algorithm == COM_FILTER_NEW_IS_WITHIN) ? within
                                                               : !within;
    }
    case COM_FILTER_ONE_EVERY_N: {
        /* Compare before incrementing, so offset zero passes the first
         * sample. Reset before the counter can wrap (SWS_Com_00231). */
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
#endif /* ((COM_RX_FILTER) == STD_ON) || ((COM_TX_IPDU_COUNT) > 0u) */

/* Opaque floats keep their byte sequence. Other floats use the integer
 * mapping of the same width (SWS_Com_00810). */
Com_SignalValueType Com_UnpackSignal(const Com_SignalConfigType *signal,
                                     const uint8 *data)
{
    if (signal->Endianness == COM_OPAQUE) {
        return Com_LoadFloatBits(signal->Type, &data[Com_StartByte(signal)]);
    }
    uint64 bits = 0u;

    const uint32 width = signal->BitSize;
    for (uint32 bit = 0u; bit < width; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint64 source = data[position / 8u];
        const uint32 shift =
            (signal->Endianness == COM_BIG_ENDIAN) ? (width - 1u - bit) : bit;

        bits |= ((source >> (position % 8u)) & 1u) << shift;
    }
    /* Extend the network field before invalidation and filtering
     * (SWS_Com_00008, SWS_Com_00352). */
    return Com_FieldValue(signal, bits);
}

#if ((COM_TX_IPDU_COUNT) > 0u) || ((COM_RX_SIGNAL_GROUP_COUNT) > 0u)
void Com_WritePackedField(uint8 *data, PduLengthType *length,
                          const Com_SignalConfigType *signal,
                          Com_SignalValueType scalar, Com_ArrayValueType array)
{
    if (signal->Array == NULL_PTR) {
        Com_PackSignal(signal, scalar, data);
    } else {
        const uint32 start = Com_StartByte(signal);
        uint32 size = signal->Array->Length;
        if (signal->Type == COM_UINT8_DYN) {
            size = array.Length;
            *length = start + size;
        }
        Com_CopyArray(&data[start], array.Data, size);
    }
}
#endif /* ((COM_TX_IPDU_COUNT) > 0u) || ((COM_RX_SIGNAL_GROUP_COUNT) > 0u) */

#if (COM_TX_IPDU_COUNT) > 0u
static void Com_ClearSignalUpdateBit(uint8 *data,
                                     const Com_TxSignalConfigType *signal)
{
    if (signal->HasUpdateBit) {
        const uint32 bit = signal->UpdateBitPosition;
        const uint8 mask = Com_BitMask(bit);
        data[bit / 8u] &= (uint8)~mask;
    }
}

void Com_ClearTxUpdateBits(PduIdType id)
{
    const Com_IPduConfigType *layout = &Com_TxIPdus[id].Layout;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        Com_ClearSignalUpdateBit(Com_TxBuffers[id].Image.Data,
                                 &Com_TxSignalConfigs[index]);
    }
}

/* SWS_Com_00015, SWS_Com_00217, SWS_Com_00117. Fill the validated
 * image first. Signal fields and update bits occupy disjoint positions. */
static void Com_LoadTxData(uint32 id)
{
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
    const Com_IPduConfigType *layout = &ipdu->Layout;
#if COM_HAS_TX_METADATA
    const Com_MetaDataConfigType *item = ipdu->MetaData;
    if (item != NULL_PTR) {
        Com_TxIds[item->Slot] = *item->DefaultValue;
    }
#endif /* COM_HAS_TX_METADATA */
    Com_ImageType *image = &Com_TxBuffers[id].Image;
    image->Length = layout->Length;
    (void)memset(image->Data, (sint16)ipdu->UnusedAreasDefault, layout->Length);
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        const Com_TxSignalConfigType *tx = &Com_TxSignalConfigs[index];
        const Com_SignalConfigType *signal = &tx->Layout;
        const Com_ArrayValueType array =
            (signal->Array != NULL_PTR) ? signal->Array->Initial
                                        : (Com_ArrayValueType){ NULL_PTR, 0u };
        Com_WriteField(image, signal, signal->InitialValue, array);
        Com_ClearSignalUpdateBit(image->Data, tx);
#if (COM_TX_SHADOW_COUNT) > 0u
        /* Initialize both images on startup and initialized restart. */
        const uint32 group = Com_TxGroupOf[index];
        if ((group != 0u) && (group <= (COM_TX_SHADOW_COUNT))) {
            Com_WriteField(&Com_TxShadows[group - 1u], signal,
                           signal->InitialValue, array);
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
            const uint16 slot = Com_TxShadowSlots[group - 1u];
            if (slot != 0u) {
                Com_TxShadowIds[slot - 1u].Staged = FALSE;
            }
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */
        }
#endif /* (COM_TX_SHADOW_COUNT) > 0u */
    }
}

static boolean Com_InitTx(void)
{
#if (COM_TX_CALLOUT_COUNT) > 0
    /* The native checker validates the slots, the application links hooks. */
    for (uint32 slot = 0u; slot < (COM_TX_CALLOUT_COUNT); ++slot) {
        if (Com_TxIpduCallouts[slot] == NULL) {
            return FALSE;
        }
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (!Com_ValidateTxMetaData(Com_TxIPdus)) {
        return FALSE;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (COM_TX_TP_COUNT) > 0
    uint32 slots = 0u;
    /* The pools are idle during configuration validation. */
    Com_LayoutCheckType check = {
        .Occupied = Com_TpLive,
        .Members = Com_TpFrozen,
        .MaskBytes = COM_TX_TP_MAX_LENGTH,
        .TpCapacity = sizeof(Com_TpLive),
    };
#if (COM_TX_SHADOW_COUNT) > 0u
    for (uint32 g = 0u; g < (COM_TX_SHADOW_COUNT); ++g) {
        Com_TxShadows[g].Data = Com_TxShadowBytes[g];
    }
#endif /* (COM_TX_SHADOW_COUNT) > 0u */
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_RETAINED_COUNT) > 0u
    uint32 retained = 0u;
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
    boolean assigned[COM_TX_SIGNAL_COUNT] = { [0] = FALSE };

    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
        const Com_IPduConfigType *layout = &ipdu->Layout;

#if (COM_TX_RETAINED_COUNT) > 0u
        if (ipdu->Retention.Slot != 0u) {
            ++retained;
            if (ipdu->Retention.Slot != retained) {
                return FALSE;
            }
        }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
        Com_TxBufferType *buffer = &Com_TxBuffers[id];
        *buffer = (Com_TxBufferType){ .Mode = NULL_PTR };
#if (COM_TX_TP_COUNT) > 0
        if (layout->Type == COM_TP) {
            const PduLengthType offset = check.TpBytes;
            if ((slots >= (COM_TX_TP_COUNT)) ||
                (ipdu->TpSlot != (slots + 1u))) {
                return FALSE;
            }
            if (!Com_ValidateTxLayout(ipdu, assigned, &check,
                                      &buffer->TimeoutTicks)) {
                return FALSE;
            }
            buffer->Image.Data = &Com_TpLive[offset];
            Com_TpTxSessions[slots] =
                (Com_TpTxSessionType){ .Data = &Com_TpFrozen[offset] };
            ++slots;
        } else
#endif /* (COM_TX_TP_COUNT) > 0 */
        {
#if (COM_TX_TP_COUNT) < (COM_TX_IPDU_COUNT)
            if (!Com_ValidateTxIPdu(ipdu, assigned, &buffer->TimeoutTicks)) {
                return FALSE;
            }
#if (COM_TX_TP_COUNT) > 0
            buffer->Image.Data = buffer->Frame;
#endif /* (COM_TX_TP_COUNT) > 0 */
#else
            return FALSE;
#endif /* NORMAL routes */
        }
        Com_TxDeadlines[id] = (Com_TxDeadlineType){ 0 };
        for (uint32 i = 0u; i < layout->SignalCount; ++i) {
            const uint32 index =
                Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
            Com_TxTriggers[index] = 0u;
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
            Com_TxOwners[index] = (PduIdType)id;
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
            Com_TxGroupOf[index] =
                Com_GroupForRef(Com_TxSignalGroups, COM_TX_SIGNAL_GROUP_COUNT,
                                layout->FirstRef + i);
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
        }
    }

#if (COM_TX_TP_COUNT) > 0
    if (slots != (COM_TX_TP_COUNT)) {
        return FALSE;
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_RETAINED_COUNT) > 0u
    if (retained != (COM_TX_RETAINED_COUNT)) {
        return FALSE;
    }
    /* Initialization requires the lower interface to be quiescent. */
    for (uint32 i = 0u; i < retained; ++i) {
        Com_TxHolds[i] = COM_COPY_IDLE;
    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
    for (uint32 i = 0u; i < (COM_TX_SIGNAL_COUNT); ++i) {
        if (!assigned[i]) {
            return FALSE;
        }
        assigned[i] = FALSE;
    }
    /* Reuse the cleared flags since each I-PDU owns at least one signal. */
    if (!Com_ValidateTxSources(Com_TxIPdus, PDUR_TX_ROUTE_COUNT, assigned)) {
        return FALSE;
    }
    /* Layout masks borrow both pools. Pack only after the final check. */
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        Com_LoadTxData(id);
    }
    return TRUE;
}
#endif /* (COM_TX_IPDU_COUNT) > 0u */

#if (COM_IPDU_GROUP_COUNT) > 0u
/* A permanent owner keeps ungrouped I-PDUs active (SWS_Com_00840).
 * Grouped members start with no active owner (SWS_Com_00444). */
static void Com_InitGroups(void)
{
    for (uint32 id = 0u; id < (COM_RX_IPDU_COUNT); ++id) {
        Com_RxActiveGroups[id] = 1u;
    }
#if (COM_TX_IPDU_COUNT) > 0u
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        Com_TxBuffers[id].ActiveGroups = 1u;
    }
#endif /* (COM_TX_IPDU_COUNT) > 0u */
    for (uint32 id = 0u; id < (COM_IPDU_GROUP_COUNT); ++id) {
        const Com_IpduGroupConfigType *group = &Com_IpduGroups[id];
        Com_GroupStarted[id] = FALSE;
        for (uint32 i = 0u; i < group->MemberCount; ++i) {
            const PduIdType member = Com_IpduGroupMembers[group->FirstRef + i];
            if (group->Direction == COM_GROUP_RX) {
                Com_RxActiveGroups[member] = 0u;
            }
#if (COM_TX_IPDU_COUNT) > 0u
            else {
                Com_TxBuffers[member].ActiveGroups = 0u;
            }
#endif /* (COM_TX_IPDU_COUNT) > 0u */
        }
    }
}
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

void Com_Init(const Com_ConfigType *config)
{
    Com_Status = COM_UNINIT;
    boolean valid = config == NULL_PTR;
#if defined(COM_TIMEOUT_EVENT_COUNT) && ((COM_TIMEOUT_EVENT_COUNT) > 0u)
    if (valid) {
        valid = Com_ValidateTimeoutEvents();
    }
#endif /* Nonempty event table */
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (valid) {
        valid = Com_ValidateGroups();
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if COM_HAS_CALLBACKS
    if (valid) {
        valid = Com_ValidateCallbacks();
    }
#endif /* COM_HAS_CALLBACKS */
    if (valid) {
        valid = Com_InitRx();
    }
#if (COM_TX_IPDU_COUNT) > 0u
    if (valid) {
        valid = Com_InitTx();
    }
#endif /* (COM_TX_IPDU_COUNT) > 0u */
    if (!valid) {
        COM_STOP_OR_RETURN_VOID(COM_SID_INIT, COM_E_INIT_FAILED);
    }
#if (COM_IPDU_GROUP_COUNT) > 0u
    Com_InitGroups();
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if (COM_TX_IPDU_COUNT) > 0u
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        Com_StartTxMode((PduIdType)id, TRUE);
    }
#endif /* (COM_TX_IPDU_COUNT) > 0u */
    Com_Status = COM_INIT;
}

Com_StatusType Com_GetStatus(void)
{
    return Com_Status;
}

#if (COM_IPDU_GROUP_COUNT) > 0u
#if (COM_TX_IPDU_COUNT) > 0u
#if (COM_TX_RETAINED_COUNT) > 0u
void Com_ReportTxLoss(void)
{
    (void)Det_ReportRuntimeError(COM_MODULE_ID, 0u, COM_SID_IPDU_GROUP_STOP,
                                 COM_E_IPDU_LOST);
}

/**
 * @brief Revoke the final owner's pending work under TxIPdu.
 * @param[in] id Valid Com Tx handle after a group transition.
 * @retval TRUE Report one accepted, unconfirmed transmission.
 * @retval FALSE No loss, already reported or acceptance undecided.
 * @see SWS_Com_00952, SWS_Com_00953
 */
static boolean Com_StopRetainedTx(PduIdType id)
{
    const uint32 slot = Com_TxIPdus[id].Retention.Slot;
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    if ((slot == 0u) || Com_TxActive(buffer)) {
        return FALSE;
    }
    Com_CopyPhaseType *phase = &Com_TxHolds[slot - 1u];
    if (*phase == COM_COPY_PENDING) {
        *phase = COM_COPY_DRAINING;
        buffer->ReloadDelay = FALSE;
        return !buffer->Submitting;
    }
    if (*phase == COM_COPY_PROCESSING) {
        *phase = COM_COPY_STOPPED;
    }
    return FALSE;
}
#endif /* (COM_TX_RETAINED_COUNT) > 0u */

static void Com_SetTxGroupMember(PduIdType id, boolean start,
                                 boolean initialize)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    if (start) {
        ++buffer->ActiveGroups;
        if (buffer->ActiveGroups == 1u) {
            /* Activation always clears update bits, even when preserving
             * the signal values (SWS_Com_00787). */
            if (initialize) {
                Com_LoadTxData(id);
            } else {
                Com_ClearTxUpdateBits(id);
            }
            Com_StartTxMode(id, initialize);
        }
    } else {
        --buffer->ActiveGroups;
        if (buffer->ActiveGroups == 0u) {
            /* Revoke even a request selected before a timeout callback
             * (SWS_Com_00777, SWS_Com_00115). The driver owns prior writes. */
#if (COM_TX_TP_COUNT) > 0
            const uint16 slot = Com_TxIPdus[id].TpSlot;
            if (slot != 0u) {
                Com_TpTxSessionType *session = &Com_TpTxSessions[slot - 1u];
                if (session->Phase == COM_TP_TX_ACTIVE) {
                    session->Phase = COM_TP_TX_DRAINING;
                }
                buffer->ReloadDelay = FALSE;
            }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
            buffer->SingleInFlight = FALSE;
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
            buffer->Sequence = (Com_TxSequenceType){ 0 };
            buffer->DelayTicks = 0u;
            buffer->PendingRequests = COM_TX_REQUEST_NONE;
            buffer->ScheduledRequests = COM_TX_REQUEST_NONE;
            Com_TxDeadlines[id] = (Com_TxDeadlineType){ 0 };
        }
    }
}
#endif /* (COM_TX_IPDU_COUNT) > 0u */
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
/**
 * @brief Detach unconfirmed triggers before releasing TxIPdu.
 * @param[in] id Validated Tx I-PDU losing its last active owner.
 * @param[in,out] notify Caller-owned bitmap with one bit per Tx signal.
 * @pre The caller holds TxIPdu and supplies a non-null bitmap.
 * @see SWS_Com_00479
 */
static void Com_CollectStoppedTx(PduIdType id, uint8 *notify)
{
    const Com_IPduConfigType *layout = &Com_TxIPdus[id].Layout;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        if (Com_TxTriggers[index] != 0u) {
            notify[index / 8u] |= Com_BitMask(index);
            Com_TxTriggers[index] = 0u;
        }
    }
}
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

/* Each group contributes at most one active owner per member
 * (SWS_Com_00771). Only a stop with Tx notifications supplies a bitmap. */
static void Com_SetGroup(uint32 id, boolean start, boolean initialize,
                         uint8 *notify)
{
#if (COM_TX_ERROR_NOTIFICATION) == STD_OFF
    (void)notify;
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_OFF */
#if ((COM_IPDU_GROUP_COUNT) > 0u) || ((COM_DEV_ERROR_DETECT) == STD_ON)
    if (Com_Status != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(start ? COM_SID_IPDU_GROUP_START
                                      : COM_SID_IPDU_GROUP_STOP,
                                COM_E_UNINIT);
    }
#endif /* I-PDU groups or DET */
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (id < (COM_IPDU_GROUP_COUNT)) {
        const Com_IpduGroupConfigType *group = &Com_IpduGroups[id];
        const PduIdType *members = &Com_IpduGroupMembers[group->FirstRef];
        if (group->Direction == COM_GROUP_RX) {
            SchM_Enter_Com_RxSignal();
            if (Com_GroupStarted[id] != start) {
                Com_GroupStarted[id] = start;
                for (uint32 i = 0u; i < group->MemberCount; ++i) {
                    Com_SetRxGroupMember(members[i], start, initialize);
                }
#if (COM_RX_DM) == STD_ON
                Com_SetGroupDM(id, start);
#endif /* (COM_RX_DM) == STD_ON */
            }
            SchM_Exit_Com_RxSignal();
        }
#if (COM_TX_IPDU_COUNT) > 0u
        else {
#if (COM_TX_RETAINED_COUNT) > 0u
            uint32 lost = 0u;
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
            SchM_Enter_Com_TxIPdu();
            if (Com_GroupStarted[id] != start) {
                Com_GroupStarted[id] = start;
                for (uint32 i = 0u; i < group->MemberCount; ++i) {
                    const PduIdType member = members[i];
                    Com_SetTxGroupMember(member, start, initialize);
#if (COM_TX_RETAINED_COUNT) > 0u
                    if (Com_StopRetainedTx(member)) {
                        ++lost;
                    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
                    if (!start && !Com_TxActive(&Com_TxBuffers[member])) {
                        Com_CollectStoppedTx(member, notify);
                    }
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
                }
            }
            SchM_Exit_Com_TxIPdu();
#if (COM_TX_RETAINED_COUNT) > 0u
            /* One report per stopped I-PDU, outside TxIPdu (SWS_Com_00953). */
            for (uint32 i = 0u; i < lost; ++i) {
                Com_ReportTxLoss();
            }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
        }
#endif /* (COM_TX_IPDU_COUNT) > 0u */
        return;
    }
#else
    (void)id;
    (void)start;
    (void)initialize;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    COM_STOP_OR_RETURN_VOID(start ? COM_SID_IPDU_GROUP_START
                                  : COM_SID_IPDU_GROUP_STOP,
                            COM_E_PARAM);
}

void Com_IpduGroupStart(Com_IpduGroupIdType IpduGroupId, boolean initialize)
{
    Com_SetGroup(IpduGroupId, TRUE, initialize, NULL_PTR);
}

void Com_IpduGroupStop(Com_IpduGroupIdType IpduGroupId)
{
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
    /* A callback can start another owner and write the same signal.
     * Isolate this stop's notifications (SWS_Com_91001, SWS_Com_91002). */
    uint8 notify[((COM_TX_SIGNAL_COUNT) + 7UL) / 8UL] = { 0u };
    Com_SetGroup(IpduGroupId, FALSE, FALSE, notify);
    for (uint32 i = 0u; i < (COM_TX_SIGNAL_COUNT); ++i) {
        if ((notify[i / 8u] & Com_BitMask(i)) != 0u) {
            const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[i];
            signal->ErrorCallback(signal->ErrorHandle);
        }
    }
#else
    Com_SetGroup(IpduGroupId, FALSE, FALSE, NULL_PTR);
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
}

static void Com_SetReceptionDM(uint32 id, boolean enabled)
{
#if ((COM_RX_DM) == STD_ON) || ((COM_DEV_ERROR_DETECT) == STD_ON)
#if (COM_DEV_ERROR_DETECT) == STD_ON
    const uint8 service =
        enabled ? COM_SID_ENABLE_RECEPTION_DM : COM_SID_DISABLE_RECEPTION_DM;
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */
    if (Com_Status != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(service, COM_E_UNINIT);
    }
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (id < (COM_IPDU_GROUP_COUNT)) {
#if (COM_RX_DM) == STD_ON
        /* Tx groups do not participate (SWS_Com_00534). */
        if (Com_IpduGroups[id].Direction == COM_GROUP_RX) {
            SchM_Enter_Com_RxSignal();
            if (Com_GroupStarted[id]) {
                Com_SetGroupDM(id, enabled);
            }
            SchM_Exit_Com_RxSignal();
        }
#endif /* (COM_RX_DM) == STD_ON */
        return;
    }
#else
    (void)id;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    COM_STOP_OR_RETURN_VOID(service, COM_E_PARAM);
#else
    (void)id;
    (void)enabled;
#endif /* reception deadline monitoring or DET */
}

void Com_EnableReceptionDM(Com_IpduGroupIdType IpduGroupId)
{
    Com_SetReceptionDM(IpduGroupId, TRUE);
}

void Com_DisableReceptionDM(Com_IpduGroupIdType IpduGroupId)
{
    Com_SetReceptionDM(IpduGroupId, FALSE);
}

void Com_DeInit(void)
{
    if (Com_Status != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(COM_SID_DEINIT, COM_E_UNINIT);
    }

#if (COM_IPDU_GROUP_COUNT) > 0u
    for (uint32 id = 0u; id < (COM_IPDU_GROUP_COUNT); ++id) {
        if (Com_GroupStarted[id]) {
            Com_IpduGroupStop((Com_IpduGroupIdType)id);
        }
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    Com_Status = COM_UNINIT;
}

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
