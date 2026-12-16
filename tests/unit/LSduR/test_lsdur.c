/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_lsdur.c
 * @brief Verify handle translation and borrowed data at the PduR boundary.
 */

#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "PduR_LSduR.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"

#include "host_det.h"
#include "unity.h"

#ifdef TEST_DEV_ERROR_DETECT
#include <stdio.h>
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

/* The serial test owns the input. Keep only scalar observations on return. */
static uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u, 4u, 5u, 6u, 7u };
static PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
static unsigned deliveries;
static PduIdType destination;
static PduLengthType forwarded_length;
static boolean original;

/* Observe the intermediate handle before the second map reverses it. */
void PduR_LSduRRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    ++deliveries;
    destination = RxPduId;
    original = PduInfoPtr == &pdu && PduInfoPtr->SduDataPtr == data &&
               PduInfoPtr->MetaDataPtr == NULL_PTR;
    if (original) {
        forwarded_length = PduInfoPtr->SduLength;
    }
}

void setUp(void)
{
    deliveries = 0u;
    original = FALSE;
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void check_forward(PduIdType source, PduIdType expected,
                          PduLengthType length)
{
    const unsigned before = deliveries;

    pdu.SduLength = length;
    LSduR_CanIfRxIndication(source, &pdu);
    TEST_ASSERT_EQUAL_UINT(before + 1u, deliveries);
    TEST_ASSERT_EQUAL_UINT16(expected, destination);
    TEST_ASSERT_TRUE(original);
    TEST_ASSERT_EQUAL_UINT32(length, forwarded_length);
}

static void test_forward_borrowed_pdu_once(void)
{
    check_forward(0u, 1u, 4u);
    check_forward(1u, 0u, 2u);
    check_forward(0u, 1u, 8u);
    check_forward(1u, 0u, 0u);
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
        LSduR_CanIfRxIndication(2u, NULL_PTR);
        return 1;
    }
    LSduR_Init(NULL_PTR);
    if (strcmp(mode, "repeat") == 0) {
        LSduR_Init(NULL_PTR);
    } else if (strcmp(mode, "id") == 0) {
        LSduR_CanIfRxIndication(2u, &pdu);
    } else if (strcmp(mode, "pdu") == 0) {
        LSduR_CanIfRxIndication(0u, NULL_PTR);
    } else if (strcmp(mode, "data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        LSduR_CanIfRxIndication(1u, &pdu);
    }
    return 1;
}
#else
static void test_before_init_does_not_forward(void)
{
    LSduR_CanIfRxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
}

static void test_invalid_inputs_do_not_forward(void)
{
    LSduR_CanIfRxIndication(2u, &pdu);
    LSduR_CanIfRxIndication(0u, NULL_PTR);
    pdu.SduDataPtr = NULL_PTR;
    LSduR_CanIfRxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
    pdu.SduDataPtr = data;
    check_forward(1u, 0u, 2u);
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
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_before_init_does_not_forward);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    LSduR_Init(NULL_PTR);
    RUN_TEST(test_forward_borrowed_pdu_once);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_inputs_do_not_forward);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
