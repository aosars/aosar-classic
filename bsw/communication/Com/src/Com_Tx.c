/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Tx.c
 * @brief Update unsigned signals and schedule ungrouped DIRECT I-PDUs.
 */

#include "Com.h"
#include "SchM_Com.h"
#include "Com_Cfg.h"

#ifdef COM_TX_IPDU_COUNT
#include "Com_Config.h"
#include "Com_Internal.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "PduR_Com.h"
#include "Std_Types.h"

#include <string.h>

/** @name Transmit service IDs for Det
 * @{ */
#define COM_SID_SEND_SIGNAL     0x0Au
#define COM_SID_TX_CONFIRMATION 0x40u
/** @} */

uint8 Com_SendSignal(Com_SignalIdType SignalId, const void *SignalDataPtr)
{
    if (!Com_Initialized) {
        COM_REPORT(COM_SID_SEND_SIGNAL, COM_E_UNINIT);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    if (SignalId < COM_RX_SIGNAL_COUNT ||
        SignalId >= COM_RX_SIGNAL_COUNT + COM_TX_SIGNAL_COUNT) {
        COM_REPORT(COM_SID_SEND_SIGNAL, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }
    if (SignalDataPtr == NULL_PTR) {
        COM_REPORT(COM_SID_SEND_SIGNAL, COM_E_PARAM_POINTER);
        return COM_SERVICE_NOT_AVAILABLE;
    }

    const uint32 index = SignalId - COM_RX_SIGNAL_COUNT;
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    const uint16 value = signal->Layout.Type == COM_UINT8
                             ? *(const uint8 *)SignalDataPtr
                             : *(const uint16 *)SignalDataPtr;

    /* The host rejects out-of-range values before changing the image. */
    if (((uint32)value >> signal->Layout.BitSize) != 0u) {
        COM_REPORT(COM_SID_SEND_SIGNAL, COM_E_PARAM);
        return COM_SERVICE_NOT_AVAILABLE;
    }

    Com_TxBufferType *buffer = &Com_TxBuffers[Com_TxOwners[index]];

    SchM_Enter_Com_TxIPdu();
    Com_PackSignal(&signal->Layout, value, buffer->Data);
    /* PENDING preserves an earlier trigger. TRIGGERED also applies when
     * the value is unchanged (SWS_Com_00625). */
    if (signal->TransferProperty == COM_TRIGGERED) {
        buffer->Requested = TRUE;
    }
    SchM_Exit_Com_TxIPdu();
    return E_OK;
}

void Com_MainFunctionTx_Host(void)
{
    if (!Com_Initialized) {
        return;
    }

    /* The non-reentrant scheduler freezes the entire tick before dispatch.
     * A callback may trigger any I-PDU, regardless of its table position. */
    static Com_TxBufferType batch[COM_TX_IPDU_COUNT];

    SchM_Enter_Com_TxIPdu();
    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        Com_TxBufferType *buffer = &Com_TxBuffers[id];

        batch[id].Requested = buffer->Requested;
        if (buffer->Requested) {
            memcpy(batch[id].Data, buffer->Data, Com_TxIPdus[id].Layout.Length);
            buffer->Requested = FALSE;
        }
    }
    SchM_Exit_Com_TxIPdu();

    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        if (batch[id].Requested) {
            const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
            const PduInfoType pdu = { batch[id].Data, NULL_PTR,
                                      ipdu->Layout.Length };

            /* One attempt per tick, no retry (SWS_Com_00478, SWS_Com_00467). */
            (void)PduR_ComTransmit(ipdu->PduRId, &pdu);
        }
    }
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (!Com_Initialized) {
        COM_REPORT(COM_SID_TX_CONFIRMATION, COM_E_UNINIT);
        return;
    }
    if (TxPduId >= COM_TX_IPDU_COUNT) {
        COM_REPORT(COM_SID_TX_CONFIRMATION, COM_E_PARAM);
        return;
    }

    /* No notification or deadline monitor is active. Neither result
     * cancels a new trigger nor schedules a retry. */
    (void)result;
}
#endif /* defined(COM_TX_IPDU_COUNT) */
