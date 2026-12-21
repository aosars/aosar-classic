/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_host_can_tx.c
 * @brief Exercise Can_Write, completion and controller stop on the serial host.
 */

#include "Aosar_HostCan.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

#ifdef TEST_DEV_ERROR_DETECT
#include "Det.h"
#include "host_det.h"
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static unsigned confirmations;
static PduIdType confirmed;
static const Can_PduType *nextWrite;
static Std_ReturnType nextResult;

/* Observe the driver boundary without implementing CanIf routing. */
void observe_driver_confirmation(PduIdType CanTxPduId)
{
    ++confirmations;
    confirmed = CanTxPduId;
    if (nextWrite != NULL_PTR) {
        const Can_PduType *request = nextWrite;

        nextWrite = NULL_PTR;
        nextResult = Can_Write(CANIF_HTH, request);
        Aosar_HostCanFrameType frame;

        TEST_ASSERT_TRUE(Aosar_HostCanIsConfirming());
        TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    }
}

void setUp(void)
{
    confirmations = 0u;
    nextWrite = NULL_PTR;
    nextResult = E_NOT_OK;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
}

void tearDown(void)
{
    TEST_ASSERT_TRUE(host_comm_teardown());
}

static void test_busy_preserves_the_borrowed_frame_copy(void)
{
    const uint8 expected[] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    uint8 data[] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    Can_PduType request = { 0x1234u, 8u, 0x7FFu, data };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    data[0] = 0xAAu;
    request.id = 0u;
    request.length = 1u;
    request.swPduHandle = 0u;
    TEST_ASSERT_EQUAL_UINT8(CAN_BUSY, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(NULL_PTR));
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);

    /* The confirmation can immediately reuse the released mailbox. */
    nextWrite = &request;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_UINT16(0x1234u, confirmed);
    TEST_ASSERT_EQUAL_UINT16(confirmed, frame.SwPduHandle);
    TEST_ASSERT_EQUAL_HEX32(0x7FFu, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame.Data, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8(E_OK, nextResult);

    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(0u, confirmed);
    TEST_ASSERT_EQUAL_HEX32(0u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, frame.Data[0]);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, confirmations);
}

static void test_rejection_leaves_mailbox_empty(void)
{
    uint8 data = 0x55u;
    Can_PduType request = { 1u, 1u, 0x321u, &data };
    Aosar_HostCanFrameType frame = { .Length = 7u };

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(host_comm_start());
#if (CAN_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(0u, &request));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, NULL_PTR));
#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_OFF
    request.sdu = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.sdu = &data;
#endif /* (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_OFF */
#endif /* (CAN_DEV_ERROR_DETECT) == STD_OFF */
    request.id = 0x800u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.id = 0xA0000321u; /* Bit 29 is reserved even with IDE set. */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.id = 0x321u;
    request.length = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
#if (CAN_DEV_ERROR_DETECT) == STD_OFF
    request.length = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.id |= AOSAR_CAN_FD_FLAG;
    request.length = 65u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
#endif /* (CAN_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(7u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
}

/* The IDE flag is independent of the numeric ID and of the FD flag.
 * Complete a full mailbox before checking that the shorter frame is padded. */
static void test_extended_frames(void)
{
    uint8 data[64] = { [0] = 0x31u, [8] = 0x42u, [11] = 0x53u, [63] = 0x64u };
    Can_PduType request = { 7u, 8u, AOSAR_CAN_EXTENDED_FLAG | 0x321u, data };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0x80000321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);

    request.id =
        AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | AOSAR_CAN_EXTENDED_ID_MAX;
    request.length = 64u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(0xDFFFFFFFu, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, sizeof(data));

    request.length = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX32(request.id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(12u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(0x42u, frame.Data[8]);
    TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[11]);
    TEST_ASSERT_EQUAL_UINT16(7u, confirmed);
    TEST_ASSERT_EQUAL_UINT(3u, confirmations);
}

static void test_fd_uses_the_next_wire_length_and_zero_padding(void)
{
    const uint8 sizes[] = { 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
    uint8 data[64];
    Can_PduType request = { 1u, 1u, AOSAR_CAN_FD_FLAG | 0x7FFu, data };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_TRUE(host_comm_start());
    for (unsigned i = 0u; i < sizeof(data); ++i) {
        data[i] = (uint8)(i + 1u);
    }
    /* Send a full frame first so stale padding is observable. */
    for (unsigned i = sizeof(sizes); i > 0u; --i) {
        const uint8 size = sizes[i - 1u];

        request.length = size;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(size, frame.Length);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(data, frame.Data, size);

        if (i > 1u) {
            request.length = (uint8)(sizes[i - 2u] + 1u);
            TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
            TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
            TEST_ASSERT_EQUAL_UINT8(size, frame.Length);
            for (unsigned j = request.length; j < size; ++j) {
                TEST_ASSERT_EQUAL_HEX8(0u, frame.Data[j]);
            }
        }
    }
}

static void check_modes(Can_ControllerStateType expected,
                        CanIf_PduModeType expected_pdu)
{
    Can_ControllerStateType mode;
    CanIf_PduModeType pdu_mode;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, CanIf_GetControllerMode(CANIF_CONTROLLER_ID, &mode));
    TEST_ASSERT_EQUAL_INT(expected, mode);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            CanIf_GetPduMode(CANIF_CONTROLLER_ID, &pdu_mode));
    TEST_ASSERT_EQUAL_INT(expected_pdu, pdu_mode);
}

#if (CAN_SET_BAUDRATE_API) == STD_ON
static void test_stopped_controller_accepts_all_baud_profiles(void)
{
    const uint8 id = CANIF_CONTROLLER_ID;
    uint8 data = 0x55u;
    const Can_PduType request = { 1u, 1u, 0x321u, &data };
    Aosar_HostCanFrameType frame;

    check_modes(CAN_CS_STOPPED, CANIF_OFFLINE);
    for (uint16 profile = 0u; profile < CAN_BAUDRATE_CONFIG_COUNT; ++profile) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Can_SetBaudrate(id, profile));
        check_modes(CAN_CS_STOPPED, CANIF_OFFLINE);
    }
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Can_SetBaudrate(id, CAN_BAUDRATE_CONFIG_COUNT));
    check_modes(CAN_CS_STOPPED, CANIF_OFFLINE);
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT16(CAN_BAUDRATE_CONFIG_COUNT - 1u,
                             frame.BaudRateConfigID);
}
#endif /* (CAN_SET_BAUDRATE_API) == STD_ON */

static void test_logical_sleep_requires_stop_before_start(void)
{
    const uint8 id = CANIF_CONTROLLER_ID;
    Can_ControllerStateType mode = CAN_CS_UNINIT;

    check_modes(CAN_CS_STOPPED, CANIF_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_GetControllerMode(1u, &mode));
    TEST_ASSERT_EQUAL_INT(CAN_CS_UNINIT, mode);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_GetControllerMode(id, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(id, CAN_CS_SLEEP));
    check_modes(CAN_CS_SLEEP, CANIF_OFFLINE);
    TEST_ASSERT_FALSE(Aosar_HostCanBusOff(id));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetControllerMode(id, CAN_CS_STARTED));
    check_modes(CAN_CS_SLEEP, CANIF_OFFLINE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(id, CAN_CS_STOPPED));
    check_modes(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(id, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetControllerMode(id, CAN_CS_SLEEP));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            CanIf_SetControllerMode(id, CAN_CS_STARTED));
    check_modes(CAN_CS_STARTED, CANIF_ONLINE);
}

static void test_stop_discards_pending_writes(void)
{
    uint8 data = 0x11u;
    const Can_PduType request = { 42u, 1u, 0x321u, &data };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(CAN_BUSY, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_FALSE(Aosar_HostCanBusOff(1u));
    TEST_ASSERT_TRUE(host_comm_bus_off());
    check_modes(CAN_CS_STOPPED, CANIF_TX_OFFLINE);
    TEST_ASSERT_FALSE(Aosar_HostCanBusOff(CANIF_CONTROLLER_ID));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));

    data = 0x22u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_HEX8(0x22u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT16(42u, confirmed);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
#if (CAN_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
#endif /* (CAN_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
}

int main(int argc, char **argv)
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        uint8 bytes[65] = { 0u };
        Can_PduType request = { 0u, 1u, 0x321u, bytes };
        if ((host_comm_prepare(&device, &config) != HOST_COMM_PREPARED) ||
            !host_comm_start()) {
            return 1;
        }
        if (strcmp(argv[1], "null") == 0) {
            (void)Can_Write(CANIF_HTH, NULL_PTR);
        } else if (strcmp(argv[1], "no-pull") == 0) {
            request.sdu = NULL_PTR;
            (void)Can_Write(CANIF_HTH, &request);
        } else {
            const boolean fd = strcmp(argv[1], "fd") == 0;
            request.length = fd ? 65u : 9u;
            request.id = fd ? AOSAR_CAN_FD_FLAG : 0u;
            (void)Can_Write(CANIF_HTH, &request);
        }
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    UNITY_BEGIN();
    RUN_TEST(test_busy_preserves_the_borrowed_frame_copy);
    RUN_TEST(test_rejection_leaves_mailbox_empty);
    RUN_TEST(test_extended_frames);
    RUN_TEST(test_fd_uses_the_next_wire_length_and_zero_padding);
#if (CAN_SET_BAUDRATE_API) == STD_ON
    RUN_TEST(test_stopped_controller_accepts_all_baud_profiles);
#endif /* (CAN_SET_BAUDRATE_API) == STD_ON */
    RUN_TEST(test_logical_sleep_requires_stop_before_start);
    RUN_TEST(test_stop_discards_pending_writes);
    return UNITY_END();
}
