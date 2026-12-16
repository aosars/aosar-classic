/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_canif_tx.c
 * @brief Exercise CanIf through the serial driver up to the LSduR boundary.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "LSduR_CanIf.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT,
                                  CAN_CS_UNINIT };
static const PduIdType command = CanIfConf_CanIfTxPduCfg_Command;
static unsigned confirmations;
static PduIdType confirmed;
static Std_ReturnType outcome;
static const PduInfoType *resubmit;
static Std_ReturnType submission;

void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    ++confirmations;
    confirmed = TxPduId;
    outcome = result;
    if (resubmit != NULL_PTR) {
        submission = CanIf_Transmit(command, resubmit);
        resubmit = NULL_PTR;
    }
}

void setUp(void)
{
    confirmations = 0u;
    submission = E_NOT_OK;
    resubmit = NULL_PTR;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
}

static void test_completion_releases_handle_before_callback(void)
{
    uint8 data[] = { 0xA5u, 0x3Cu, 0x7Eu };
    const PduInfoType pdu = { data, NULL_PTR, 3u };
    const PduInfoType other = { data, NULL_PTR, 2u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(command, &pdu));
    data[0] = 0x11u;
    /* The second handle shares the HTH. A busy write owns no callback. */
    const PduIdType second = command == 0u ? 1u : 0u;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(second, &other));
    CanIf_TxConfirmation(second);
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    resubmit = &pdu;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, submission);
    TEST_ASSERT_EQUAL_UINT16(command, frame.SwPduHandle);
#ifdef CanIfConf_CanIfTxPduCfg_FdData
    TEST_ASSERT_EQUAL_HEX32(0x421u, frame.CanId);
#else
    TEST_ASSERT_EQUAL_HEX32(0x321u, frame.CanId);
#endif /* defined(CanIfConf_CanIfTxPduCfg_FdData) */
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(LSduRConf_LSduRPathDestinationPdu_Command,
                             confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[0]);
    CanIf_TxConfirmation(command);
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
}

static void test_bus_off_fails_once_and_recovery_requires_online(void)
{
    uint8 data = 0x12u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(command, &pdu));
    submission = E_OK;
    resubmit = &pdu;
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(LSduRConf_LSduRPathDestinationPdu_Command,
                             confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, outcome);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, submission);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(command, &pdu));
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    CanIf_TxConfirmation(command);
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(command, &pdu));

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(command, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);
}

static void test_tx_offline_consumes_completion_without_forwarding(void)
{
    uint8 data = 0x12u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(command, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
}

#ifdef CanIfConf_CanIfTxPduCfg_FdData
static void test_fd_format_is_selected_by_configuration(void)
{
    const PduIdType fd = CanIfConf_CanIfTxPduCfg_FdData;
    uint8 data[65] = { 0xA5u, [8] = 0x3Cu, [63] = 0x7Eu };
    PduInfoType pdu = { data, NULL_PTR, 65u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(fd, &pdu));
    pdu.SduLength = 64u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, 64u);
    TEST_ASSERT_EQUAL_UINT16(LSduRConf_LSduRPathDestinationPdu_FdData,
                             confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

    pdu.SduLength = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(12u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x3Cu, frame.Data[8]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);

    pdu.SduLength = 3u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x40000422u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(3u, confirmations);
}
#endif /* defined(CanIfConf_CanIfTxPduCfg_FdData) */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_completion_releases_handle_before_callback);
    RUN_TEST(test_bus_off_fails_once_and_recovery_requires_online);
    RUN_TEST(test_tx_offline_consumes_completion_without_forwarding);
#ifdef CanIfConf_CanIfTxPduCfg_FdData
    RUN_TEST(test_fd_format_is_selected_by_configuration);
#endif /* defined(CanIfConf_CanIfTxPduCfg_FdData) */
    return UNITY_END();
}
