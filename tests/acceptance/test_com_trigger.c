/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_trigger.c
 * @brief Check explicit I-PDU sends through the serial CAN mailbox.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "unity.h"

static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;
static const PduIdType command = ComConf_ComIPdu_Command;
static const PduIdType data = ComConf_ComIPdu_FdData;
static const PduIdType stream = ComConf_ComIPdu_FdStreamTx;
static const PduIdType page = ComConf_ComIPdu_FdPageTx;

/* The serial fixture borrows the device until teardown. Each setup resets
 * the counters. Inspect the frame only after a successful completion. */
static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static Aosar_HostCanFrameType frame;
static unsigned successes;
static unsigned failures;
static unsigned timeouts;

/* Each tick allows one attempt. Save its logical bytes before routing,
 * including rejected images. Only the first length bytes are valid. */
static boolean attempted;
static PduIdType route;
static PduLengthType length;
static uint8 submitted[64];
static Std_ReturnType result;

/**
 * @brief Observe one submission and forward it to the real route.
 * @param[in] id PduR source handle.
 * @param[in] pdu Non-null Com snapshot borrowed for this synchronous call.
 *                SduLength counts readable payload bytes.
 * @retval E_OK The route accepted the request.
 * @retval E_NOT_OK The route rejected the request.
 */
Std_ReturnType trace_trigger_transmit(PduIdType id, const PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_FALSE(attempted);
    attempted = TRUE;
    route = id;
    length = pdu->SduLength;
    TEST_ASSERT_TRUE(length <= sizeof(submitted));
    for (PduLengthType i = 0u; i < length; ++i) {
        submitted[i] = pdu->SduDataPtr[i];
    }
    result = PduR_ComTransmit(id, pdu);
    return result;
}

/**
 * @brief Deliver the counted confirmation to the renamed Com implementation.
 * @param[in] id Com transmit handle forwarded by PduR.
 * @param[in] status Completion result for an inline or hardware frame.
 */
void confirm_trigger_transmit(PduIdType id, Std_ReturnType status);

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType status)
{
    if (status == E_OK) {
        ++successes;
    } else {
        ++failures;
    }
    confirm_trigger_transmit(TxPduId, status);
}

static void trigger(PduIdType id)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
}

static void timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++timeouts;
    trigger(data);
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { timeout, timeout };

static void set_mode(CanIf_PduModeType mode)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, mode));
}

void setUp(void)
{
    successes = 0u;
    failures = 0u;
    timeouts = 0u;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
    Com_IpduGroupStart(vehicle, TRUE);
    set_mode(CANIF_ONLINE);
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void tick(void)
{
    attempted = FALSE;
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
}

static void idle(unsigned ticks)
{
    for (unsigned i = 0u; i < ticks; ++i) {
        tick();
        TEST_ASSERT_FALSE(attempted);
    }
}

static void attempt(PduIdType id, PduLengthType bytes, Std_ReturnType expected)
{
    tick();
    TEST_ASSERT_TRUE(attempted);
    TEST_ASSERT_EQUAL_UINT16(id, route);
    TEST_ASSERT_EQUAL_UINT32(bytes, length);
    TEST_ASSERT_EQUAL_UINT8(expected, result);
}

static void complete(Can_IdType id, uint8 bytes)
{
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(bytes, frame.Length);
}

static void expect_data(void)
{
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
}

static void expect_page(void)
{
    attempt(PduRConf_PduRSrcPdu_FdPage, 64u, E_OK);
    complete(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
}

static void write_byte(Com_SignalIdType id, uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, &value));
}

static void write_stream(uint8 bytes, uint8 value)
{
    uint8 payload[63] = { 0u };
    payload[0] = value;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, payload, bytes));
}

/* TRG-02, TRG-03. A stopped request cannot survive restart. DIRECT N=2
 * sends the committed value once and leaves the new group shadow private. */
static void test_committed_image(void)
{
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerIPDUSend(data));
    Com_IpduGroupStart(vehicle, FALSE);
    idle(1u);
    write_byte(ComConf_ComSignal_FdModeTx, 3u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    expect_data();
    idle(4u);
    expect_data();
    idle(4u);
    expect_data();
    write_byte(ComConf_ComSignal_FdModeTx, 4u);
    trigger(data);
    expect_data();
    TEST_ASSERT_EQUAL_HEX8(3u, frame.Data[49] & 0x0Fu);
    idle(11u);
}

/* TRG-04. The explicit send at T4 leaves the T10 slot unchanged. */
static void test_periodic_phase(void)
{
    Com_SwitchIpduTxMode(page, FALSE);
    expect_page();
    idle(3u);
    trigger(page);
    expect_page();
    idle(5u);
    expect_page();
}

/* TRG-08. Only cyclic MDT determines whether T0 blocks T1. The first
 * explicit send always delays the next one by three ticks. */
static void test_periodic_delay(void)
{
    Com_SwitchIpduTxMode(page, FALSE);
    expect_page();
    trigger(page);
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON
    idle(2u);
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_ON */
    expect_page();
    trigger(page);
    idle(2u);
    expect_page();
}

/* TRG-05. The T0 cycle, event and trigger earn one credit. With the next
 * cycle at T8, only repeats can produce T2 and T4. T6 must stay idle. */
static void test_mixed_credit(void)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    write_byte(ComConf_ComSignal_CommandByte, 0x5Au);
    trigger(command);
    for (unsigned i = 0u; i < 3u; ++i) {
        attempt(PduRConf_PduRSrcPdu_Command, 3u, E_OK);
        complete(0x421u, 3u);
        TEST_ASSERT_EQUAL_HEX8(0x5Au, frame.Data[2]);
        idle(1u);
    }
    TEST_ASSERT_EQUAL_UINT(3u, successes);
    idle(1u);
}

/* TRG-06. NONE with an alternative accepts explicit work but cannot
 * start monitoring, even when confirmation arrives after the deadline. */
static void test_silent_alternative(void)
{
    Com_SwitchIpduTxMode(data, FALSE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    idle(18u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
}

/* TRG-07. Requests at T1 and T2 merge. Sample bytes only at T3. */
static void test_delayed_image(void)
{
    trigger(page);
    expect_page();
    trigger(page);
    idle(1u);
    trigger(page);
    idle(1u);
    write_byte(ComConf_ComSignal_FdPageSeqTx, 0x83u);
    expect_page();
    TEST_ASSERT_EQUAL_HEX8(0x83u, frame.Data[0]);
    idle(3u);
}

/* TRG-09. A separate success at T2 neither spends repetition credit
 * nor shifts the T5 and T10 deadlines. */
static void test_direct_credit(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    expect_data();
    idle(1u);
    trigger(data);
    expect_data();
    idle(2u);
    expect_data();
    idle(4u);
    expect_data();
    idle(17u);
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
}

/* TRG-09, TRG-13. The event arms monitoring before T0, so the 17th tick
 * is T16. A separate success at T2 must not move that deadline. */
static void test_direct_deadline(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    expect_data();
    idle(1u);
    trigger(data);
    expect_data();
    set_mode(CANIF_TX_OFFLINE);
    for (unsigned i = 3u; i < 16u; ++i) {
        tick();
    }
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    expect_data();
}

/**
 * @brief TRG-09, TRG-13. A rejected trigger at T0 would expire at T17.
 * The first DIRECT event resets the timer before T10, moving expiry to T26.
 * @see SWS_Com_00739
 */
static void test_event_after_trigger(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    for (unsigned i = 1u; i < 10u; ++i) {
        tick();
    }
    write_byte(ComConf_ComSignal_FdByte, 1u);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    for (unsigned i = 11u; i < 26u; ++i) {
        tick();
    }
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    expect_data();
}

/* TRG-08, TRG-10. With cyclic MDT off a retry still owns explicit MDT.
 * With Retry off even rejection starts MDT. */
static void test_rejected_delay(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(page);
    attempt(PduRConf_PduRSrcPdu_FdPage, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    expect_page();
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    trigger(page);
    idle(2u);
    expect_page();
}

/* TRG-10. Hold the lower gate closed for two ticks. */
static void test_rejection(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    set_mode(CANIF_ONLINE);
    expect_data();
#else
    idle(1u);
    set_mode(CANIF_ONLINE);
    idle(1u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    idle(5u);
}

#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/* TRG-09. The inline explicit result cannot spend the hardware event's
 * credit. Complete that event separately and still require both repeats. */
static void test_inline_credit(void)
{
    write_byte(ComConf_ComSignal_FdByte, 1u);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    complete(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    set_mode(CANIF_ONLINE);
    idle(3u);
    expect_data();
    idle(4u);
    expect_data();
    idle(5u);
}

/* TRG-12. An inline success cannot consume the pending hardware frame. */
static void test_inline_then_bus_off(void)
{
    write_stream(4u, 0x66u);
    trigger(stream);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    TEST_ASSERT_EQUAL_UINT(0u, successes);
    set_mode(CANIF_TX_OFFLINE_ACTIVE);
    trigger(stream);
    attempt(PduRConf_PduRSrcPdu_FdStream, 5u, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    TEST_ASSERT_EQUAL_UINT(0u, failures);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, failures);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    set_mode(CANIF_ONLINE);
    idle(2u);
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    TEST_ASSERT_EQUAL_UINT(1u, failures);
}
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */

/* TRG-13. Rejection at T0 starts a 17-tick deadline. Expiry revokes the
 * old request before the timeout callback queues new work for T18. */
static void test_expiry(void)
{
    set_mode(CANIF_TX_OFFLINE);
    trigger(data);
    attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    for (unsigned i = 1u; i < 17u; ++i) {
        attempt(PduRConf_PduRSrcPdu_FdData, 64u, E_NOT_OK);
    }
#else
    idle(16u);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    TEST_ASSERT_EQUAL_UINT(0u, timeouts);
    set_mode(CANIF_ONLINE);
    idle(1u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
    expect_data();
    idle(17u);
    TEST_ASSERT_EQUAL_UINT(1u, timeouts);
}

/* TRG-14, TRG-15. PENDING writes cannot schedule this DIRECT route.
 * A rejected 64-byte image retains its bit until the five-byte retry. */
static void test_dynamic_length(void)
{
    const PduIdType id = PduRConf_PduRSrcPdu_FdStream;
    const Can_IdType canId = AOSAR_CAN_FD_FLAG | 0x423u;
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    write_stream(8u, 0x45u);
    trigger(stream);
    attempt(id, 9u, E_OK);
    complete(canId, 12u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[9], 3u);
    trigger(stream);
    attempt(id, 9u, E_OK);
    complete(canId, 12u);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[0]);

    set_mode(CANIF_TX_OFFLINE);
    write_stream(63u, 0x67u);
    trigger(stream);
    attempt(id, 64u, E_NOT_OK);
    TEST_ASSERT_EQUAL_HEX8(0x80u, submitted[0]);
    TEST_ASSERT_EQUAL_HEX8(0x67u, submitted[1]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &submitted[2], 62u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(stream, &pdu));
    TEST_ASSERT_EQUAL_UINT32(64u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(submitted, bytes, sizeof(bytes));
    write_stream(4u, 0x89u);
    set_mode(CANIF_ONLINE);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    idle(1u);
    trigger(stream);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */
    attempt(id, 5u, E_OK);
    complete(canId, 5u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(submitted, frame.Data, 5u);
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x89u, frame.Data[1]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &frame.Data[2], 3u);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_committed_image);
    RUN_TEST(test_periodic_phase);
    RUN_TEST(test_periodic_delay);
    RUN_TEST(test_mixed_credit);
    RUN_TEST(test_silent_alternative);
    RUN_TEST(test_delayed_image);
    RUN_TEST(test_direct_credit);
    RUN_TEST(test_direct_deadline);
    RUN_TEST(test_event_after_trigger);
    RUN_TEST(test_rejected_delay);
    RUN_TEST(test_rejection);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    RUN_TEST(test_inline_credit);
    RUN_TEST(test_inline_then_bus_off);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    RUN_TEST(test_expiry);
    RUN_TEST(test_dynamic_length);
    return UNITY_END();
}
