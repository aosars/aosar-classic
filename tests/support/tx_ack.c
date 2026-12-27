/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file tx_ack.c
 * @brief Check the callback index independently of the application handle.
 */

#include "tx_ack.h"

#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "host_schm.h"
#include "unity.h"

static unsigned state_acks;
static unsigned byte_acks;
static unsigned fd_acks;
static unsigned record_acks;
static unsigned page_acks;

static void command_ack(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (handle == 0u) {
        ++state_acks;
    } else {
        TEST_ASSERT_EQUAL_HEX16(0xFFFFu, handle);
        ++byte_acks;
    }
}

static void fd_ack(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (handle == 0x412u) {
        ++fd_acks;
    } else if (handle == 0x413u) {
        ++record_acks;
    } else {
        TEST_ASSERT_EQUAL_HEX16(0x414u, handle);
        ++page_acks;
    }
}

const Com_TxAckCallbackType Com_TxAckCallbacks[COM_TX_ACK_CALLBACK_COUNT] = {
    &command_ack, &fd_ack
};

void tx_ack_reset(void)
{
    state_acks = 0u;
    byte_acks = 0u;
    fd_acks = 0u;
    record_acks = 0u;
    page_acks = 0u;
}

void tx_ack_check(unsigned command, unsigned fdData, unsigned page)
{
    TEST_ASSERT_EQUAL_UINT(command, state_acks);
    TEST_ASSERT_EQUAL_UINT(command, byte_acks);
    TEST_ASSERT_EQUAL_UINT(fdData, fd_acks);
    TEST_ASSERT_EQUAL_UINT(fdData, record_acks);
    TEST_ASSERT_EQUAL_UINT(page, page_acks);
}
