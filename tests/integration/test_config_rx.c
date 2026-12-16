/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_config_rx.c
 * @brief Exercise every configured path through the serial host binding.
 */

#ifdef TEST_HOST_THREE
#include "CanIf.h"
#endif /* defined(TEST_HOST_THREE) */
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "PduR_RxConfig.h"
#include "Std_Types.h"

#if CANIF_TX_PDU_COUNT == 0u
#include "Aosar_HostCan.h"
#endif /* CANIF_TX_PDU_COUNT == 0u */

#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

#include <string.h>

/* Raw DLC in the test input is independent of the driver's decoder. */
static const uint8 fd_lengths[] = { 0u, 1u,  2u,  3u,  4u,  5u,  6u,  7u,
                                    8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };

void setUp(void)
{
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
}

static void check_signals(const uint16 *expected)
{
    for (uint32 i = 0u; i < Com_RxSignalCount; ++i) {
        const Com_SignalIdType id = (Com_SignalIdType)i;
        uint16 value = 0u;

        TEST_ASSERT_EQUAL_UINT8(E_OK, host_rx_read(id, &value));
        TEST_ASSERT_EQUAL_HEX16(expected[id], value);
    }
}

static void test_configured_routes(void)
{
    uint16 expected[COM_RX_SIGNAL_COUNT];

#if CANIF_TX_PDU_COUNT == 0u
    /* Polling an empty mailbox must link without a transmit callback. */
    Aosar_HostCanFrameType empty = { .Length = 1u };

    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&empty));
    TEST_ASSERT_EQUAL_UINT8(1u, empty.Length);
#endif /* CANIF_TX_PDU_COUNT == 0u */

    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        expected[id] = Com_RxSignalConfigs[id].InitialValue;
    }
    check_signals(expected);

    /* All ones exercise every configured bit without reproducing the
     * unpacker. Signals on other routes must retain their values. */
    for (uint32 i = 0u; i < CanIf_RxPduCount; ++i) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[i];
        if (filter->LSduRId >= LSDUR_RX_ROUTE_COUNT) {
            continue; /* Direct BusNm paths have no Com signals. */
        }
        const PduIdType route = LSduR_RxDestinations[filter->LSduRId];
        const Com_IPduConfigType *ipdu =
            &Com_RxIPdus[PduR_RxDestinations[route]];
        const boolean fd = (filter->CanId & AOSAR_CAN_FD_FLAG) != 0u;
        const Can_HwType mailbox = { filter->CanId & ~AOSAR_CAN_FD_FLAG,
                                     filter->Hrh, CANIF_CONTROLLER_ID };
        uint8 data[AOSAR_CAN_FD_MAX_LEN];
        uint8 dlc = 0u;
        while (dlc < 15u && fd_lengths[dlc] < filter->MinLength) {
            ++dlc;
        }
        const host_can_frame frame = { mailbox,
                                       fd ? HOST_CAN_FD
                                          : HOST_CAN_STANDARD_DATA,
                                       dlc, data, sizeof(data) };
        memset(data, 0xFF, sizeof(data));

#ifdef TEST_HOST_THREE
        /* Equal handles would hide dispatch by filter index. */
        TEST_ASSERT_NOT_EQUAL(i, filter->LSduRId);
#endif /* defined(TEST_HOST_THREE) */
        for (uint32 j = 0u; j < ipdu->SignalCount; ++j) {
            const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + j];
            const uint8 width = Com_RxSignalConfigs[id].BitSize;

            expected[id] = (uint16)(((uint32)1u << width) - 1u);
        }
        TEST_ASSERT_TRUE(host_rx_inject(&frame));
        check_signals(expected);
    }
}

#ifdef TEST_HOST_THREE
static void test_fd_reception(void)
{
    uint8 data[65] = { 0x55u, 0xAAu, 0u, 0x7Eu };
    host_can_frame frame = {
        { 0x123u, 0u, CANIF_CONTROLLER_ID }, HOST_CAN_FD, 4u, data, sizeof(data)
    };
    uint16 expected[COM_RX_SIGNAL_COUNT] = {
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
    for (uint8 dlc = 0u; dlc < sizeof(fd_lengths); ++dlc) {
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
    expected[ComConf_ComSignal_FdTailValue] = 0x1234u;
    check_signals(expected);
    frame.capacity = 63u;
    TEST_ASSERT_FALSE(host_rx_inject(&frame));
    frame.dlc = 14u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_signals(expected);

    /* Malformed driver indications must not alias the standard FD route. */
    pdu.SduLength = 65u;
    CanIf_RxIndication(&mailbox, &pdu);
    pdu.SduLength = 64u;
    mailbox.CanId |= 0x80000000u;
    CanIf_RxIndication(&mailbox, &pdu);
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
    uint16 expected[COM_RX_SIGNAL_COUNT] = {
        [ComConf_ComSignal_BatteryState] = 0x5u,
        [ComConf_ComSignal_BatteryVoltage] = 0x3CAu,
        [ComConf_ComSignal_BatteryByte] = 0x7Eu
    };

    TEST_ASSERT_EQUAL_UINT32(1u, CANIF_HRH_COUNT);
    TEST_ASSERT_EQUAL_UINT32(5u, LSduR_RxDestinationCount);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_signals(expected);

    /* CanIf rejects the entire short frame. A direct Com indication
     * still updates the complete field listed after two incomplete ones. */
    frame.dlc = 1u;
    frame.data = &first;
    frame.capacity = sizeof(first);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_signals(expected);
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &partial);
    expected[ComConf_ComSignal_BatteryState] = 0x6u;
    check_signals(expected);
}
#endif /* defined(TEST_HOST_THREE) */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_configured_routes);
#ifdef TEST_HOST_THREE
    RUN_TEST(test_battery_reception);
    RUN_TEST(test_fd_reception);
#endif /* defined(TEST_HOST_THREE) */
    return UNITY_END();
}
