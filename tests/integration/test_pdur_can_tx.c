/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_pdur_can_tx.c
 * @brief Exercise the direct PduR path through LSduR, CanIf and the driver.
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
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const PduIdType command = PduRConf_PduRSrcPdu_Command;
static const PduIdType can_command = CanIfConf_CanIfTxPduCfg_Command;
static unsigned confirmations;
static PduIdType confirmed;
static Std_ReturnType outcome;
static const PduInfoType *resubmit;
static Std_ReturnType submission;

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
    const PduInfoType retry = { data, NULL_PTR, 1u };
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
    const PduInfoType pdu = { &data, NULL_PTR, 1u };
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

    pdu.SduLength = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComTransmit(command, &pdu));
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_completion_releases_handle_before_callback);
    RUN_TEST(test_bus_off_fails_once_and_recovery_requires_online);
    RUN_TEST(test_tx_offline_consumes_completion_without_forwarding);
#ifdef PduRConf_PduRSrcPdu_FdData
    RUN_TEST(test_fd_format_is_selected_by_configuration);
#endif /* defined(PduRConf_PduRSrcPdu_FdData) */
    return UNITY_END();
}
