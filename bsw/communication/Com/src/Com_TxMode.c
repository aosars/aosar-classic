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
 * @file Com_TxMode.c
 * @brief Select the transmit schedule from committed signal conditions.
 */

#include "Com.h"
#include "Com_Cfg.h"

#if (COM_TX_IPDU_COUNT) > 0u
#include "Com_Config.h"
#include "Com_Filter.h"
#include "Com_Internal.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
#include <stddef.h>
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

#if (COM_DEV_ERROR_DETECT) == STD_ON
#define COM_SID_SWITCH_IPDU_TX_MODE 0x27u
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */

/** @brief The cause determines the first request and cyclic offset. */
typedef enum
{
    COM_TX_MODE_START,    /**< Establish the initial schedule. */
    COM_TX_MODE_EXPLICIT, /**< Apply the requested mode and its offset. */
    COM_TX_MODE_UPDATE    /**< Apply the committed data without an offset. */
} Com_TxModeCauseType;

#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* A write changes only the conditions of the committed signals. */
static Com_FilterStateType Com_TxFilters[COM_TX_SIGNAL_COUNT];
static boolean Com_TxConditions[COM_TX_SIGNAL_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Tx filters select the schedule without rejecting data (SWS_Com_00602).
 * Read the committed image so shadow and serialized groups agree. */
void Com_UpdateCondition(uint32 index, const Com_ImageType *image)
{
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    if (signal->Filter != NULL_PTR) {
        const Com_SignalConfigType *field = &signal->Layout;
        const Com_SignalValueType value =
            (field->Array == NULL_PTR) ? Com_UnpackSignal(field, image->Data)
                                       : 0u;
        Com_TxConditions[index] = Com_EvaluateFilter(
            field, signal->Filter, &Com_TxFilters[index], value, TRUE);
    }
}

/* No contributors means TRUE. Otherwise OR only configured conditions
 * (SWS_Com_00676 through SWS_Com_00679). */
static const Com_TxModeConfigType *
Com_SelectTxMode(const Com_TxIPduConfigType *ipdu)
{
    if (ipdu->ModeFalse == NULL_PTR) {
        return &ipdu->ModeTrue;
    }
    const Com_IPduConfigType *layout = &ipdu->Layout;
    boolean filtered = FALSE;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        if (Com_TxSignalConfigs[index].Filter != NULL_PTR) {
            filtered = TRUE;
            if (Com_TxConditions[index]) {
                return &ipdu->ModeTrue;
            }
        }
    }
    return filtered ? ipdu->ModeFalse : &ipdu->ModeTrue;
}

/**
 * @brief Replace the previous event at the committing service.
 * @param[in] id Validated Tx I-PDU handle under TxIPdu.
 * @param[in] repeat TRUE to use the mode's configured repetitions.
 * @see SWS_Com_00279, SWS_Com_00330, SWS_Com_00741, SWS_Com_00582
 * @see SWS_Com_00767, SWS_Com_00768, SWS_Com_00769, SWS_Com_00770
 * @see SWS_Com_00878, SWS_Com_00739, SWS_Com_00494
 */
static void Com_QueueTxEvent(PduIdType id, boolean repeat)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    const Com_TxModeConfigType *mode = buffer->Mode;

    if (mode->NumberOfRepetitions != 0u) {
        /* A dispatch hook may queue another event after sampling a
         * single send. Only an unfinished sequence loses its event bit.
         * Retire stale retry credit and keep independent MIXED cycles. */
        const Com_TxRequestType keep =
            (buffer->Sequence.Remaining != 0u)
                ? COM_TX_KEEP_ON_REPLACE
                : (COM_TX_KEEP_ON_REPLACE | COM_TX_REQUEST_EVENT);
        Com_EndTxSequence(buffer, keep);
        if (repeat) {
            /* Include the first transmission even at 255 repetitions. */
            buffer->Sequence.Remaining = mode->NumberOfRepetitions;
            ++buffer->Sequence.Remaining;
        }
        /* A single send starts ordinary monitoring at submission.
         * DIRECT still resets an active window. */
        if (repeat || (Com_TxDeadlines[id].RemainingTicks != 0u)) {
            Com_ArmTxDeadline(id, mode->Mode == COM_DIRECT);
        }
    }
    buffer->PendingRequests = (Com_TxRequestType)((buffer->PendingRequests &
                                                   ~COM_TX_REQUEST_REPETITION) |
                                                  COM_TX_REQUEST_EVENT);
}

/**
 * @brief Replace mode requests while preserving explicit sends and retries.
 * @see SWS_Com_00239, SWS_Com_00244, SWS_Com_00495, SWS_Com_00582
 * @see SWS_Com_00773, SWS_Com_00881
 */
static void Com_ApplyTxMode(PduIdType id, const Com_TxModeConfigType *mode,
                            Com_TxModeCauseType cause)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    buffer->Mode = mode;
    buffer->Sequence = (Com_TxSequenceType){ 0 };
#if ((COM_TX_TP_COUNT) > 0) || (((COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) && \
                                ((COM_TX_CALLOUT_COUNT) > 0))
    /* A pull hook may retire the mode before CanIf accepts its frame.
     * Even a pure cycle loses credit across this mode boundary. */
    if (buffer->Submitting) {
        buffer->SubmittingRequests = COM_TX_REQUEST_NONE;
    }
#endif /* TP or routed pulls with callouts */
    /* A timeout callback can change modes after request selection.
     * Initialization and the last group stop already clear both masks. */
    buffer->ScheduledRequests &= COM_TX_KEEP_ON_SWITCH;
    buffer->PendingRequests &= COM_TX_KEEP_ON_SWITCH;
#if (COM_IPDU_GROUP_COUNT) > 0u
    const boolean trigger =
        (cause == COM_TX_MODE_EXPLICIT) && Com_TxActive(buffer);
#else
    const boolean trigger = cause == COM_TX_MODE_EXPLICIT;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    /* A data-driven switch is handled by Com_RequestTx so a single
     * request never inherits the new mode's repetition count. */
    if (trigger && (mode->Mode == COM_DIRECT)) {
        Com_QueueTxEvent(id, TRUE);
    }
    buffer->CycleStarted = FALSE;
    buffer->CycleTicks = 0u;
    if (mode->PeriodTicks != 0u) {
        buffer->CycleTicks =
            ((cause == COM_TX_MODE_UPDATE) || (mode->OffsetTicks == 0u))
                ? 1u
                : mode->OffsetTicks;
    }
    if ((mode->Mode == COM_NONE) && !Com_NoneOnly(&Com_TxIPdus[id])) {
        /* Disable monitoring in the silent alternative (SWS_Com_00835). */
        Com_TxDeadlines[id].RemainingTicks = 0u;
    }
}

void Com_StartTxMode(PduIdType id, boolean initialize)
{
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    const Com_IPduConfigType *layout = &ipdu->Layout;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
        if (signal->Filter == NULL_PTR) {
            continue;
        }
        /* Initial data establishes the TMC without consuming a sample
         * (SWS_Com_00603, SWS_Com_00604, SWS_Com_00787). */
        if (signal->Filter->Algorithm == COM_FILTER_ONE_EVERY_N) {
            Com_TxFilters[index].Occurrence = 0u;
            Com_TxConditions[index] =
                signal->Filter->Params.EveryN.Offset == 0u;
        } else {
#if (COM_IPDU_GROUP_COUNT) > 0u
            if (!initialize) {
                /* Reuse the last result without consuming a sample. */
                continue;
            }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
            Com_TxFilters[index].OldValue = signal->Layout.InitialValue;
            Com_TxFilters[index].TimedOut = FALSE;
            Com_UpdateCondition(index, &buffer->Image);
        }
    }
    /* A preserving restart resumes the previous phase if still applicable
     * (SWS_Com_00222, SWS_Com_00223, SWS_Com_00229). */
    const Com_TxModeConfigType *mode = Com_SelectTxMode(ipdu);
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (initialize || (mode != buffer->Mode)) {
        Com_ApplyTxMode(id, mode, COM_TX_MODE_START);
    }
    const boolean monitor = Com_TxActive(buffer) && Com_NoneOnly(ipdu);
#else
    (void)initialize;
    Com_ApplyTxMode(id, mode, COM_TX_MODE_START);
    const boolean monitor = Com_NoneOnly(ipdu);
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    if (monitor && (buffer->TimeoutTicks != 0u)) {
        /* Group start owns the first NONE-only window (SWS_Com_00696). */
        Com_TxDeadlines[id].RemainingTicks = ipdu->FirstTimeoutTicks;
    }
}

void Com_SwitchIpduTxMode(PduIdType PduId, boolean Mode)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(COM_SID_SWITCH_IPDU_TX_MODE, COM_E_UNINIT);
    } else if (PduId >= (COM_TX_IPDU_COUNT)) {
        COM_STOP_OR_RETURN_VOID(COM_SID_SWITCH_IPDU_TX_MODE, COM_E_PARAM);
    } else {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[PduId];
        const Com_TxModeConfigType *mode =
            Mode ? &ipdu->ModeTrue : ipdu->ModeFalse;
        if (mode == NULL_PTR) {
            COM_STOP_OR_RETURN_VOID(COM_SID_SWITCH_IPDU_TX_MODE, COM_E_PARAM);
        } else {
            SchM_Enter_Com_TxIPdu();
            if (mode != Com_TxBuffers[PduId].Mode) {
                Com_ApplyTxMode(PduId, mode, COM_TX_MODE_EXPLICIT);
            }
            SchM_Exit_Com_TxIPdu();
        }
    }
}

/* Called once per standalone write or group commit while holding TxIPdu. */
uint8 Com_RequestTx(uint32 index, boolean changed)
{
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    const PduIdType id = Com_TxOwners[index];
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    /* A write or group commit counts even if the value is unchanged
     * (SWS_Com_00061, SWS_Com_00801). */
    if (signal->HasUpdateBit) {
        const uint32 bit = signal->UpdateBitPosition;
        buffer->Image.Data[bit / 8u] |= Com_BitMask(bit);
    }
#if (COM_IPDU_GROUP_COUNT) > 0u
    /* A stopped write changes only the buffered value (SWS_Com_00334). */
    if (!Com_TxActive(buffer)) {
        return COM_SERVICE_NOT_AVAILABLE;
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    const Com_TxModeConfigType *mode = Com_SelectTxMode(&Com_TxIPdus[id]);
    const Com_TransferPropertyType property = signal->TransferProperty;
    const boolean trigger =
        ((mode->Mode == COM_DIRECT) || (mode->Mode == COM_MIXED)) &&
        ((property == COM_TRIGGERED) ||
         (property == COM_TRIGGERED_WITHOUT_REPETITION) || changed);
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
    if (trigger && (signal->ErrorCallback != NULL)) {
        Com_TxTriggers[index] |= COM_TX_TRIGGER_PENDING;
    }
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
    const boolean switched = mode != buffer->Mode;
    if (switched) {
        Com_ApplyTxMode(id, mode, COM_TX_MODE_UPDATE);
    }
    /* A mode change can initiate DIRECT even without a user trigger.
     * Equal writes alone preserve the repetition grid (SWS_Com_00734). */
    if (trigger || (switched && (mode->Mode == COM_DIRECT))) {
        Com_QueueTxEvent(id, !trigger || Com_TxRepeats(property));
    }
    return E_OK;
}

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_TX_IPDU_COUNT) > 0u */
