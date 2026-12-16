/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com.c
 * @brief Store complete unsigned signals and return protected snapshots.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "SchM_Com.h"

/* Arguments must be side-effect free. Disabled reports skip evaluation. */
#if COM_DEV_ERROR_DETECT == STD_ON
#include "Det.h"
#define COM_REPORT(api, error) \
    ((void)Det_ReportError(COM_MODULE_ID, 0u, (api), (error)))
#else
#define COM_REPORT(api, error) ((void)0)
#endif /* COM_DEV_ERROR_DETECT == STD_ON */

/** @name Service IDs used in Com development reports
 * @{ */
#define COM_SID_INIT           0x01u
#define COM_SID_DEINIT         0x02u
#define COM_SID_RECEIVE_SIGNAL 0x0Bu
#define COM_SID_RX_INDICATION  0x42u
/** @} */

/* Only the serial lifecycle owner changes readiness, with no active users. */
static boolean Com_Initialized;

/* Com_Init loads initial values. RxSignal protects subsequent access. */
static uint16 Com_RxSignals[COM_RX_SIGNAL_COUNT];

void Com_Init(const Com_ConfigType *config)
{
    boolean assignedSignals[COM_RX_SIGNAL_COUNT] = { FALSE };

    Com_Initialized = FALSE;
    if (config != NULL_PTR || Com_RxIPduCount != COM_RX_IPDU_COUNT ||
        Com_RxSignalCount != COM_RX_SIGNAL_COUNT) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }

    for (uint32 i = 0u; i < Com_RxIPduCount; ++i) {
        if (!Com_ValidateRxIPdu(&Com_RxIPdus[i], COM_MAX_IPDU_LENGTH,
                                assignedSignals)) {
            COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
            return;
        }
    }

    /* Ungrouped I-PDUs start at initialization (SWS_Com_00840).
     * Do not expose any values until every signal has an owner. */
    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        if (!assignedSignals[id]) {
            COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
            return;
        }
        Com_RxSignals[id] = Com_RxSignalConfigs[id].InitialValue;
    }
    Com_Initialized = TRUE;
}

void Com_DeInit(void)
{
    if (!Com_Initialized) {
        COM_REPORT(COM_SID_DEINIT, COM_E_UNINIT);
        return;
    }

    Com_Initialized = FALSE;
}

/* The validated field fits in 16 bits. Assemble the unsigned value without
 * assuming payload alignment or using the host byte order. */
static uint16 Com_UnpackSignal(const Com_SignalConfigType *signal,
                               const uint8 *data)
{
    uint32 value = 0u;

    for (uint32 bit = 0u; bit < signal->BitSize; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint32 source = data[position / 8u];
        const uint32 shift = signal->Endianness == COM_BIG_ENDIAN
                                 ? signal->BitSize - 1u - bit
                                 : bit;

        value |= ((source >> (position % 8u)) & 1u) << shift;
    }
    return (uint16)value;
}

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (!Com_Initialized) {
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

    const Com_IPduConfigType *ipdu = &Com_RxIPdus[RxPduId];

    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + i];
        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        /* Both packing orders advance by increasing byte address.
         * Skip incomplete signals independently (SWS_Com_00574). */
        const uint32 lastBit = Com_BitPosition(signal, signal->BitSize - 1u);

        if (lastBit / 8u < PduInfoPtr->SduLength) {
            const uint16 value =
                Com_UnpackSignal(signal, PduInfoPtr->SduDataPtr);

            /* Protect only Com-owned data (SWS_BSW_00134). */
            SchM_Enter_Com_RxSignal();
            Com_RxSignals[id] = value;
            SchM_Exit_Com_RxSignal();
        }
    }
}

uint8 Com_ReceiveSignal(Com_SignalIdType SignalId, void *SignalDataPtr)
{
    if (!Com_Initialized) {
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
    const uint16 value = Com_RxSignals[SignalId];
    SchM_Exit_Com_RxSignal();

    if (Com_RxSignalConfigs[SignalId].Type == COM_UINT8) {
        *(uint8 *)SignalDataPtr = (uint8)value;
    } else {
        *(uint16 *)SignalDataPtr = value;
    }
    return E_OK;
}
