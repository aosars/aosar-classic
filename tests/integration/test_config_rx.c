/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_config_rx.c
 * @brief Exercise every configured path through the serial host binding.
 */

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

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT,
                                  CAN_CS_UNINIT };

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
        const Can_HwType mailbox = { filter->CanId, filter->Hrh,
                                     CANIF_CONTROLLER_ID };
        uint8 data[] = {
            0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu
        };
        const host_can_frame frame = { mailbox, HOST_CAN_STANDARD_DATA,
                                       (uint8)filter->MinLength, data,
                                       sizeof(data) };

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
    TEST_ASSERT_EQUAL_UINT32(3u, LSduR_RxDestinationCount);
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
#endif /* defined(TEST_HOST_THREE) */
    return UNITY_END();
}
