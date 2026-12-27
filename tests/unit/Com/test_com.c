/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com.c
 * @brief Check immediate signal copies and rejected access through Com.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "com_fixture.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stddef.h>
#ifdef TEST_DEV_ERROR_DETECT
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

/* A complete test object exercises invalid set selection without casting
 * between unrelated pointer types. The pre-compile profile accepts only null. */
struct Com_ConfigType
{
    uint8 selector; /**< Unsupported configuration set. */
};

static unsigned attempts;
static boolean trigger_during_write;
static uint8 submitted_byte;
static unsigned limit_attempts;

/* Reject every attempt. A reentrant update must not touch the snapshot. */
Std_ReturnType PduR_ComTransmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (TxPduId == PduRConf_PduRSrcPdu_Limit) {
        ++limit_attempts;
        TEST_ASSERT_EQUAL_UINT32(2u, PduInfoPtr->SduLength);
        TEST_ASSERT_EQUAL_HEX8(0x12u, PduInfoPtr->SduDataPtr[0]);
        TEST_ASSERT_EQUAL_HEX8(0x34u, PduInfoPtr->SduDataPtr[1]);
        return E_NOT_OK;
    }
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRSrcPdu_Command, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(3u, PduInfoPtr->SduLength);
    TEST_ASSERT_NULL(PduInfoPtr->MetaDataPtr);
    ++attempts;
    if (trigger_during_write) {
        const uint8 next = 0x22u;
        const uint16 limit = 0x1234u;

        trigger_during_write = FALSE;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &limit));
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &next));
    }
    submitted_byte = PduInfoPtr->SduDataPtr[2];
    return E_NOT_OK;
}

void setUp(void)
{
    attempts = 0u;
    limit_attempts = 0u;
    trigger_during_write = FALSE;
    Com_Init(NULL_PTR);
}

void tearDown(void)
{
    end_com_case(__LINE__);
}

static void test_immediate_copy_and_independent_reads(void)
{
    uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    CHECK_COM_SIGNALS(0u, 0u);

    const size_t before = host_schm_entry_count();
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT32(before + 1u, host_schm_entry_count());
    data[0] = 0xF0u;
    data[1] = 0x3Cu;
    CHECK_COM_SIGNALS(0x5Au, 0u);

    pdu.SduLength = 2u;
    Com_RxIndication(1u, &pdu);
    data[1] = 0u;
    CHECK_COM_SIGNALS(0x5Au, 0x3Cu);

    TEST_ASSERT_EQUAL_INT(COM_INIT, Com_GetStatus());
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(COM_UNINIT, Com_GetStatus());
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_INT(COM_INIT, Com_GetStatus());
    CHECK_COM_SIGNALS(0u, 0u);
}

static void test_incomplete_signal_preserves_last_value(void)
{
    uint8 data[] = { 0x11u, 0x3Cu };
    PduInfoType pdu = { data, NULL_PTR, 2u };

    Com_RxIndication(1u, &pdu);
    const size_t before = host_schm_entry_count();
    data[1] = 0xA5u;
    pdu.SduLength = 1u;
    Com_RxIndication(1u, &pdu);
    pdu.SduLength = 0u;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    CHECK_COM_SIGNALS(0u, 0x3Cu);

    pdu.SduLength = 2u;
    Com_RxIndication(1u, &pdu);
    CHECK_COM_SIGNALS(0u, 0xA5u);
}

static void test_direct_snapshot_survives_new_trigger_without_retry(void)
{
    const uint8 superseded = 0xFFu;
    const uint8 first = 0x11u;

    /* Count at PduR so a busy mailbox cannot hide extra submissions. */
    trigger_during_write = TRUE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &superseded));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &first));
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, attempts);
    TEST_ASSERT_EQUAL_HEX8(first, submitted_byte);
    TEST_ASSERT_EQUAL_UINT(0u, limit_attempts);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, attempts);
    TEST_ASSERT_EQUAL_HEX8(0x22u, submitted_byte);
    TEST_ASSERT_EQUAL_UINT(1u, limit_attempts);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, attempts);
    TEST_ASSERT_EQUAL_UINT(1u, limit_attempts);
}

static void test_uninitialized_tick_and_restart_drop_old_requests(void)
{
    const uint8 data = 1u;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &data));
    Com_DeInit();
    const size_t before = host_schm_entry_count();

    Com_MainFunctionRx_Host();
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_INT(COM_UNINIT, Com_GetStatus());
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
    Com_Init(NULL_PTR);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
}

/* The default host has no I-PDU or signal groups, so even ID 0 is invalid.
 * Until Com_Init, COM_E_UNINIT takes precedence over COM_E_PARAM. */
#ifdef TEST_DEV_ERROR_DETECT
static int run_stop_case(const char *mode)
{
    static const Det_HookType hooks[] = { observe_stop };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    uint8 value = 0u;
    PduInfoType pdu = { &value, NULL_PTR, 1u };

    Det_Init(&config);
    Det_Start();

    if (strcmp(mode, "init-set") == 0) {
        static const Com_ConfigType other = { 1u };
        Com_Init(&other);
        return 1;
    }
    if (strcmp(mode, "deinit-uninit") == 0) {
        Com_DeInit();
        return 1;
    }
    if (strcmp(mode, "uninit") == 0) {
        Com_RxIndication(2u, NULL_PTR);
        return 1;
    }
    if (strcmp(mode, "dm-uninit") == 0) {
        Com_EnableReceptionDM(0u);
        return 1;
    }
    if (strcmp(mode, "group-uninit") == 0) {
        Com_IpduGroupStart(0u, TRUE);
        return 1;
    }
    if (strcmp(mode, "rx-group-uninit") == 0) {
        (void)Com_ReceiveSignalGroup(0u);
        return 1;
    }
    if (strcmp(mode, "tx-group-uninit") == 0) {
        (void)Com_SendSignalGroup(0u);
        return 1;
    }
    if (strcmp(mode, "tx-uninit") == 0) {
        (void)Com_SendSignal(ComConf_ComSignal_CommandByte, &value);
        return 1;
    }
    if (strcmp(mode, "inv-uninit") == 0) {
        (void)Com_InvalidateSignal(ComConf_ComSignal_CommandByte);
        return 1;
    }
    if (strcmp(mode, "send-uninit") == 0) {
        (void)Com_TriggerIPDUSend(0u);
        return 1;
    }
    if (strcmp(mode, "pull-uninit") == 0) {
        (void)Com_TriggerTransmit(0u, &pdu);
        return 1;
    }
    if (strcmp(mode, "confirm-uninit") == 0) {
        Com_TxConfirmation(0u, E_OK);
        return 1;
    }
    Com_Init(NULL_PTR);
    if (strcmp(mode, "dm-id") == 0) {
        Com_DisableReceptionDM(0u);
    } else if (strcmp(mode, "group-id") == 0) {
        Com_IpduGroupStop(0u);
    } else if (strcmp(mode, "rx-group-id") == 0) {
        (void)Com_ReceiveSignalGroup(0u);
    } else if (strcmp(mode, "tx-group-id") == 0) {
        (void)Com_InvalidateSignalGroup(0u);
    } else if (strcmp(mode, "tx-signal") == 0) {
        (void)Com_SendSignal(ComConf_ComSignal_StatusByte, &value);
    } else if (strcmp(mode, "tx-data") == 0) {
        (void)Com_SendSignal(ComConf_ComSignal_CommandByte, NULL_PTR);
    } else if (strcmp(mode, "tx-width") == 0) {
        value = 16u;
        (void)Com_SendSignal(ComConf_ComSignal_CommandState, &value);
    } else if (strcmp(mode, "inv-id") == 0) {
        (void)Com_InvalidateSignal(ComConf_ComSignal_StatusByte);
    } else if (strcmp(mode, "send-id") == 0) {
        (void)Com_TriggerIPDUSend(COM_TX_IPDU_COUNT);
    } else if (strcmp(mode, "pull-id") == 0) {
        (void)Com_TriggerTransmit(COM_TX_IPDU_COUNT, &pdu);
    } else if (strcmp(mode, "pull-data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        (void)Com_TriggerTransmit(0u, &pdu);
    } else if (strcmp(mode, "confirm-id") == 0) {
        Com_TxConfirmation(COM_TX_IPDU_COUNT, E_OK);
    } else if (strcmp(mode, "pdu") == 0) {
        Com_RxIndication(2u, &pdu);
    } else if (strcmp(mode, "payload") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        Com_RxIndication(0u, &pdu);
    } else if (strcmp(mode, "signal") == 0) {
        (void)Com_ReceiveSignal(2u, &value);
    } else if (strcmp(mode, "output") == 0) {
        (void)Com_ReceiveSignal(0u, NULL_PTR);
    } else if (strcmp(mode, "deinit") == 0) {
        Com_DeInit();
        (void)Com_ReceiveSignal(0u, &value);
    }
    return 1;
}
#else
/* DIAG-01. Rejection leaves services unavailable until a valid restart. */
static void test_invalid_set(void)
{
    static const Com_ConfigType other = { 1u };
    Com_DeInit();
    Com_Init(&other);
    TEST_ASSERT_EQUAL_INT(COM_UNINIT, Com_GetStatus());
    Com_DeInit();
    Com_MainFunctionRx_Host();
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_INT(COM_INIT, Com_GetStatus());
    CHECK_COM_SIGNALS(0u, 0u);
}

/* The caller checks that the SchM entry count stays unchanged across these
 * rejected calls, proving that none entered a Com exclusive area. */
static void check_unavailable_groups(void)
{
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroup(0u));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE, Com_SendSignalGroup(0u));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_InvalidateSignalGroup(0u));
}

static void test_invalid_access_preserves_storage_and_output(void)
{
    uint8 value = 0x5Au;
    PduInfoType pdu = { &value, NULL_PTR, 1u };

    Com_RxIndication(0u, &pdu);
    size_t before = host_schm_entry_count();
    Com_IpduGroupStart(0u, TRUE);
    Com_IpduGroupStop(0u);
    Com_EnableReceptionDM(0u);
    Com_DisableReceptionDM(0u);
    check_unavailable_groups();
    value = 0xA5u;
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_StatusByte, &value));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal((COM_RX_SIGNAL_COUNT) + (COM_TX_SIGNAL_COUNT), &value));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_CommandByte, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_CommandState, &value));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_InvalidateSignal(ComConf_ComSignal_StatusByte));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_InvalidateSignal((COM_RX_SIGNAL_COUNT) + (COM_TX_SIGNAL_COUNT)));
    /* TRG-01. An invalid Tx handle must leave the scheduler untouched. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerIPDUSend(COM_TX_IPDU_COUNT));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Com_TriggerTransmit(COM_TX_IPDU_COUNT, &pdu));
    Com_TxConfirmation(COM_TX_IPDU_COUNT, E_NOT_OK);
    Com_RxIndication(2u, &pdu);
    Com_RxIndication(0u, NULL_PTR);
    pdu.SduDataPtr = NULL_PTR;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(2u, &value));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(0u, NULL_PTR));
    TEST_ASSERT_EQUAL_HEX8(0xA5u, value);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    CHECK_COM_SIGNALS(0x5Au, 0u);

    Com_DeInit();
    before = host_schm_entry_count();
    Com_IpduGroupStart(0u, FALSE);
    Com_IpduGroupStop(0u);
    Com_EnableReceptionDM(0u);
    Com_DisableReceptionDM(0u);
    check_unavailable_groups();
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_InvalidateSignal(ComConf_ComSignal_CommandByte));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerIPDUSend(0u));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(0u, &pdu));
    Com_TxConfirmation(0u, E_OK);
    pdu.SduDataPtr = &value;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX8(0xA5u, value);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    Com_Init(NULL_PTR);
}
#endif /* defined(TEST_DEV_ERROR_DETECT) */

int main(int argc, char **argv)
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        return run_stop_case(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    Det_Init(&host_det_config);
    Det_Start();
    /* Before the first initialization neither task may enter SchM. */
    Com_MainFunctionRx_Host();
    Com_MainFunctionTx_Host();
    if ((Com_GetStatus() != COM_UNINIT) || (attempts != 0u) ||
        (host_schm_entry_count() != 0u) || (host_det_count() != 0u)) {
        return 1;
    }

    UNITY_BEGIN();
    RUN_TEST(test_immediate_copy_and_independent_reads);
    RUN_TEST(test_incomplete_signal_preserves_last_value);
    RUN_TEST(test_direct_snapshot_survives_new_trigger_without_retry);
    RUN_TEST(test_uninitialized_tick_and_restart_drop_old_requests);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_set);
    RUN_TEST(test_invalid_access_preserves_storage_and_output);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
