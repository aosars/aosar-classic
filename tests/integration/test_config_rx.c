/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_config_rx.c
 * @brief Exercise every configured path through the serial host binding.
 */

#include "CanIf.h"
#include "CanIf_Config.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#ifdef TEST_HOST_THREE
#include "CanIf_TxConfig.h"
#endif /* defined(TEST_HOST_THREE) */
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#if defined(TEST_HOST_THREE) && ((COM_META_DATA_SUPPORT) == STD_ON)
#include "Com_TxConfig.h"
#endif /* host-three metadata */
#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "PduR_RxConfig.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#if defined(TEST_DEV_ERROR_DETECT) || ((CANIF_TX_PDU_COUNT) == 0u)
#include "Can.h"
#endif /* Driver write checks */
#ifdef TEST_DEV_ERROR_DETECT
#include "Det.h"
#include "host_det.h"
#endif /* defined(TEST_DEV_ERROR_DETECT) */
#if (CANIF_TX_PDU_COUNT) == 0u
#include "Aosar_HostCan.h"
#include "Can_Cfg.h"
#endif /* (CANIF_TX_PDU_COUNT) == 0u */

#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

#include <stdint.h>
#include <string.h>

#if (LSDUR_RX_ROUTE_COUNT) > 0u
/* Raw DLC in the test input is independent of the driver's decoder. */
static const uint8 fd_lengths[] = { 0u, 1u,  2u,  3u,  4u,  5u,  6u,  7u,
                                    8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };

void setUp(void)
{
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
#if (CANIF_CONTROLLER_COUNT) > 1
    for (uint32 i = 0u; i < (CANIF_CONTROLLER_COUNT); ++i) {
        const uint8 id = CanIf_ControllerIds[i];
        if (id != device.controller) {
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, CanIf_SetControllerMode(id, CAN_CS_STARTED));
            TEST_ASSERT_EQUAL_UINT8(E_OK,
                                    CanIf_SetPduMode(id, CANIF_TX_OFFLINE));
        }
    }
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
#if (COM_IPDU_GROUP_COUNT) > 0u
    for (uint32 id = 0u; id < (COM_IPDU_GROUP_COUNT); ++id) {
        Com_IpduGroupStart((Com_IpduGroupIdType)id, TRUE);
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
}

void tearDown(void)
{
#if (CANIF_CONTROLLER_COUNT) > 1
    for (uint32 i = 0u; i < (CANIF_CONTROLLER_COUNT); ++i) {
        const uint8 id = CanIf_ControllerIds[i];
        if (id != device.controller) {
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, CanIf_SetControllerMode(id, CAN_CS_STOPPED));
        }
    }
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
    TEST_ASSERT_TRUE(host_comm_teardown());
}

static void check_signals(const uint64 *expected)
{
    for (uint32 i = 0u; i < Com_RxSignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[i];
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
        if (Com_GroupForRef(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT, i) >
            (COM_RX_SHADOW_COUNT)) {
            continue;
        }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
        if (Com_RxSignalConfigs[id].Array != NULL_PTR) {
            /* Check complete arrays separately, without a scalar conversion. */
            continue;
        }
        uint64 value = 0u;

        TEST_ASSERT_EQUAL_UINT8(E_OK, host_rx_read(id, &value));
        TEST_ASSERT_EQUAL_HEX64(expected[id], value);
    }
}

#if ((COM_RX_FILTER) == STD_ON) && ((LSDUR_RX_ROUTE_COUNT) > 0u)
/* Each route receives one all-ones sample after initialization. Derive the
 * expectation from the ECU table, independently of the live filter state. */
static boolean accepts_ones(Com_SignalIdType id)
{
    const Com_RxFilterType *filter = &Com_RxFilters[id];
    const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
    const uint64 field = Com_FieldMask(signal->BitSize);

    switch (filter->Algorithm) {
    case COM_FILTER_ALWAYS:
        return TRUE;
    case COM_FILTER_ONE_EVERY_N:
        return filter->Params.EveryN.Offset == 0u;
    case COM_FILTER_MASKED_NEW_EQUALS_X:
    case COM_FILTER_MASKED_NEW_DIFFERS_X: {
        const uint64 difference = (uint64)filter->Params.Masked.Mask ^
                                  (uint64)filter->Params.Masked.X;
        return ((difference & field) == 0u) ==
               (filter->Algorithm == COM_FILTER_MASKED_NEW_EQUALS_X);
    }
    case COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD:
        return (~signal->InitialValue & field &
                (uint64)filter->Params.Masked.Mask) != 0u;
    case COM_FILTER_NEW_IS_WITHIN:
    case COM_FILTER_NEW_IS_OUTSIDE: {
        const uint64 key = Com_FilterOrderKey(signal, field, field);
        const uint64 low = (uint64)filter->Params.Range.Min;
        const uint64 high = (uint64)filter->Params.Range.Max;
        const boolean within = Com_FilterOrderKey(signal, low, field) <= key &&
                               key <= Com_FilterOrderKey(signal, high, field);
        return within == (filter->Algorithm == COM_FILTER_NEW_IS_WITHIN);
    }
    case COM_FILTER_NEVER:
    default:
        return FALSE;
    }
}

/* A filter miss in any member leaves the whole group unchanged. */
static boolean accepts_ref(uint32 ref)
{
#if (COM_RX_SIGNAL_GROUP_COUNT) > 0u
    const uint16 group =
        Com_GroupForRef(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT, ref);
    if (group != 0u) {
        const Com_SignalGroupConfigType *members =
            &Com_RxSignalGroups[group - 1u];
        for (uint32 i = 0u; i < members->SignalCount; ++i) {
            if (!accepts_ones(Com_RxSignalRefs[members->FirstRef + i])) {
                return FALSE;
            }
        }
        return TRUE;
    }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > 0u */
    return accepts_ones(Com_RxSignalRefs[ref]);
}
#endif /* Rx filters on NORMAL routes */

static void test_configured_routes(void)
{
    uint64 expected[COM_RX_SIGNAL_COUNT];

#if (COM_RX_DM) == STD_ON
    /* Walking deferred routes advances time on unrelated I-PDUs. */
    for (uint32 g = 0u; g < (COM_IPDU_GROUP_COUNT); ++g) {
        Com_DisableReceptionDM((Com_IpduGroupIdType)g);
    }
#endif /* (COM_RX_DM) == STD_ON */

#if (CANIF_TX_PDU_COUNT) == 0u
    /* Polling an empty mailbox must link without a transmit callback. */
    Aosar_HostCanFrameType empty = { .Length = 1u };

#if (CAN_DEV_ERROR_DETECT) == STD_OFF
    /* No HTH exists, even for a valid one-byte request. */
    uint8 byte = 0u;
    const Can_PduType request = { 0u, 1u, 0x321u, &byte };
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(0u, &request));
#endif /* (CAN_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&empty));
    TEST_ASSERT_EQUAL_UINT8(1u, empty.Length);
#endif /* (CANIF_TX_PDU_COUNT) == 0u */

    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        expected[id] = Com_RxSignalConfigs[id].InitialValue;
    }
    check_signals(expected);

#if (LSDUR_RX_ROUTE_COUNT) > 0u
    TEST_ASSERT_EQUAL_UINT32(16u, sizeof(fd_lengths) / sizeof(fd_lengths[0]));
    /* All ones exercise every configured bit without reproducing the
     * unpacker. Signals on other routes must retain their values. */
    for (uint32 i = 0u; i < CanIf_RxPduCount; ++i) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[i];
        if (filter->LSduRId >= (LSDUR_RX_ROUTE_COUNT)) {
            continue; /* NM and TP use separate paths. */
        }
        const PduIdType route = LSduR_RxDestinations[filter->LSduRId];
        const Com_RxIPduConfigType *config =
            &Com_RxIPdus[PduR_RxDestinations[route]];
        const Com_IPduConfigType *ipdu = &config->Layout;
        const boolean fd = (filter->CanId & AOSAR_CAN_FD_FLAG) != 0u;
        const boolean extended =
            (filter->CanId & AOSAR_CAN_EXTENDED_FLAG) != 0u;
        const host_can_format format =
            extended ? (fd ? HOST_CAN_EXTENDED_FD : HOST_CAN_EXTENDED_DATA)
                     : (fd ? HOST_CAN_FD : HOST_CAN_STANDARD_DATA);
        const Can_HwType mailbox = { filter->CanId & AOSAR_CAN_EXTENDED_ID_MAX,
                                     filter->Hrh,
                                     CanIf_HohController(filter->Hrh) };
        uint8 data[AOSAR_CAN_FD_MAX_LEN];
        uint8 dlc = 0u;
        while (dlc < 15u && fd_lengths[dlc] < filter->MinLength) {
            ++dlc;
        }
        const host_can_frame frame = { mailbox, format, dlc, data,
                                       sizeof(data) };
        memset(data, 0xFF, sizeof(data));

#ifdef TEST_HOST_THREE
        /* Equal handles would hide dispatch by filter index. */
        TEST_ASSERT_NOT_EQUAL(i, filter->LSduRId);
#endif /* defined(TEST_HOST_THREE) */
        for (uint32 j = 0u; j < ipdu->SignalCount; ++j) {
            const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + j];
            const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
            if (signal->Array != NULL_PTR) {
                continue;
            }
            const uint64 ones = Com_IsSigned(signal->Type)
                                    ? UINT64_MAX
                                    : UINT64_MAX >> (64u - signal->BitSize);
#if (COM_RX_INVALID) == STD_ON
            /* An all-ones field may be the configured invalid value. */
            if (Com_RxInvalid[id].InvalidValue == ones) {
                if (Com_RxInvalid[id].Action == COM_INVALID_NOTIFY) {
                    continue;
                }
                if (Com_RxInvalid[id].Action == COM_INVALID_REPLACE) {
                    expected[id] = Com_RxSignalConfigs[id].InitialValue;
                    continue;
                }
            }
#endif /* (COM_RX_INVALID) == STD_ON */
#if (COM_RX_FILTER) == STD_ON
            if (!accepts_ref(ipdu->FirstRef + j)) {
                continue;
            }
#endif /* (COM_RX_FILTER) == STD_ON */
            expected[id] = ones;
        }
#if (CANIF_CONTROLLER_COUNT) > 1
        if (mailbox.ControllerId != device.controller) {
            TEST_ASSERT_TRUE(host_rx_stop());
            TEST_ASSERT_FALSE(host_rx_inject(&frame));
            TEST_ASSERT_TRUE(host_rx_resume());
        }
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
        TEST_ASSERT_TRUE(host_rx_inject(&frame));
        if (config->SignalProcessing == COM_DEFERRED) {
            TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
        }
#if (COM_RX_SHADOW_COUNT) > 0u
        for (uint32 g = 0u; g < (COM_RX_SHADOW_COUNT); ++g) {
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, Com_ReceiveSignalGroup((Com_SignalGroupIdType)g));
        }
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
        check_signals(expected);
        for (uint32 j = 0u; j < ipdu->SignalCount; ++j) {
#if (COM_RX_FILTER) == STD_ON
            /* Only accepted arrays carry the injected bytes. */
            if (!accepts_ref(ipdu->FirstRef + j)) {
                continue;
            }
#endif /* (COM_RX_FILTER) == STD_ON */
            const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + j];
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
            const uint32 ref = ipdu->FirstRef + j;
            const uint16 group = Com_GroupForRef(
                Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT, ref);
            if (group > (COM_RX_SHADOW_COUNT)) {
                const Com_SignalGroupConfigType *configGroup =
                    &Com_RxSignalGroups[group - 1u];
                uint8 bytes[COM_MAX_IPDU_LENGTH];
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK, Com_ReceiveSignalGroupArray(
                              (Com_SignalGroupIdType)(group - 1u), bytes));
                TEST_ASSERT_EACH_EQUAL_HEX8(0xFFu, bytes,
                                            configGroup->ArrayLength);
                j += configGroup->SignalCount - 1u;
                continue;
            }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
            const Com_ArrayConfigType *array = Com_RxSignalConfigs[id].Array;
            if (Com_RxSignalConfigs[id].Type == COM_UINT8_DYN) {
                uint8 dataOut[COM_MAX_IPDU_LENGTH];
                uint32 length = sizeof(dataOut);
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK, Com_ReceiveDynSignal(id, dataOut, &length));
                TEST_ASSERT_EQUAL_UINT32(
                    fd_lengths[dlc] - Com_RxSignalConfigs[id].BitPosition / 8u,
                    length);
                if (length != 0u) {
                    TEST_ASSERT_EACH_EQUAL_HEX8(0xFFu, dataOut, length);
                }
            } else if (array != NULL_PTR && array->Length != 0u) {
                uint8 value[COM_MAX_IPDU_LENGTH] = { 0u };
                TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, value));
                TEST_ASSERT_EACH_EQUAL_HEX8(0xFFu, value, array->Length);
            }
        }
    }
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */
}

#ifdef TEST_HOST_THREE
static void test_fd_reception(void)
{
    uint8 data[65] = { 0x55u, 0xAAu, 0u, 0x7Eu };
    host_can_frame frame = {
        { 0x123u, 0u, CANIF_CONTROLLER_ID }, HOST_CAN_FD, 4u, data, sizeof(data)
    };
    uint64 expected[COM_RX_SIGNAL_COUNT] = {
        [ComConf_ComSignal_BatteryByte] = 0x42u,
        [ComConf_ComSignal_FdStatusByte] = 0x7Eu,
    };

    /* Same HRH and arbitration ID, independent Classical and FD signals. */
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x123u, frame.mailbox.CanId);
    check_signals(expected);
    data[3] = 0u;
    frame.format = HOST_CAN_STANDARD_DATA;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    expected[ComConf_ComSignal_StatusByte] = 0x55u;
    check_signals(expected);

    frame.format = HOST_CAN_FD;
    frame.mailbox.CanId = 0x456u;
    Can_HwType mailbox;
    PduInfoType pdu;
    for (uint8 dlc = 0u; dlc < 16u; ++dlc) {
        frame.dlc = dlc;
        TEST_ASSERT_TRUE(host_can_decode(&device, &frame, &mailbox, &pdu));
        TEST_ASSERT_EQUAL_UINT32(fd_lengths[dlc], pdu.SduLength);
        TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x456u, mailbox.CanId);
    }

    frame.dlc = 15u;
    /* Only DLC 15 carries the last two bytes. Reuse the buffer immediately. */
    data[62] = 0x34u;
    data[63] = 0x12u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    memset(data, 0, sizeof(data));
    check_signals(expected);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    expected[ComConf_ComSignal_FdTailValue] = 0x1234u;
    check_signals(expected);
    frame.capacity = 63u;
    TEST_ASSERT_FALSE(host_rx_inject(&frame));
    frame.dlc = 14u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_signals(expected);

    /* Reject an oversized payload and ignore the unmatched extended ID. */
    pdu.SduLength = 65u;
    CanIf_RxIndication(&mailbox, &pdu);
    pdu.SduLength = 64u;
    mailbox.CanId |= AOSAR_CAN_EXTENDED_FLAG;
    CanIf_RxIndication(&mailbox, &pdu);
    /* Flush any unexpected delivery before the third-tick FD timeout. */
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_signals(expected);
}

static void test_extended_filters(void)
{
    uint8 data[] = { 0x11u, 0x22u, 0x33u };
    host_can_frame frame = { { 0x1FFFFFF9u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_EXTENDED_DATA,
                             3u,
                             data,
                             sizeof(data) };
    uint64 expected[COM_RX_SIGNAL_COUNT] = {
        [ComConf_ComSignal_BatteryByte] = 0x42u,
    };

    /* The mask ignores FD and bits 1..7. The interval requires FD. */
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    expected[ComConf_ComSignal_ExtGroupByte] = 0x11u;
    check_signals(expected);
    data[0] = 0x44u;
    frame.format = HOST_CAN_EXTENDED_FD;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    expected[ComConf_ComSignal_ExtWindowByte] = 0x22u;
    check_signals(expected);
    frame.mailbox.CanId = 0x1FFFFFFFu;
    data[1] = 0x55u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    expected[ComConf_ComSignal_ExtWindowByte] = 0x55u;
    check_signals(expected);

    /* A short exact match must not fall back to either broader rule. */
    frame.mailbox.CanId = 0x1FFFFFFBu;
    frame.dlc = 2u;
    data[1] = 0x66u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_signals(expected);
    frame.dlc = 3u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
#if (COM_RX_FILTER) != STD_ON
    expected[ComConf_ComSignal_ExtNodeByte] = 0x33u;
#endif /* (COM_RX_FILTER) != STD_ON */
    check_signals(expected);

    /* A range also accepts even IDs excluded by the mask. */
    frame.mailbox.CanId = 0x1FFFFFFEu;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    expected[ComConf_ComSignal_ExtWindowByte] = 0x66u;
    check_signals(expected);
    data[1] = 0x77u;
    frame.mailbox.CanId = 0x1FFFFFF8u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_signals(expected);
    frame.mailbox.CanId = 0x1FFFFFF7u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    expected[ComConf_ComSignal_ExtGroupByte] = 0x44u;
    check_signals(expected);
    frame.mailbox.CanId = 0x20000000u;
    TEST_ASSERT_FALSE(host_rx_inject(&frame));
    frame.format = HOST_CAN_FD;
    frame.mailbox.CanId = 0x800u;
    TEST_ASSERT_FALSE(host_rx_inject(&frame));
    check_signals(expected);
}

static void test_battery_reception(void)
{
    const Can_HwType mailbox = { 0x777u, 0u, CANIF_CONTROLLER_ID };
    uint8 data[] = { 0xA5u, 0x3Cu, 0x7Eu };
    host_can_frame frame = { mailbox, HOST_CAN_STANDARD_DATA, 3u, data,
                             sizeof(data) };
    uint8 first = 0x36u;
    const PduInfoType partial = { &first, NULL_PTR, 1u };
    uint64 expected[COM_RX_SIGNAL_COUNT] = {
        [ComConf_ComSignal_BatteryState] = 0x5u,
        [ComConf_ComSignal_BatteryVoltage] = 0x3CAu,
        [ComConf_ComSignal_BatteryByte] = 0x7Eu
    };

    TEST_ASSERT_EQUAL_UINT32(1u, CANIF_HRH_COUNT);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_signals(expected);

    /* CanIf rejects the entire short frame. A direct Com indication
     * still updates the complete field listed after two incomplete ones. */
    frame.dlc = 1u;
    frame.data = &first;
    frame.capacity = sizeof(first);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_signals(expected);
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &partial);
    check_signals(expected);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    expected[ComConf_ComSignal_BatteryState] = 0x6u;
    check_signals(expected);
}
#endif /* defined(TEST_HOST_THREE) */

#ifdef TEST_HOST_THREE
/* Fixed bits must admit a legal frame. When IDE and FD are supplied by
 * metadata, a high arbitration bit and a full FD payload can coexist. */
static void test_tx_identifier_layout(void)
{
    CanIf_TxPduConfigType frame = { .Hth = CANIF_HTH,
                                    .CanId = AOSAR_CAN_EXTENDED_FLAG |
                                             AOSAR_CAN_EXTENDED_ID_MAX,
                                    .Length = 8u };
    TEST_ASSERT_TRUE(CanIf_IsValidTxPdu(&frame));
    frame.Length = 9u;
    TEST_ASSERT_FALSE(CanIf_IsValidTxPdu(&frame));
    frame.CanId |= AOSAR_CAN_FD_FLAG;
    frame.Length = 64u;
    TEST_ASSERT_TRUE(CanIf_IsValidTxPdu(&frame));
    frame.CanId |= 0x20000000u;
    TEST_ASSERT_FALSE(CanIf_IsValidTxPdu(&frame));
    frame.CanId = AOSAR_CAN_FD_FLAG | 0x800u;
    TEST_ASSERT_FALSE(CanIf_IsValidTxPdu(&frame));
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    frame.UseCanId32 = TRUE;
    frame.CanId = 0x18DA0000u;
    frame.CanIdMask = 0x3FFF0000u;
    TEST_ASSERT_TRUE(CanIf_IsValidTxPdu(&frame));
    const uint8 item[] = { 0x12u, 0x34u, 0u, 0xC0u };
    TEST_ASSERT_EQUAL_HEX32(0xD8DA3412u, CanIf_ResolveTxId(&frame, item));
    frame.CanIdMask |= AOSAR_CAN_EXTENDED_FLAG;
    TEST_ASSERT_FALSE(CanIf_IsValidTxPdu(&frame));
    frame.CanId |= AOSAR_CAN_EXTENDED_FLAG;
    TEST_ASSERT_TRUE(CanIf_IsValidTxPdu(&frame));
    frame.CanIdMask |= AOSAR_CAN_FD_FLAG;
    TEST_ASSERT_FALSE(CanIf_IsValidTxPdu(&frame));
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
}
#endif /* defined(TEST_HOST_THREE) */

#if defined(TEST_HOST_THREE) && ((COM_META_DATA_SUPPORT) == STD_ON)
/* TP uses SDU addressing. Reuse the FD layouts without passing their frame
 * IDs or pull hooks into the transport path. Each attempt has a fresh budget. */
static void test_tp_frame_bindings(void)
{
    uint8 occupied[64];
    uint8 members[64];
    Com_LayoutCheckType check = { .Occupied = occupied,
                                  .Members = members,
                                  .MaskBytes = sizeof(occupied),
                                  .TpCapacity = sizeof(occupied) };
    Com_RxIPduConfigType rx = Com_RxIPdus[ComConf_ComIPdu_ExtWindowIPdu];
    Com_TxIPduConfigType tx = Com_TxIPdus[ComConf_ComIPdu_FdStreamTx];
    Com_RxLayoutStateType state = { 0 };
    uint32 timeoutTicks = 1u;
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
    rx.Layout.Type = COM_TP;
    tx.Layout.Type = COM_TP;
    tx.TriggerTransmit = FALSE;
#if (COM_TX_CALLOUT_COUNT) > 0
    tx.TriggerTransmitCalloutSlot = 0u;
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
    TEST_ASSERT_FALSE(
        Com_ValidateRxLayout(&rx, rx.Layout.Length, &state, &check));
    rx.MetaData = NULL_PTR;
    state = (Com_RxLayoutStateType){ 0 };
    check.TpBytes = 0u;
    TEST_ASSERT_TRUE(
        Com_ValidateRxLayout(&rx, rx.Layout.Length, &state, &check));
    check.TpBytes = 0u;
    TEST_ASSERT_FALSE(
        Com_ValidateTxLayout(&tx, assigned, &check, &timeoutTicks));
    tx.MetaData = NULL_PTR;
    (void)memset(assigned, 0, sizeof(assigned));
#if (COM_TX_CALLOUT_COUNT) > 0
    tx.TriggerTransmitCalloutSlot = 1u;
    check.TpBytes = 0u;
    TEST_ASSERT_FALSE(
        Com_ValidateTxLayout(&tx, assigned, &check, &timeoutTicks));
    tx.TriggerTransmitCalloutSlot = 0u;
    (void)memset(assigned, 0, sizeof(assigned));
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
    check.TpBytes = 0u;
    TEST_ASSERT_TRUE(
        Com_ValidateTxLayout(&tx, assigned, &check, &timeoutTicks));
    TEST_ASSERT_EQUAL_UINT32(0u, timeoutTicks);
}

/* META-02/03. Mutate local copies only. Com slots follow handle order,
 * not CanIf filter order. An absent default differs from a zero ID. */
static void test_metadata_config(void)
{
    Com_RxIPduConfigType rx[COM_RX_IPDU_COUNT];
    Com_TxIPduConfigType tx[COM_TX_IPDU_COUNT];
    (void)memcpy(rx, Com_RxIPdus, sizeof(rx));
    (void)memcpy(tx, Com_TxIPdus, sizeof(tx));
    TEST_ASSERT_TRUE(Com_ValidateRxMetaData(rx));
    TEST_ASSERT_TRUE(Com_ValidateTxMetaData(tx));
    const Com_CanId32Type zero = { { 0u } };
    Com_MetaDataConfigType item = { .Slot = 1u, .DefaultValue = &zero };
    rx[ComConf_ComIPdu_ExtWindowIPdu].MetaData = &item;
    tx[ComConf_ComIPdu_FdStreamTx].MetaData = &item;
    TEST_ASSERT_TRUE(Com_ValidateRxMetaData(rx));
    TEST_ASSERT_TRUE(Com_ValidateTxMetaData(tx));
    item.Slot = 0u;
    TEST_ASSERT_FALSE(Com_ValidateRxMetaData(rx));
    TEST_ASSERT_FALSE(Com_ValidateTxMetaData(tx));
    item.Slot = 1u;
    item.DefaultValue = NULL_PTR;
    TEST_ASSERT_FALSE(Com_ValidateRxMetaData(rx));
    TEST_ASSERT_FALSE(Com_ValidateTxMetaData(tx));
    rx[ComConf_ComIPdu_ExtWindowIPdu].MetaData = NULL_PTR;
    tx[ComConf_ComIPdu_FdStreamTx].MetaData = NULL_PTR;
    TEST_ASSERT_FALSE(Com_ValidateRxMetaData(rx));
    TEST_ASSERT_FALSE(Com_ValidateTxMetaData(tx));

    /* Keep two dense I-PDU slots. A serialized group needs no staging,
     * but moving that slot to FdRecordTx requires a shadow ID as well. */
    item.DefaultValue = &zero;
    tx[ComConf_ComIPdu_FdPageTx].MetaData = &item;
    TEST_ASSERT_TRUE(Com_ValidateTxMetaData(tx));
    tx[ComConf_ComIPdu_FdPageTx].MetaData = NULL_PTR;
    tx[ComConf_ComIPdu_FdData].MetaData = &item;
    TEST_ASSERT_FALSE(Com_ValidateTxMetaData(tx));

    CanIf_RxPduConfigType filter =
        CanIf_RxPdus[CanIfConf_CanIfRxPduCfg_ExtNode];
    filter.UseCanId32 = TRUE;
    TEST_ASSERT_FALSE(CanIf_IsValidRxFilter(&filter));
}
#endif /* host-three metadata */

int main(int argc, char **argv)
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        /* Even without Tx objects, uninitialized use precedes invalid HTH.
         * Avoid the configured HTH even in custom single-mailbox ECUs. */
#if ((CANIF_TX_PDU_COUNT) > 0u) && ((CANIF_CONTROLLER_COUNT) == 1u)
        const Can_HwHandleType invalid = ((CANIF_HTH) == 0u) ? 1u : 0u;
#else
        const Can_HwHandleType invalid = 0u;
#endif /* Single HTH */
        static const Det_HookType hooks[] = { &host_det_print };
        const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        uint8 byte = 0u;
        const Can_PduType request = { 0u, 1u, 0x321u, &byte };
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "handle") == 0) {
            Can_Init(NULL_PTR);
        }
        (void)Can_Write(invalid, &request);
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    UNITY_BEGIN();
    RUN_TEST(test_configured_routes);
#ifdef TEST_HOST_THREE
    RUN_TEST(test_battery_reception);
    RUN_TEST(test_fd_reception);
    RUN_TEST(test_extended_filters);
    RUN_TEST(test_tx_identifier_layout);
#if (COM_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_tp_frame_bindings);
    RUN_TEST(test_metadata_config);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#endif /* defined(TEST_HOST_THREE) */
    return UNITY_END();
}
