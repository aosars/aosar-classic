/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Tx.c
 * @brief Update signals and schedule DIRECT I-PDUs.
 */

#include "Com.h"
#include "SchM_Com.h"
#include "Com_Cfg.h"

#if COM_TX_IPDU_COUNT > 0u
#include "Com_Config.h"
#include "Com_Internal.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "PduR_Com.h"
#include "Std_Types.h"

#include <string.h>

/** @name Transmit service IDs for Det
 * @{ */
#define COM_SID_SEND_SIGNAL             0x0Au
#define COM_SID_SEND_SIGNAL_GROUP       0x0Du
#define COM_SID_INVALIDATE_SIGNAL_GROUP 0x1Bu
#define COM_SID_SEND_SIGNAL_GROUP_ARRAY 0x23u
#define COM_SID_SEND_DYN_SIGNAL         0x21u
#define COM_SID_INVALIDATE_SIGNAL       0x10u
#define COM_SID_TX_CONFIRMATION         0x40u
#define COM_SID_TRIGGER_TRANSMIT        0x41u
/** @} */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

static boolean Com_TxActive(const Com_TxBufferType *buffer)
{
#if COM_IPDU_GROUP_COUNT > 0u
    return buffer->ActiveGroups != 0u;
#else
    (void)buffer;
    return TRUE;
#endif /* COM_IPDU_GROUP_COUNT > 0u */
}

/* Called once per standalone write or group commit while holding TxIPdu. */
static boolean Com_RequestTx(Com_TxBufferType *buffer,
                             const Com_TxSignalConfigType *signal)
{
    /* A write or group commit counts even if the value is unchanged
     * (SWS_Com_00061, SWS_Com_00801). */
    if (signal->HasUpdateBit) {
        const uint32 bit = signal->UpdateBitPosition;
        buffer->Image.Data[bit / 8u] |= (uint8)(1u << (bit % 8u));
    }
    /* PENDING preserves an earlier trigger. TRIGGERED also applies when
     * the value is unchanged (SWS_Com_00625, SWS_Com_00741). */
    const boolean active = Com_TxActive(buffer);
    if (active && signal->TransferProperty == COM_TRIGGERED) {
        buffer->Requested = TRUE;
    }
    return active;
}

static boolean Com_ValidateTxSignal(Com_SignalIdType id, uint8 service)
{
#if COM_DEV_ERROR_DETECT == STD_OFF
    (void)service;
#endif /* COM_DEV_ERROR_DETECT == STD_OFF */
    if (Com_GetStatus() != COM_INIT) {
        COM_REPORT(service, COM_E_UNINIT);
        return FALSE;
    }
    if (id < COM_RX_SIGNAL_COUNT ||
        id >= COM_RX_SIGNAL_COUNT + COM_TX_SIGNAL_COUNT) {
        COM_REPORT(service, COM_E_PARAM);
        return FALSE;
    }
#if COM_TX_SIGNAL_GROUP_COUNT > COM_TX_SHADOW_COUNT
    /* Array members have no individual application access (SWS_Com_00843). */
    if (Com_TxGroupOf[id - COM_RX_SIGNAL_COUNT] > COM_TX_SHADOW_COUNT) {
        COM_REPORT(service, COM_E_PARAM);
        return FALSE;
    }
#endif /* COM_TX_SIGNAL_GROUP_COUNT > COM_TX_SHADOW_COUNT */
    return TRUE;
}

/* Invalidation follows the same update path as a write (SWS_Com_00099).
 * Both inputs are already in the representation used by the packer. */
static uint8 Com_StoreTxSignal(uint32 index, Com_SignalValueType value,
                               Com_ArrayValueType array)
{
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    Com_TxBufferType *buffer = &Com_TxBuffers[Com_TxOwners[index]];

    SchM_Enter_Com_TxIPdu();
#if COM_TX_SHADOW_COUNT > 0u
    const uint16 group = Com_TxGroupOf[index];
    if (group != 0u) {
        Com_WriteField(&Com_TxShadows[group - 1u], &signal->Layout, value,
                       array);
        const boolean active = Com_TxActive(buffer);
        SchM_Exit_Com_TxIPdu();
        return active ? E_OK : COM_SERVICE_NOT_AVAILABLE;
    }
#endif /* COM_TX_SHADOW_COUNT > 0u */
    Com_WriteField(&buffer->Image, &signal->Layout, value, array);
    const boolean active = Com_RequestTx(buffer, signal);
    SchM_Exit_Com_TxIPdu();
    /* A stopped write changes only the buffered value (SWS_Com_00334). */
    return active ? E_OK : COM_SERVICE_NOT_AVAILABLE;
}

static uint8 Com_UpdateSignal(Com_SignalIdType id, const void *data,
                              uint32 length, uint8 service)
{
    if (!Com_ValidateTxSignal(id, service)) {
        return COM_SERVICE_NOT_AVAILABLE;
    }
    if (data == NULL_PTR) {
        COM_REPORT(service, COM_E_PARAM_POINTER);
        return COM_SERVICE_NOT_AVAILABLE;
    }

    const uint32 index = id - COM_RX_SIGNAL_COUNT;
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    if ((signal->Layout.Type == COM_UINT8_DYN) !=
        (service == COM_SID_SEND_DYN_SIGNAL)) {
        COM_REPORT(service, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    Com_SignalValueType value;
    switch (signal->Layout.Type) {
    case COM_UINT8_DYN:
        if (length > signal->Layout.Array->Length) {
            return E_NOT_OK;
        }
        value = 0u;
        break;
    case COM_UINT8_N:
        length = signal->Layout.Array->Length;
        value = 0u; /* Copy the borrowed bytes under TxIPdu below. */
        break;
    case COM_FLOAT32:
    case COM_FLOAT64:
        value = Com_LoadFloatBits(signal->Layout.Type, data);
        break;
    case COM_BOOLEAN:
        value = *(const boolean *)data ? 1u : 0u;
        break;
    case COM_UINT8:
        value = *(const uint8 *)data;
        break;
    case COM_UINT16:
        value = *(const uint16 *)data;
        break;
    case COM_UINT32:
        value = *(const uint32 *)data;
        break;
    case COM_UINT64:
        value = *(const uint64 *)data;
        break;
    case COM_SINT64:
        value = (Com_SignalValueType)(*(const sint64 *)data);
        break;
    case COM_SINT32:
        value = (Com_SignalValueType)(*(const sint32 *)data);
        break;
    case COM_SINT8:
        value = (Com_SignalValueType)(*(const sint8 *)data);
        break;
    case COM_SINT16:
        value = (Com_SignalValueType)(*(const sint16 *)data);
        break;
    default:
        return COM_SERVICE_NOT_AVAILABLE;
    }

    /* The host rejects out-of-range values before changing the image. */
    if (signal->Layout.Array == NULL_PTR &&
        !Com_ValueFits(&signal->Layout, value)) {
        COM_REPORT(service, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }

    return Com_StoreTxSignal(index, value,
                             (Com_ArrayValueType){ data, length });
}

uint8 Com_SendSignal(Com_SignalIdType SignalId, const void *SignalDataPtr)
{
    return Com_UpdateSignal(SignalId, SignalDataPtr, 0u, COM_SID_SEND_SIGNAL);
}

uint8 Com_SendDynSignal(Com_SignalIdType SignalId, const void *SignalDataPtr,
                        uint32 Length)
{
    return Com_UpdateSignal(SignalId, SignalDataPtr, Length,
                            COM_SID_SEND_DYN_SIGNAL);
}

uint8 Com_InvalidateSignal(Com_SignalIdType SignalId)
{
    if (!Com_ValidateTxSignal(SignalId, COM_SID_INVALIDATE_SIGNAL)) {
        return COM_SERVICE_NOT_AVAILABLE;
    }
    const uint32 index = SignalId - COM_RX_SIGNAL_COUNT;
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    if (!signal->HasInvalidValue) {
        return COM_SERVICE_NOT_AVAILABLE;
    }
    return Com_StoreTxSignal(index, signal->InvalidValue,
                             signal->Layout.Array != NULL_PTR
                                 ? signal->Layout.Array->Invalid
                                 : (Com_ArrayValueType){ 0 });
}

#if COM_TX_SHADOW_COUNT > 0u
/* Merge only the member bits. Interleaved standalone fields and other
 * groups may have changed since the last commit (SWS_Com_00050). */
static void Com_CommitMember(Com_ImageType *image, const Com_ImageType *shadow,
                             const Com_SignalConfigType *signal)
{
    if (signal->Array == NULL_PTR) {
        Com_PackSignal(signal, Com_UnpackSignal(signal, shadow->Data),
                       image->Data);
    } else {
        const uint32 start = signal->BitPosition / 8u;
        const Com_ArrayValueType value = { &shadow->Data[start],
                                           signal->Type == COM_UINT8_DYN
                                               ? shadow->Length - start
                                               : signal->Array->Length };
        Com_WriteField(image, signal, 0u, value);
    }
}
#endif /* COM_TX_SHADOW_COUNT > 0u */

static uint8 Com_CommitTxGroup(Com_SignalGroupIdType id, uint8 service,
                               const uint8 *data)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_REPORT(service, COM_E_UNINIT);
        return COM_SERVICE_NOT_AVAILABLE;
    }
#if COM_TX_SIGNAL_GROUP_COUNT > 0u
    const uint32 firstTx = COM_RX_SIGNAL_GROUP_COUNT;
    if (id < firstTx || id >= firstTx + COM_TX_SIGNAL_GROUP_COUNT) {
        COM_REPORT(service, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    const uint32 index = id - firstTx;
    const Com_SignalGroupConfigType *group = &Com_TxSignalGroups[index];
    const boolean arrayAccess = group->ArrayLength != 0u;
    if (service != COM_SID_INVALIDATE_SIGNAL_GROUP &&
        (service == COM_SID_SEND_SIGNAL_GROUP_ARRAY) != arrayAccess) {
        COM_REPORT(service, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    if (service == COM_SID_SEND_SIGNAL_GROUP_ARRAY && data == NULL_PTR) {
        COM_REPORT(service, COM_E_PARAM_POINTER);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    const Com_SignalIdType *members = &Com_TxSignalRefs[group->FirstRef];
    const uint32 first = members[0] - COM_RX_SIGNAL_COUNT;
    Com_TxBufferType *buffer = &Com_TxBuffers[Com_TxOwners[first]];
    Com_ImageType *target = &buffer->Image;
#if COM_TX_SHADOW_COUNT > 0u
    if (!arrayAccess) {
        target = &Com_TxShadows[index];
    }
#endif /* COM_TX_SHADOW_COUNT > 0u */

    SchM_Enter_Com_TxIPdu();
    if (arrayAccess && data != NULL_PTR) {
        /* Include all padding, without repacking fields (SWS_Com_00846). */
        memcpy(&target->Data[group->ArrayStart], data, group->ArrayLength);
    } else if (service == COM_SID_INVALIDATE_SIGNAL_GROUP) {
        boolean changed = FALSE;
        for (uint32 i = 0u; i < group->SignalCount; ++i) {
            const Com_TxSignalConfigType *member =
                &Com_TxSignalConfigs[members[i] - COM_RX_SIGNAL_COUNT];
            if (member->HasInvalidValue) {
                const Com_ArrayConfigType *array = member->Layout.Array;
                Com_WriteField(target, &member->Layout, member->InvalidValue,
                               array != NULL_PTR ? array->Invalid
                                                 : (Com_ArrayValueType){ 0 });
                changed = TRUE;
            }
        }
        if (!changed) {
            SchM_Exit_Com_TxIPdu();
            return COM_SERVICE_NOT_AVAILABLE;
        }
    }
#if COM_TX_SHADOW_COUNT > 0u
    if (!arrayAccess) {
        for (uint32 i = 0u; i < group->SignalCount; ++i) {
            const uint32 member = members[i] - COM_RX_SIGNAL_COUNT;
            Com_CommitMember(&buffer->Image, target,
                             &Com_TxSignalConfigs[member].Layout);
        }
    }
#endif /* COM_TX_SHADOW_COUNT > 0u */
    const boolean active = Com_RequestTx(buffer, &Com_TxSignalConfigs[first]);
    SchM_Exit_Com_TxIPdu();
    return active ? E_OK : COM_SERVICE_NOT_AVAILABLE;
#else
    (void)data;
    (void)id;
    (void)service;
    COM_REPORT(service, COM_E_PARAM);
    return COM_SERVICE_NOT_AVAILABLE;
#endif /* COM_TX_SIGNAL_GROUP_COUNT > 0u */
}

uint8 Com_SendSignalGroup(Com_SignalGroupIdType SignalGroupId)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_SEND_SIGNAL_GROUP,
                             NULL_PTR);
}

#if COM_ENABLE_SIGNAL_GROUP_ARRAY_API == STD_ON
uint8 Com_SendSignalGroupArray(Com_SignalGroupIdType SignalGroupId,
                               const uint8 *SignalGroupArrayPtr)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_SEND_SIGNAL_GROUP_ARRAY,
                             SignalGroupArrayPtr);
}
#endif /* COM_ENABLE_SIGNAL_GROUP_ARRAY_API == STD_ON */

uint8 Com_InvalidateSignalGroup(Com_SignalGroupIdType SignalGroupId)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_INVALIDATE_SIGNAL_GROUP,
                             NULL_PTR);
}

Std_ReturnType Com_TriggerTransmit(PduIdType TxPduId, PduInfoType *PduInfoPtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_REPORT(COM_SID_TRIGGER_TRANSMIT, COM_E_UNINIT);
        return E_NOT_OK;
    }
    if (TxPduId >= COM_TX_IPDU_COUNT) {
        COM_REPORT(COM_SID_TRIGGER_TRANSMIT, COM_E_PARAM);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR || PduInfoPtr->SduDataPtr == NULL_PTR) {
        COM_REPORT(COM_SID_TRIGGER_TRANSMIT, COM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[TxPduId];
    SchM_Enter_Com_TxIPdu();
    const PduLengthType length = Com_TxBuffers[TxPduId].Image.Length;
    if (PduInfoPtr->SduLength < length) {
        SchM_Exit_Com_TxIPdu();
        return E_NOT_OK;
    }
#if COM_IPDU_GROUP_COUNT > 0u
    if (Com_TxBuffers[TxPduId].ActiveGroups == 0u) {
        SchM_Exit_Com_TxIPdu();
        return E_NOT_OK;
    }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    /* Copy the marked image before consuming its bits (SWS_Com_00578). */
    memcpy(PduInfoPtr->SduDataPtr, Com_TxBuffers[TxPduId].Image.Data, length);
    if (ipdu->ClearUpdateBit == COM_CLEAR_ON_TRIGGER_TRANSMIT) {
        Com_ClearTxUpdateBits(TxPduId);
    }
    SchM_Exit_Com_TxIPdu();
    PduInfoPtr->SduLength = length;
    return E_OK;
}

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
/* Notify every bound signal, including PENDING fields (SWS_Com_00304).
 * The user may write signals while handling the timeout. */
static void Com_NotifyTxTimeout(const Com_IPduConfigType *layout)
{
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalRefs[layout->FirstRef + i] - COM_RX_SIGNAL_COUNT;
        const Com_TxTimeoutNotificationType *notification =
            Com_TxSignalConfigs[index].TimeoutNotification;

        if (notification != NULL_PTR) {
            Com_TxTimeoutCallbacks[notification->CallbackIndex](
                notification->Handle);
        }
    }
}
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */

static void Com_SubmitTxIPdu(uint32 id, Com_ImageType *snapshot)
{
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
    const PduInfoType pdu = { snapshot->Data, NULL_PTR, snapshot->Length };

    /* A group stop during notification can revoke a frozen request. */
    SchM_Enter_Com_TxIPdu();
    if (!Com_TxBuffers[id].Scheduled) {
        SchM_Exit_Com_TxIPdu();
        return;
    }
    Com_TxBuffers[id].Scheduled = FALSE;

    /* Start before submission, even on rejection. Repeated requests
     * cannot extend a running deadline (SWS_Com_00878, SWS_Com_00879). */
    if (ipdu->TimeoutTicks != 0u) {
        Com_TxDeadlineType *deadline = &Com_TxDeadlines[id];

        if (deadline->RemainingTicks == 0u) {
            deadline->RemainingTicks = deadline->Started
                                           ? ipdu->TimeoutTicks
                                           : ipdu->FirstTimeoutTicks;
            deadline->Started = TRUE;
        }
    }
    SchM_Exit_Com_TxIPdu();

    /* One attempt per tick, no retry (SWS_Com_00478, SWS_Com_00467). */
    const Std_ReturnType result = PduR_ComTransmit(ipdu->PduRId, &pdu);
    if (result == E_OK && ipdu->ClearUpdateBit == COM_CLEAR_ON_TRANSMIT) {
        /* PduR has accepted the snapshot (SWS_Com_00062). */
        SchM_Enter_Com_TxIPdu();
        Com_ClearTxUpdateBits((PduIdType)id);
        SchM_Exit_Com_TxIPdu();
    }
}

void Com_MainFunctionTx_Host(void)
{
    if (Com_GetStatus() != COM_INIT) {
        return;
    }

    /* The non-reentrant scheduler freezes the entire tick before dispatch.
     * A callback may trigger any I-PDU, regardless of its table position. */
    static Com_ImageType batch[COM_TX_IPDU_COUNT];
    static PduIdType pending[COM_TX_IPDU_COUNT];
    uint32 count = 0u;
#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
    static boolean expired[COM_TX_IPDU_COUNT];
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */

    SchM_Enter_Com_TxIPdu();
    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        Com_TxBufferType *buffer = &Com_TxBuffers[id];
        Com_TxDeadlineType *deadline = &Com_TxDeadlines[id];

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
        expired[id] = deadline->RemainingTicks == 1u;
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
        if (deadline->RemainingTicks != 0u) {
            --deadline->RemainingTicks;
        }
        buffer->Scheduled = buffer->Requested;
        if (buffer->Requested) {
            pending[count] = (PduIdType)id;
            ++count;
            batch[id].Length = buffer->Image.Length;
            memcpy(batch[id].Data, buffer->Image.Data, buffer->Image.Length);
            buffer->Requested = FALSE;
        }
    }
    SchM_Exit_Com_TxIPdu();

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        if (expired[id]) {
            Com_NotifyTxTimeout(&Com_TxIPdus[id].Layout);
        }
    }
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
    for (uint32 i = 0u; i < count; ++i) {
        const PduIdType id = pending[i];
        Com_SubmitTxIPdu(id, &batch[id]);
    }
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_REPORT(COM_SID_TX_CONFIRMATION, COM_E_UNINIT);
        return;
    }
    if (TxPduId >= COM_TX_IPDU_COUNT) {
        COM_REPORT(COM_SID_TX_CONFIRMATION, COM_E_PARAM);
        return;
    }

    /* Confirmation identifies only the I-PDU. Even a late success stops
     * its current timer without consuming a new trigger (SWS_Com_00880). */
    if (result == E_OK) {
        SchM_Enter_Com_TxIPdu();
#if COM_IPDU_GROUP_COUNT > 0u
        if (Com_TxBuffers[TxPduId].ActiveGroups == 0u) {
            SchM_Exit_Com_TxIPdu();
            return;
        }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
        Com_TxDeadlines[TxPduId].RemainingTicks = 0u;
        if (Com_TxIPdus[TxPduId].ClearUpdateBit == COM_CLEAR_ON_CONFIRMATION) {
            /* Confirmation clears all bits, even for signals rewritten
             * since submission. Keep data and queued triggers (SWS_Com_00577). */
            Com_ClearTxUpdateBits(TxPduId);
        }
        SchM_Exit_Com_TxIPdu();
    }
}

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* COM_TX_IPDU_COUNT > 0u */
