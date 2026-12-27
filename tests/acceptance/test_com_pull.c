/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_pull.c
 * @brief Exercise synchronous mailbox pulls across both routers.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "PduR_LSduR.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "host_det.h"
#include "host_schm.h"
#include "tx_ack.h"
#include "unity.h"

#include <string.h>

static const PduIdType command = ComConf_ComIPdu_Command;
#if ((CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) || \
    ((COM_META_DATA_SUPPORT) == STD_ON)
static const PduIdType stream = ComConf_ComIPdu_FdStreamTx;
#endif /* Routed pulls or stream metadata */
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
static const PduIdType page = ComConf_ComIPdu_FdPageTx;
static const PduIdType data = ComConf_ComIPdu_FdData;
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleTx;

/* The serial fixture owns the mailbox copy. Read it only after completion. */
static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static Aosar_HostCanFrameType frame;

/* Reset before each case. Count at the real router and confirmation edges. */
static struct
{
    unsigned sends;      /**< Entry and dispatch hooks. */
    unsigned attempts;   /**< Forward requests including rejections. */
    unsigned pulls;      /**< Pull hooks, including short calls. */
    unsigned successes;  /**< Inline and hardware successes. */
    unsigned failures;   /**< Cancelled hardware requests. */
    unsigned timeouts;   /**< Expired FdData windows. */
    PduIdType id;        /**< Last pulled Com handle. */
    PduLengthType bytes; /**< Last logical length before padding. */
    boolean edit;        /**< Apply successive edits on Command. */
    boolean veto;        /**< Reject the next dispatch. */
    boolean switchMode;  /**< Leave and re-enter MIXED in the pull. */
    boolean replace;     /**< Start a new event in a pull. */
#if (COM_META_DATA_SUPPORT) == STD_ON
    boolean update;   /**< Commit a new stream at expiry. */
    uint8 address[4]; /**< Persistent ID seen in the pull. */
#endif                /* (COM_META_DATA_SUPPORT) == STD_ON */
} trace;

static void write_byte(Com_SignalIdType id, uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, &value));
}

static boolean send_hook(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++trace.sends;
    if (trace.edit && (id == command)) {
        TEST_ASSERT_EQUAL_HEX8(0x11u, pdu->SduDataPtr[2]);
        pdu->SduDataPtr[2] = 0x22u;
    }
    return !trace.veto;
}

static boolean pull_hook(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++trace.pulls;
    trace.id = id;
    trace.bytes = pdu->SduLength;
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (id == stream) {
        TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
        (void)memcpy(trace.address, pdu->MetaDataPtr, sizeof(trace.address));
        /* Inject an illegal metadata edit to verify isolation. */
        pdu->MetaDataPtr[0] = 0xFFu;
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    if (trace.edit && (id == command)) {
        TEST_ASSERT_EQUAL_HEX8(0x22u, pdu->SduDataPtr[2]);
        pdu->SduDataPtr[2] = 0x33u;
    }
    if (trace.replace) {
        trace.replace = FALSE;
        if (trace.switchMode) {
            write_byte(ComConf_ComSignal_CommandState, 1u);
            write_byte(ComConf_ComSignal_CommandState, 2u);
        }
        write_byte(ComConf_ComSignal_CommandByte, 0x66u);
    }
    return FALSE;
}

static void timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_HEX16(0x412u, handle);
    ++trace.timeouts;
#if (COM_META_DATA_SUPPORT) == STD_ON
    if (trace.update) {
        const uint8 bytes[4] = { 1u, 2u, 3u, 4u };
        const uint8 next[4] = { 0x39u, 0u, 0u, 0u };
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx,
                                                bytes, sizeof(bytes), next));
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
}

const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &send_hook, &pull_hook };
const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { &timeout,
                                                             &timeout };

/**
 * @brief Check the configured SDU pointer before calling the real PduR.
 * @param[in] id PduR source handle.
 * @param[in] pdu Non-null descriptor borrowed from Com until return.
 * @retval E_OK Accepted by the stack.
 * @retval E_NOT_OK Rejected by the stack.
 */
Std_ReturnType trace_pull(PduIdType id, const PduInfoType *pdu)
{
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    TEST_ASSERT_NULL(pdu->SduDataPtr);
#else
    TEST_ASSERT_NOT_NULL(pdu->SduDataPtr);
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++trace.attempts;
    return PduR_ComTransmit(id, pdu);
}

/**
 * @brief Renamed Com confirmation under test.
 * @param[in] id Com transmit handle.
 * @param[in] status Success or failure from CanIf.
 */
void confirm_pull(PduIdType id, Std_ReturnType status);

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (result == E_OK) {
        ++trace.successes;
    } else {
        ++trace.failures;
    }
    confirm_pull(TxPduId, result);
}

static void mode(CanIf_PduModeType value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, value));
}

void setUp(void)
{
    tx_ack_reset();
    (void)memset(&trace, 0, sizeof(trace));
    host_det_clear();
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, &host_det_config));
    TEST_ASSERT_TRUE(host_comm_start());
    Com_IpduGroupStart(vehicle, TRUE);
    mode(CANIF_ONLINE);
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_FALSE(host_det_overflowed());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void ticks(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    }
}

static void trigger(PduIdType id)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
}

static void expect_frame(Can_IdType id, uint8 bytes)
{
    ticks(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(bytes, frame.Length);
}

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/* PULL-04/07/15/16. Only dispatch edits reach the pull. A standalone
 * pull after return must not reuse the edited batch entry. */
static void test_command(void)
{
    uint8 bytes[8];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    write_byte(ComConf_ComSignal_CommandByte, 0x11u);
    trace.edit = TRUE;
    trigger(command);
    expect_frame(0x421u, 8u);
    TEST_ASSERT_EQUAL_UINT(2u, trace.sends);
    TEST_ASSERT_EQUAL_UINT(1u, trace.pulls);
    TEST_ASSERT_EQUAL_UINT16(command, trace.id);
    TEST_ASSERT_EQUAL_HEX8(1u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(0x33u, frame.Data[2]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5u, &frame.Data[3], 5u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.successes);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    trace.edit = FALSE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_Command, &pdu));
    TEST_ASSERT_EQUAL_UINT32(8u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0x11u, bytes[2]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5u, &bytes[3], 5u);
#if (COM_META_DATA_SUPPORT) == STD_ON
    /* A pull supplies the payload without replacing the selected CAN ID. */
    const uint8 extended[4] = { 0x12u, 0x34u, 0xDAu, 0x98u };
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(command, extended));
    expect_frame(0x98DA3412u, 8u);
    TEST_ASSERT_EQUAL_UINT(2u, trace.successes);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
}

/* PULL-07/09. Format rejection is a runtime diagnostic even without DET. */
static void test_format_limit(void)
{
    uint8 item[4] = { 0x21u, 4u, 0u, 0u };
    PduInfoType pdu = { NULL_PTR, item, 9u };
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanIf_Transmit(CanIfConf_CanIfTxPduCfg_Command, &pdu));
    pdu.SduLength = 65u;
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanIf_Transmit(CanIfConf_CanIfTxPduCfg_FdStream, &pdu));
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
    for (unsigned i = 0u; i < 2u; ++i) {
        const host_det_event *event = host_det_get(i);
        TEST_ASSERT_NOT_NULL(event);
        TEST_ASSERT_EQUAL_UINT16(CANIF_MODULE_ID, event->module_id);
        TEST_ASSERT_EQUAL_HEX8(0x49u, event->api_id);
        TEST_ASSERT_EQUAL_UINT8(CANIF_E_DATA_LENGTH_MISMATCH, event->error_id);
    }
    TEST_ASSERT_EQUAL_UINT(0u, trace.pulls);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* A pull may write only the logical bytes, including after a shrink.
 * Keep one extra sentinel beyond the advertised capacity. */
static void check_stream(const uint8 *tail, unsigned count, uint8 prefix)
{
    uint8 out[65];
    PduInfoType pdu = { out, NULL_PTR, 64u };
    (void)memset(out, 0xC9, sizeof(out));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(stream, &pdu));
    TEST_ASSERT_EQUAL_UINT32(count + 1u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(prefix, out[0]);
    if (count != 0u) {
        TEST_ASSERT_EQUAL_HEX8_ARRAY(tail, &out[1], count);
    }
    TEST_ASSERT_EACH_EQUAL_HEX8(0xC9u, &out[count + 1u], 64u - count);
}

/* PULL-08 to 10. Shrink from the longest frame through every DLC,
 * including the empty tail. The driver alone adds padding. */
static void test_fd_lengths(void)
{
    static const uint8 dlc[] = { 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
    const uint8 initial = 0xAAu;
    uint8 bytes[63];
    check_stream(&initial, 1u, 0x5Au);
    unsigned slot = (sizeof(dlc) / sizeof(dlc[0])) - 1u;
    for (unsigned length = 64u; length > 0u; --length) {
        const unsigned n = length - 1u;
        if ((slot > 0u) && (length == dlc[slot - 1u])) {
            --slot;
        }
        const uint8 wire = (length <= 8u) ? (uint8)length : dlc[slot];
        for (unsigned i = 0u; i < n; ++i) {
            bytes[i] = (uint8)(i + length);
        }
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, bytes, n));
        trigger(stream);
        expect_frame(AOSAR_CAN_FD_FLAG | 0x423u, wire);
        TEST_ASSERT_EQUAL_UINT32(length, trace.bytes);
        TEST_ASSERT_EQUAL_UINT16(stream, trace.id);
        TEST_ASSERT_EQUAL_HEX8(0xDAu, frame.Data[0]);
        if (n > 0u) {
            TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, &frame.Data[1], n);
        }
        for (unsigned j = length; j < wire; ++j) {
            TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[j]);
        }

        /* A preserving restart clears the update bit but keeps the data. */
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, bytes, n));
        check_stream(bytes, n, 0xDAu);
        Com_IpduGroupStop(vehicle);
        Com_IpduGroupStart(vehicle, FALSE);
        check_stream(bytes, n, 0x5Au);
    }
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    check_stream(&initial, 1u, 0x5Au);
}

/* Check the shared record and the surrounding unused bits. */
static void check_record(uint16 count, uint8 modeValue)
{
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(data, &pdu));
    TEST_ASSERT_EQUAL_UINT32(sizeof(bytes), pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8((uint8)(0x0Au | ((count & 15u) << 4u)), bytes[0]);
    TEST_ASSERT_EQUAL_HEX8((uint8)(count >> 4u), bytes[1]);
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[2]);
    TEST_ASSERT_EQUAL_HEX8(0x50u, bytes[45]);
    TEST_ASSERT_EQUAL_HEX8(modeValue, bytes[49]);
}

/* An overlapping group keeps the committed image. Initializing after
 * the last stop also resets the shadow used by the next commit. */
static void test_record_restart(void)
{
    const Com_IpduGroupIdType diagnostic = ComConf_ComIPduGroup_DiagnosticTx;
    const uint16 count = 0xABCu;
    check_record(0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_FdCountTx, &count));
    write_byte(ComConf_ComSignal_FdModeTx, 9u);
    check_record(0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    check_record(count, 9u);
    Com_IpduGroupStart(diagnostic, TRUE);
    Com_IpduGroupStop(vehicle);
    check_record(count, 9u);
    Com_IpduGroupStop(diagnostic);
    Com_IpduGroupStart(vehicle, FALSE);
    check_record(count, 9u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    check_record(0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroup(ComConf_ComSignalGroup_FdRecordTx));
    check_record(0u, 0u);
}

/* SWS_Com_00217. The sequence, big-endian code, tag and flags replace
 * the fill byte. Bit 15 is clear even though the pattern has it set. */
static void check_initial_page(void)
{
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_FdPage, &pdu));
    TEST_ASSERT_EQUAL_UINT32(sizeof(bytes), pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x7Fu, bytes[1]);
    TEST_ASSERT_EQUAL_HEX8(0x12u, bytes[2]);
    TEST_ASSERT_EQUAL_HEX8(0x34u, bytes[3]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xFFu, &bytes[4], 36u);
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[40]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xFFu, &bytes[41], 22u);
    TEST_ASSERT_EQUAL_HEX8(0u, bytes[63]);
}

/* SWS_Com_00787, SWS_Com_00222. Array writes own the gaps inside
 * the group. Only an initialized restart restores the fill pattern. */
static void test_page_restart(void)
{
    uint8 input[COM_FD_PAGE_LENGTH];
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };

    check_initial_page();
    (void)memset(input, 0x36, sizeof(input));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, input));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT(0u, trace.attempts);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_FdPage, &pdu));
    TEST_ASSERT_EQUAL_UINT32(sizeof(bytes), pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0x7Fu, bytes[1]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(input, &bytes[2], sizeof(input));

    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    ticks(1u);
    check_initial_page();
    TEST_ASSERT_EQUAL_UINT(0u, trace.attempts);
}

/* PULL-11/17/20. A short pull must not consume the group bit. An
 * independent success during MDT cannot release or lose the next send. */
static void test_page(void)
{
    uint8 input[COM_FD_PAGE_LENGTH] = { 0u };
    uint8 bytes[64];
    uint8 item[4] = { 1u, 2u, 3u, 4u };
    PduInfoType pdu = { bytes, item, 63u };
    (void)memset(bytes, 0x5A, sizeof(bytes));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, input));
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_FdPage, &pdu));
    TEST_ASSERT_EQUAL_UINT(1u, trace.pulls);
    TEST_ASSERT_EQUAL_UINT32(63u, pdu.SduLength);
    TEST_ASSERT_EQUAL_PTR(bytes, pdu.SduDataPtr);
    TEST_ASSERT_EQUAL_PTR(item, pdu.MetaDataPtr);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x5Au, bytes, sizeof(bytes));
    trigger(page);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
    TEST_ASSERT_EQUAL_HEX8(0xFFu, frame.Data[1]);
    trigger(page);
    ticks(1u);
    pdu.SduLength = sizeof(bytes);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_FdPage, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0x7Fu, bytes[1]);
    TEST_ASSERT_EQUAL_UINT8(1u, item[0]);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.attempts);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
}

/* PULL-17/20. A failed write after a successful pull cannot restore the
 * update bit. A standalone pull during MDT leaves the T10 phase intact. */
static void test_pull_phase(void)
{
    uint8 input[COM_FD_PAGE_LENGTH] = { 0u };
    uint8 bytes[64];
    PduInfoType pdu = { bytes, NULL_PTR, sizeof(bytes) };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignalGroupArray(ComConf_ComSignalGroup_FdPageTx, input));
    Com_SwitchIpduTxMode(page, FALSE);
    trigger(page);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.pulls);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    mode(CANIF_ONLINE);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_FdPage, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0x7Fu, bytes[1]);
    ticks(8u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.attempts);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x424u, 64u);
}

/* PULL-17. FdStream consumes its bit at acceptance, before confirmation. */
static void test_transmit_bit(void)
{
    uint8 out[64];
    const uint8 value = 0x43u;
    PduInfoType pdu = { out, NULL_PTR, sizeof(out) };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, &value, 1u));
    trigger(stream);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_TriggerTransmit(CanIfConf_CanIfTxPduCfg_FdStream, &pdu));
    TEST_ASSERT_EQUAL_UINT32(2u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, out[0]);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0xDAu, frame.Data[0]);
}

/* PULL-13/14. Neither a stopped source nor a dispatch veto leaves
 * a hardware request. A veto also bypasses Retry. */
static void test_rejected(void)
{
    const PduInfoType pdu = { NULL_PTR, NULL_PTR, 64u };
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            PduR_ComTransmit(PduRConf_PduRSrcPdu_FdPage, &pdu));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    Com_IpduGroupStart(vehicle, TRUE);
    trigger(command);
    trace.veto = TRUE;
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT(0u, trace.attempts);
    TEST_ASSERT_EQUAL_UINT(0u, trace.pulls);
    trace.veto = FALSE;
    trigger(command);
    expect_frame(0x421u, 8u);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* PULL-18/22. Retry keeps the selected override, but resolves the new
 * payload and persistent item together. Pull edits cannot redirect it. */
static void test_override(void)
{
    const uint8 item[4] = { 0x31u, 1u, 0u, 0u };
    const uint8 once[4] = { 0x52u, 2u, 0u, 0u };
    const uint8 bytes[4] = { 1u, 2u, 3u, 4u };
    mode(CANIF_TX_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(stream, once));
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT(0u, trace.pulls);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx, bytes,
                                            sizeof(bytes), item));
    mode(CANIF_ONLINE);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x452u, 5u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(item, trace.address, sizeof(item));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, &frame.Data[1], sizeof(bytes));
    TEST_ASSERT_EQUAL_HEX8(0xDAu, frame.Data[0]);
    trigger(stream);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x431u, 5u);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, frame.Data[0]);
}

/* PULL-19. The T17 timeout precedes dispatch of the selected stream. */
static void test_latest(void)
{
    const uint8 bytes[8] = { 0xABu };
    trace.update = TRUE;
    trigger(data);
    ticks(17u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    mode(CANIF_ONLINE);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK,
        Com_SendDynSignal(ComConf_ComSignal_FdStreamTx, bytes, sizeof(bytes)));
    trigger(stream);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x439u, 5u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.timeouts);
    TEST_ASSERT_EQUAL_HEX8(0x39u, trace.address[0]);
    TEST_ASSERT_EQUAL_HEX8(4u, frame.Data[4]);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/* PULL-21. Only an independent MIXED cycle can pay the first credit of
 * the event created in its pull. A replaced event pays none. */
static void check_credit(boolean merged)
{
    write_byte(ComConf_ComSignal_CommandState, 2u);
    if (merged) {
        write_byte(ComConf_ComSignal_CommandByte, 0x11u);
    }
    trace.replace = TRUE;
    expect_frame(0x421u, 8u);
    TEST_ASSERT_NOT_EQUAL(0x66u, frame.Data[2]);
    const unsigned remaining = (merged || trace.switchMode) ? 3u : 2u;
    const unsigned cycleAck = trace.switchMode ? 1u : 0u;
    for (unsigned i = 0u; i < remaining; ++i) {
        tx_ack_check(cycleAck, 0u, 0u);
        expect_frame(0x421u, 8u);
        TEST_ASSERT_EQUAL_HEX8(0x66u, frame.Data[2]);
        ticks(1u);
    }
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT(remaining + 1u, trace.attempts);
    TEST_ASSERT_EQUAL_UINT(remaining + 1u, trace.successes);
    tx_ack_check(cycleAck + 1u, 0u, 0u);
}

static void test_cycle(void)
{
    check_credit(FALSE);
}

static void test_event(void)
{
    check_credit(TRUE);
}

/* A cycle from a retired mode cannot count in the new MIXED mode. */
static void test_retired_cycle(void)
{
    trace.switchMode = TRUE;
    check_credit(FALSE);
}

/* PULL-16/22. FdData has no pull hook. Its original deadline ends
 * the retry stream even when CanIf remains offline for all 17 ticks. */
static void test_expiry(void)
{
    mode(CANIF_TX_OFFLINE);
    trigger(data);
    ticks(18u);
    TEST_ASSERT_EQUAL_UINT(17u, trace.attempts);
    TEST_ASSERT_EQUAL_UINT(1u, trace.timeouts);
    mode(CANIF_ONLINE);
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    trigger(data);
    expect_frame(AOSAR_CAN_FD_FLAG | 0x422u, 64u);
    TEST_ASSERT_EQUAL_UINT(0u, trace.pulls);
}

/* PULL-23. Simulated success must not consume the prior hardware handle. */
static void test_completion(void)
{
    trigger(command);
    ticks(1u);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    mode(CANIF_TX_OFFLINE_ACTIVE);
    trigger(command);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.successes);
    TEST_ASSERT_EQUAL_UINT(1u, trace.pulls);
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
    mode(CANIF_TX_OFFLINE);
    const unsigned before = trace.successes;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(before, trace.successes);
    tx_ack_check(before, 0u, 0u);
    mode(CANIF_ONLINE);
    trigger(command);
    ticks(1u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, trace.failures);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    mode(CANIF_ONLINE);
    trigger(command);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STOPPED));
    TEST_ASSERT_EQUAL_UINT(2u, trace.failures);
    tx_ack_check(before, 0u, 0u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
}

/* PULL-06/24. Run each fault in a fresh process so even an uninitialized
 * router is observable. DET checks the exact reporting layer. Without DET
 * only the end-to-end rejection and absence of a pull hook are observable. */
static int reject(const char *layer, const char *fault)
{
    static const Det_HookType hooks[] = { &host_det_print };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    uint8 out[64] = { 0u };
    PduInfoType pdu = { out, NULL_PTR, sizeof(out) };
    const boolean invalid = strcmp(fault, "id") == 0;
    if (strcmp(fault, "uninit") == 0) {
        Det_Init(&config);
        Det_Start();
    } else if (host_comm_prepare(&device, &config) != HOST_COMM_PREPARED) {
        return 1;
    }
    if (strcmp(fault, "uninit") != 0) {
        Com_IpduGroupStart(vehicle, TRUE);
    }
    if (strcmp(fault, "data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
    }
    PduInfoType *arg = (strcmp(fault, "null") == 0) ? NULL_PTR : &pdu;
    Std_ReturnType result;
    if (strcmp(layer, "canif") == 0) {
        result =
            CanIf_TriggerTransmit(invalid ? CanIfConf_CanIfTxPduCfg_BodyNm
                                          : CanIfConf_CanIfTxPduCfg_Command,
                                  arg);
    } else if (strcmp(layer, "lsdur") == 0) {
        result = LSduR_CanIfTriggerTransmit(
            invalid ? (LSDUR_TX_ROUTE_COUNT)
                    : LSduRConf_LSduRPathDestinationPdu_Command,
            arg);
    } else if (strcmp(layer, "pdur") == 0) {
        result = PduR_LSduRTriggerTransmit(
            invalid ? (PDUR_TX_ROUTE_COUNT) : PduRConf_PduRDestPdu_Command,
            arg);
    } else {
        return 1;
    }
    return ((result == E_NOT_OK) && (trace.pulls == 0u)) ? 0 : 1;
}

#else
/* PULL-01. The same scheduler and Tx hook still deliver Command directly
 * when the ECU has no reverse API or pull maps. */
static void test_command(void)
{
    write_byte(ComConf_ComSignal_CommandByte, 0x11u);
    trace.edit = TRUE;
    trigger(command);
    expect_frame(0x421u, 3u);
    TEST_ASSERT_EQUAL_UINT(2u, trace.sends);
    TEST_ASSERT_EQUAL_UINT(0u, trace.pulls);
    TEST_ASSERT_EQUAL_HEX8(0x22u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT(1u, trace.successes);
}
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

int main(int argc, char **argv)
{
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    if (argc == 3) {
        return reject(argv[1], argv[2]);
    }
#else
    (void)argv;
    if (argc == 3) {
        return 77;
    }
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    UNITY_BEGIN();
    RUN_TEST(test_command);
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    RUN_TEST(test_format_limit);
    RUN_TEST(test_fd_lengths);
    RUN_TEST(test_record_restart);
    RUN_TEST(test_page_restart);
    RUN_TEST(test_page);
    RUN_TEST(test_transmit_bit);
    RUN_TEST(test_pull_phase);
    RUN_TEST(test_rejected);
#if (COM_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_override);
    RUN_TEST(test_latest);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    RUN_TEST(test_cycle);
    RUN_TEST(test_event);
    RUN_TEST(test_retired_cycle);
    RUN_TEST(test_expiry);
    RUN_TEST(test_completion);
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    return UNITY_END();
}
