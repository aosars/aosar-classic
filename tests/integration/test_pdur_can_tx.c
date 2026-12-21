/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_pdur_can_tx.c
 * @brief Check direct and pulled PduR writes through the CAN stack.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
#include "Can.h"
#include "Can_Cfg.h"
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "host_det.h"
#include "unity.h"

#ifdef TEST_DEV_ERROR_DETECT
#include "Det.h"
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const PduIdType command = PduRConf_PduRSrcPdu_Command;
/* Direct callers supply Command's full platform-order ID on host-three.
 * The fixed-ID profile ignores these bytes and keeps its own ID. */
static uint8 command_id[4] = { 0x21u, 0x04u, 0u, 0u };
static const PduIdType can_command = CanIfConf_CanIfTxPduCfg_Command;
static unsigned confirmations;
static PduIdType confirmed;
static Std_ReturnType outcome;
static const PduInfoType *resubmit;
static Std_ReturnType submission;

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/* The fake upper layer selects its own length regardless of the
 * requested logical length. No direct route may invoke this callback. */
static unsigned pulls;
static PduLengthType supplied;

Std_ReturnType Com_TriggerTransmit(PduIdType TxPduId, PduInfoType *PduInfoPtr)
{
    ++pulls;
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdStreamTx, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(64u, PduInfoPtr->SduLength);
    TEST_ASSERT_NULL(PduInfoPtr->MetaDataPtr);
    PduInfoPtr->SduDataPtr[0] = 0x57u;
    PduInfoPtr->SduLength = supplied;
    return E_OK;
}
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

/* Observe results at the Com boundary without a transmit scheduler. */
void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    TEST_ASSERT_FALSE(host_comm_teardown());
    if (result == E_NOT_OK) {
        Can_ControllerStateType mode;
        CanIf_PduModeType pdu_mode;

        TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetControllerMode(0u, &mode));
        TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, mode);
        TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(0u, &pdu_mode));
        TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, pdu_mode);
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
        TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                              CanIf_GetTxConfirmationState(0u));
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    }
    ++confirmations;
    confirmed = TxPduId;
    outcome = result;
    if (resubmit != NULL_PTR) {
        submission = PduR_ComTransmit(command, resubmit);
        resubmit = NULL_PTR;
    }
}

void setUp(void)
{
    host_det_clear();
    confirmations = 0u;
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    pulls = 0u;
    supplied = 5u;
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    submission = E_NOT_OK;
    resubmit = NULL_PTR;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, &host_det_config));
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

/* Borrow the complete Command descriptor until return. Each rejected
 * request must add exactly one runtime report and no confirmation. */
static void expect_command_error(const PduInfoType *pdu, uint8 error)
{
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(command, pdu));
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    const host_det_event *event = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANIF_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_HEX8(0x49u, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(error, event->error_id);
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
}

/* Offline takes precedence even when the ID would resolve to 0x800. */
static void test_offline_precedes_id_resolution(void)
{
    uint8 data[3] = { 0u };
    uint8 invalid[4] = { 0u, 0x08u, 0u, 0u };
    const PduInfoType pdu = { data, invalid, 3u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_OFFLINE));
    expect_command_error(&pdu, CANIF_E_STOPPED);
}

#if (CANIF_META_DATA_SUPPORT) == STD_ON
/* A second request with the same arbitration ID and a different FD flag
 * cannot overwrite the pending frame or change its callback handle. */
static void test_extended_command(void)
{
    uint8 bytes[] = { 0x71u, 0x82u, 0x93u };
    uint8 item[] = { 0xFFu, 0xFFu, 0xFFu, 0x9Fu };
    const PduInfoType pdu = { bytes, item, sizeof(bytes) };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(command, &pdu));
    item[3] = 0xDFu;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x9FFFFFFFu, frame.CanId);
    TEST_ASSERT_EQUAL_UINT16(can_command, frame.SwPduHandle);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_Command, confirmed);
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);

    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(command, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0xDFFFFFFFu, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, frame.Data, sizeof(bytes));
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
}

/* Command has a three-byte limit. Nine bytes exceed the Classical CAN
 * limit but fit FD. An unsupported ID must not hide either diagnostic. */
static void test_length_errors_with_unsupported_id(void)
{
    uint8 data[65] = { 0u };
    uint8 item[4] = { 0u, 0x08u, 0u, 0u };
    PduInfoType pdu = { data, item, 9u };
    expect_command_error(&pdu, CANIF_E_DATA_LENGTH_MISMATCH);
    item[3] = 0x40u;
    expect_command_error(&pdu, CANIF_E_TXPDU_LENGTH_EXCEEDED);
    pdu.SduLength = 65u;
    expect_command_error(&pdu, CANIF_E_DATA_LENGTH_MISMATCH);
    item[3] = 0xA0u; /* Reserved bit 29 remains invalid with IDE set. */
    pdu.SduLength = 0u;
    expect_command_error(&pdu, CANIF_E_DATA_LENGTH_MISMATCH);

    /* A valid length must not produce a spurious length diagnostic. */
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
    pdu.SduLength = 3u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
}
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

static void test_completion_releases_handle_before_callback(void)
{
    uint8 data[] = { 0xA5u, 0x3Cu, 0x7Eu };
    const PduInfoType pdu = { data, command_id, 3u };
    const PduInfoType other = { data, NULL_PTR, 2u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(command, &pdu));
    data[0] = 0x11u;
    /* The second handle shares the HTH. A busy write owns no callback. */
#ifdef PduRConf_PduRSrcPdu_FdData
    const PduIdType second = PduRConf_PduRSrcPdu_FdData;
    const PduIdType can_second = CanIfConf_CanIfTxPduCfg_FdData;
#else
    const PduIdType second = PduRConf_PduRSrcPdu_Limit;
    const PduIdType can_second = CanIfConf_CanIfTxPduCfg_Limit;
#endif /* defined(PduRConf_PduRSrcPdu_FdData) */

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(second, &other));
    CanIf_TxConfirmation(can_second);
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    resubmit = &pdu;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, submission);
    TEST_ASSERT_EQUAL_UINT16(can_command, frame.SwPduHandle);
#ifdef PduRConf_PduRSrcPdu_FdData
    TEST_ASSERT_EQUAL_HEX32(0x421u, frame.CanId);
#else
    TEST_ASSERT_EQUAL_HEX32(0x321u, frame.CanId);
#endif /* defined(PduRConf_PduRSrcPdu_FdData) */
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_Command, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[0]);
    CanIf_TxConfirmation(can_command);
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
}

static void test_bus_off_fails_once_and_recovery_requires_online(void)
{
#ifdef PduRConf_PduRSrcPdu_FdData
    const PduIdType source = PduRConf_PduRSrcPdu_FdData;
    const PduIdType can_handle = CanIfConf_CanIfTxPduCfg_FdData;
    const PduIdType ipdu = ComConf_ComIPdu_FdData;
    uint8 data[64] = { 0x12u };
#else
    const PduIdType source = command;
    const PduIdType can_handle = can_command;
    const PduIdType ipdu = ComConf_ComIPdu_Command;
    uint8 data[3] = { 0x12u };
#endif /* defined(PduRConf_PduRSrcPdu_FdData) */
    const PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    /* The confirmation hook resubmits Command, even for an FD failure. */
    const PduInfoType retry = { data, command_id, 1u };
    Aosar_HostCanFrameType frame;

    /* Establish history before canceling a second write of the same PDU. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(source, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(source, &pdu));
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_INT(CANIF_TX_RX_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
    TEST_ASSERT_EQUAL_INT(CANIF_TX_RX_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    submission = E_OK;
    resubmit = &retry;
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(ipdu, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, outcome);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, submission);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(source, &pdu));
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(source, &pdu));

    /* Offline suppression must not mask a stale confirmation. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    CanIf_TxConfirmation(can_handle);
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    data[sizeof(data) - 1u] = 0x34u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(source, &pdu));
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(sizeof(data), frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT16(can_handle, frame.SwPduHandle);
    TEST_ASSERT_EQUAL_UINT16(ipdu, confirmed);
    TEST_ASSERT_EQUAL_UINT(3u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

    /* A requested stop has the same cleanup but no bus-off event. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(source, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STOPPED));
    TEST_ASSERT_EQUAL_UINT(4u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, outcome);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

static void test_tx_offline_consumes_completion_without_forwarding(void)
{
    uint8 data = 0x12u;
    const PduInfoType pdu = { &data, command_id, 1u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(command, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
}

#ifdef PduRConf_PduRSrcPdu_FdData
static void test_fd_format_is_selected_by_configuration(void)
{
    const PduIdType fd = PduRConf_PduRSrcPdu_FdData;
    uint8 data[65] = { 0xA5u, [8] = 0x3Cu, [63] = 0x7Eu };
    PduInfoType pdu = { data, NULL_PTR, 65u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(fd, &pdu));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    pdu.SduLength = 64u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_UINT16(CanIfConf_CanIfTxPduCfg_FdData, frame.SwPduHandle);
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x422u, frame.CanId);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, 64u);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdData, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

#if ((CANIF_META_DATA_SUPPORT) == STD_ON) && \
    ((CANIF_DEV_ERROR_DETECT) == STD_OFF)
    /* A valid length isolates rejection of a missing CAN_ID_32 item. */
    pdu.SduLength = 3u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(command, &pdu));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
#endif /* CAN_ID_32 without development stops */
    pdu.SduLength = 9u;
    pdu.MetaDataPtr = command_id;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(command, &pdu));
    pdu.MetaDataPtr = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(12u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x3Cu, frame.Data[8]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);

    pdu.SduLength = 3u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(AOSAR_CAN_FD_FLAG | 0x422u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(3u, confirmations);
}
#endif /* defined(PduRConf_PduRSrcPdu_FdData) */

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/* PULL-02, 08, 12. A busy HTH cannot start a pull. A bad result cannot
 * be narrowed into a legal length or reserve a confirmation. */
static void test_shared_mailbox(void)
{
    uint8 bytes[3] = { 0u };
    const PduInfoType direct = { bytes, command_id, sizeof(bytes) };
    const PduInfoType pull = { NULL_PTR, command_id, 5u };
    const PduIdType id = PduRConf_PduRSrcPdu_FdStream;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(command, &direct));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(id, &pull));
    TEST_ASSERT_EQUAL_UINT(0u, pulls);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_Command, confirmed);
    /* Even the pull-enabled route preserves a supplied SDU. */
    bytes[0] = 0xA6u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(id, &direct));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0xA6u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT(0u, pulls);
    /* Zero is rejected by host policy without a length diagnostic. */
    supplied = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(id, &pull));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT(1u, pulls);
#if (CAN_DEV_ERROR_DETECT) == STD_OFF
    /* A late length must be checked before narrowing 257 to one byte.
     * Nine bytes fit the mailbox but not a Classical CAN frame. */
    const Can_PduType classic = { CanIfConf_CanIfTxPduCfg_FdStream, 5u, 0x321u,
                                  NULL_PTR };
    supplied = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &classic));
    supplied = 257u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(id, &pull));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT(3u, pulls);
#endif /* (CAN_DEV_ERROR_DETECT) == STD_OFF */
    const unsigned before = pulls;
    supplied = 5u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(id, &pull));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(before + 1u, pulls);
    TEST_ASSERT_EQUAL_UINT8(5u, frame.Length);
    TEST_ASSERT_NOT_EQUAL(0u, frame.CanId & AOSAR_CAN_FD_FLAG);
    TEST_ASSERT_EQUAL_HEX8(0x57u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdStreamTx, confirmed);
    TEST_ASSERT_EQUAL_UINT(3u, confirmations);
    supplied = 6u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComTransmit(id, &pull));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(6u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(4u, confirmations);
}
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

int main(int argc, char **argv)
{
#if defined(TEST_DEV_ERROR_DETECT) && \
    ((CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON)
    if (argc == 2) {
        /* The stub reports a new byte count without writing past capacity.
         * Both initial lengths are legal. Only the pull result is invalid. */
        static const Det_HookType hooks[] = { &host_det_print };
        const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        const boolean fd = strcmp(argv[1], "fd") == 0;
        const Can_PduType request = { CanIfConf_CanIfTxPduCfg_FdStream, 5u,
                                      fd ? AOSAR_CAN_FD_FLAG : 0u, NULL_PTR };
        if ((host_comm_prepare(&device, &config) != HOST_COMM_PREPARED) ||
            !host_comm_start()) {
            return 1;
        }
        supplied = fd ? 257u : 9u;
        (void)Can_Write(CANIF_HTH, &request);
        return 1;
    }
#else
    (void)argv;
    if (argc == 2) {
        return 77;
    }
#endif /* Driver diagnostics with routed pulls */
    UNITY_BEGIN();
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    RUN_TEST(test_shared_mailbox);
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    RUN_TEST(test_offline_precedes_id_resolution);
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_extended_command);
    RUN_TEST(test_length_errors_with_unsupported_id);
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    RUN_TEST(test_completion_releases_handle_before_callback);
    RUN_TEST(test_bus_off_fails_once_and_recovery_requires_online);
    RUN_TEST(test_tx_offline_consumes_completion_without_forwarding);
#ifdef PduRConf_PduRSrcPdu_FdData
    RUN_TEST(test_fd_format_is_selected_by_configuration);
#endif /* defined(PduRConf_PduRSrcPdu_FdData) */
    return UNITY_END();
}
