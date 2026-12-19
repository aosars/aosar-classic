/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_canif.c
 * @brief Check CanIf filtering, transmit state and diagnostics.
 */

#include "CanIf.h"
#include "CanSM_CanIf.h"
#include "CanIf_Cfg.h"
#include "Can.h"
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
static unsigned writes;
static unsigned successes;
static unsigned failures[CANIF_TX_PDU_COUNT];
static Std_ReturnType write_result;

static unsigned bus_offs;
static unsigned indications;
static Can_ControllerStateType indicated_mode;

void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    TEST_ASSERT_EQUAL_UINT8(CANIF_CONTROLLER_ID, ControllerId);
    indicated_mode = ControllerMode;
    ++indications;
}

void CanSM_ControllerBusOff(uint8 ControllerId)
{
    TEST_ASSERT_EQUAL_UINT8(CANIF_CONTROLLER_ID, ControllerId);
    TEST_ASSERT_EQUAL_UINT(1u, failures[0]);
    TEST_ASSERT_EQUAL_UINT(1u, failures[1]);
    ++bus_offs;
}

#if (CANIF_SET_BAUDRATE_API) == STD_ON
Std_ReturnType Can_SetBaudrate(uint8 Controller, uint16 BaudRateConfigID)
{
    TEST_ASSERT_EQUAL_UINT8(CANIF_CONTROLLER_ID, Controller);
    TEST_ASSERT_EQUAL_HEX16(0x1234u, BaudRateConfigID);
    return E_NOT_OK;
}
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */

/* Accept requests without indicating completion until the test supplies it. */
Std_ReturnType Can_SetControllerMode(uint8 Controller,
                                     Can_ControllerStateType Transition)
{
    TEST_ASSERT_EQUAL_UINT8(CANIF_CONTROLLER_ID, Controller);
    TEST_ASSERT_TRUE(Transition == CAN_CS_STARTED ||
                     Transition == CAN_CS_STOPPED);
    return E_OK;
}

Std_ReturnType Can_GetControllerMode(uint8 Controller,
                                     Can_ControllerStateType *ControllerModePtr)
{
    TEST_ASSERT_EQUAL_UINT8(CANIF_CONTROLLER_ID, Controller);
    TEST_ASSERT_NOT_NULL(ControllerModePtr);
    *ControllerModePtr = CAN_CS_STOPPED;
    return E_OK;
}

/* Model independent driver acceptances to exercise the full stop sweep. */
Std_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo)
{
    TEST_ASSERT_EQUAL_UINT8(CANIF_HTH, Hth);
    TEST_ASSERT_NOT_NULL(PduInfo);
    ++writes;
    return write_result;
}

void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    TEST_ASSERT_TRUE(TxPduId < (CANIF_TX_PDU_COUNT));
    if (result == E_OK) {
        TEST_ASSERT_EQUAL_UINT8(0u, TxPduId);
        ++successes;
        return;
    }
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, result);
    ++failures[TxPduId];
}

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
    bus_offs = 0u;
    indications = 0u;
    indicated_mode = CAN_CS_UNINIT;
    deliveries = 0u;
    writes = 0u;
    successes = 0u;
    write_result = E_OK;
    failures[0] = 0u;
    failures[1] = 0u;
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
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, indicated_mode);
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

static void test_simulation_keeps_pending_hardware_write(void)
{
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    pdu.SduLength = 2u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT(1u, successes);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_INT(CANIF_NO_NOTIFICATION,
                          CanIf_GetTxConfirmationState(0u));
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
    CanIf_TxConfirmation(0u);
    CanIf_TxConfirmation(0u);
    TEST_ASSERT_EQUAL_UINT(2u, successes);
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    TEST_ASSERT_EQUAL_UINT(0u, failures[0]);
#elif (CANIF_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
}

static void test_stop_fails_only_accepted_requests_once(void)
{
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    pdu.SduLength = 2u;
    write_result = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    CanIf_TxConfirmation(0u);
    write_result = E_OK;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(1u, &pdu));
    TEST_ASSERT_EQUAL_UINT(3u, writes);

    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    TEST_ASSERT_EQUAL_UINT(0u, failures[0] + failures[1]);
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    TEST_ASSERT_EQUAL_UINT(3u, indications);
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, indicated_mode);
    CanIf_TxConfirmation(1u);
    TEST_ASSERT_EQUAL_UINT(1u, failures[0]);
    TEST_ASSERT_EQUAL_UINT(1u, failures[1]);
}

static void test_request_waits_for_indication_and_bus_off_is_distinct(void)
{
    Can_ControllerStateType mode;
    CanIf_PduModeType pdu_mode;

#if (CANIF_SET_BAUDRATE_API) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetBaudrate(0u, 0x1234u));
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetControllerMode(0u, &mode));
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT(0u, indications);

    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    pdu.SduLength = 2u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_Transmit(1u, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STOPPED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_GetPduMode(0u, &pdu_mode));
    TEST_ASSERT_EQUAL_INT(CANIF_TX_OFFLINE, pdu_mode);
    TEST_ASSERT_EQUAL_UINT(0u, failures[0] + failures[1]);

    /* A fault may arrive while the stop request is outstanding. */
    CanIf_ControllerBusOff(0u);
    TEST_ASSERT_EQUAL_UINT(1u, bus_offs);
    TEST_ASSERT_EQUAL_UINT(1u, indications);
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    TEST_ASSERT_EQUAL_UINT(2u, indications);
    TEST_ASSERT_EQUAL_UINT(1u, bus_offs);
    TEST_ASSERT_EQUAL_UINT(2u, failures[0] + failures[1]);
}

static void test_tx_runtime_errors_precede_driver_access(void)
{
    const uint8 errors[] = { 70u, 70u, 90u, 62u, 62u };

    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    CanIf_ControllerModeIndication(0u, CAN_CS_SLEEP);
    pdu.SduLength = 2u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    CanIf_ControllerModeIndication(0u, CAN_CS_STOPPED);
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    pdu.SduLength = 4u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    pdu.SduLength = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    pdu.SduLength = 258u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT(0u, writes);
    TEST_ASSERT_EQUAL_UINT32(sizeof(errors), host_det_count());
    for (size_t i = 0u; i < sizeof(errors); ++i) {
        const host_det_event *event = host_det_get(i);

        TEST_ASSERT_NOT_NULL(event);
        TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
        TEST_ASSERT_EQUAL_UINT16(CANIF_MODULE_ID, event->module_id);
        TEST_ASSERT_EQUAL_UINT8(0x49u, event->api_id);
        TEST_ASSERT_EQUAL_UINT8(errors[i], event->error_id);
    }
    host_det_clear();
}

/* Inject the first reserved code in the low byte on the little-endian host. */
static CanIf_PduModeType invalid_pdu_mode(void)
{
    CanIf_PduModeType mode = CANIF_OFFLINE;
    ((unsigned char *)&mode)[0] = 0x04u;
    return mode;
}

#ifdef TEST_DEV_ERROR_DETECT
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    if (deliveries == 0u && writes == 0u) {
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
    if (strcmp(mode, "tx-uninit") == 0) {
        (void)CanIf_Transmit(0u, &pdu);
        return 1;
    }
    if (strcmp(mode, "confirm-uninit") == 0) {
        CanIf_TxConfirmation(0u);
        return 1;
    }
    setUp();
    CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
    (void)CanIf_SetPduMode(0u, CANIF_TX_OFFLINE);
    if (strcmp(mode, "ctrl-mode") == 0) {
        (void)CanIf_SetControllerMode(0u, CAN_CS_UNINIT);
    } else if (strcmp(mode, "ctrl-out") == 0) {
        (void)CanIf_GetControllerMode(0u, NULL_PTR);
    } else if (strcmp(mode, "pdu-out") == 0) {
        (void)CanIf_GetPduMode(0u, NULL_PTR);
    } else if (strcmp(mode, "pdu-ctrl-id") == 0) {
        /* A valid output isolates the controller check (SWS_CANIF_00346). */
        CanIf_PduModeType value = CANIF_ONLINE;
        (void)CanIf_GetPduMode(255u, &value);
    } else if (strcmp(mode, "bus-off") == 0) {
        CanIf_ControllerBusOff(1u);
    } else if (strcmp(mode, "tx-id") == 0) {
        (void)CanIf_Transmit(CANIF_TX_PDU_COUNT, &pdu);
    } else if (strcmp(mode, "tx-pdu") == 0) {
        (void)CanIf_Transmit(0u, NULL_PTR);
    } else if (strcmp(mode, "tx-data") == 0) {
        pdu.SduDataPtr = NULL_PTR;
        (void)CanIf_Transmit(0u, &pdu);
    } else if (strcmp(mode, "confirm-id") == 0) {
        CanIf_TxConfirmation(CANIF_TX_PDU_COUNT);
    } else if (strcmp(mode, "mode") == 0) {
        (void)CanIf_SetPduMode(0u, invalid_pdu_mode());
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
    Can_ControllerStateType mode = CAN_CS_SLEEP;
    CanIf_PduModeType pdu_mode = CANIF_ONLINE;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetControllerMode(0u, CAN_CS_UNINIT));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_GetControllerMode(1u, &mode));
    TEST_ASSERT_EQUAL_INT(CAN_CS_SLEEP, mode);
    /* The only controller is zero. Check beyond the first invalid ID
     * so comparing against a Boolean subexpression cannot pass unnoticed. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_GetPduMode(1u, &pdu_mode));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_GetPduMode(2u, &pdu_mode));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_GetPduMode(255u, &pdu_mode));
    TEST_ASSERT_EQUAL_INT(CANIF_ONLINE, pdu_mode);
    CanIf_ControllerBusOff(1u);
    TEST_ASSERT_EQUAL_UINT(0u, bus_offs);
    CanIf_ControllerModeIndication(1u, CAN_CS_STARTED);
    CanIf_ControllerModeIndication(0u, CAN_CS_UNINIT);
    TEST_ASSERT_EQUAL_UINT(0u, indications);
    enable_rx();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(CANIF_TX_PDU_COUNT, &pdu));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, NULL_PTR));
    CanIf_TxConfirmation(CANIF_TX_PDU_COUNT);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(1u, CANIF_OFFLINE));
    const CanIf_PduModeType invalid = invalid_pdu_mode();
    TEST_ASSERT_EQUAL_UINT32(0x04u, invalid);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_SetPduMode(0u, invalid));
    CanIf_RxIndication(NULL_PTR, &pdu);
    CanIf_RxIndication(&mailbox, NULL_PTR);
    pdu.SduDataPtr = NULL_PTR;
    CanIf_RxIndication(&mailbox, &pdu);
    pdu.SduDataPtr = data;
    mailbox.ControllerId = 1u;
    CanIf_RxIndication(&mailbox, &pdu);
    mailbox.ControllerId = 2u;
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
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, CanIf_Transmit(0u, &pdu));
    CanIf_TxConfirmation(0u);
    TEST_ASSERT_EQUAL_UINT(0u, writes);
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
    RUN_TEST(test_simulation_keeps_pending_hardware_write);
    RUN_TEST(test_stop_fails_only_accepted_requests_once);
    RUN_TEST(test_request_waits_for_indication_and_bus_off_is_distinct);
    RUN_TEST(test_tx_runtime_errors_precede_driver_access);
#ifndef TEST_DEV_ERROR_DETECT
    RUN_TEST(test_invalid_input_cannot_dispatch_or_change_mode);
#endif /* !defined(TEST_DEV_ERROR_DETECT) */
    return UNITY_END();
}
