/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_lsdur_canif_tx.c
 * @brief Exercise LSduR and CanIf through the serial driver to PduR.
 */

#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_PduR.h"
#include "PduR_Cfg.h"
#include "PduR_LSduR.h"
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT,
                                  CAN_CS_UNINIT };
static const PduIdType command = LSduRConf_LSduRPathSourcePdu_Command;
static const PduIdType can_command = CanIfConf_CanIfTxPduCfg_Command;
static unsigned confirmations;
static PduIdType confirmed;
static Std_ReturnType outcome;
static const PduInfoType *resubmit;
static Std_ReturnType submission;

/* Observe the PduR boundary without implementing its routing logic. */
void PduR_LSduRTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    ++confirmations;
    confirmed = TxPduId;
    outcome = result;
    if (resubmit != NULL_PTR) {
        submission = LSduR_PduRTransmit(command, resubmit);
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

    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(command, &pdu));
    data[0] = 0x11u;
    /* The second handle shares the HTH. A busy write owns no callback. */
#ifdef LSduRConf_LSduRPathSourcePdu_FdData
    const PduIdType second = LSduRConf_LSduRPathSourcePdu_FdData;
    const PduIdType can_second = CanIfConf_CanIfTxPduCfg_FdData;
#else
    const PduIdType second = LSduRConf_LSduRPathSourcePdu_Limit;
    const PduIdType can_second = CanIfConf_CanIfTxPduCfg_Limit;
#endif /* defined(LSduRConf_LSduRPathSourcePdu_FdData) */

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(second, &other));
    CanIf_TxConfirmation(can_second);
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    resubmit = &pdu;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_OK, submission);
    TEST_ASSERT_EQUAL_UINT16(can_command, frame.SwPduHandle);
#ifdef LSduRConf_LSduRPathSourcePdu_FdData
    TEST_ASSERT_EQUAL_HEX32(0x421u, frame.CanId);
#else
    TEST_ASSERT_EQUAL_HEX32(0x321u, frame.CanId);
#endif /* defined(LSduRConf_LSduRPathSourcePdu_FdData) */
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRDestPdu_Command, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x11u, frame.Data[0]);
    CanIf_TxConfirmation(can_command);
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
}

static void test_bus_off_fails_once_and_recovery_requires_online(void)
{
    uint8 data = 0x12u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(command, &pdu));
    submission = E_OK;
    resubmit = &pdu;
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRDestPdu_Command, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, outcome);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, submission);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(command, &pdu));
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    CanIf_TxConfirmation(can_command);
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(command, &pdu));

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(command, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);
}

static void test_tx_offline_consumes_completion_without_forwarding(void)
{
    uint8 data = 0x12u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(command, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
}

#ifdef LSduRConf_LSduRPathSourcePdu_FdData
static void test_fd_format_is_selected_by_configuration(void)
{
    const PduIdType fd = LSduRConf_LSduRPathSourcePdu_FdData;
    uint8 data[65] = { 0xA5u, [8] = 0x3Cu, [63] = 0x7Eu };
    PduInfoType pdu = { data, NULL_PTR, 65u };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(fd, &pdu));
    pdu.SduLength = 64u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, 64u);
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRDestPdu_FdData, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, outcome);

    pdu.SduLength = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(command, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(12u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x3Cu, frame.Data[8]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[9]);

    pdu.SduLength = 3u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x40000422u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(3u, confirmations);

    TEST_ASSERT_EQUAL_UINT8(E_OK, LSduR_PduRTransmit(fd, &pdu));
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_UINT(4u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRDestPdu_FdData, confirmed);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, outcome);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}
#endif /* defined(LSduRConf_LSduRPathSourcePdu_FdData) */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_completion_releases_handle_before_callback);
    RUN_TEST(test_bus_off_fails_once_and_recovery_requires_online);
    RUN_TEST(test_tx_offline_consumes_completion_without_forwarding);
#ifdef LSduRConf_LSduRPathSourcePdu_FdData
    RUN_TEST(test_fd_format_is_selected_by_configuration);
#endif /* defined(LSduRConf_LSduRPathSourcePdu_FdData) */
    return UNITY_END();
}
