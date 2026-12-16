/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_lsdur.c
 * @brief Verify handle mapping and data ownership across LSduR.
 */

#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_PduR.h"
#include "LSduR_Cfg.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "PduR_LSduR.h"
#include "PduR_Cfg.h"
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
static uint8 data[65];
static PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
static unsigned deliveries;
static PduIdType destination;
static PduLengthType forwarded_length;
static boolean original;
static Std_ReturnType write_result;
static Std_ReturnType confirmation;

static void observe_pdu(PduIdType id, const PduInfoType *info)
{
    ++deliveries;
    destination = id;
    original = info == &pdu && info->SduDataPtr == data;
    if (original) {
        forwarded_length = info->SduLength;
    }
}

void PduR_LSduRRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    observe_pdu(RxPduId, PduInfoPtr);
}

Std_ReturnType CanIf_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    observe_pdu(TxPduId, PduInfoPtr);
    return write_result;
}

void PduR_LSduRTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    ++deliveries;
    destination = TxPduId;
    confirmation = result;
}

void setUp(void)
{
    pdu = (PduInfoType){ data, NULL_PTR, sizeof(data) };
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
    TEST_ASSERT_NULL(pdu.MetaDataPtr);
}

static void test_forward_borrowed_pdu_once(void)
{
    check_forward(0u, 1u, 4u);
    check_forward(1u, 0u, 2u);
    check_forward(0u, 1u, 8u);
    check_forward(1u, 0u, 0u);
}

static void test_singlecast_preserves_descriptor_and_driver_result(void)
{
    const PduIdType source = LSduRConf_LSduRPathSourcePdu_Command;
    uint8 metadata = 0x5Au;

    /* Even excessive lengths reach CanIf for its own runtime diagnostic. */
    pdu.MetaDataPtr = &metadata;
    write_result = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(source, &pdu));
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
    TEST_ASSERT_EQUAL_UINT16(CanIfConf_CanIfTxPduCfg_Command, destination);
    TEST_ASSERT_TRUE(original);
    TEST_ASSERT_EQUAL_UINT32(65u, forwarded_length);
    TEST_ASSERT_EQUAL_PTR(&metadata, pdu.MetaDataPtr);

    pdu.SduLength = 2u;
    write_result = E_OK;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, LSduR_PduRTransmit(LSduRConf_LSduRPathSourcePdu_Limit, &pdu));
    TEST_ASSERT_EQUAL_UINT(2u, deliveries);
    TEST_ASSERT_EQUAL_UINT16(CanIfConf_CanIfTxPduCfg_Limit, destination);
    TEST_ASSERT_TRUE(original);
    TEST_ASSERT_EQUAL_UINT32(2u, forwarded_length);
    pdu.MetaDataPtr = NULL_PTR;
}

static void test_confirmation_uses_its_own_mapping(void)
{
    const PduIdType limit = LSduRConf_LSduRPathDestinationPdu_Limit;
    const PduIdType command = LSduRConf_LSduRPathDestinationPdu_Command;

    LSduR_CanIfTxConfirmation(limit, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, deliveries);
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRDestPdu_Limit, destination);
    TEST_ASSERT_EQUAL_UINT8(E_OK, confirmation);
    LSduR_CanIfTxConfirmation(command, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(2u, deliveries);
    TEST_ASSERT_EQUAL_UINT16(PduRConf_PduRDestPdu_Command, destination);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, confirmation);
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
    if (strcmp(mode, "tx-uninit") == 0) {
        (void)LSduR_PduRTransmit(0u, &pdu);
        return 1;
    }
    if (strcmp(mode, "confirm-uninit") == 0) {
        LSduR_CanIfTxConfirmation(0u, E_OK);
        return 1;
    }
    LSduR_Init(NULL_PTR);
    if (strcmp(mode, "tx-id") == 0) {
        (void)LSduR_PduRTransmit(LSDUR_TX_ROUTE_COUNT, &pdu);
    } else if (strcmp(mode, "tx-pdu") == 0) {
        (void)LSduR_PduRTransmit(0u, NULL_PTR);
    } else if (strcmp(mode, "tx-data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        (void)LSduR_PduRTransmit(0u, &pdu);
    } else if (strcmp(mode, "confirm-id") == 0) {
        LSduR_CanIfTxConfirmation(LSDUR_TX_ROUTE_COUNT, E_OK);
    } else if (strcmp(mode, "repeat") == 0) {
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
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(0u, &pdu));
    LSduR_CanIfTxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT(0u, deliveries);
}

static void test_invalid_inputs_do_not_forward(void)
{
    LSduR_CanIfRxIndication(2u, &pdu);
    LSduR_CanIfRxIndication(0u, NULL_PTR);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            LSduR_PduRTransmit(LSDUR_TX_ROUTE_COUNT, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(0u, NULL_PTR));
    LSduR_CanIfTxConfirmation(LSDUR_TX_ROUTE_COUNT, E_NOT_OK);
    pdu.SduDataPtr = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, LSduR_PduRTransmit(0u, &pdu));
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
    RUN_TEST(test_singlecast_preserves_descriptor_and_driver_result);
    RUN_TEST(test_confirmation_uses_its_own_mapping);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_inputs_do_not_forward);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
