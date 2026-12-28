/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_groups.c
 * @brief Exercise GRP-01 through GRP-19 on the host-three ECU.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_det.h"
#include "host_schm.h"
#include "tx_ack.h"
#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static unsigned timeouts;
static unsigned fd_timeouts;
static boolean restart_on_timeout;
static boolean start_diagnostic;

/* Application handles are independent of Com signal IDs. */
enum
{
    STOP_COMMAND, /**< Classical CAN signal. */
    STOP_RECORD,  /**< CAN FD shadow group. */
    STOP_PAGE,    /**< CAN FD array group. */
    STOP_FD_BYTE, /**< CAN FD standalone signal. */
    STOP_COUNT    /**< Number of observed handles. */
};
static unsigned stops[STOP_COUNT];

void Com_HostTxError(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_LESS_THAN_UINT16(STOP_COUNT, handle);
    ++stops[handle];
    if (start_diagnostic && (handle == STOP_COMMAND)) {
        const uint8 value = 0x66u;
        Com_IpduGroupStart(ComConf_ComIPduGroup_DiagnosticTx, TRUE);
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_FdByte, &value));
    }
}

static void observe_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++timeouts;
    if (handle == 0x412u) {
        ++fd_timeouts;
    } else {
        TEST_ASSERT_TRUE((handle == 0u) || (handle == 0xFFFFu));
    }
    if (restart_on_timeout && timeouts == 1u) {
        Com_IpduGroupStop(ComConf_ComIPduGroup_VehicleTx);
        Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, FALSE);
    }
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { observe_timeout,
                                                             observe_timeout };

void setUp(void)
{
    host_det_clear();
    tx_ack_reset();
    timeouts = 0u;
    fd_timeouts = 0u;
    (void)memset(stops, 0, sizeof(stops));
    start_diagnostic = FALSE;
    restart_on_timeout = FALSE;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, &host_det_config));
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    /* Borrowed Classical CAN and FD payloads never incur a retention loss. */
    TEST_ASSERT_FALSE(host_det_overflowed());
    for (size_t i = 0u; i < host_det_count(); ++i) {
        const host_det_event *event = host_det_get(i);
        TEST_ASSERT_NOT_NULL(event);
        TEST_ASSERT_FALSE((event->module_id == COM_MODULE_ID) &&
                          (event->error_id == COM_E_IPDU_LOST));
    }
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void tick(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    }
}

/* FdData and FdPageTx both fill 64 bytes. Check the reported length
 * before a later pull can reuse it as the caller's capacity. */
static void check_fixed_fd_pull(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(id, pdu));
    TEST_ASSERT_EQUAL_UINT32(64u, pdu->SduLength);
}

static void check_read(Com_SignalIdType id, uint8 status, uint64 expected)
{
    uint64 value = 0xFFFFu;
    TEST_ASSERT_EQUAL_UINT8(status, host_rx_read(id, &value));
    TEST_ASSERT_EQUAL_HEX64(expected, value);
}

static void test_initial_groups(void)
{
    uint8 data[] = { 0x55u, 0u, 0u, 0u };
    host_can_frame frame = { { 0x123u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             4u,
                             data,
                             sizeof(data) };
    Aosar_HostCanFrameType sent;

    /* GRP-01: controller startup leaves grouped I-PDUs stopped. */
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_read(ComConf_ComSignal_StatusByte, E_OK, 0x55u);
    frame.mailbox.CanId = 0x777u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_read(ComConf_ComSignal_BatteryByte, COM_SERVICE_NOT_AVAILABLE, 0x42u);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(ComConf_ComSignal_FdByte, data));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&sent));
}

static void test_shared_reception(void)
{
    uint8 data[64] = { 0xA5u, 0x3Cu, 0x7Eu, [62] = 0x34u, [63] = 0x12u };
    host_can_frame frame = { { 0x777u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             3u,
                             data,
                             sizeof(data) };
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleRx;
    const Com_IpduGroupIdType battery = ComConf_ComIPduGroup_BatteryRx;

    /* GRP-03: repeated starts and a second owner preserve active data. */
    Com_IpduGroupStart(battery, TRUE);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    Com_IpduGroupStart(battery, TRUE);
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_BatteryVoltage, E_OK, 0x3CAu);
    frame.format = HOST_CAN_FD;
    frame.mailbox.CanId = 0x456u;
    frame.dlc = 15u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_FdTailValue, E_OK, 0x1234u);

    /* GRP-04/05: only the FD member loses its last owner. */
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStop(vehicle);
    data[63] = 0u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_read(ComConf_ComSignal_FdTailValue, COM_SERVICE_NOT_AVAILABLE,
               0x1234u);
    frame.format = HOST_CAN_STANDARD_DATA;
    frame.mailbox.CanId = 0x777u;
    frame.dlc = 3u;
    data[2] = 0x88u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_BatteryByte, E_OK, 0x88u);
    Com_IpduGroupStop(battery);
    data[2] = 0u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_read(ComConf_ComSignal_BatteryByte, COM_SERVICE_NOT_AVAILABLE, 0x88u);
    check_read(ComConf_ComSignal_BatteryVoltage, COM_SERVICE_NOT_AVAILABLE,
               0x3CAu);

    /* GRP-02: restore initial values only when requested on activation. */
    Com_IpduGroupStart(vehicle, FALSE);
    check_read(ComConf_ComSignal_BatteryByte, E_OK, 0x88u);
    check_read(ComConf_ComSignal_FdTailValue, E_OK, 0x1234u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    check_read(ComConf_ComSignal_BatteryByte, E_OK, 0x42u);
    check_read(ComConf_ComSignal_FdTailValue, E_OK, 0u);
}

static void test_stopped_writes(void)
{
    const Com_IpduGroupIdType group = ComConf_ComIPduGroup_VehicleTx;
    const uint8 state = 5u;
    const uint8 trigger = 0x33u;
    Aosar_HostCanFrameType frame;

    /* GRP-06: preserve packed values but never replay an old trigger. */
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_CommandState, &state));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_CommandByte, &trigger));
    Com_IpduGroupStart(group, FALSE);
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(state, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &trigger));
    Com_IpduGroupStop(group);
    Com_IpduGroupStart(group, TRUE);
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(1u, frame.Data[0]);
}

static void test_invalidate_signal(void)
{
    const Com_SignalIdType pending = ComConf_ComSignal_CommandValue;
    const Com_SignalIdType trigger = ComConf_ComSignal_CommandByte;
    const Com_SignalIdType fd = ComConf_ComSignal_FdByte;
    const uint8 byte = 0x24u;
    uint8 data[64] = { 0u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    Aosar_HostCanFrameType frame;

    /* A stopped invalidation buffers data but does not schedule a frame. */
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_InvalidateSignal(fd));
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, FALSE);
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, data[63]);
    TEST_ASSERT_EQUAL_HEX8(0u, data[62]);

    /* No sentinel for CommandByte. The 12-bit PENDING value waits for it. */
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_InvalidateSignal(trigger));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(pending));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trigger, &byte));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0xF1u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(byte, frame.Data[2]);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(fd));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[62]);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, frame.Data[63]);
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0u, data[62]);
}

static void test_shared_fd_bits(void)
{
    const Com_SignalIdType trim_id = ComConf_ComSignal_FdTrim;
    const Com_SignalIdType delta_id = ComConf_ComSignal_FdDeltaTx;
    const Com_SignalIdType ready_id = ComConf_ComSignal_FdReadyTx;
    const boolean ready = TRUE;
    const uint8 trigger = 0x5Au;
    const sint8 trim = -3;
    const sint16 delta = -3;
    Aosar_HostCanFrameType frame;

    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(trim_id, &trim));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(delta_id, &delta));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(ready_id, &ready));
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    /* Both signs of overflow must leave the previously packed values intact. */
    const sint8 low = -65;
    const sint16 high = 512;
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(trim_id, &low));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(delta_id, &high));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    /* The big-endian delta ends at bit 466, next to FdReadyTx at 465.
     * The trim shares byte 62 with FdByte's update flag. */
    TEST_ASSERT_EQUAL_HEX8(0x0Fu, frame.Data[57]);
    TEST_ASSERT_EQUAL_HEX8(0xF6u, frame.Data[58]);
    TEST_ASSERT_EQUAL_HEX8(0xFDu, frame.Data[62]);
    TEST_ASSERT_EQUAL_HEX8(trigger, frame.Data[63]);

    const host_can_frame incoming = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      frame.Data,
                                      sizeof(frame.Data) };
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    check_read(ComConf_ComSignal_FdReady, E_OK, FALSE);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_FdReady, E_OK, TRUE);
    /* The ten-bit field must sign-extend into exactly one sint16. */
    sint16 samples[] = { 1234, 0, -1234 };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdDelta, &samples[1]));
    TEST_ASSERT_EQUAL_INT16(1234, samples[0]);
    TEST_ASSERT_EQUAL_INT16(delta, samples[1]);
    TEST_ASSERT_EQUAL_INT16(-1234, samples[2]);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(ready_id));
    PduInfoType pdu = { frame.Data, NULL_PTR, sizeof(frame.Data) };
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0xF4u, frame.Data[58]);
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_FdReady, E_OK, FALSE);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(trim_id));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(delta_id));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x08u, frame.Data[57]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[58]);
    TEST_ASSERT_EQUAL_HEX8(0xC0u, frame.Data[62]);
}

static void test_wide_fd_round_trip(void)
{
    const uint32 ticks = UINT32_MAX;
    const sint32 position = INT32_MIN;
    const uint64 timestamp = UINT64_MAX;
    const sint64 balance = INT64_MAX;
    const uint8 time_bytes[] = { 0xF8u, 0xFFu, 0xFFu, 0xFFu, 0xFFu,
                                 0xFFu, 0xFFu, 0xFFu, 0x07u };
    const uint8 balance_bytes[] = { 0x07u, 0xFFu, 0xFFu, 0xFFu, 0xFFu,
                                    0xFFu, 0xFFu, 0xFFu, 0xF0u };
    const uint8 trigger = 0x42u;
    const uint8 expected[] = { 0xF8u, 0xFFu, 0xFFu, 0xFFu, 0x07u,
                               0x08u, 0u,    0u,    0u,    0u };
    Aosar_HostCanFrameType frame;
    const host_can_frame incoming = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      frame.Data,
                                      sizeof(frame.Data) };
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdTicksTx, &ticks));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdPositionTx, &position));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdTimeTx, &timestamp));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdBalanceTx, &balance));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(time_bytes, &frame.Data[16],
                                 sizeof(time_bytes));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(balance_bytes, &frame.Data[26],
                                 sizeof(balance_bytes));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, &frame.Data[40], sizeof(expected));

    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    check_read(ComConf_ComSignal_FdPosition, E_OK, 0);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_FdTicks, E_OK, ticks);
    check_read(ComConf_ComSignal_FdPosition, E_OK, (uint64)position);
    check_read(ComConf_ComSignal_FdTime, E_OK, timestamp);
    check_read(ComConf_ComSignal_FdBalance, E_OK, (uint64)balance);
    Com_IpduGroupStop(ComConf_ComIPduGroup_VehicleRx);
    check_read(ComConf_ComSignal_FdTicks, COM_SERVICE_NOT_AVAILABLE, ticks);
    check_read(ComConf_ComSignal_FdTime, COM_SERVICE_NOT_AVAILABLE, timestamp);
    check_read(ComConf_ComSignal_FdBalance, COM_SERVICE_NOT_AVAILABLE,
               (uint64)balance);
    check_read(ComConf_ComSignal_FdPosition, COM_SERVICE_NOT_AVAILABLE,
               (uint64)position);

    const sint32 next = INT32_MAX;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdPositionTx, &next));

    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_InvalidateSignal(ComConf_ComSignal_FdTicksTx));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_InvalidateSignal(ComConf_ComSignal_FdPositionTx));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_InvalidateSignal(ComConf_ComSignal_FdTimeTx));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_InvalidateSignal(ComConf_ComSignal_FdBalanceTx));
    PduInfoType pdu = { frame.Data, NULL_PTR, sizeof(frame.Data) };
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0xF0u, frame.Data[16]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&time_bytes[1], &frame.Data[17],
                                 sizeof(time_bytes) - 1u);
    TEST_ASSERT_EQUAL_HEX8(0x08u, frame.Data[26]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[27], 8u);
    TEST_ASSERT_EQUAL_HEX8(0xF0u, frame.Data[40]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&expected[1], &frame.Data[41],
                                 sizeof(expected) - 1u);
}

static void test_float_fd_round_trip(void)
{
    /* NaN payloads cross byte boundaries in both packing orders. */
    const uint32 speed_bits = UINT32_C(0xFFC12345);
    const uint64 distance_bits = UINT64_C(0xFFF8123456789ABC);
    const uint32 raw_bits = 1u; /* Smallest positive binary32 subnormal. */
    const uint8 speed_bytes[] = { 0x28u, 0x1Au, 0x09u, 0xFEu, 0x07u };
    const uint8 distance_bytes[] = { 0x0Fu, 0xFFu, 0x81u, 0x23u, 0x45u,
                                     0x67u, 0x89u, 0xABu, 0xC0u };
    float32 speed;
    float64 distance;
    float32 raw;
    const uint8 trigger = 0x5Au;
    Aosar_HostCanFrameType frame;
    const host_can_frame incoming = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      frame.Data,
                                      sizeof(frame.Data) };

    memcpy(&speed, &speed_bits, sizeof(speed));
    memcpy(&distance, &distance_bits, sizeof(distance));
    memcpy(&raw, &raw_bits, sizeof(raw));
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdSpeedTx, &speed));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdDistanceTx, &distance));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdRawTx, &raw));
    /* Reuse both caller objects before scheduling the 64-byte frame. */
    speed = 0.0F;
    distance = 0.0;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(speed_bytes, &frame.Data[35],
                                 sizeof(speed_bytes));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(distance_bytes, &frame.Data[3],
                                 sizeof(distance_bytes));
    TEST_ASSERT_EQUAL_MEMORY(&raw, &frame.Data[12], sizeof(raw));
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    check_read(ComConf_ComSignal_FdSpeed, E_OK, 0u);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    /* Compare representations without evaluating either NaN. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdSpeed, &speed));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdDistance, &distance));
    TEST_ASSERT_EQUAL_MEMORY(&speed_bits, &speed, sizeof(speed));
    TEST_ASSERT_EQUAL_MEMORY(&distance_bits, &distance, sizeof(distance));
#if (COM_RX_FILTER) == STD_OFF
    check_read(ComConf_ComSignal_FdRaw, E_OK, raw_bits);
#else
    check_read(ComConf_ComSignal_FdRaw, E_OK, 0u);
#endif /* (COM_RX_FILTER) == STD_OFF */

    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_InvalidateSignal(ComConf_ComSignal_FdSpeedTx));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_InvalidateSignal(ComConf_ComSignal_FdDistanceTx));
    PduInfoType pdu = { frame.Data, NULL_PTR, sizeof(frame.Data) };
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    const uint8 invalid_speed[] = { 0u, 0u, 0xD0u, 0x23u, 0x06u };
    const uint8 invalid_distance[] = { 0x0Cu, 0x08u, 0xF4u, 0u, 0u,
                                       0u,    0u,    0u,    0u };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(invalid_speed, &frame.Data[35],
                                 sizeof(invalid_speed));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(invalid_distance, &frame.Data[3],
                                 sizeof(invalid_distance));
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    check_read(ComConf_ComSignal_FdSpeed, E_OK, 0u);
#if (COM_RX_FILTER) == STD_OFF
    check_read(ComConf_ComSignal_FdDistance, E_OK, 0u);
#else
    /* ONE_EVERY_N skips the second sample after invalid replacement. */
    check_read(ComConf_ComSignal_FdDistance, E_OK, distance_bits);
#endif /* (COM_RX_FILTER) == STD_OFF */
}

static void test_fixed_array_fd_round_trip(void)
{
    const uint8 expected[] = { 0xDEu, 0xADu, 0u, 0xFFu, 0u, 0xBEu, 0xEDu };
    const uint8 invalid[] = { 0xDEu, 0xADu, 0u, 0xFFu, 0u, 0xBEu, 0xEFu };
    const uint8 initial[7] = { 0u };
    uint8 source[7];
    uint8 out[9] = { [0] = 0x55u, [8] = 0xAAu };
    const uint8 trigger = 0x5Au;
    const Com_SignalIdType rx = ComConf_ComSignal_FdBlock;
    const Com_SignalIdType tx = ComConf_ComSignal_FdBlockTx;
    Aosar_HostCanFrameType frame;
    const host_can_frame incoming = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      frame.Data,
                                      sizeof(frame.Data) };
    PduInfoType pdu = { frame.Data, NULL_PTR, sizeof(frame.Data) };

    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    memcpy(source, expected, sizeof(source));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(tx, source));
    memset(source, 0u, sizeof(source));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &trigger));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, &frame.Data[50], sizeof(expected));
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    memset(frame.Data, 0u, sizeof(frame.Data));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(rx, &out[1]));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(initial, &out[1], sizeof(initial));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(rx, &out[1]));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, &out[1], sizeof(expected));
    TEST_ASSERT_EQUAL_HEX8(0x55u, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, out[8]);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(tx));
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(invalid, &frame.Data[50], sizeof(invalid));
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
#if (COM_RX_FILTER) == STD_ON
    /* ONE_EVERY_N accepts the third sample. */
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
#endif /* (COM_RX_FILTER) == STD_ON */
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(rx, &out[1]));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(initial, &out[1], sizeof(initial));
}

static void test_signal_group_commit(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecordTx;
    const Com_SignalIdType countId = ComConf_ComSignal_FdCountTx;
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const PduIdType id = ComConf_ComIPdu_FdData;
    const uint16 count = 0x123u;
    const uint8 mode = 0xAu;
    uint8 tag[] = { 0x5Au };
    const sint32 position = 15;
    uint8 data[64];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    Aosar_HostCanFrameType frame;
    const host_can_frame incoming = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      frame.Data,
                                      sizeof(frame.Data) };

    Com_IpduGroupStart(vehicle, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(countId, &count));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdTagTx, tag));
    tag[0] = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdModeTx, &mode));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdPositionTx, &position));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, data, 3u);
    TEST_ASSERT_EQUAL_HEX8(0xF0u, data[49]);

    /* The next edit must not leak into the committed frame. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(countId));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x31u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, frame.Data[2]);
    TEST_ASSERT_EQUAL_HEX8(0xFAu, frame.Data[49]);
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroup(ComConf_ComSignalGroup_FdRecord));
    check_read(ComConf_ComSignal_FdCount, E_OK, count);
    check_read(ComConf_ComSignal_FdMode, E_OK, mode);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_ReceiveSignal(ComConf_ComSignal_FdTag, tag));
    TEST_ASSERT_EQUAL_HEX8(0x5Au, tag[0]);

    /* Confirmation clears the group bit. Invalidation commits once. */
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x30u, data[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(group));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0xE1u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, frame.Data[2]);
    TEST_ASSERT_EQUAL_HEX8(0xFEu, frame.Data[49]);
}

static void test_signal_group_array(void)
{
    const Com_SignalGroupIdType tx = ComConf_ComSignalGroup_FdPageTx;
    const Com_SignalGroupIdType rx = ComConf_ComSignalGroup_FdPage;
    const uint8 seq = 0xA7u;
    uint8 page[COM_FD_PAGE_LENGTH];
    uint8 out[COM_FD_PAGE_LENGTH + 2u];
    uint8 pulled[64];
    PduInfoType pdu = { pulled, NULL_PTR, sizeof(pulled) };
    Aosar_HostCanFrameType frame;

    for (uint32 i = 0u; i < COM_FD_PAGE_LENGTH; ++i) {
        page[i] = (uint8)(0x40u + i);
    }
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalGroupArray(tx, page));
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, FALSE);
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_fixed_fd_pull(ComConf_ComIPdu_FdPageTx, &pdu);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &pulled[2], sizeof(page));

    /* An independent field precedes the update bit and the array. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdPageSeqTx, &seq));
    page[1] = 0x81u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(tx, page));
    check_fixed_fd_pull(ComConf_ComIPdu_FdPageTx, &pdu);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &pulled[2], sizeof(page));
    memset(page, 0, sizeof(page));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x424u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(seq, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(pulled, frame.Data, sizeof(pulled));

    check_fixed_fd_pull(ComConf_ComIPdu_FdPageTx, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0u, pulled[1]);
    Com_IpduGroupStop(ComConf_ComIPduGroup_VehicleTx);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    check_fixed_fd_pull(ComConf_ComIPdu_FdPageTx, &pdu);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &pulled[4], sizeof(pulled) - 4u);

    const host_can_frame incoming = { { 0x424u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      frame.Data,
                                      sizeof(frame.Data) };
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    TEST_ASSERT_TRUE(host_rx_inject(&incoming));
    memcpy(page, &frame.Data[2], sizeof(page));
    memset(frame.Data, 0, sizeof(frame.Data));
    memset(out, 0xCC, sizeof(out));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupArray(rx, &out[1]));
    TEST_ASSERT_EQUAL_HEX8(0x12u, out[1]);
    TEST_ASSERT_EQUAL_HEX8(0x34u, out[2]);
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupArray(rx, &out[1]));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(page, &out[1], sizeof(page));
    TEST_ASSERT_EQUAL_HEX8(0xCCu, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xCCu, out[sizeof(out) - 1u]);
}

static void test_signal_group_array_access(void)
{
    const Com_SignalGroupIdType tx = ComConf_ComSignalGroup_FdPageTx;
    const Com_SignalGroupIdType rx = ComConf_ComSignalGroup_FdPage;
    uint8 page[COM_FD_PAGE_LENGTH] = { [5] = 0x9Au };
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroupArray(tx, page));
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE, Com_SendSignalGroup(tx));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroup(rx));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdRecordTx, page));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_ReceiveSignalGroupArray(ComConf_ComSignalGroup_FdRecord, page));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalGroupArray(tx, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroupArray(rx, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_FdPageFlagsTx, page));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_InvalidateSignal(ComConf_ComSignal_FdPageFlagsTx));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_ReceiveSignal(ComConf_ComSignal_FdPageFlags, page));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    /* Reject scalar access before entering Com, including with Det on. */
    check_read(ComConf_ComSignal_FdPageCode, COM_SERVICE_NOT_AVAILABLE,
               0xFFFFu);
    /* Invalidating the last field preserves all gap bytes. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignalGroup(tx));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0xFEu, frame.Data[63]);
    TEST_ASSERT_EQUAL_HEX8(0x9Au, frame.Data[7]);
    Com_IpduGroupStop(ComConf_ComIPduGroup_VehicleRx);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroupArray(rx, page));
    TEST_ASSERT_EQUAL_HEX8(0x12u, page[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &page[2], sizeof(page) - 2u);
}

static void test_stopped_signal_group(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecordTx;
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const uint16 count = 0x123u;
    uint8 data[64];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_FdCountTx, &count));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignalGroup(group));
    Com_IpduGroupStart(vehicle, FALSE);
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_fixed_fd_pull(ComConf_ComIPdu_FdData, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x30u, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12u, data[1]);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignalGroup(group));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(1u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[1]);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecord));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroup(group));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_InvalidateSignalGroup(UINT16_MAX));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
}

/* MDT-01. With zero delay every consecutive tick may carry a new length. */
static void test_dynamic_fd_round_trip(void)
{
    /* The update bit occupies the prefix. The driver rounds the wire
     * size up to an encodable DLC. The receiver cannot infer padding. */
    const uint8 wire[] = { 1u,  2u,  3u,  4u,  5u,  6u,  7u, 8u,
                           12u, 16u, 20u, 24u, 32u, 48u, 64u };
    const Com_SignalIdType tx = ComConf_ComSignal_FdStreamTx;
    const Com_SignalIdType rx = ComConf_ComSignal_FdStream;
    Aosar_HostCanFrameType frame;
    host_can_frame incoming = { { 0x423u, 0u, CANIF_CONTROLLER_ID },
                                HOST_CAN_FD,
                                0u,
                                frame.Data,
                                sizeof(frame.Data) };
    uint8 source[63];
    uint8 pulled[65];
    uint8 guarded[sizeof(source) + 2u];
    uint8 *const out = &guarded[1];
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);

    /* Descending sizes expose stale bytes from the previous longer send. */
    for (uint32 n = sizeof(source);; --n) {
        uint8 dlc = 1u;
        while (wire[dlc - 1u] < n + 1u) {
            ++dlc;
        }
        incoming.dlc = dlc;
        memset(source, 0x5Au, sizeof(source));
        if (n != 0u) {
            source[n - 1u] = 0u;
        }
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(tx, source, n));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_SendDynSignal(tx, source, 64u));
        memset(pulled, 0xCC, sizeof(pulled));
        PduInfoType pdu = { pulled, NULL_PTR, n };
        /* Short buffers still require a protected length check. Verify
         * release at each rejection before retrying with enough space. */
        const size_t tx_entries = host_schm_entry_count();
        TEST_ASSERT_EQUAL_UINT8(
            E_NOT_OK, Com_TriggerTransmit(ComConf_ComIPdu_FdStreamTx, &pdu));
        TEST_ASSERT_EQUAL_UINT32(tx_entries + 1u, host_schm_entry_count());
        TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
        /* One byte short even for an empty tail. Rejection must preserve
         * the whole descriptor and buffer before the exact-size retry. */
        TEST_ASSERT_EQUAL_PTR(pulled, pdu.SduDataPtr);
        TEST_ASSERT_NULL(pdu.MetaDataPtr);
        TEST_ASSERT_EQUAL_UINT32(n, pdu.SduLength);
        TEST_ASSERT_EACH_EQUAL_HEX8(0xCCu, pulled, sizeof(pulled));
        pdu.SduLength = n + 1u;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_TriggerTransmit(ComConf_ComIPdu_FdStreamTx, &pdu));
        TEST_ASSERT_EQUAL_UINT32(n + 1u, pdu.SduLength);
        TEST_ASSERT_EQUAL_HEX8(0x80u, pulled[0]);
        TEST_ASSERT_EQUAL_HEX8(0xCCu, pulled[n + 1u]);
        if (n != 0u) {
            TEST_ASSERT_EQUAL_HEX8_ARRAY(source, &pulled[1], n);
        }
        memset(source, 0xCC, sizeof(source));
        tick(1u);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x423u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(wire[dlc - 1u], frame.Length);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(pulled, frame.Data, n + 1u);
        for (uint32 i = n + 1u; i < frame.Length; ++i) {
            TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[i]);
            pulled[i] = 0u;
        }
        TEST_ASSERT_TRUE(host_rx_inject(&incoming));
        memset(frame.Data, 0xCC, sizeof(frame.Data));
        TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
        memset(guarded, 0xCC, sizeof(guarded));
        /* The FD tail includes padding. Check the returned length against
         * the known frame size before reusing it as the retry capacity. */
        const uint32 expected = wire[dlc - 1u] - 1u;
        uint32 size = expected;
        if (expected != 0u) {
            --size;
            const size_t rx_entries = host_schm_entry_count();
            TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                                    Com_ReceiveDynSignal(rx, out, &size));
            TEST_ASSERT_EQUAL_UINT32(rx_entries + 1u, host_schm_entry_count());
            TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
            TEST_ASSERT_EQUAL_UINT32(expected, size);
            TEST_ASSERT_EACH_EQUAL_HEX8(0xCCu, guarded, sizeof(guarded));
        }
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(rx, out, &size));
        TEST_ASSERT_EQUAL_UINT32(expected, size);
        /* Both guards and the unused tail must survive even an empty read. */
        TEST_ASSERT_EQUAL_HEX8(0xCCu, guarded[0]);
        TEST_ASSERT_EACH_EQUAL_HEX8(0xCCu, &out[size],
                                    sizeof(guarded) - 1u - size);
        if (size != 0u) {
            TEST_ASSERT_EQUAL_HEX8_ARRAY(&pulled[1], out, size);
        }
        if (n == 0u) {
            break;
        }
    }
}

static void test_dynamic_group_control(void)
{
    const Com_SignalIdType id = ComConf_ComSignal_FdStreamTx;
    const PduIdType pduId = ComConf_ComIPdu_FdStreamTx;
    const Com_IpduGroupIdType group = ComConf_ComIPduGroup_VehicleTx;
    const uint8 input[] = { 1u, 2u, 3u };
    uint8 data[64];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendDynSignal(id, input, sizeof(input)));
    Com_IpduGroupStart(group, FALSE);
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(pduId, &pdu));
    TEST_ASSERT_EQUAL_UINT32(4u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(input, &data[1], sizeof(input));
    Com_IpduGroupStop(group);
    Com_IpduGroupStart(group, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(pduId, &pdu));
    TEST_ASSERT_EQUAL_UINT32(2u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, data[1]);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_SendDynSignal(id, input, UINT32_MAX));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_InvalidateSignal(id));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0xDEu, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0xADu, frame.Data[2]);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(id, input));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendDynSignal(ComConf_ComSignal_FdBlockTx, input, 1u));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
}

static void test_fd_confirmation_update_bit(void)
{
    const Com_IpduGroupIdType group = ComConf_ComIPduGroup_VehicleTx;
    const PduIdType id = ComConf_ComIPdu_FdData;
    const uint8 first = 0x5Au;
    const uint8 next = 0xA5u;
    uint8 data[64] = { [62] = 0x11u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &first));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(id, &pdu));
    TEST_ASSERT_EQUAL_UINT32(sizeof(data), pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0x11u, data[62]);
    Com_IpduGroupStart(group, FALSE);
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0u, data[62]);
    TEST_ASSERT_EQUAL_HEX8(first, data[63]);

    /* An unchanged write sets the bit. Starting a second group preserves it. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &first));
    Com_IpduGroupStart(ComConf_ComIPduGroup_DiagnosticTx, TRUE);
    tick(1u);
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[62]);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[62]);

    TEST_ASSERT_TRUE(host_comm_recover_controller());
    /* TRG-14. Synchronous rejection must preserve the bit and payload
     * left by the earlier hardware failure until a successful confirmation. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    tick(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[62]);
    TEST_ASSERT_EQUAL_HEX8(first, data[63]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &next));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[62]);
    TEST_ASSERT_EQUAL_HEX8(first, frame.Data[63]);
    /* SWS_Com_00577 clears the live bits, keeping the next trigger and data. */
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[62]);
    TEST_ASSERT_EQUAL_HEX8(next, frame.Data[63]);

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    /* A simulated success reenters Com before PduR_ComTransmit returns. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &next));
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[62]);
    tick(1u);
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0u, data[62]);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
}

static void test_shared_transmission(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const Com_IpduGroupIdType diagnostic = ComConf_ComIPduGroup_DiagnosticTx;
    const uint8 tail = 0xA5u;
    Aosar_HostCanFrameType frame;

    /* GRP-03: sharing preserves both a request and its running deadline. */
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &tail));
    Com_IpduGroupStart(diagnostic, TRUE);
    Com_IpduGroupStop(vehicle);
    tick(3u);
    Com_IpduGroupStart(vehicle, TRUE);
    Com_IpduGroupStop(diagnostic);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x422u, frame.CanId);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[62]);
    TEST_ASSERT_EQUAL_HEX8(tail, frame.Data[63]);

    /* GRP-07: the driver still owns an accepted write after the last stop. */
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &tail));
    tick(1u);
    Com_IpduGroupStop(vehicle);
    tick(6u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    Com_IpduGroupStart(vehicle, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &tail));
    tick(5u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, timeouts);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
}

static void commit_record(void)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
}

static void send_command_byte(uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
}

static void send_fd_byte(uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &value));
}

/* GRP-09, SWS_Com_00479. A shadow write alone has no user trigger. A group
 * commit and a standalone write have different application handles. */
static void test_last_stop_notifications(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const Com_IpduGroupIdType diagnostic = ComConf_ComIPduGroup_DiagnosticTx;
    const uint16 count = 0x123u;
    const uint8 value = 0xA5u;
    const uint8 page[COM_FD_PAGE_LENGTH] = { 0x81u };
    Aosar_HostCanFrameType frame;

    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdCountTx, &count));
    /* A pending MIXED cycle without a user commit needs no callback. */
    tick(100u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_RECORD]);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_PAGE]);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x424u, frame.CanId);

    Com_IpduGroupStart(vehicle, FALSE);
    Com_IpduGroupStart(diagnostic, TRUE);
    commit_record();
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, page));
    send_command_byte(value);
    send_fd_byte(value);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_COMMAND]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_PAGE]);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_RECORD]);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_FD_BYTE]);
    Com_IpduGroupStop(diagnostic);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_RECORD]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    Com_IpduGroupStop(diagnostic);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &value));
    Com_IpduGroupStart(vehicle, FALSE);
    Com_IpduGroupStop(vehicle);
    for (unsigned i = 0u; i < STOP_COUNT; ++i) {
        TEST_ASSERT_EQUAL_UINT(1u, stops[i]);
    }
}

/* GRP-10. The old hardware confirmation must not consume a newer trigger whose
 * submission was rejected by the occupied mailbox. */
static void test_stop_after_busy(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const uint8 value = 0x45u;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(value);
    tick(1u);
    commit_record();
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(value, frame.Data[63]);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_FD_BYTE]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_RECORD]);

    /* A later successful attempt covers the retained trigger. */
    Com_IpduGroupStart(vehicle, TRUE);
    send_command_byte(value);
    tick(1u);
    commit_record();
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(value, frame.Data[2]);
    send_fd_byte(value);
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_COMMAND]);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_FD_BYTE]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_RECORD]);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* GRP-11. An inline result covers only the second image. A late result
 * for the first must not consume a trigger after restart. */
static void test_stop_after_inline(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const uint8 value = 0x36u;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(value);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    commit_record();
    tick(1u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_RECORD]);
    Com_IpduGroupStart(vehicle, FALSE);
    commit_record();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(value, frame.Data[63]);
    tx_ack_check(0u, 1u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_RECORD]);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* GRP-12. TX-08 with different regular intervals. FdData keeps its seven-tick
 * deadline while moving between owners. Only a full stop reopens five. */
static void test_independent_windows(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const Com_IpduGroupIdType diagnostic = ComConf_ComIPduGroup_DiagnosticTx;
    const uint8 value = 0x23u;
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    send_command_byte(value);
    send_fd_byte(value);
    tick(5u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, fd_timeouts);

    send_command_byte(value);
    send_fd_byte(value);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(3u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(5u, timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, fd_timeouts);
    Com_IpduGroupStart(diagnostic, TRUE);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_COMMAND]);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_FD_BYTE]);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(5u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(6u, timeouts);
    TEST_ASSERT_EQUAL_UINT(2u, fd_timeouts);
    Com_IpduGroupStop(diagnostic);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);

    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(value);
    tick(5u);
    TEST_ASSERT_EQUAL_UINT(6u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, fd_timeouts);
    send_fd_byte(value);
    tick(7u);
    TEST_ASSERT_EQUAL_UINT(7u, timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(4u, fd_timeouts);
    TEST_ASSERT_EQUAL_UINT(8u, timeouts);
}

/* GRP-13. Switching to DIRECT with repetitions starts a new sequence.
 * The accepted single frame still owns its successful confirmation. */
static void test_stop_after_mode_switch(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(vehicle, TRUE);
    send_command_byte(0x39u);
    tick(1u);
    Com_SwitchIpduTxMode(ComConf_ComIPdu_Command, FALSE);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x421u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x39u, frame.Data[2]);
    tx_ack_check(1u, 0u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_COMMAND]);
}

/* GRP-14. Bus-off releases the mailbox without confirming a user write. */
static void test_stop_after_bus_off(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(0x78u);
    tick(1u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    Com_IpduGroupStart(vehicle, FALSE);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
}

/* GRP-15. The Command callback starts another owner of FdData and writes
 * it before the first stop has delivered its FdByte notification. */
static void test_restart_other_group(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    Com_IpduGroupStart(vehicle, TRUE);
    send_command_byte(0x43u);
    send_fd_byte(0x12u);
    start_diagnostic = TRUE;
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_COMMAND]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    Com_IpduGroupStop(ComConf_ComIPduGroup_DiagnosticTx);
    TEST_ASSERT_EQUAL_UINT(2u, stops[STOP_FD_BYTE]);
}

static void test_stop_during_timeout(void)
{
    const uint8 value = 0xA5u;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
    tick(5u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &value));
    /* GRP-07: stopping inside the first notification revokes the frozen FD
     * request even when the group is immediately restarted. */
    restart_on_timeout = TRUE;
    tick(1u);
    /* Both signals were already due at the point of stop (SWS_Com_00304). */
    TEST_ASSERT_EQUAL_UINT(2u, timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_COMMAND]);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* GRP-16. The confirmed byte predates a busy write of the same signal.
 * Restart without initialization retains that second value. */
static void test_same_source_busy(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(vehicle, TRUE);
    send_command_byte(0x11u);
    tick(1u);
    send_command_byte(0x22u);
    tick(1u);
    tx_ack_check(0u, 0u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[2]);
    tx_ack_check(1u, 0u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_COMMAND]);
    Com_IpduGroupStart(vehicle, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_Command));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x22u, frame.Data[2]);
    tx_ack_check(2u, 0u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_COMMAND]);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* GRP-17. Confirm both one-shot writes of FdByte in reverse order. */
static void test_same_source_inline(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(0x11u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    send_fd_byte(0x22u);
    tick(1u);
    tx_ack_check(0u, 1u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[63]);
    tx_ack_check(0u, 2u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_FD_BYTE]);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* GRP-18. Recover a failed write with a successful explicit request. */
static void test_failed_then_resubmitted(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(0x4Eu);
    tick(1u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    tx_ack_check(0u, 0u, 0u);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(ComConf_ComIPdu_FdData));
    tick(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x4Eu, frame.Data[63]);
    tx_ack_check(0u, 1u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, stops[STOP_FD_BYTE]);
}

/* A successful independent pull supplies data only. Notify on the
 * corresponding result, never on a failed pull or a duplicate result. */
static void test_pull_ack(void)
{
    const PduIdType id = ComConf_ComIPdu_Command;
    uint8 bytes[3];
    PduInfoType pdu = { bytes, NULL_PTR, 2u };
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(id, &pdu));
    Com_TxConfirmation(id, E_OK);
    tx_ack_check(0u, 0u, 0u);
    pdu.SduLength = sizeof(bytes);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(id, &pdu));
    tx_ack_check(0u, 0u, 0u);
    Com_TxConfirmation(id, E_OK);
    tx_ack_check(1u, 0u, 0u);
    Com_TxConfirmation(id, E_OK);
    tx_ack_check(1u, 0u, 0u);
}

/* GRP-19. Drain the stopped frame before an independent pull reuses
 * the same handle. Neither a failed pull result nor its duplicate earns
 * a success notification for the replacement image. */
static void test_pull_after_restart(void)
{
    const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
    const PduIdType id = ComConf_ComIPdu_FdData;
    Aosar_HostCanFrameType frame;
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    Com_IpduGroupStart(vehicle, TRUE);
    send_fd_byte(0x4Eu);
    tick(1u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
    Com_IpduGroupStart(vehicle, TRUE);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x4Eu, frame.Data[63]);
    tx_ack_check(0u, 0u, 0u);
    check_fixed_fd_pull(id, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[63]);
    Com_TxConfirmation(id, E_NOT_OK);
    Com_TxConfirmation(id, E_OK);
    tx_ack_check(0u, 0u, 0u);
    check_fixed_fd_pull(id, &pdu);
    tx_ack_check(0u, 0u, 0u);
    Com_TxConfirmation(id, E_OK);
    tx_ack_check(0u, 1u, 0u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT(1u, stops[STOP_FD_BYTE]);
}

static void test_reinitialization(void)
{
    const uint8 value = 0xA5u;
    Aosar_HostCanFrameType frame;
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleRx, TRUE);
    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &value));

    /* GRP-08: neither the command deadline nor the FD trigger survives. */
    Com_DeInit();
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    tick(6u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_read(ComConf_ComSignal_BatteryByte, COM_SERVICE_NOT_AVAILABLE, 0x42u);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_SendSignal(ComConf_ComSignal_FdByte, &value));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_initial_groups);
    RUN_TEST(test_shared_reception);
    RUN_TEST(test_stopped_writes);
    RUN_TEST(test_invalidate_signal);
    RUN_TEST(test_shared_fd_bits);
    RUN_TEST(test_wide_fd_round_trip);
    RUN_TEST(test_float_fd_round_trip);
    RUN_TEST(test_fixed_array_fd_round_trip);
    RUN_TEST(test_signal_group_commit);
    RUN_TEST(test_signal_group_array);
    RUN_TEST(test_signal_group_array_access);
    RUN_TEST(test_stopped_signal_group);
    RUN_TEST(test_dynamic_fd_round_trip);
    RUN_TEST(test_dynamic_group_control);
    RUN_TEST(test_fd_confirmation_update_bit);
    RUN_TEST(test_shared_transmission);
    RUN_TEST(test_independent_windows);
    RUN_TEST(test_last_stop_notifications);
    RUN_TEST(test_stop_after_busy);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_stop_after_inline);
    RUN_TEST(test_same_source_inline);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_stop_after_mode_switch);
    RUN_TEST(test_stop_after_bus_off);
    RUN_TEST(test_restart_other_group);
    RUN_TEST(test_stop_during_timeout);
    RUN_TEST(test_same_source_busy);
    RUN_TEST(test_failed_then_resubmitted);
    RUN_TEST(test_pull_ack);
    RUN_TEST(test_pull_after_restart);
    RUN_TEST(test_reinitialization);
    return UNITY_END();
}
