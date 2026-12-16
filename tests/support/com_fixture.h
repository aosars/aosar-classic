/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file com_fixture.h
 * @brief Share Com teardown and signal checks across receive tests.
 */

#ifndef AOSAR_TEST_COM_FIXTURE_H
#define AOSAR_TEST_COM_FIXTURE_H

#include "Com.h"
#include "Com_Cfg.h"
#include "Std_Types.h"
#include "host_det.h"
#include "host_schm.h"

/* Use Unity's public header for its line-aware assertion macros. */
#include "unity.h" /* IWYU pragma: keep */

#include <stddef.h>
#ifdef TEST_DEV_ERROR_DETECT
#include <stdio.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

/**
 * @brief Check all reports and locks before resetting the entry counter.
 * @param[in] line Unity teardown line in the calling test.
 * @pre All callbacks and signal reads have returned.
 * @note Setup must preserve evidence from one-time router initialization.
 */
static inline void end_com_case(UNITY_LINE_TYPE line)
{
    Com_DeInit();
    UNITY_TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status(), line,
                                "Unbalanced RxSignal area");
    UNITY_TEST_ASSERT(!host_det_overflowed(), line, "Det log overflow");
    UNITY_TEST_ASSERT_EQUAL_UINT32(0u, host_det_count(), line,
                                   "Unexpected Det report");
    host_schm_reset();
}

/**
 * @brief Check a successful byte read and its single exclusive area entry.
 * @param[in] id Configured Com signal handle.
 * @param[in] expected Expected byte after the preceding operation.
 * @param[in] line Line of the expectation in the calling test.
 */
static inline void check_com_signal(Com_SignalIdType id, uint8 expected,
                                    UNITY_LINE_TYPE line)
{
    uint8 value = 0xFFu;
    const size_t before = host_schm_entry_count();
    const uint8 result = Com_ReceiveSignal(id, &value);

    UNITY_TEST_ASSERT_EQUAL_UINT8(E_OK, result, line, "Com_ReceiveSignal");
    UNITY_TEST_ASSERT_EQUAL_HEX8(
        expected, value, line,
        id == ComConf_ComSignal_StatusByte ? "StatusByte" : "WheelByte");
    UNITY_TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status(), line,
                                "Unbalanced RxSignal area");
    UNITY_TEST_ASSERT_EQUAL_UINT32(before + 1u, host_schm_entry_count(), line,
                                   "RxSignal entry count");
}

/** @brief Check both expected bytes at the call site, evaluating each once. */
#define CHECK_COM_SIGNALS(status, wheel) \
    do { \
        check_com_signal(ComConf_ComSignal_StatusByte, (status), __LINE__); \
        check_com_signal(ComConf_ComSignal_WheelByte, (wheel), __LINE__); \
    } while (0)

#ifdef TEST_DEV_ERROR_DETECT
/* A rejected Com or PduR call must stop before touching signal storage. */
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    if (host_schm_status() == HOST_SCHM_IDLE && host_schm_entry_count() == 0u) {
        printf("%u %u %u %u\n", (unsigned)module, (unsigned)instance,
               (unsigned)api, (unsigned)error);
        fflush(stdout);
    }
    return E_OK;
}
#endif /* defined(TEST_DEV_ERROR_DETECT) */

#endif /* AOSAR_TEST_COM_FIXTURE_H */
