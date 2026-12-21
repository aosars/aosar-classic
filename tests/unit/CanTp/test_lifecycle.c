/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_lifecycle.c
 * @brief Exercise the serial CanTp task without a transport peer.
 */
#include "CanTp.h"
#include "CanTp_Cfg.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "Can_GeneralTypes.h"
#include "Det.h"
#include "SchM_CanTp.h"
#include "Std_Types.h"
#include "check_cantp.h"
#include "host_det.h"
#include "unity.h"

#if (CANTP_DEV_ERROR_DETECT) == STD_ON
#include <string.h>
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

/* Channel zero shares Classical CAN Rx and Tx. A second, FD-only
 * receiver has a sparse handle and a separate scheduling slot. */
static const CanTp_FrameType incoming[2] = {
    { 4u, 0x321u, 8u, FALSE },
    { 2u, AOSAR_CAN_FD_FLAG | AOSAR_CAN_EXTENDED_FLAG | 0x18DA0102u, 64u,
      FALSE }
};
static const CanTp_FrameType outgoing[1] = { { 5u, 0x123u, 8u, FALSE } };
static const CanTp_RxNSduType receivers[2] = { { .Link = { .Length = 7u } },
                                               { .Link = { .Id = 2u,
                                                           .CallbackId = 1u,
                                                           .Length = 62u,
                                                           .Channel = 1u,
                                                           .DataFrame = 1u,
                                                           .Functional =
                                                               TRUE } } };
static const CanTp_TxNSduType senders[1] = {
    { .Link = { .Length = 7u }, .NasUs = 2000u, .NcsUs = 1000u }
};
static const CanTp_ConfigType mixed = { .PeriodUs = 1000u,
                                        .ChannelCount = 2u,
                                        .FlexibleDataRate = TRUE,
                                        .RxFrames = CANTP_TABLE(incoming),
                                        .TxFrames = CANTP_TABLE(outgoing),
                                        .Rx = CANTP_TABLE(receivers),
                                        .Tx = CANTP_TABLE(senders) };
static const CanTp_ConfigType classical = { .PeriodUs = 250u,
                                            .ChannelCount = 1u,
                                            .TxFrames = CANTP_TABLE(outgoing),
                                            .Tx = CANTP_TABLE(senders) };

void setUp(void)
{
    host_det_clear();
}

void tearDown(void)
{
    if (CanTp_Runtime.State == CANTP_ON) {
        CanTp_Shutdown();
    }
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

/* No public state query is part of CanTp. Inspect the private pool,
 * including retired slots that a smaller configuration cannot reach. */
static void check_idle(void)
{
    for (uint32 i = 0u; i < (CANTP_CHANNEL_CAPACITY); ++i) {
        const CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
        TEST_ASSERT_FALSE(channel->Rx.Active);
        TEST_ASSERT_FALSE(channel->Tx.Active);
        TEST_ASSERT_EQUAL_UINT32(0u, channel->Rx.RemainingUs);
        TEST_ASSERT_EQUAL_UINT32(0u, channel->Tx.RemainingUs);
    }
}

static void test_power_up(void)
{
    Aosar_TpBindingType rx[3];
    Aosar_TpBindingType tx[1];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&mixed, rx, 3u, tx, 1u));
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&classical, NULL_PTR, 0u, tx, 1u));
    TEST_ASSERT_EQUAL(CANTP_OFF, CanTp_Runtime.State);
    CanTp_MainFunction();
    TEST_ASSERT_NULL(CanTp_Runtime.Config);
    CanTp_Init(&mixed);
    TEST_ASSERT_EQUAL(CANTP_ON, CanTp_Runtime.State);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    CanTp_MainFunction();
    check_idle();
}

static void test_tick_and_reset(void)
{
    CanTp_Init(&mixed);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    /* Seed owned deadlines directly until the protocol starts sessions.
     * A tick must neither wrap a short deadline nor release ownership. */
    CanTp_ChannelType *first = &CanTp_Runtime.Channels[0];
    CanTp_ChannelType *second = &CanTp_Runtime.Channels[1];
    first->Rx.Active = TRUE;
    first->Rx.RemainingUs = 1000u;
    first->Tx.Active = TRUE;
    first->Tx.RemainingUs = 2501u;
    second->Rx.Active = TRUE;
    second->Rx.RemainingUs = 999u;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0u, first->Rx.RemainingUs);
    TEST_ASSERT_EQUAL_UINT32(1501u, first->Tx.RemainingUs);
    TEST_ASSERT_EQUAL_UINT32(0u, second->Rx.RemainingUs);
    TEST_ASSERT_TRUE(first->Rx.Active);
    TEST_ASSERT_TRUE(second->Rx.Active);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(501u, first->Tx.RemainingUs);
    TEST_ASSERT_EQUAL_UINT32(0u, first->Rx.RemainingUs);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* Only the non-diagnostic build returns from a duplicate Init. */
    CanTp_Init(&mixed);
    check_idle();
    second->Rx.Active = TRUE;
    second->Rx.RemainingUs = 4000u;
#else
    CanTp_Shutdown();
    check_idle();
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    CanTp_Init(&classical);
    TEST_ASSERT_EQUAL_PTR(&classical, CanTp_Runtime.Config);
    check_idle();
    first->Tx.Active = TRUE;
    first->Tx.RemainingUs = 251u;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, first->Tx.RemainingUs);
    CanTp_Shutdown();
    TEST_ASSERT_EQUAL(CANTP_OFF, CanTp_Runtime.State);
    TEST_ASSERT_NULL(CanTp_Runtime.Config);
    CanTp_MainFunction();
    check_idle();
    CanTp_Init(&mixed);
    TEST_ASSERT_EQUAL(CANTP_ON, CanTp_Runtime.State);
    check_idle();
}

#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
static void test_rejection(void)
{
    CanTp_Shutdown();
    CanTp_Init(NULL_PTR);
    TEST_ASSERT_EQUAL(CANTP_OFF, CanTp_Runtime.State);
    CanTp_Init(&mixed);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    CanTp_ChannelType *first = &CanTp_Runtime.Channels[0];
    first->Tx.Active = TRUE;
    first->Tx.RemainingUs = 1001u;
    static const CanTp_ConfigType bad_period = { .ChannelCount = 1u,
                                                 .TxFrames =
                                                     CANTP_TABLE(outgoing),
                                                 .Tx = CANTP_TABLE(senders) };
    CanTp_Init(&bad_period);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    CanTp_ConfigType bad = mixed;
    bad.ChannelCount = 1u;
    CanTp_Init(&bad);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    bad.ChannelCount = 3u;
    CanTp_Init(&bad);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    bad = mixed;
    bad.Rx.Items = NULL_PTR;
    CanTp_Init(&bad);
    CanTp_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_EQUAL(CANTP_ON, CanTp_Runtime.State);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, first->Tx.RemainingUs);
}
#else
/* The last slot retires on the smaller configuration. Suppress the
 * expected diagnostic line if Det observes a connection still owned. */
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    if ((error == CANTP_E_ALREADY_INITIALIZED) &&
        CanTp_Runtime.Channels[1].Rx.Active) {
        return E_NOT_OK;
    }
    return host_det_print(module, instance, api, error);
}

/* A normal return fails the subprocess test. Only the expected Det
 * report followed by the platform stop satisfies the contract. */
static void trigger_error(const char *mode)
{
    static const Det_HookType hooks[1] = { &observe_stop };
    static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    Det_Init(&config);
    Det_Start();
    CanTp_MainFunction();
    if (strcmp(mode, "null") == 0) {
        CanTp_Init(NULL_PTR);
    } else if (strcmp(mode, "off") == 0) {
        CanTp_Shutdown();
    } else if (strcmp(mode, "repeat") == 0) {
        CanTp_Init(&mixed);
        CanTp_Runtime.Channels[1].Rx.Active = TRUE;
        CanTp_Init(&classical);
    } else if (strcmp(mode, "closed") == 0) {
        CanTp_Init(&mixed);
        CanTp_Shutdown();
        CanTp_MainFunction();
        CanTp_Shutdown();
    } else {
        CanTp_ConfigType bad = mixed;
        CanTp_Init(&mixed);
        if (strcmp(mode, "period") == 0) {
            bad.PeriodUs = 0u;
        } else {
            bad.ChannelCount = 3u;
        }
        CanTp_Init(&bad);
    }
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */

int main(int argc, char **argv)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (argc == 2) {
        trigger_error(argv[1]);
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_power_up);
    RUN_TEST(test_tick_and_reset);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_rejection);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    return UNITY_END();
}
