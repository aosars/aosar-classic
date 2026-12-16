/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_canif_com.c
 * @brief Check filtering and signal reads through the four linked modules.
 */

#include "Can.h"
#include "CanIf.h"
#include "CanSM.h"
#ifdef TEST_DEV_ERROR_DETECT
#include "CanSM_Cfg.h"
#include "Rte_ComM_Type.h"
#endif /* defined(TEST_DEV_ERROR_DETECT) */
#include "CanSM_CanIf.h"
#include "LSduR.h"
#include "PduR.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "com_fixture.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stddef.h>
#include <string.h>

/* A public dependency must not silently raise the caller's C standard. */
#if !defined(_MSC_VER) && __STDC_VERSION__ != 199901L
#error "Compile the interface consumer in C99 mode"
#endif /* !defined(_MSC_VER) && __STDC_VERSION__ != 199901L */

void setUp(void)
{
    Com_Init(NULL_PTR);
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STOPPED));
    CanIf_DeInit();
    Can_DeInit();
    end_com_case(__LINE__);
}

static void test_both_ids_update_independent_signals(void)
{
    Can_HwType mailbox = { 0x123u, 0u, 0u };
    uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u, 4u, 5u, 6u, 7u };
    PduInfoType pdu = { data, NULL_PTR, 4u };

    CanIf_RxIndication(&mailbox, &pdu);
    CHECK_COM_SIGNALS(0x5Au, 0u);

    mailbox.CanId = 0x456u;
    data[0] = 0xF0u;
    data[1] = 0x3Cu;
    pdu.SduLength = 2u;
    CanIf_RxIndication(&mailbox, &pdu);
    CHECK_COM_SIGNALS(0x5Au, 0x3Cu);

    mailbox.CanId = 0x123u;
    data[0] = 0xA5u;
    data[1] = 1u;
    data[2] = 2u;
    data[3] = 3u;
    pdu.SduLength = sizeof(data);
    CanIf_RxIndication(&mailbox, &pdu);
    memset(data, 0, sizeof(data));
    CHECK_COM_SIGNALS(0xA5u, 0x3Cu);
}

static void check_rejection(const Can_HwType *mailbox, const PduInfoType *pdu)
{
    const size_t before = host_schm_entry_count();

    CanIf_RxIndication(mailbox, pdu);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    CHECK_COM_SIGNALS(0x5Au, 0u);
}

static void test_rejected_frames_preserve_last_value(void)
{
    Can_HwType mailbox = { 0x123u, 0u, 0u };
    uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    CanIf_RxIndication(&mailbox, &pdu);

    data[0] = 0u;
    pdu.SduLength = 3u;
    check_rejection(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    const host_det_event *event = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(60u, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(0x14u, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(61u, event->error_id);
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();

    pdu.SduLength = sizeof(data);
    mailbox.CanId = 0x321u;
    check_rejection(&mailbox, &pdu);
    mailbox.CanId = 0x123u;
    mailbox.Hoh = 1u;
    check_rejection(&mailbox, &pdu);

    mailbox.Hoh = 0u;
    data[0] = 0xA5u;
    CanIf_RxIndication(&mailbox, &pdu);
    CHECK_COM_SIGNALS(0xA5u, 0u);
}

int main(int argc, char **argv)
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        static const Det_HookType hooks[] = { observe_stop };
        const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "timeout-uninit") == 0) {
            CanSM_TxTimeoutException(CANSM_NETWORK_HANDLE);
        } else if (strcmp(argv[1], "timeout-network") == 0) {
            CanSM_Init(NULL_PTR);
            CanSM_TxTimeoutException(1u);
        } else if (strcmp(argv[1], "wake-uninit") == 0) {
            (void)CanSM_StartWakeupSource(CANSM_NETWORK_HANDLE);
        } else if (strcmp(argv[1], "stop-uninit") == 0) {
            (void)CanSM_StopWakeupSource(CANSM_NETWORK_HANDLE);
        } else if (strcmp(argv[1], "wake-network") == 0) {
            CanSM_Init(NULL_PTR);
            (void)CanSM_StartWakeupSource(1u);
        } else if (strcmp(argv[1], "stop-network") == 0) {
            CanSM_Init(NULL_PTR);
            (void)CanSM_StopWakeupSource(1u);
        } else if (strcmp(argv[1], "early-deinit") == 0) {
            CanSM_Init(NULL_PTR);
            CanSM_DeInit();
        } else if (strcmp(argv[1], "bad-network") == 0) {
            CanSM_Init(NULL_PTR);
            (void)CanSM_RequestComMode(1u, COMM_FULL_COMMUNICATION);
        } else if (strcmp(argv[1], "bad-output") == 0) {
            CanSM_Init(NULL_PTR);
            (void)CanSM_GetCurrentComMode(CANSM_NETWORK_HANDLE, NULL_PTR);
        } else if (strcmp(argv[1], "uninit") == 0) {
            CanIf_Init(NULL_PTR);
            CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
        } else if (strcmp(argv[1], "bus-off") == 0) {
            CanIf_Init(NULL_PTR);
            CanIf_ControllerBusOff(0u);
        } else if (strcmp(argv[1], "controller") == 0) {
            CanSM_Init(NULL_PTR);
            CanSM_ControllerModeIndication(1u, CAN_CS_STARTED);
        }
        return 1;
    }
#else
    (void)argc;
    (void)argv;
    CanSM_ControllerModeIndication(0u, CAN_CS_STARTED);
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    Det_Init(&host_det_config);
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
#ifndef TEST_DEV_ERROR_DETECT
    CanSM_ControllerModeIndication(1u, CAN_CS_STARTED);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */

    UNITY_BEGIN();
    RUN_TEST(test_both_ids_update_independent_signals);
    RUN_TEST(test_rejected_frames_preserve_last_value);
    return UNITY_END();
}
