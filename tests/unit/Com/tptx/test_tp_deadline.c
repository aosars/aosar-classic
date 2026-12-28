/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_tp_deadline.c
 * @brief Check TP layout boundaries and missing application bindings.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "unity.h"

#include <stddef.h>
#include <stdint.h>

/* Adjacent references occupy different bytes. Each validation below
 * selects one pair without changing the immutable ECU tables. */
const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = { 1u, 2u, 3u,
                                                                 4u, 5u, 6u };
const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = UINT32_MAX },
    { .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR } },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 0x80000000u },
    { .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 0x7FFFFFFFu },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = UINT32_MAX },
    { .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 1u }
};

/* The success table alone must enable the startup binding check. */
const Com_TxAckCallbackType Com_TxAckCallbacks[COM_TX_ACK_CALLBACK_COUNT] = {
    NULL
};

static void test_missing_tx_ack(void)
{
    TEST_ASSERT_FALSE(Com_ValidateCallbacks());
}

void setUp(void)
{
}

void tearDown(void)
{
}

/* SWS_Com_00445. UINT32_MAX is a period, never a disabled sentinel.
 * Conversion from ECUC seconds is outside this tick-level test. */
static void test_deadline_tick_width(void)
{
    static const uint32 expected[] = { UINT32_MAX, 0x80000000u, 0x7FFFFFFFu,
                                       0x7FFFFFFFu, 1u };
    for (uint32 i = 0u; i < (sizeof(expected) / sizeof(expected[0])); ++i) {
        const Com_TxIPduConfigType ipdu = { .Layout = { 8u, i, 2u, COM_TP },
                                            .TpSlot = 1u,
                                            .FirstTimeoutTicks = 6u,
                                            .CancelOnTimeout = TRUE };
        uint8 occupied[8];
        Com_LayoutCheckType check = { .Occupied = occupied,
                                      .MaskBytes = sizeof(occupied),
                                      .TpCapacity = sizeof(occupied) };
        boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
        uint32 ticks = 0u;
        TEST_ASSERT_TRUE(Com_ValidateTxLayout(&ipdu, assigned, &check, &ticks));
        TEST_ASSERT_EQUAL_UINT32(expected[i], ticks);
    }
}

/* Use division as an independent 3600 s bound for each tick field.
 * A missing time base leaves the whole tick range available. */
static void test_deadline_limits(void)
{
    static const uint32 bases[] = { 0u,          1u,          2u,
                                    7u,          13u,         1000u,
                                    2000u,       1001u,       1999u,
                                    999983u,     1000001u,    200000000u,
                                    200000001u,  3599999999u, 3600000000u,
                                    3600000001u, UINT32_MAX };
    for (size_t i = 0u; i < (sizeof(bases) / sizeof(bases[0])); ++i) {
        const uint32 us = bases[i];
        const uint32 limit = (us == 0u) ? UINT32_MAX : (3600000000u / us);
        const uint32 ticks[] = { 0u,
                                 1u,
                                 limit,
                                 (limit == 0u) ? 0u : limit - 1u,
                                 (limit == UINT32_MAX) ? limit : limit + 1u,
                                 UINT32_MAX };
        const size_t count = sizeof(ticks) / sizeof(ticks[0]);
        for (size_t a = 0u; a < count; ++a) {
            for (size_t b = 0u; b < count; ++b) {
                const boolean expected =
                    (ticks[b] == 0u) ||
                    ((ticks[a] <= limit) && (ticks[b] <= limit));
                TEST_ASSERT_EQUAL(expected,
                                  Com_ValidDeadlines(ticks[a], ticks[b], us));
            }
        }
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_deadline_tick_width);
    RUN_TEST(test_deadline_limits);
    RUN_TEST(test_missing_tx_ack);
    return UNITY_END();
}
