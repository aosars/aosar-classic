/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_nm.c
 * @brief Exercise both NM protocols through direct LSduR paths and one mailbox.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanNm.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Nm.h"
#include "Nm_Cfg.h"
#include "Nm_Config.h"
#include "NmStack_Types.h"
#include "OsekNm.h"
#include "SchM_CanNm.h"
#include "SchM_OsekNm.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_det.h"
#include "unity.h"

#include <string.h>

#define BODY   NmConf_NmChannelConfig_Body
#define LEGACY NmConf_NmChannelConfig_Legacy

/* Distinct nonzero bytes expose reordering and distinguish a cleared ring. */
static const uint8 received_payload[6] = { 0xA5u, 0x39u, 0xC7u,
                                           0x52u, 0x8Bu, 0xE4u };
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
/* CanNm sends 0xFF in each user byte, independent of received data. */
static const uint8 cannm_fill[6] = { 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu };
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
/* OsekNm clears the ring on wakeup and sends empty non-ring payloads. */
static const uint8 cleared_payload[6] = { 0u };
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static unsigned wakeups;
static unsigned failures;
static Nm_ModeType last_mode;
static NetworkHandleType notified;

static void network_start(NetworkHandleType network)
{
    ++wakeups;
    notified = network;
}

static void mode_changed(NetworkHandleType network, Nm_ModeType mode)
{
    last_mode = mode;
    notified = network;
}

static void tx_timeout(NetworkHandleType network)
{
    ++failures;
    notified = network;
}

void setUp(void)
{
    const Nm_ConfigType config = { network_start, mode_changed, tx_timeout };
    failures = 0u;
    host_det_clear();
    wakeups = 0u;
    last_mode = NM_MODE_BUS_SLEEP;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, &host_det_config));
    Nm_Init(&config);
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
    CanNm_Init(NULL_PTR);
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
    OsekNm_Init();
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_SetPduMode(CANIF_CONTROLLER_ID, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void expect_state(NetworkHandleType network, Nm_StateType expected,
                         Nm_ModeType mode)
{
    Nm_StateType actual;
    Nm_ModeType current;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_GetState(network, &actual, &current));
    TEST_ASSERT_EQUAL_INT(expected, actual);
    TEST_ASSERT_EQUAL_INT(mode, current);
}

static void receive(Can_IdType source, uint8 first, uint8 opcode)
{
    uint8 data[8] = { [0] = first, [1] = opcode };
    (void)memcpy(&data[2], received_payload, sizeof(received_payload));
    const host_can_frame frame = { { source, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_STANDARD_DATA,
                                   8u,
                                   data,
                                   8u };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
}

static void complete(Can_IdType id, uint8 first, uint8 opcode,
                     const uint8 expected[6])
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(first, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(opcode, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, &frame.Data[2], 6u);
}

static void tick(void (*run)(void), unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        run();
    }
}

#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
static void test_autosar_sleep_and_wakeup(void)
{
    expect_state(BODY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
    receive(0x512u, 0x12u, 0u);
    TEST_ASSERT_EQUAL_UINT(1u, wakeups);
    TEST_ASSERT_EQUAL_UINT8(BODY, notified);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT8(CANNM_E_NET_START_IND, host_det_get(0u)->error_id);
    expect_state(BODY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_PassiveStartUp(BODY));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_PassiveStartUp(BODY));
    expect_state(BODY, NM_STATE_REPEAT_MESSAGE, NM_MODE_NETWORK);
    CanNm_MainFunction();
    complete(0x511u, 0x11u, 0u, cannm_fill);
    tick(CanNm_MainFunction, 2u);
    complete(0x511u, 0x11u, 0u, cannm_fill);
    CanNm_MainFunction();
    expect_state(BODY, NM_STATE_READY_SLEEP, NM_MODE_NETWORK);
    tick(CanNm_MainFunction, 4u);
    expect_state(BODY, NM_STATE_READY_SLEEP, NM_MODE_NETWORK);
    CanNm_MainFunction();
    expect_state(BODY, NM_STATE_PREPARE_BUS_SLEEP, NM_MODE_PREPARE_BUS_SLEEP);
    receive(0x512u, 0x12u, 0u);
    expect_state(BODY, NM_STATE_REPEAT_MESSAGE, NM_MODE_NETWORK);
    tick(CanNm_MainFunction, 6u);
    TEST_ASSERT_EQUAL_INT(NM_MODE_PREPARE_BUS_SLEEP, last_mode);
    tick(CanNm_MainFunction, 3u);
    expect_state(BODY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
    TEST_ASSERT_EQUAL_INT(NM_MODE_BUS_SLEEP, last_mode);
    expect_state(LEGACY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
}

static void test_autosar_node_detection(void)
{
    /* Guard both ends of the eight-byte output passed through Nm. */
    uint8 data[10];
    uint8 node;
    (void)memset(data, 0xCC, sizeof(data));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_GetPduData(BODY, &data[1]));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xCCu, data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_GetLocalNodeIdentifier(BODY, &node));
    TEST_ASSERT_EQUAL_HEX8(0x11u, node);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_RepeatMessageRequest(BODY));
    receive(0x512u, 0x12u, 0u);
    /* Bypass the CAN length filter. Neither adjacent length may replace
     * the stored eight bytes or report another network start. */
    uint8 shortFrame[7] = { [0] = 0x12u };
    uint8 longFrame[9] = { [0] = 0x12u };
    const PduInfoType shortPdu = { shortFrame, NULL_PTR, sizeof(shortFrame) };
    const PduInfoType longPdu = { longFrame, NULL_PTR, sizeof(longFrame) };
    CanNm_RxIndication(NM_PDU_BODY, &shortPdu);
    CanNm_RxIndication(NM_PDU_BODY, &longPdu);
    TEST_ASSERT_EQUAL_UINT(1u, wakeups);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_GetPduData(BODY, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_GetPduData(BODY, &data[1]));
    TEST_ASSERT_EQUAL_HEX8(0xCCu, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12u, data[1]);
    TEST_ASSERT_EQUAL_HEX8(0u, data[2]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(received_payload, &data[3],
                                 sizeof(received_payload));
    TEST_ASSERT_EQUAL_HEX8(0xCCu, data[9]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_GetNodeIdentifier(BODY, &node));
    TEST_ASSERT_EQUAL_HEX8(0x12u, node);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_PassiveStartUp(BODY));
    tick(CanNm_MainFunction, 4u);
    complete(0x511u, 0x11u, 0u, cannm_fill);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_RepeatMessageRequest(BODY));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_RepeatMessageRequest(BODY));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(BODY));
    tick(CanNm_MainFunction, 4u);
    complete(0x511u, 0x11u, 1u, cannm_fill);
    CanNm_MainFunction();
    complete(0x511u, 0x11u, 0u, cannm_fill);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_RepeatMessageRequest(BODY));
    CanNm_MainFunction();
    complete(0x511u, 0x11u, 1u, cannm_fill);
}

static void test_autosar_peer_repeat_in_normal_operation(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(BODY));
    tick(CanNm_MainFunction, 4u);
    complete(0x511u, 0x11u, 0u, cannm_fill);
    expect_state(BODY, NM_STATE_NORMAL_OPERATION, NM_MODE_NETWORK);
    /* Keep the local request active to exercise SWS_CanNm_00119. */
    receive(0x512u, 0x12u, 1u);
    expect_state(BODY, NM_STATE_REPEAT_MESSAGE, NM_MODE_NETWORK);
}

static void test_autosar_timeout_and_repeat_bit(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(BODY));
    tick(CanNm_MainFunction, 3u);
    expect_state(BODY, NM_STATE_REPEAT_MESSAGE, NM_MODE_NETWORK);
    /* A second request must not extend Repeat Message or NM timeout. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(BODY));
    CanNm_MainFunction();
    expect_state(BODY, NM_STATE_NORMAL_OPERATION, NM_MODE_NETWORK);
    CanNm_MainFunction();
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    CanNm_MainFunction();
    expect_state(BODY, NM_STATE_NORMAL_OPERATION, NM_MODE_NETWORK);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT8(CANNM_E_NETWORK_TIMEOUT,
                            host_det_get(0u)->error_id);
    complete(0x511u, 0x11u, 0u, cannm_fill);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRelease(BODY));
    expect_state(BODY, NM_STATE_READY_SLEEP, NM_MODE_NETWORK);
    /* The same bit after release exercises SWS_CanNm_00111. */
    receive(0x512u, 0x12u, 1u);
    expect_state(BODY, NM_STATE_REPEAT_MESSAGE, NM_MODE_NETWORK);
}
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */

#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
static void test_osek_ring_sleep_handshake(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(LEGACY));
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x01u, cleared_payload);
    receive(0x622u, 0x21u, 0x02u);
    /* Both headers address this node. Reject the lengths before replacing
     * the six ring bytes that the next scheduled frame must forward. */
    uint8 shortFrame[7] = { [0] = 0x21u, [1] = 0x02u };
    uint8 longFrame[9] = { [0] = 0x21u, [1] = 0x02u };
    const PduInfoType shortPdu = { shortFrame, NULL_PTR, sizeof(shortFrame) };
    const PduInfoType longPdu = { longFrame, NULL_PTR, sizeof(longFrame) };
    OsekNm_RxIndication(NM_PDU_LEGACY, &shortPdu);
    OsekNm_RxIndication(NM_PDU_LEGACY, &longPdu);
    tick(OsekNm_MainFunction, 2u);
    complete(0x621u, 0x22u, 0x02u, received_payload);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRelease(LEGACY));
    receive(0x622u, 0x21u, 0x12u);
    tick(OsekNm_MainFunction, 2u);
    complete(0x621u, 0x22u, 0x12u, received_payload);
    receive(0x622u, 0x21u, 0x12u);
    tick(OsekNm_MainFunction, 2u);
    expect_state(LEGACY, NM_STATE_READY_SLEEP, NM_MODE_NETWORK);
    receive(0x622u, 0u, 0x01u);
    complete(0x621u, 0x22u, 0x32u, received_payload);
    expect_state(LEGACY, NM_STATE_READY_SLEEP, NM_MODE_NETWORK);
    receive(0x622u, 0x21u, 0x12u);
    tick(OsekNm_MainFunction, 2u);
    complete(0x621u, 0x22u, 0x12u, received_payload);
    receive(0x622u, 0x21u, 0x12u);
    tick(OsekNm_MainFunction, 2u);
    complete(0x621u, 0x22u, 0x32u, received_payload);
    expect_state(LEGACY, NM_STATE_PREPARE_BUS_SLEEP, NM_MODE_PREPARE_BUS_SLEEP);
    tick(OsekNm_MainFunction, 3u);
    expect_state(LEGACY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
    receive(0x622u, 0x33u, 0x02u);
    TEST_ASSERT_EQUAL_UINT(0u, wakeups);
    receive(0x622u, 0u, 0x01u);
    TEST_ASSERT_EQUAL_UINT(1u, wakeups);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_PassiveStartUp(LEGACY));
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x01u, cleared_payload);
    tick(OsekNm_MainFunction, 2u);
    complete(0x621u, 0x22u, 0x12u, cleared_payload);
    TEST_ASSERT_EQUAL_UINT8(LEGACY, notified);
}

static void enter_osek_limp_home(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(LEGACY));
    OsekNm_MainFunction();
    for (unsigned i = 0u; i < 2u; ++i) {
        complete(0x621u, 0u, 0x01u, cleared_payload);
        tick(OsekNm_MainFunction, 2u);
        complete(0x621u, 0x22u, 0x02u, cleared_payload);
        tick(OsekNm_MainFunction, 5u);
    }
    expect_state(LEGACY, NM_STATE_OFFLINE, NM_MODE_NETWORK);
}

static void test_osek_rejoin_on_peer_alive(void)
{
    enter_osek_limp_home();
    /* No local restart may precede the peer Alive (AOSAR_OsekNm_02). */
    receive(0x622u, 0u, 0x01u);
    expect_state(LEGACY, NM_STATE_NORMAL_OPERATION, NM_MODE_NETWORK);
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x01u, cleared_payload);
}

static void test_osek_limp_home_sleep_and_local_restart(void)
{
    enter_osek_limp_home();
    tick(OsekNm_MainFunction, 7u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x04u, cleared_payload);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRelease(LEGACY));
    tick(OsekNm_MainFunction, 8u);
    complete(0x621u, 0u, 0x14u, cleared_payload);
    tick(OsekNm_MainFunction, 4u);
    expect_state(LEGACY, NM_STATE_OFFLINE, NM_MODE_NETWORK);
    receive(0x622u, 0u, 0x04u);
    OsekNm_MainFunction();
    expect_state(LEGACY, NM_STATE_OFFLINE, NM_MODE_NETWORK);
    tick(OsekNm_MainFunction, 7u);
    complete(0x621u, 0u, 0x14u, cleared_payload);
    tick(OsekNm_MainFunction, 5u);
    expect_state(LEGACY, NM_STATE_PREPARE_BUS_SLEEP, NM_MODE_PREPARE_BUS_SLEEP);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(LEGACY));
    receive(0x622u, 0u, 0x01u);
    expect_state(LEGACY, NM_STATE_NORMAL_OPERATION, NM_MODE_NETWORK);
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x01u, cleared_payload);
}
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */

#if (NM_BUSNM_CANNM_ENABLED) == STD_ON && (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
static void test_channel_requires_selected_timing(void)
{
    Nm_ChannelConfigType channel = Nm_Channels[NM_PDU_LEGACY];

    /* A peer ID matching the message cycle must not supply CanNm timers. */
    channel.Timing.Osek.PeerId = 2u;
    TEST_ASSERT_TRUE(Nm_ValidChannel(&channel));
    channel.Bus = NM_BUSNM_CANNM;
    TEST_ASSERT_FALSE(Nm_ValidChannel(&channel));
}

static void test_stop_retries_alive_and_preserves_a_deadline(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(LEGACY));
    OsekNm_MainFunction();
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x01u, cleared_payload);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(BODY));
    CanNm_MainFunction();
    TEST_ASSERT_TRUE(host_rx_resume());
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, failures);
    TEST_ASSERT_EQUAL_UINT8(BODY, notified);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRelease(BODY));
    tick(CanNm_MainFunction, 5u);
    expect_state(BODY, NM_STATE_PREPARE_BUS_SLEEP, NM_MODE_PREPARE_BUS_SLEEP);
}

static void test_networks_share_mailbox_without_sharing_state(void)
{
    Nm_StateType state = NM_STATE_OFFLINE;
    Nm_ModeType mode = NM_MODE_NETWORK;
    expect_state(BODY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
    expect_state(LEGACY, NM_STATE_BUS_SLEEP, NM_MODE_BUS_SLEEP);
    /* A query through the wrong protocol must leave both outputs intact. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanNm_GetState(LEGACY, &state, &mode));
    TEST_ASSERT_EQUAL_INT(NM_STATE_OFFLINE, state);
    TEST_ASSERT_EQUAL_INT(NM_MODE_NETWORK, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, OsekNm_GetState(BODY, &state, &mode));
    TEST_ASSERT_EQUAL_INT(NM_STATE_OFFLINE, state);
    TEST_ASSERT_EQUAL_INT(NM_MODE_NETWORK, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_GetState(0u, &state, &mode));
    TEST_ASSERT_EQUAL_INT(NM_STATE_OFFLINE, state);
    TEST_ASSERT_EQUAL_INT(NM_MODE_NETWORK, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Nm_RepeatMessageRequest(LEGACY));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanNm_NetworkRequest(LEGACY));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, OsekNm_NetworkRequest(BODY));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(BODY));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRequest(LEGACY));
    CanNm_MainFunction();
    OsekNm_MainFunction();
    complete(0x511u, 0x11u, 0u, cannm_fill);
    OsekNm_MainFunction();
    complete(0x621u, 0u, 0x01u, cleared_payload);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Nm_NetworkRelease(LEGACY));
    expect_state(LEGACY, NM_STATE_READY_SLEEP, NM_MODE_NETWORK);
    expect_state(BODY, NM_STATE_REPEAT_MESSAGE, NM_MODE_NETWORK);
}
#endif /* NM_BUSNM_CANNM_ENABLED && NM_BUSNM_OSEKNM_ENABLED */

int main(void)
{
    UNITY_BEGIN();
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
    RUN_TEST(test_autosar_sleep_and_wakeup);
    RUN_TEST(test_autosar_node_detection);
    RUN_TEST(test_autosar_peer_repeat_in_normal_operation);
    RUN_TEST(test_autosar_timeout_and_repeat_bit);
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
    RUN_TEST(test_osek_ring_sleep_handshake);
    RUN_TEST(test_osek_rejoin_on_peer_alive);
    RUN_TEST(test_osek_limp_home_sleep_and_local_restart);
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON && (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
    RUN_TEST(test_channel_requires_selected_timing);
    RUN_TEST(test_stop_retries_alive_and_preserves_a_deadline);
    RUN_TEST(test_networks_share_mailbox_without_sharing_state);
#endif /* NM_BUSNM_CANNM_ENABLED && NM_BUSNM_OSEKNM_ENABLED */
    return UNITY_END();
}
