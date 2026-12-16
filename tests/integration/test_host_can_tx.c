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
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "host_can.h"
#include "host_comm.h"
#include "unity.h"

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT,
                                  CAN_CS_UNINIT };
static unsigned confirmations;
static PduIdType confirmed;
static const Can_PduType *nextWrite;
static Std_ReturnType nextResult;

/* Observe the driver boundary without implementing CanIf routing. */
void CanIf_TxConfirmation(PduIdType CanTxPduId)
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
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(0u, &request));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, NULL_PTR));
    request.sdu = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.sdu = &data;
    request.id = 0x800u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.id = 0x80000321u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.id = 0x321u;
    request.length = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.length = 9u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    request.id |= AOSAR_CAN_FD_FLAG;
    request.length = 65u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(7u, frame.Length);
    TEST_ASSERT_EQUAL_UINT(0u, confirmations);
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

static void test_stop_discards_pending_writes(void)
{
    uint8 data = 0x11u;
    const Can_PduType request = { 42u, 1u, 0x321u, &data };
    Aosar_HostCanFrameType frame;

    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_UINT8(CAN_BUSY, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_TRUE(host_comm_bus_off());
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
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Can_Write(CANIF_HTH, &request));
    TEST_ASSERT_EQUAL_UINT(1u, confirmations);
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_busy_preserves_the_borrowed_frame_copy);
    RUN_TEST(test_rejection_leaves_mailbox_empty);
    RUN_TEST(test_fd_uses_the_next_wire_length_and_zero_padding);
    RUN_TEST(test_stop_discards_pending_writes);
    return UNITY_END();
}
