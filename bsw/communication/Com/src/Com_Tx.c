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
#define COM_SID_SEND_SIGNAL       0x0Au
#define COM_SID_SEND_DYN_SIGNAL   0x21u
#define COM_SID_INVALIDATE_SIGNAL 0x10u
#define COM_SID_TX_CONFIRMATION   0x40u
#define COM_SID_TRIGGER_TRANSMIT  0x41u
/** @} */

/* Freeze length with the data before any callback can rewrite the
 * live I-PDU (SWS_Com_00832). */
typedef struct
{
    uint8 Data[COM_MAX_IPDU_LENGTH]; /**< Payload copied for this dispatch. */
    PduLengthType Length;            /**< Number of bytes to transmit. */
} Com_TxSnapshotType;

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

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
    if (signal->Layout.Array != NULL_PTR) {
        const uint32 start = signal->Layout.BitPosition / 8u;
        Com_CopyArray(&buffer->Data[start], array.Data, array.Length);
        if (signal->Layout.Type == COM_UINT8_DYN) {
            /* Exclude stale tail bytes after a shorter write (SWS_Com_00757). */
            buffer->Length = start + array.Length;
        }
    } else {
        Com_PackSignal(&signal->Layout, value, buffer->Data);
    }
    /* A valid write counts even if the value did not change (SWS_Com_00061). */
    if (signal->HasUpdateBit) {
        const uint32 bit = signal->UpdateBitPosition;
        buffer->Data[bit / 8u] |= (uint8)(1u << (bit % 8u));
    }
    /* PENDING preserves an earlier trigger. TRIGGERED also applies when
     * the value is unchanged (SWS_Com_00625). */
#if COM_IPDU_GROUP_COUNT > 0u
    const boolean active = buffer->ActiveGroups != 0u;
#else
    const boolean active = TRUE;
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    if (active && signal->TransferProperty == COM_TRIGGERED) {
        buffer->Requested = TRUE;
    }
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
    const PduLengthType length = Com_TxBuffers[TxPduId].Length;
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
    memcpy(PduInfoPtr->SduDataPtr, Com_TxBuffers[TxPduId].Data, length);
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

static void Com_SubmitTxIPdu(uint32 id, Com_TxSnapshotType *snapshot)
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
    static Com_TxSnapshotType batch[COM_TX_IPDU_COUNT];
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
            batch[id].Length = buffer->Length;
            memcpy(batch[id].Data, buffer->Data, buffer->Length);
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
