/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_det.c
 * @brief Check Det hook ordering, log capacity and process termination.
 */

#include "Det.h"
#include "Std_Types.h"
#include "host_det.h"
#include "unity.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

void setUp(void)
{
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
}

void tearDown(void)
{
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void test_runtime_reports_are_ordered(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Det_ReportRuntimeError(60u, 0u, 0x14u, 61u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Det_ReportRuntimeError(0x1234u, 9u, 3u, 7u));
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    const host_det_event *event = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_UINT16(60u, event->module_id);
    event = host_det_get(1u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(0x1234u, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(9u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(3u, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(7u, event->error_id);
    TEST_ASSERT_NULL(host_det_get(2u));
}

static void test_overflow_preserves_the_first_records(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(UINT16_MAX, HOST_DET_CAPACITY);
    for (uint32 i = 0u; i < HOST_DET_CAPACITY; ++i) {
        (void)Det_ReportRuntimeError((uint16)i, 0u, 0u, 0u);
    }
    TEST_ASSERT_FALSE(host_det_overflowed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Det_ReportRuntimeError(255u, 0u, 0u, 0u));
    TEST_ASSERT_TRUE(host_det_overflowed());
    TEST_ASSERT_EQUAL_UINT32(HOST_DET_CAPACITY, host_det_count());
    const host_det_event *first = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_EQUAL_UINT16(0u, first->module_id);
    host_det_clear();
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_NULL(host_det_get(0u));
}

/* A runtime report inside a development hook must return E_OK without
 * adding a second record. Only flush the original report on success. */
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    const Std_ReturnType nested =
        Det_ReportRuntimeError(module, instance, api, error);
    const host_det_event *event = host_det_get(0u);
    if (nested == E_OK && host_det_count() == 1u && event != NULL_PTR &&
        event->kind == HOST_DET_DEVELOPMENT && event->module_id == module &&
        event->instance_id == instance && event->api_id == api &&
        event->error_id == error) {
        printf("development %u %u %u %u\n", (unsigned)module,
               (unsigned)instance, (unsigned)api, (unsigned)error);
        fflush(stdout);
    }
    return E_OK;
}

/* The runtime hook already calls Det_ReportError. Give an unexpected
 * development dispatch a visible result without reporting back to Det. */
static Std_ReturnType unexpected_dispatch(uint16 module, uint8 instance,
                                          uint8 api, uint8 error)
{
    fprintf(stderr, "unexpected development %u %u %u %u\n", (unsigned)module,
            (unsigned)instance, (unsigned)api, (unsigned)error);
    fflush(stderr);
    return E_OK;
}

static int run_stop_case(const char *mode)
{
    const Det_HookType hooks[] = { host_det_config.ErrorHooks[0],
                                   observe_stop };
    Det_ConfigType config = host_det_config;
    if (strcmp(mode, "after-init") == 0) {
        config.ErrorHooks = hooks;
        config.ErrorHookCount = 2u;
        Det_Init(&config);
    } else if (strcmp(mode, "in-hook") == 0) {
        /* A nested development report must stop without dispatching the
         * development hooks or returning to the runtime caller. */
        const Det_HookType nested = &Det_ReportError;
        const Det_HookType unexpected = &unexpected_dispatch;
        config.ErrorHooks = &unexpected;
        config.ErrorHookCount = 1u;
        config.RuntimeErrorCallouts = &nested;
        config.RuntimeErrorCalloutCount = 1u;
        Det_Init(&config);
        return Det_ReportRuntimeError(132u, 60u, 0x42u, 2u);
    } else if (strcmp(mode, "before-init") != 0) {
        return 1;
    }
    return Det_ReportError(132u, 60u, 0x42u, 2u);
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        return run_stop_case(argv[1]);
    }
    if (Det_ReportRuntimeError(60u, 0u, 0x14u, 61u) != E_OK ||
        host_det_count() != 0u) {
        return 1;
    }
    Det_Init(&host_det_config);
    Det_Start();

    UNITY_BEGIN();
    RUN_TEST(test_runtime_reports_are_ordered);
    RUN_TEST(test_overflow_preserves_the_first_records);
    return UNITY_END();
}
