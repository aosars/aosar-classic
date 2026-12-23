/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_classic.c
 * @brief Check the pre-compile FD limit with an eight-byte receive route.
 * @see ECUC_CanTp_00305, SWS_CanTp_00008
 */
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "Std_Types.h"
#include "check_cantp.h"
#include "host_det.h"
#include "unity.h"

void setUp(void)
{
    host_det_clear();
}

void tearDown(void)
{
    CanTp_Shutdown();
    TEST_ASSERT_EQUAL_size_t(0u, host_det_count());
}

static void test_classic_only(void)
{
    static const CanTp_FrameType standard[1] = { { .CanId = 0x321u,
                                                   .Length = 8u } };
    static const CanTp_FrameType fd[1] = {
        { .CanId = AOSAR_CAN_FD_FLAG | 0x321u, .Length = 8u }
    };
    static const CanTp_RxNSduType rx[1] = { { .Link = { .Length = 7u },
                                              .Bs = 3u } };
    static const CanTp_ConfigType classic = { .PeriodUs = 500u,
                                              .ChannelCount = 1u,
                                              .RxFrames = CANTP_TABLE(standard),
                                              .Rx = CANTP_TABLE(rx) };
    Aosar_TpBindingType row[1];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&classic, row, 1u, NULL_PTR, 0u));
    CanTp_Init(&classic);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_BS, 5u));

    /* TP-42. A nonzero period can still disagree with the task.
     * @see ECUC_CanTp_00240, SWS_CanTp_00147 */
    CanTp_ConfigType candidate = classic;
    candidate.PeriodUs = 1000u;
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&candidate, row, 1u, NULL_PTR, 0u));
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&candidate));

    /* Reject the unsupported capability even before an FD row is added. */
    candidate = classic;
    candidate.FlexibleDataRate = TRUE;
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&candidate, row, 1u, NULL_PTR, 0u));
    candidate.RxFrames.Items = fd;
    TEST_ASSERT_EQUAL_UINT16(0u, CanTp_DeriveChannelCount(&candidate));
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&candidate, row, 1u, NULL_PTR, 0u));
    /* Reading back 5 instead of the table default 3 proves that rejecting
     * the replacement preserved the live BS. With DET on, invalid Init
     * stops execution, so only the original override is read back. */
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    CanTp_Init(&candidate);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    uint16 bs = 0u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_BS, &bs));
    TEST_ASSERT_EQUAL_UINT16(5u, bs);
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_classic_only);
    return UNITY_END();
}
