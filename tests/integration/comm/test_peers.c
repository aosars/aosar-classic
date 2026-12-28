/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_peers.c
 * @brief Separate accepted commands, actual reads and inline indications.
 */

#include "ComM.h"
#include "ComM_BswM.h"
#include "ComM_Nm.h"
#include "CanSM.h"
#include "ComStack_Types.h"
#include "Nm.h"
#include "Rte_ComM_Type.h"
#include "SchM_ComM.h"
#include "Std_Types.h"
#include "unity.h"

#ifdef TEST_GROUPED
#define TEST_BUS 7u
static ComM_ModeType physical;
#else
#define TEST_BUS 3u
static boolean fail_read;
static unsigned reads;
#endif /* defined(TEST_GROUPED) */
static boolean fail_write;
static boolean fail_nm;
static boolean defer_mode;
static boolean defer_bus;
static unsigned passive;
static unsigned writes;
static unsigned requests;
static unsigned releases;
static ComM_ModeType target;

Std_ReturnType CanSM_GetCurrentComMode(NetworkHandleType network,
                                       ComM_ModeType *mode)
{
#ifdef TEST_GROUPED
    TEST_ASSERT_EQUAL_UINT8(TEST_BUS, network);
    *mode = physical;
    return E_OK;
#else
    ++reads;
    if (network == 3u) {
        *mode = COMM_FULL_COMMUNICATION;
        return fail_read ? E_NOT_OK : E_OK;
    }
    TEST_ASSERT_EQUAL_UINT8(7u, network);
    *mode = COMM_SILENT_COMMUNICATION;
    return E_OK;
#endif /* defined(TEST_GROUPED) */
}

Std_ReturnType CanSM_RequestComMode(NetworkHandleType network,
                                    ComM_ModeType mode)
{
    ++writes;
    target = mode;
    if (fail_write) {
        return E_NOT_OK;
    }
    if (!defer_bus) {
#ifdef TEST_GROUPED
        physical = mode;
#endif /* defined(TEST_GROUPED) */
        ComM_CanSM_ModeIndication(network, mode);
    }
    return E_OK;
}

Std_ReturnType Nm_NetworkRequest(NetworkHandleType NetworkHandle)
{
    TEST_ASSERT_EQUAL_UINT8(3u, NetworkHandle);
    ++requests;
    if (fail_nm) {
        return E_NOT_OK;
    }
    if (!defer_mode) {
        ComM_Nm_NetworkMode(NetworkHandle);
    }
    return E_OK;
}

Std_ReturnType Nm_NetworkRelease(NetworkHandleType NetworkHandle)
{
    TEST_ASSERT_EQUAL_UINT8(3u, NetworkHandle);
    ++releases;
    return fail_nm ? E_NOT_OK : E_OK;
}

Std_ReturnType Nm_PassiveStartUp(NetworkHandleType NetworkHandle)
{
    TEST_ASSERT_EQUAL_UINT(0u, requests);
    ++passive;
    TEST_ASSERT_EQUAL_UINT8(3u, NetworkHandle);
    if (!fail_nm && !defer_mode) {
        ComM_Nm_NetworkMode(NetworkHandle);
    }
    return fail_nm ? E_NOT_OK : E_OK;
}

void setUp(void)
{
    writes = 0u;
    requests = 0u;
    releases = 0u;
#ifdef TEST_GROUPED
    physical = COMM_NO_COMMUNICATION;
#else
    reads = 0u;
    fail_read = FALSE;
#endif /* defined(TEST_GROUPED) */
    fail_write = FALSE;
    fail_nm = FALSE;
    defer_mode = FALSE;
    defer_bus = FALSE;
    passive = 0u;
    ComM_Init(NULL_PTR);
    ComM_CommunicationAllowed(3u, TRUE);
    ComM_CommunicationAllowed(7u, TRUE);
}

void tearDown(void)
{
}

#ifdef TEST_GROUPED
/* A rejected start must not borrow the sibling's Silent mode or start
 * a minimum Full timer. The sibling remains ready for a wakeup. */
static void test_reject_shared_start(void)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    ComM_Nm_PrepareBusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, physical);
    TEST_ASSERT_EQUAL_UINT(1u, releases);

    fail_write = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(42u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
    ComM_ModeType current;
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetCurrentComMode(42u, &current));
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, current);
    ComM_CommunicationAllowed(7u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(42u, COMM_NO_COMMUNICATION));
    fail_write = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(3u, writes);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetCurrentComMode(65534u, &current));
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, current);
    ComM_Nm_BusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, physical);
}
#else
static void test_query(void)
{
    ComM_ModeType current = 99u;
    fail_read = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, ComM_GetCurrentComMode(0u, &current));
    TEST_ASSERT_EQUAL_UINT(2u, reads);
    TEST_ASSERT_EQUAL_UINT8(99u, current);
    fail_read = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetCurrentComMode(0u, &current));
    TEST_ASSERT_EQUAL_UINT(4u, reads);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, current);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ComM_GetCurrentComMode(65534u, &current));
    TEST_ASSERT_EQUAL_UINT(5u, reads);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, current);
}

static void test_cancel_rejected_start(void)
{
    fail_write = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(0u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(7u);
    Aosar_ComMMainFunction(3u);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT(0u, requests);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(0u, COMM_NO_COMMUNICATION));
    fail_write = FALSE;
    Aosar_ComMMainFunction(7u);
    Aosar_ComMMainFunction(3u);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT(0u, requests);
}
#endif /* defined(TEST_GROUPED) */

/* Nm may accept startup before reporting Network Mode. A missing
 * indication in the next tick must not shut down the physical bus. */
static void test_passive_indication(void)
{
    defer_mode = TRUE;
    fail_nm = TRUE;
    ComM_Nm_NetworkStartIndication(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, passive);
    fail_nm = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT(2u, passive);
    TEST_ASSERT_EQUAL_UINT(0u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    ComM_Nm_NetworkMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    ComM_Nm_PrepareBusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, target);
    ComM_Nm_BusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
}

/* A release is due even if Bus Sleep arrives before Ready Sleep.
 * A pending user request must then start a fresh Nm session. */
static void test_sleep_release(boolean active)
{
    if (active) {
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    } else {
        ComM_Nm_RestartIndication(3u);
    }
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, active ? requests : passive);
    TEST_ASSERT_EQUAL_UINT(0u, releases);
    ComM_Nm_BusSleepMode(3u);
    fail_nm = TRUE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    ComM_CommunicationAllowed(3u, FALSE);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, releases);
    fail_nm = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(3u, releases);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    ComM_CommunicationAllowed(3u, TRUE);
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(3u, releases);
    TEST_ASSERT_EQUAL_UINT(active ? 3u : 2u, writes);
    TEST_ASSERT_EQUAL_UINT(active ? 2u : 0u, requests);
    TEST_ASSERT_EQUAL_UINT(active ? 0u : 1u, passive);
}

static void test_active_sleep(void)
{
    test_sleep_release(TRUE);
}

static void test_passive_sleep(void)
{
    test_sleep_release(FALSE);
}

static void test_passive_takeover(void)
{
    ComM_Nm_NetworkStartIndication(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, passive);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
    TEST_ASSERT_EQUAL_UINT(0u, releases);
    ComM_Nm_BusSleepMode(3u);
    fail_nm = TRUE;
    fail_write = TRUE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    fail_nm = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, releases);
    fail_write = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(2u, releases);
}

static void start_active(void)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
}

static void delay_shutdown(void)
{
    start_active();
    defer_bus = TRUE;
    ComM_Nm_BusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(2u, writes);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
}

/* The last Full indication is still visible while CanSM shuts down.
 * A rejected new Full request must not leave Nm with an orphaned vote. */
static void test_restart_during_shutdown(void)
{
    delay_shutdown();
    fail_write = TRUE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
    ComM_CanSM_ModeIndication(TEST_BUS, COMM_NO_COMMUNICATION);
    fail_write = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
    ComM_CanSM_ModeIndication(TEST_BUS, COMM_FULL_COMMUNICATION);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
}

static void prepare_sleep(void)
{
    start_active();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    ComM_Nm_PrepareBusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, target);
}

static void test_resume_ready_sleep(void)
{
    prepare_sleep();
    ComM_Nm_NetworkMode(3u);
    fail_nm = TRUE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, releases);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
    fail_nm = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    ComM_Nm_NetworkMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(3u, releases);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
}

static void check_overlapping_start(void)
{
    start_active();
    TEST_ASSERT_EQUAL_UINT(1u, passive);
    TEST_ASSERT_EQUAL_UINT(0u, releases);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    TEST_ASSERT_EQUAL_UINT(1u, passive);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
}

static void test_start_and_vote(void)
{
    ComM_Nm_NetworkStartIndication(3u);
    check_overlapping_start();
}

static void test_restart_and_vote(void)
{
    ComM_Nm_RestartIndication(3u);
    check_overlapping_start();
}

static void test_cancel_deferred_restart(void)
{
    prepare_sleep();
    defer_bus = TRUE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    ComM_CanSM_ModeIndication(TEST_BUS, COMM_FULL_COMMUNICATION);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
}

/* Cancelling a restart from Prepare Bus Sleep must restore Silent.
 * Only Nm can take this channel to Bus Sleep. */
static void test_cancel_prepare_restart(void)
{
    prepare_sleep();
    /* CanSM accepts Full inline but Nm refuses the restart. */
    fail_nm = TRUE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(2u, requests);
    fail_nm = FALSE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, target);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(4u, writes);
    TEST_ASSERT_EQUAL_UINT8(COMM_SILENT_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(2u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    ComM_Nm_BusSleepMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
}

/* A Full indication from the old session may be cached or repeated
 * before CanSM accepts the new request. Neither authorizes Nm startup. */
static void check_delayed_restart(boolean repeatFull)
{
    delay_shutdown();
    if (repeatFull) {
        ComM_CanSM_ModeIndication(TEST_BUS, COMM_FULL_COMMUNICATION);
    }
    for (unsigned i = 0u; i < 3u; ++i) {
        Aosar_ComMMainFunction(TEST_BUS);
        TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
        TEST_ASSERT_EQUAL_UINT(3u, writes);
        TEST_ASSERT_EQUAL_UINT(1u, requests);
        TEST_ASSERT_EQUAL_UINT(0u, passive);
    }
    ComM_CanSM_ModeIndication(TEST_BUS, COMM_FULL_COMMUNICATION);
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
}

static void test_accepted_restart_before_indication(void)
{
    check_delayed_restart(FALSE);
}

static void test_old_full_before_restart(void)
{
    check_delayed_restart(TRUE);
}

static void test_release_before_indication(void)
{
    defer_mode = TRUE;
    start_active();
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    ComM_Nm_NetworkMode(3u);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
}

static void test_nm_retry(void)
{
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    fail_nm = TRUE;
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, requests);
    fail_nm = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, requests);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    fail_nm = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            ComM_RequestComMode(65534u, COMM_NO_COMMUNICATION));
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(1u, releases);
    fail_nm = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT(2u, releases);
    TEST_ASSERT_EQUAL_UINT(1u, writes);
    /* A vote arriving after Bus Sleep must survive the shutdown. */
    ComM_Nm_BusSleepMode(3u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, ComM_RequestComMode(65534u, COMM_FULL_COMMUNICATION));
    fail_write = TRUE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    fail_write = FALSE;
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_NO_COMMUNICATION, target);
    Aosar_ComMMainFunction(TEST_BUS);
    TEST_ASSERT_EQUAL_UINT8(COMM_FULL_COMMUNICATION, target);
    TEST_ASSERT_EQUAL_UINT(4u, writes);
}

int main(void)
{
    UNITY_BEGIN();
#ifdef TEST_GROUPED
    RUN_TEST(test_reject_shared_start);
#else
    RUN_TEST(test_query);
    RUN_TEST(test_cancel_rejected_start);
#endif /* defined(TEST_GROUPED) */
    RUN_TEST(test_passive_indication);
    RUN_TEST(test_start_and_vote);
    RUN_TEST(test_restart_and_vote);
    RUN_TEST(test_resume_ready_sleep);
    RUN_TEST(test_cancel_deferred_restart);
    RUN_TEST(test_active_sleep);
    RUN_TEST(test_passive_sleep);
    RUN_TEST(test_passive_takeover);
    RUN_TEST(test_restart_during_shutdown);
    RUN_TEST(test_cancel_prepare_restart);
    RUN_TEST(test_accepted_restart_before_indication);
    RUN_TEST(test_old_full_before_restart);
    RUN_TEST(test_release_before_indication);
    RUN_TEST(test_nm_retry);
    return UNITY_END();
}
