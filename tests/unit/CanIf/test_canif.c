/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_canif.c
 * @brief Check CanIf filtering and mode changes at the LSduR boundary.
 */

#include "CanIf.h"
#include "Can_GeneralTypes.h"
#include "LSduR_CanIf.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "host_det.h"
#include "unity.h"

#include <stddef.h>
#ifdef TEST_DEV_ERROR_DETECT
#include <stdio.h>
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

/* One extra byte exercises the Classic CAN upper bound without overread. */
static uint8 data[9];
static Can_HwType mailbox;
static PduInfoType pdu;
static unsigned deliveries;
static PduIdType handle;
static PduLengthType forwarded_length;
static boolean original;

/* Capture arguments while the borrowed descriptor is valid. */
void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    ++deliveries;
    handle = RxPduId;
    original = PduInfoPtr == &pdu && PduInfoPtr->SduDataPtr == data;
    if (original) {
        forwarded_length = PduInfoPtr->SduLength;
    }
}

void setUp(void)
{
    deliveries = 0u;
    original = FALSE;
    mailbox = (Can_HwType){ 0x123u, 0u, 0u };
    pdu = (PduInfoType){ data, NULL_PTR, 4u };
    CanIf_Init(NULL_PTR);
}

void tearDown(void)
{
    CanIf_DeInit();
    TEST_ASSERT_FALSE(host_det_overflowed());
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void enable_rx(void)
{
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
}

static void test_controller_and_pdu_mode_both_gate_reception(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_OFFLINE));
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    CanIf_ControllerModeIndication(0u, CAN_CS_SLEEP);
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
}

static void test_filter_precedes_length_check_and_preserves_actual_length(void)
{
    enable_rx();
    pdu.SduLength = 1u;
    mailbox.Hoh = 1u;
    CanIf_RxIndication(&mailbox, &pdu);
    mailbox.Hoh = 0u;
    mailbox.CanId = 0x321u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());

    pdu.SduLength = 8u;
    mailbox.CanId = 0x40000123u;
    CanIf_RxIndication(&mailbox, &pdu);
    mailbox.CanId = 0x80000123u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
    mailbox.CanId = 0x123u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
    TEST_ASSERT_TRUE(original);
    TEST_ASSERT_EQUAL_UINT16(0u, handle);
    TEST_ASSERT_EQUAL_UINT32(8u, forwarded_length);

    mailbox.CanId = 0x456u;
    pdu.SduLength = 2u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(2u, deliveries);
    TEST_ASSERT_TRUE(original);
    TEST_ASSERT_EQUAL_UINT16(1u, handle);
    TEST_ASSERT_EQUAL_UINT32(2u, forwarded_length);
}

static void test_invalid_lengths_are_not_forwarded(void)
{
    enable_rx();
    pdu.SduLength = 3u;
    CanIf_RxIndication(&mailbox, &pdu);
    mailbox.CanId = 0x456u;
    pdu.SduLength = 1u;
    CanIf_RxIndication(&mailbox, &pdu);
    pdu.SduLength = 9u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
    TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
    for (size_t i = 0u; i < 3u; ++i) {
        const host_det_event *event = host_det_get(i);
        TEST_ASSERT_NOT_NULL(event);
        TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
        TEST_ASSERT_EQUAL_UINT8(61u, event->error_id);
    }
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
}

#ifdef TEST_DEV_ERROR_DETECT
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    if (deliveries == 0u) {
        printf("%u %u %u %u\n", (unsigned)module, (unsigned)instance,
               (unsigned)api, (unsigned)error);
        fflush(stdout);
    }
    return E_OK;
}

static int run_stop_case(const char *mode)
{
    static const Det_HookType hooks[] = { observe_stop };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };

    Det_Init(&config);
    Det_Start();

    if (strcmp(mode, "uninit") == 0) {
        CanIf_RxIndication(NULL_PTR, NULL_PTR);
        return 1;
    }
    setUp();
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    (void)CanIf_SetPduMode(0u, CANIF_TX_OFFLINE);
    if (strcmp(mode, "mode") == 0) {
        (void)CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE);
    } else if (strcmp(mode, "mailbox") == 0) {
        CanIf_RxIndication(NULL_PTR, &pdu);
    } else if (strcmp(mode, "pdu") == 0) {
        CanIf_RxIndication(&mailbox, NULL_PTR);
    } else {
        if (strcmp(mode, "controller") == 0) {
            mailbox.ControllerId = 1u;
        } else if (strcmp(mode, "hrh") == 0) {
            mailbox.Hoh = 2u;
        } else if (strcmp(mode, "id") == 0) {
            mailbox.CanId = 0x800u;
        } else if (strcmp(mode, "data") == 0) {
            pdu.SduDataPtr = NULL_PTR;
        }
        CanIf_RxIndication(&mailbox, &pdu);
    }
    return 1;
}
#else
static void test_invalid_input_cannot_dispatch_or_change_mode(void)
{
    enable_rx();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(1u, CANIF_OFFLINE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    CanIf_RxIndication(NULL_PTR, &pdu);
    CanIf_RxIndication(&mailbox, NULL_PTR);
    pdu.SduDataPtr = NULL_PTR;
    CanIf_RxIndication(&mailbox, &pdu);
    pdu.SduDataPtr = data;
    mailbox.ControllerId = 1u;
    CanIf_RxIndication(&mailbox, &pdu);
    mailbox.ControllerId = 0u;
    mailbox.Hoh = 2u;
    CanIf_RxIndication(&mailbox, &pdu);
    mailbox.Hoh = 0u;
    mailbox.CanId = 0x800u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
    mailbox.CanId = 0x123u;
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
    CanIf_DeInit();
    CanIf_RxIndication(&mailbox, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
    CanIf_Init(NULL_PTR);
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

    UNITY_BEGIN();
    RUN_TEST(test_controller_and_pdu_mode_both_gate_reception);
    RUN_TEST(test_filter_precedes_length_check_and_preserves_actual_length);
    RUN_TEST(test_invalid_lengths_are_not_forwarded);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_input_cannot_dispatch_or_change_mode);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
