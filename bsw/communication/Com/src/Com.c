/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com.c
 * @brief Manage I-PDU activation, signal storage and reception.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_Internal.h"
#if COM_IPDU_GROUP_COUNT > 0u
#include "Com_GroupConfig.h"
#endif /* COM_IPDU_GROUP_COUNT > 0u */
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "PduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "SchM_Com.h"

/** @name Service IDs used in Com development reports
 * @{ */
#define COM_SID_INIT             0x01u
#define COM_SID_DEINIT           0x02u
#define COM_SID_IPDU_GROUP_START 0x03u
#define COM_SID_IPDU_GROUP_STOP  0x04u
#define COM_SID_RECEIVE_SIGNAL   0x0Bu
#define COM_SID_RX_INDICATION    0x42u
/** @} */

#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Only the serial lifecycle owner changes readiness, with no active users. */
static Com_StatusType Com_Status;

/* Com_Init loads initial values. RxSignal protects subsequent access. */
static uint16 Com_RxSignals[COM_RX_SIGNAL_COUNT];

#if COM_IPDU_GROUP_COUNT > 0u
static boolean Com_GroupStarted[COM_IPDU_GROUP_COUNT];
static uint32 Com_RxActiveGroups[COM_RX_IPDU_COUNT];
static PduIdType Com_RxOwners[COM_RX_SIGNAL_COUNT];
#endif /* COM_IPDU_GROUP_COUNT > 0u */

#if COM_TX_IPDU_COUNT > 0u
Com_TxBufferType Com_TxBuffers[COM_TX_IPDU_COUNT];
Com_TxDeadlineType Com_TxDeadlines[COM_TX_IPDU_COUNT];
PduIdType Com_TxOwners[COM_TX_SIGNAL_COUNT];

#endif /* COM_TX_IPDU_COUNT > 0u */

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

#if COM_TX_IPDU_COUNT > 0u
void Com_PackSignal(const Com_SignalConfigType *signal, uint16 value,
                    uint8 *data)
{
    for (uint32 bit = 0u; bit < signal->BitSize; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint32 shift = signal->Endianness == COM_BIG_ENDIAN
                                 ? signal->BitSize - 1u - bit
                                 : bit;
        const uint32 mask = 1u << (position % 8u);
        uint8 *byte = &data[position / 8u];

        if (((uint32)value & (1u << shift)) != 0u) {
            *byte = (uint8)(*byte | mask);
        } else {
            *byte = (uint8)(*byte & ~mask);
        }
    }
}

/* Initial values never request transmission (SWS_Com_00217). */
static void Com_LoadTxData(uint32 id)
{
    const Com_IPduConfigType *layout = &Com_TxIPdus[id].Layout;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalRefs[layout->FirstRef + i] - COM_RX_SIGNAL_COUNT;
        const Com_SignalConfigType *signal = &Com_TxSignalConfigs[index].Layout;
        Com_PackSignal(signal, signal->InitialValue, Com_TxBuffers[id].Data);
    }
}

static boolean Com_InitTx(void)
{
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
    if (!Com_ValidateTxCallbacks(Com_TxTimeoutCallbacks)) {
        return FALSE;
    }
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */

    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
        const Com_IPduConfigType *layout = &ipdu->Layout;

        if (ipdu->PduRId >= PDUR_TX_ROUTE_COUNT ||
            !Com_ValidateTxIPdu(ipdu, assigned)) {
            return FALSE;
        }

        /* Unused bits start at zero and are never written. */
        Com_TxBuffers[id] = (Com_TxBufferType){ 0 };
        Com_TxDeadlines[id] = (Com_TxDeadlineType){ 0 };
        for (uint32 i = 0u; i < layout->SignalCount; ++i) {
            const uint32 index =
                Com_TxSignalRefs[layout->FirstRef + i] - COM_RX_SIGNAL_COUNT;
            Com_TxOwners[index] = (PduIdType)id;
        }
        Com_LoadTxData(id);
    }

    for (uint32 i = 0u; i < COM_TX_SIGNAL_COUNT; ++i) {
        if (!assigned[i]) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* COM_TX_IPDU_COUNT > 0u */

#if COM_IPDU_GROUP_COUNT > 0u
/* A permanent owner keeps ungrouped I-PDUs active (SWS_Com_00840).
 * Grouped members start with no active owner (SWS_Com_00444). */
static void Com_InitGroups(void)
{
    for (uint32 id = 0u; id < COM_RX_IPDU_COUNT; ++id) {
        Com_RxActiveGroups[id] = 1u;
    }
#if COM_TX_IPDU_COUNT > 0u
    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        Com_TxBuffers[id].ActiveGroups = 1u;
    }
#endif /* COM_TX_IPDU_COUNT > 0u */
    for (uint32 id = 0u; id < COM_IPDU_GROUP_COUNT; ++id) {
        const Com_IpduGroupConfigType *group = &Com_IpduGroups[id];
        Com_GroupStarted[id] = FALSE;
        for (uint32 i = 0u; i < group->MemberCount; ++i) {
            const PduIdType member = Com_IpduGroupMembers[group->FirstRef + i];
            if (group->Direction == COM_GROUP_RX) {
                Com_RxActiveGroups[member] = 0u;
            }
#if COM_TX_IPDU_COUNT > 0u
            else {
                Com_TxBuffers[member].ActiveGroups = 0u;
            }
#endif /* COM_TX_IPDU_COUNT > 0u */
        }
    }
}
#endif /* COM_IPDU_GROUP_COUNT > 0u */

void Com_Init(const Com_ConfigType *config)
{
    boolean assignedSignals[COM_RX_SIGNAL_COUNT] = { FALSE };

    Com_Status = COM_UNINIT;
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
#if COM_IPDU_GROUP_COUNT > 0u
        const Com_IPduConfigType *layout = &Com_RxIPdus[i];
        for (uint32 j = 0u; j < layout->SignalCount; ++j) {
            Com_RxOwners[Com_RxSignalRefs[layout->FirstRef + j]] = (PduIdType)i;
        }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    }

    /* Do not expose any values until every signal has an owner. */
    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        if (!assignedSignals[id]) {
            COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
            return;
        }
        Com_RxSignals[id] = Com_RxSignalConfigs[id].InitialValue;
    }
#if COM_TX_IPDU_COUNT > 0u
    if (!Com_InitTx()) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }
#endif /* COM_TX_IPDU_COUNT > 0u */
#if COM_IPDU_GROUP_COUNT > 0u
    if (!Com_ValidateGroups()) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }
    Com_InitGroups();
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    Com_Status = COM_INIT;
}

Com_StatusType Com_GetStatus(void)
{
    return Com_Status;
}

#if COM_IPDU_GROUP_COUNT > 0u
static void Com_SetRxGroupMember(PduIdType id, boolean start,
                                 boolean initialize)
{
    if (!start) {
        --Com_RxActiveGroups[id];
        return;
    }
    ++Com_RxActiveGroups[id];
    if (Com_RxActiveGroups[id] == 1u && initialize) {
        const Com_IPduConfigType *ipdu = &Com_RxIPdus[id];
        for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
            const Com_SignalIdType signal =
                Com_RxSignalRefs[ipdu->FirstRef + i];
            Com_RxSignals[signal] = Com_RxSignalConfigs[signal].InitialValue;
        }
    }
}

#if COM_TX_IPDU_COUNT > 0u
static void Com_SetTxGroupMember(PduIdType id, boolean start,
                                 boolean initialize)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    if (start) {
        ++buffer->ActiveGroups;
        if (buffer->ActiveGroups == 1u && initialize) {
            Com_LoadTxData(id);
        }
    } else {
        --buffer->ActiveGroups;
        if (buffer->ActiveGroups == 0u) {
            /* Revoke even a snapshot waiting behind a timeout callback
             * (SWS_Com_00777, SWS_Com_00115). The driver owns prior writes. */
            buffer->Requested = FALSE;
            buffer->Scheduled = FALSE;
            Com_TxDeadlines[id] = (Com_TxDeadlineType){ 0 };
        }
    }
}
#endif /* COM_TX_IPDU_COUNT > 0u */
#endif /* COM_IPDU_GROUP_COUNT > 0u */

/* Check the group flag under its directional exclusive area. Each group
 * contributes at most one active owner per member (SWS_Com_00771). */
static void Com_SetGroup(uint32 id, boolean start, boolean initialize)
{
    if (Com_Status != COM_INIT) {
        COM_REPORT(start ? COM_SID_IPDU_GROUP_START : COM_SID_IPDU_GROUP_STOP,
                   COM_E_UNINIT);
        return;
    }
#if COM_IPDU_GROUP_COUNT > 0u
    if (id < COM_IPDU_GROUP_COUNT) {
        const Com_IpduGroupConfigType *group = &Com_IpduGroups[id];
        const PduIdType *members = &Com_IpduGroupMembers[group->FirstRef];
        if (group->Direction == COM_GROUP_RX) {
            SchM_Enter_Com_RxSignal();
            if (Com_GroupStarted[id] != start) {
                Com_GroupStarted[id] = start;
                for (uint32 i = 0u; i < group->MemberCount; ++i) {
                    Com_SetRxGroupMember(members[i], start, initialize);
                }
            }
            SchM_Exit_Com_RxSignal();
        }
#if COM_TX_IPDU_COUNT > 0u
        else {
            SchM_Enter_Com_TxIPdu();
            if (Com_GroupStarted[id] != start) {
                Com_GroupStarted[id] = start;
                for (uint32 i = 0u; i < group->MemberCount; ++i) {
                    Com_SetTxGroupMember(members[i], start, initialize);
                }
            }
            SchM_Exit_Com_TxIPdu();
        }
#endif /* COM_TX_IPDU_COUNT > 0u */
        return;
    }
#else
    (void)id;
    (void)start;
    (void)initialize;
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    COM_REPORT(start ? COM_SID_IPDU_GROUP_START : COM_SID_IPDU_GROUP_STOP,
               COM_E_PARAM);
}

void Com_IpduGroupStart(Com_IpduGroupIdType IpduGroupId, boolean initialize)
{
    Com_SetGroup(IpduGroupId, TRUE, initialize);
}

void Com_IpduGroupStop(Com_IpduGroupIdType IpduGroupId)
{
    Com_SetGroup(IpduGroupId, FALSE, FALSE);
}

void Com_DeInit(void)
{
    if (Com_Status != COM_INIT) {
        COM_REPORT(COM_SID_DEINIT, COM_E_UNINIT);
        return;
    }

#if COM_IPDU_GROUP_COUNT > 0u
    for (uint32 id = 0u; id < COM_IPDU_GROUP_COUNT; ++id) {
        if (Com_GroupStarted[id]) {
            Com_IpduGroupStop((Com_IpduGroupIdType)id);
        }
    }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    Com_Status = COM_UNINIT;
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
    if (Com_Status != COM_INIT) {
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
#if COM_IPDU_GROUP_COUNT > 0u
            if (Com_RxActiveGroups[RxPduId] == 0u) {
                SchM_Exit_Com_RxSignal();
                return;
            }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
            Com_RxSignals[id] = value;
            SchM_Exit_Com_RxSignal();
        }
    }
}

uint8 Com_ReceiveSignal(Com_SignalIdType SignalId, void *SignalDataPtr)
{
    if (Com_Status != COM_INIT) {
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
#if COM_IPDU_GROUP_COUNT > 0u
    const boolean active = Com_RxActiveGroups[Com_RxOwners[SignalId]] != 0u;
#else
    const boolean active = TRUE;
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    SchM_Exit_Com_RxSignal();

    if (Com_RxSignalConfigs[SignalId].Type == COM_UINT8) {
        *(uint8 *)SignalDataPtr = (uint8)value;
    } else {
        *(uint16 *)SignalDataPtr = value;
    }
    /* Stopped reads still supply the last or initial data (Table 7.3). */
    return active ? E_OK : COM_SERVICE_NOT_AVAILABLE;
}

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
