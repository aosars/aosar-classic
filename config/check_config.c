/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_config.c
 * @brief Validate the linked host tables before using the selected ECU.
 */

#include "CanSM_Cfg.h"
#include "CanSM_NetworkConfig.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "Can_GeneralTypes.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#if (COM_IPDU_GROUP_COUNT) > 0u
#include "Com_GroupConfig.h"
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#ifdef AOSAR_NATIVE_COMM
#include "ComM_Cfg.h"
#include "ComM_Config.h"
#endif /* defined(AOSAR_NATIVE_COMM) */
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"
#include "LSduR_RxConfig.h"
#if (LSDUR_NM_ROUTE_COUNT) > 0u
#include "LSduR_NmConfig.h"
#include "Nm_Config.h"
#include "Nm_Cfg.h"
#include "NmStack_Types.h"
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
#include "LSduR_TxConfig.h"
#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Std_Types.h"
#ifdef AOSAR_DEM_TABLES
#include "check_dem.h"
#endif /* defined(AOSAR_DEM_TABLES) */
#ifdef AOSAR_CROSS_ECU
#include "Aosar_ComSettings.h"
#endif /* defined(AOSAR_CROSS_ECU) */
#if defined(AOSAR_CANTP_TABLES)
#include "CanTp.h"
#include "CanTp_Config.h"
#include "tp_frames.h"
#if ((COM_RX_TP_COUNT) == 0) && ((COM_TX_TP_COUNT) == 0)
#error "CanTp tables require a TP route"
#endif /* No TP routes */
#endif /* AOSAR_CANTP_TABLES */
#if ((COM_RX_TP_COUNT) > 0) || ((COM_TX_TP_COUNT) > 0)
#include "tp_routes.h"
#endif /* Buffered TP */

#include <stdio.h>
#include <stdlib.h>

#ifdef AOSAR_NATIVE_COMM
/* Local table checks are shared with ComM_Init. Also verify that every
 * physical network has its owner and every FULL channel has one Nm row. */
static boolean valid_comm(void)
{
    static boolean seen[AOSAR_COMM_USER_COUNT];
    if (!ComM_ValidConfig(seen)) {
        return FALSE;
    }
    for (uint32 n = 0u; n < (CANSM_NETWORK_COUNT); ++n) {
        const NetworkHandleType handle = CanSM_NetworkConfigs[n].Handle;
        if ((ComM_FindChannel(handle) >= COMM_CHANNELS) ||
            (ComM_Bus(handle) != handle)) {
            return FALSE;
        }
    }
    uint16 full = 0u;
    for (uint16 i = 0u; i < COMM_CHANNELS; ++i) {
        const ComM_ChannelType cfg = ComM_Channel(i);
        const NetworkHandleType bus = ComM_Bus(cfg.Channel);
        boolean found = FALSE;
        for (uint32 n = 0u; n < (CANSM_NETWORK_COUNT); ++n) {
            if (CanSM_NetworkConfigs[n].Handle == bus) {
                found = TRUE;
            }
        }
        if (!found) {
            return FALSE;
        }
        if (cfg.FullNm) {
            ++full;
        }
    }
#ifdef AOSAR_COMM_NM_FULL
    return (full > 0u) && (full == (LSDUR_NM_ROUTE_COUNT));
#else
    return full == 0u;
#endif /* defined(AOSAR_COMM_NM_FULL) */
}

#if (LSDUR_NM_ROUTE_COUNT) > 0u
static boolean valid_nm_owner(NetworkHandleType network, uint8 controller)
{
    const uint16 slot = ComM_FindChannel(network);
    if ((slot >= COMM_CHANNELS) || !ComM_Channel(slot).FullNm) {
        return FALSE;
    }
    uint32 offset = 0u;
    for (uint32 n = 0u; n < (CANSM_NETWORK_COUNT); ++n) {
        const CanSM_NetworkConfigType *net = &CanSM_NetworkConfigs[n];
        for (uint32 j = 0u; j < net->ControllerCount; ++j) {
            if (CanSM_ControllerIds[offset + j] == controller) {
                return net->Handle == ComM_Bus(network);
            }
        }
        offset += net->ControllerCount;
    }
    return FALSE;
}
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
#endif /* defined(AOSAR_NATIVE_COMM) */

#if (LSDUR_NM_ROUTE_COUNT) > 0u
_Static_assert(((NM_CHANNEL_COUNT) == (LSDUR_NM_ROUTE_COUNT)) &&
                   ((NM_CHANNEL_COUNT) <= 256u),
               "Each network needs one direct LSduR path");

static boolean valid_nm_path(uint32 id, const CanIf_RxPduConfigType *filter)
{
    const Nm_ChannelConfigType *cfg = &Nm_Channels[id];
    const LSduR_NmRouteType *route = &LSduR_NmRoutes[id];
    if (!CanIf_IsValidTxId(route->CanIfTxId) || (route->Bus != cfg->Bus) ||
        (filter->Match != CANIF_RX_EXACT) || (filter->MinLength != 8u) ||
        ((filter->CanId & AOSAR_CAN_FD_FLAG) != 0u)) {
        return FALSE;
    }
    const CanIf_TxPduConfigType *frame = &CanIf_TxPdus[route->CanIfTxId];
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (frame->UseCanId32) {
        return FALSE;
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    if (frame->TriggerTransmit || !CanIf_IsValidTxPdu(frame) ||
        (CanIf_HohController(filter->Hrh) != CanIf_HohController(frame->Hth)) ||
        (frame->Length != 8u) || ((frame->CanId & AOSAR_CAN_FD_FLAG) != 0u) ||
        (frame->ConfirmationId != ((LSDUR_TX_ROUTE_COUNT) + id))) {
        return FALSE;
    }
    for (uint32 prior = 0u; prior < id; ++prior) {
        if (Nm_Channels[prior].Network == cfg->Network) {
            return FALSE;
        }
    }
#ifdef AOSAR_NATIVE_COMM
    if (!valid_nm_owner(cfg->Network, CanIf_HohController(frame->Hth))) {
        return FALSE;
    }
#endif /* defined(AOSAR_NATIVE_COMM) */
    return Nm_ValidChannel(cfg) &&
           (cfg->Bus != NM_BUSNM_GENERICNM ||
            ((frame->CanId & 0xFFu) == cfg->NodeId &&
             (filter->CanId & 0xFFu) == cfg->Timing.Osek.PeerId));
}
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */

#if (COM_RX_TP_COUNT) > 0
/* Validate in Com handle order, independent of the TP callback order. */
static boolean check_tp_rx_layouts(Com_RxLayoutStateType *state)
{
    uint8 occupied[COM_RX_TP_MAX_LENGTH];
    uint8 members[COM_RX_TP_MAX_LENGTH];
    Com_LayoutCheckType check = { .Occupied = occupied,
                                  .Members = members,
                                  .MaskBytes = sizeof(occupied),
                                  .TpCapacity = COM_RX_TP_BYTES };
    uint32 slots = 0u;
    for (uint32 id = 0u; id < Com_RxIPduCount; ++id) {
        const Com_RxIPduConfigType *ipdu = &Com_RxIPdus[id];
        if (ipdu->Layout.Type == COM_TP) {
            ++slots;
            if (ipdu->TpSlot != slots) {
                return FALSE;
            }
            if (!Com_ValidateRxLayout(ipdu, 0u, state, &check)) {
                return FALSE;
            }
        }
    }
#if !defined(AOSAR_CANTP_TABLES)
    if (!valid_tp_rx(Aosar_TpRxBindings)) {
        return FALSE;
    }
#endif /* !defined(AOSAR_CANTP_TABLES) */
    return slots == (COM_RX_TP_COUNT);
}
#endif /* (COM_RX_TP_COUNT) > 0 */

static int check_rx(void)
{
    Com_RxLayoutStateType state = { 0 };

    if ((CanIf_RxPduCount != (CANIF_RX_PDU_COUNT)) ||
        (LSduR_RxDestinationCount != (LSDUR_RX_ROUTE_COUNT)) ||
        (PduR_RxDestinationCount != (PDUR_RX_ROUTE_COUNT)) ||
        (Com_RxIPduCount != (COM_RX_IPDU_COUNT)) ||
        (Com_RxSignalCount != (COM_RX_SIGNAL_COUNT))) {
        fputs("Receive table counts disagree with ECU headers\n", stderr);
        return EXIT_FAILURE;
    }

#if (COM_META_DATA_SUPPORT) == STD_ON
    if (!Com_ValidateRxMetaData(Com_RxIPdus)) {
        fputs("Invalid Com Rx metadata slots\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (COM_RX_TP_COUNT) > 0
    if (!check_tp_rx_layouts(&state)) {
        fputs("Invalid TP receive layout or route\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* (COM_RX_TP_COUNT) > 0 */
    for (uint32 index = 0u; index < CanIf_RxPduCount; ++index) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[index];
        const PduIdType input = filter->LSduRId;

        if (!CanIf_IsValidRxFilter(filter)) {
            fprintf(stderr, "Invalid CanIf filter %u\n", (unsigned)index);
            return EXIT_FAILURE;
        }

        if (input >= (LSduR_RxDestinationCount + (LSDUR_NM_ROUTE_COUNT) +
                      (LSDUR_TP_RX_ROUTE_COUNT))) {
            fprintf(stderr, "CanIf filter %u references LSduR input %u\n",
                    (unsigned)index, (unsigned)input);
            return EXIT_FAILURE;
        }

        const uint32 prior = CanIf_FirstRxConflict(index);
        if (prior != index) {
            fprintf(stderr, "CanIf filters %u and %u share a %s\n",
                    (unsigned)prior, (unsigned)index,
                    CanIf_RxPdus[prior].LSduRId == input ? "destination"
                                                         : "filter key");
            return EXIT_FAILURE;
        }

#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
        const uint32 tpBase = LSduR_RxDestinationCount + (LSDUR_NM_ROUTE_COUNT);
#if ((LSDUR_RX_ROUTE_COUNT) > 0u) || ((LSDUR_NM_ROUTE_COUNT) > 0u)
        if (input >= tpBase)
#endif /* Earlier routes in this direction */
        {
            if (!valid_tp_input(&CanTp_Config, input - tpBase, CanIf_RxPdus,
                                index)) {
                fputs("Invalid transport input\n", stderr);
                return EXIT_FAILURE;
            }
            continue;
        }
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (LSDUR_NM_ROUTE_COUNT) > 0u
#if (LSDUR_RX_ROUTE_COUNT) > 0u
        if (input >= LSduR_RxDestinationCount)
#endif /* Earlier routes in this direction */
        {
            if (!valid_nm_path(input - LSduR_RxDestinationCount, filter)) {
                fprintf(stderr, "Invalid NM path at filter %u\n",
                        (unsigned)index);
                return EXIT_FAILURE;
            }
            continue;
        }
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */
#if ((LSDUR_RX_ROUTE_COUNT) > 0u) && ((PDUR_RX_ROUTE_COUNT) > 0u)
        const PduIdType route = LSduR_RxDestinations[input];
        if (route >= PduR_RxDestinationCount) {
            fprintf(stderr, "Invalid LSduR route %u\n", (unsigned)input);
            return EXIT_FAILURE;
        }

        const PduIdType ipdu = PduR_RxDestinations[route];
        if ((ipdu >= Com_RxIPduCount) ||
            (Com_RxIPdus[ipdu].Layout.Type != COM_NORMAL)) {
            fprintf(stderr, "Invalid PduR route %u\n", (unsigned)route);
            return EXIT_FAILURE;
        }

#if (COM_META_DATA_SUPPORT) == STD_ON
        /* Routers preserve the single typed item, even with remapped IDs. */
        const Com_MetaDataConfigType *item = Com_RxIPdus[ipdu].MetaData;
        if ((item != NULL_PTR) != filter->UseCanId32) {
            fprintf(stderr, "CanIf filter %u: inconsistent Rx metadata\n",
                    (unsigned)index);
            return EXIT_FAILURE;
        }
        if (item != NULL_PTR) {
            const Can_IdType defaultId =
                CanIf_ReadCanId32(item->DefaultValue->Bytes);
            if (CanIf_FrameLengthLimit(defaultId) == 0u) {
                fprintf(stderr, "Invalid Rx default ID for filter %u\n",
                        (unsigned)index);
                return EXIT_FAILURE;
            }
        }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        /* A repeated route reuses at least one signal. CFG-03 also
         * requires every signal to fit the shortest accepted frame. */
        if (Com_RxIPdus[ipdu].Layout.Length > CanIf_RxLengthLimit(filter) ||
            !Com_ValidateRxIPdu(&Com_RxIPdus[ipdu], filter->MinLength,
                                &state)) {
            fprintf(stderr,
                    "CanIf filter %u to Com I-PDU %u: "
                    "invalid I-PDU or signal layout (MinLength %u)\n",
                    (unsigned)index, (unsigned)ipdu,
                    (unsigned)filter->MinLength);
            return EXIT_FAILURE;
        }
#endif /* NORMAL Rx routes */
    }
    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        if (!state.Assigned[id]) {
            fprintf(stderr, "Unassigned Com signal %u\n", (unsigned)id);
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}

#if !defined(AOSAR_CROSS_ECU) && ((CANIF_TX_PDU_COUNT) > 0u) && \
    ((CANIF_CONTROLLER_COUNT) == 1u)
/* With one HTH, 255 HRHs would require the extended hardware range
 * (SWS_Can_00429). */
_Static_assert(((CANIF_HTH) == (CANIF_HRH_COUNT)) && ((CANIF_HRH_COUNT) < 255u),
               "The host needs one HTH after the HRHs in the standard range");
#endif /* Host transmit hardware */
#if (COM_TX_IPDU_COUNT) > 0u
/* Estimate the event sequence without bus latency or confirmation delays.
 * MIXED can also count cyclic confirmations, so only warn here. */
static void warn_tx_window(uint32 id, const Com_TxIPduConfigType *ipdu,
                           const Com_TxModeConfigType *mode,
                           uint32 timeoutTicks)
{
    if (mode == NULL_PTR || mode->NumberOfRepetitions == 0u ||
        timeoutTicks == 0u) {
        return;
    }

    /* Switching into DIRECT can start a sequence on its own. Otherwise
     * only a repeating signal or group can use this window. */
    boolean repeats =
        (mode->Mode == COM_DIRECT) && (ipdu->ModeFalse != NULL_PTR);
    const Com_IPduConfigType *layout = &ipdu->Layout;
    for (uint32 i = 0u; !repeats && (i < layout->SignalCount); ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        repeats = Com_TxRepeats(Com_TxSignalConfigs[index].TransferProperty);
    }
    if (!repeats) {
        return;
    }
    const uint32 period = mode->RepetitionPeriodTicks;
    const uint32 first =
        ipdu->MinimumDelayTicks > period ? ipdu->MinimumDelayTicks : period;
    const uint32 next =
        (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON ? first : period;
    /* The first window starts one tick before dispatch. Later events
     * can inherit a full MDT from a preceding attempt or confirmation. */
    const uint32 wait =
        ipdu->MinimumDelayTicks != 0u ? ipdu->MinimumDelayTicks : 1u;
    const uint64 span = first + (uint64)(mode->NumberOfRepetitions - 1u) * next;
    if (ipdu->FirstTimeoutTicks <= 1u + span || timeoutTicks <= wait + span) {
        fprintf(stderr,
                "Warning: Com Tx I-PDU %u %s may time out before the last "
                "repetition is confirmed\n",
                (unsigned)id,
                mode == &ipdu->ModeTrue ? "ModeTrue" : "ModeFalse");
    }
}

#if (PDUR_TX_ROUTE_COUNT) > 0u
static boolean valid_tx_route(uint32 id)
{
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];

    /* The host CAN route requires a nonempty payload even when the
     * dynamic tail is empty. Check the fixed prefix after layout validation. */
    for (uint32 i = 0u; i < ipdu->Layout.SignalCount; ++i) {
        const uint32 signalId = Com_TxSignalRefs[ipdu->Layout.FirstRef + i];
        const Com_SignalConfigType *field =
            &Com_TxSignalConfigs[signalId - (COM_RX_SIGNAL_COUNT)].Layout;
        if (field->Type == COM_UINT8_DYN && field->BitPosition == 0u) {
            return FALSE;
        }
    }
    if (ipdu->PduRId >= (PDUR_TX_ROUTE_COUNT)) {
        return FALSE;
    }
    const PduIdType source = PduR_TxDestinations[ipdu->PduRId];
    if (source >= (LSDUR_TX_ROUTE_COUNT)) {
        return FALSE;
    }
    const PduIdType txId = LSduR_TxDestinations[source];
    if (!CanIf_IsValidTxId(txId)) {
        return FALSE;
    }
    const CanIf_TxPduConfigType *frame = &CanIf_TxPdus[txId];
#if (COM_META_DATA_SUPPORT) == STD_ON
    if ((ipdu->MetaData != NULL_PTR) != frame->UseCanId32) {
        return FALSE;
    }
    if (frame->UseCanId32) {
        const Can_IdType defaultId =
            CanIf_ResolveTxId(frame, ipdu->MetaData->DefaultValue->Bytes);
        if (frame->Length > CanIf_FrameLengthLimit(defaultId)) {
            return FALSE;
        }
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    if (!CanIf_IsValidTxPdu(frame) || frame->Length != ipdu->Layout.Length ||
        frame->ConfirmationId >= (LSDUR_TX_ROUTE_COUNT)) {
        return FALSE;
    }

    /* A round trip for every I-PDU also excludes merged host routes. */
    const PduIdType callback = LSduR_TxConfirmations[frame->ConfirmationId];
    if ((callback >= (PDUR_TX_ROUTE_COUNT)) ||
        (PduR_TxConfirmations[callback] != id)) {
        return FALSE;
    }
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    const boolean pull = frame->TriggerTransmit;
    return (ipdu->TriggerTransmit == pull) &&
           (PduR_TxPullSources[ipdu->PduRId] == pull) &&
           (LSduR_TxPullSources[source] == pull) &&
           (LSduR_TxPullDestinations[frame->ConfirmationId] == pull) &&
           (PduR_TxPullDestinations[callback] == pull);
#else
    return !frame->TriggerTransmit && !ipdu->TriggerTransmit;
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
}
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
#endif /* (COM_TX_IPDU_COUNT) > 0u */

#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
/* SWS_CanSM_00497 needs a hardware confirmation from each member. Run
 * after checking every route and controller slice. An unused HTH alone
 * cannot provide a confirmation. Index by the public uint8 controller ID. */
static boolean valid_polling_routes(void)
{
    boolean hasTx[256u] = { [0] = FALSE };
#if (CANIF_TX_PDU_COUNT) > 0u
    for (uint32 i = 0u; i < (CANIF_TX_PDU_COUNT); ++i) {
        const Can_HwHandleType hth = CanIf_TxPdus[i].Hth;
        if (!CanIf_IsHth(hth)) {
            return FALSE;
        }
        hasTx[CanIf_HohController(hth)] = TRUE;
    }
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
    uint32 offset = 0u;
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        const CanSM_NetworkConfigType *net = &CanSM_NetworkConfigs[i];
        for (uint32 j = 0u; j < net->ControllerCount; ++j) {
            const uint8 id = CanSM_ControllerIds[offset + j];
            if (net->BorTxConfirmationPolling && !hasTx[id]) {
                fprintf(stderr,
                        "CanSM network %u requires a Tx PDU on controller %u\n",
                        (unsigned)net->Handle, (unsigned)id);
                return FALSE;
            }
        }
        offset += net->ControllerCount;
    }
    return TRUE;
}
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */

int main(void)
{
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF
    /* ECUC_CanSM_00339, ECUC_CanIf_00733 apply to every target network. */
    for (uint32 id = 0u; id < (CANSM_NETWORK_COUNT); ++id) {
        if (CanSM_NetworkConfigs[id].BorTxConfirmationPolling) {
            fprintf(stderr, "CanSM network %u requires CanIf Tx polling\n",
                    (unsigned)id);
            return EXIT_FAILURE;
        }
    }
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF */
    /* CanSM partitions the CanIf controllers. Network handles need not be
     * contiguous, and the controller slices need not be in driver order. */
    if (!CanSM_ValidConfig() ||
        ((CANSM_CONTROLLER_COUNT) != (CANIF_CONTROLLER_COUNT))) {
        fputs("Invalid CanSM host binding\n", stderr);
        return EXIT_FAILURE;
    }
#ifdef AOSAR_NATIVE_COMM
    if (!valid_comm()) {
        fputs("Invalid ComM users, channel timing or network binding\n",
              stderr);
        return EXIT_FAILURE;
    }
#endif /* defined(AOSAR_NATIVE_COMM) */
#ifdef CANSM_NETWORK_HANDLE
    /* An external ECU may omit the example application's default handle. */
    if (CanSM_NetworkConfigs[0].Handle != (CANSM_NETWORK_HANDLE)) {
        fputs("Invalid default CanSM network handle\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* defined(CANSM_NETWORK_HANDLE) */
    for (uint32 i = 0u; i < (CANSM_CONTROLLER_COUNT); ++i) {
        if (CanIf_ControllerIndex(CanSM_ControllerIds[i]) >=
            (CANIF_CONTROLLER_COUNT)) {
            fputs("Invalid CanSM controller ID\n", stderr);
            return EXIT_FAILURE;
        }
    }
#if (CANIF_CONTROLLER_COUNT) > 1
    if (!CanIf_ValidOwners()) {
        fputs("Invalid CanIf hardware owners\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
#if defined(COM_TIMEOUT_EVENT_COUNT) && ((COM_TIMEOUT_EVENT_COUNT) > 0u)
    if (!Com_ValidateTimeoutEvents()) {
        fputs("Invalid Com timeout event table\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* Nonempty event table */
#ifdef AOSAR_DEM_TABLES
    if (!Aosar_CheckComDem()) {
        return EXIT_FAILURE;
    }
#endif /* defined(AOSAR_DEM_TABLES) */
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (!Com_ValidateGroups()) {
        fputs("Invalid Com I-PDU group membership\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if defined(AOSAR_CANTP_TABLES)
    if ((CanTp_Config.RxFrames.Count != (LSDUR_TP_RX_ROUTE_COUNT)) ||
        (CanTp_Config.TxFrames.Count != (LSDUR_TP_TX_ROUTE_COUNT)) ||
        !valid_cantp_routes(&CanTp_Config)) {
        fputs("Invalid CanTp configuration or TP route\n", stderr);
        return EXIT_FAILURE;
    }
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
    if (!valid_tp_outputs(&CanTp_Config.TxFrames)) {
        fputs("Invalid transport output\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* AOSAR_CANTP_TABLES */
    if (check_rx() != EXIT_SUCCESS) {
        return EXIT_FAILURE;
    }
#if (COM_TX_IPDU_COUNT) > 0u
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (!Com_ValidateTxMetaData(Com_TxIPdus)) {
        fputs("Invalid Com Tx metadata slots\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (COM_TX_TP_COUNT) > 0
#if !defined(AOSAR_CANTP_TABLES)
    if (!valid_tp_tx(Aosar_TpTxBindings, PduR_TpTxConfirmations)) {
        fputs("Invalid TP transmit route\n", stderr);
        return EXIT_FAILURE;
    }
#endif /* !defined(AOSAR_CANTP_TABLES) */
    uint8 occupied[COM_TX_TP_MAX_LENGTH];
    uint8 members[COM_TX_TP_MAX_LENGTH];
    Com_LayoutCheckType check = { .Occupied = occupied,
                                  .Members = members,
                                  .MaskBytes = sizeof(occupied),
                                  .TpCapacity = COM_TX_TP_BYTES };
    uint32 slots = 0u;
#endif /* (COM_TX_TP_COUNT) > 0 */
    boolean assigned[COM_TX_SIGNAL_COUNT] = { [0] = FALSE };

    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];

        boolean valid;
        uint32 timeoutTicks = 0u;
#if (COM_TX_TP_COUNT) > 0
        if (ipdu->Layout.Type == COM_TP) {
            ++slots;
            valid =
                Com_ValidateTxLayout(ipdu, assigned, &check, &timeoutTicks) &&
                (ipdu->TpSlot == slots);
        } else
#endif /* (COM_TX_TP_COUNT) > 0 */
        {
#if (PDUR_TX_ROUTE_COUNT) > 0u
            valid = Com_ValidateTxIPdu(ipdu, assigned, &timeoutTicks) &&
                    valid_tx_route(id);
#else
            valid = FALSE;
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
        }
        if (!valid) {
            fprintf(stderr,
                    "Invalid Com Tx layout, timing or route for "
                    "I-PDU %u\n",
                    (unsigned)id);
            return EXIT_FAILURE;
        }
        warn_tx_window(id, ipdu, &ipdu->ModeTrue, timeoutTicks);
        warn_tx_window(id, ipdu, ipdu->ModeFalse, timeoutTicks);
    }
    for (uint32 i = 0u; i < (COM_TX_SIGNAL_COUNT); ++i) {
        if (!assigned[i]) {
            fprintf(stderr, "Unassigned Com Tx signal %u\n",
                    (unsigned)((COM_RX_SIGNAL_COUNT) + i));
            return EXIT_FAILURE;
        }
    }
#endif /* (COM_TX_IPDU_COUNT) > 0u */
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    if (!valid_polling_routes()) {
        return EXIT_FAILURE;
    }
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
#ifdef AOSAR_CROSS_ECU
    if (!report_com_settings()) {
        return EXIT_FAILURE;
    }
#endif /* defined(AOSAR_CROSS_ECU) */
    return EXIT_SUCCESS;
}
