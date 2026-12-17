/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com.c
 * @brief Initialize Com and control I-PDU groups.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_Internal.h"
#if COM_IPDU_GROUP_COUNT > 0u
#include "Com_GroupConfig.h"
#endif /* COM_IPDU_GROUP_COUNT > 0u */
#include "Com_TxConfig.h"
#include "PduR_Cfg.h"

#include "ComStack_Types.h"
#include "Std_Types.h"

#include "SchM_Com.h"

_Static_assert(sizeof(float32) == sizeof(uint32) &&
                   sizeof(float64) == sizeof(uint64),
               "Com requires binary32 and binary64 storage");

/** @name Service IDs used in Com development reports
 * @{ */
#define COM_SID_INIT                 0x01u
#define COM_SID_DEINIT               0x02u
#define COM_SID_IPDU_GROUP_START     0x03u
#define COM_SID_IPDU_GROUP_STOP      0x04u
#define COM_SID_DISABLE_RECEPTION_DM 0x05u
#define COM_SID_ENABLE_RECEPTION_DM  0x06u
/** @} */

#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Only the serial lifecycle owner changes readiness, with no active users. */
static Com_StatusType Com_Status;

#if COM_IPDU_GROUP_COUNT > 0u
static boolean Com_GroupStarted[COM_IPDU_GROUP_COUNT];
uint32 Com_RxActiveGroups[COM_RX_IPDU_COUNT];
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
void Com_PackSignal(const Com_SignalConfigType *signal,
                    Com_SignalValueType value, uint8 *data)
{
    if (signal->Endianness == COM_OPAQUE) {
        Com_StoreFloatBits(signal->Type, value,
                           &data[signal->BitPosition / 8u]);
        return;
    }

    for (uint32 bit = 0u; bit < signal->BitSize; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        const uint32 shift = signal->Endianness == COM_BIG_ENDIAN
                                 ? signal->BitSize - 1u - bit
                                 : bit;
        const uint32 mask = 1u << (position % 8u);
        uint8 *byte = &data[position / 8u];

        if (((value >> shift) & 1u) != 0u) {
            *byte = (uint8)(*byte | mask);
        } else {
            *byte = (uint8)(*byte & ~mask);
        }
    }
}

void Com_ClearTxUpdateBits(PduIdType id)
{
    const Com_IPduConfigType *layout = &Com_TxIPdus[id].Layout;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalRefs[layout->FirstRef + i] - COM_RX_SIGNAL_COUNT;
        const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
        if (signal->HasUpdateBit) {
            const uint32 bit = signal->UpdateBitPosition;
            const uint8 mask = (uint8)(1u << (bit % 8u));
            Com_TxBuffers[id].Data[bit / 8u] &= (uint8)~mask;
        }
    }
}

/* Initial values never request transmission (SWS_Com_00217). */
static void Com_LoadTxData(uint32 id)
{
    const Com_IPduConfigType *layout = &Com_TxIPdus[id].Layout;
    Com_TxBuffers[id].Length = layout->Length;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalRefs[layout->FirstRef + i] - COM_RX_SIGNAL_COUNT;
        const Com_SignalConfigType *signal = &Com_TxSignalConfigs[index].Layout;
        uint8 *data = Com_TxBuffers[id].Data;
        if (signal->Array != NULL_PTR) {
            const uint32 start = signal->BitPosition / 8u;
            uint32 size = signal->Array->Length;
            if (signal->Type == COM_UINT8_DYN) {
                size = signal->Array->Initial.Length;
                Com_TxBuffers[id].Length = start + size;
            }
            Com_CopyArray(&data[start], signal->Array->Initial.Data, size);
        } else {
            Com_PackSignal(signal, signal->InitialValue, data);
        }
    }
}

static boolean Com_InitTx(void)
{
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };

    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
        const Com_IPduConfigType *layout = &ipdu->Layout;

        if (ipdu->PduRId >= PDUR_TX_ROUTE_COUNT ||
            !Com_ValidateTxIPdu(ipdu, assigned)) {
            return FALSE;
        }

        /* Clear all update bits before packing initial data (SWS_Com_00117). */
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
    Com_Status = COM_UNINIT;
    if (config != NULL_PTR) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }

#if COM_IPDU_GROUP_COUNT > 0u
    if (!Com_ValidateGroups()) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    if (!Com_ValidateCallbacks() || !Com_InitRx()) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }
#if COM_TX_IPDU_COUNT > 0u
    if (!Com_InitTx()) {
        COM_REPORT(COM_SID_INIT, COM_E_INIT_FAILED);
        return;
    }
#endif /* COM_TX_IPDU_COUNT > 0u */
#if COM_IPDU_GROUP_COUNT > 0u
    Com_InitGroups();
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    Com_Status = COM_INIT;
}

Com_StatusType Com_GetStatus(void)
{
    return Com_Status;
}

#if COM_IPDU_GROUP_COUNT > 0u
#if COM_TX_IPDU_COUNT > 0u
static void Com_SetTxGroupMember(PduIdType id, boolean start,
                                 boolean initialize)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    if (start) {
        ++buffer->ActiveGroups;
        if (buffer->ActiveGroups == 1u) {
            /* Activation always clears update bits, even when preserving
             * the signal values (SWS_Com_00787). */
            Com_ClearTxUpdateBits(id);
            if (initialize) {
                Com_LoadTxData(id);
            }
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
#if COM_RX_DM == STD_ON
                Com_SetGroupDM(id, start);
#endif /* COM_RX_DM == STD_ON */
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

static void Com_SetReceptionDM(uint32 id, boolean enabled)
{
#if COM_DEV_ERROR_DETECT == STD_ON
    const uint8 service =
        enabled ? COM_SID_ENABLE_RECEPTION_DM : COM_SID_DISABLE_RECEPTION_DM;
#elif COM_RX_DM != STD_ON
    (void)enabled;
#endif /* COM_DEV_ERROR_DETECT == STD_ON */
    if (Com_Status != COM_INIT) {
        COM_REPORT(service, COM_E_UNINIT);
        return;
    }
#if COM_IPDU_GROUP_COUNT > 0u
    if (id < COM_IPDU_GROUP_COUNT) {
#if COM_RX_DM == STD_ON
        /* Tx groups do not participate (SWS_Com_00534). */
        if (Com_IpduGroups[id].Direction == COM_GROUP_RX) {
            SchM_Enter_Com_RxSignal();
            if (Com_GroupStarted[id]) {
                Com_SetGroupDM(id, enabled);
            }
            SchM_Exit_Com_RxSignal();
        }
#endif /* COM_RX_DM == STD_ON */
        return;
    }
#else
    (void)id;
#endif /* COM_IPDU_GROUP_COUNT > 0u */
    COM_REPORT(service, COM_E_PARAM);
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

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
