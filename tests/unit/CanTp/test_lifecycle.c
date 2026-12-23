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
#include "ComStack_Types.h"
#include "Det.h"
#include "SchM_CanTp.h"
#include "Std_Types.h"
#include "check_cantp.h"
#include "cantp_service.h"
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
static const CanTp_RxNSduType receivers[2] = {
    /* Fourteen bytes require two CFs, so STmin must fit N_Cr. */
    { .Link = { .Length = 14u, .FcSlot = 1u },
      .Bs = 3u,
      .STmin = 1u,
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 10000u,
      .PeerNbsUs = 10000u },
    { .Link = { .Id = 2u,
                .CallbackId = 1u,
                .Length = 62u,
                .Channel = 1u,
                .DataFrame = 1u,
                .Functional = TRUE },
      .Bs = 17u,
      .STmin = 0xF8u }
};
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

/* An omitted source must not silently select the valid address zero.
 * Refuse the replacement before clearing the live Tx deadline. */
static const CanTp_FrameType dynamic[1] = { { 5u, 0x98DA0000u, 8u, TRUE } };
static const CanTp_TxNSduType specific[1] = { { .Link = { .Length = 7u,
                                                          .Format =
                                                              CANTP_NORMALFIXED,
                                                          .NTa = { 0u, TRUE } },
                                                .NasUs = 2000u,
                                                .NcsUs = 1000u } };
static const CanTp_ConfigType staged = { .PeriodUs = 250u,
                                         .ChannelCount = 1u,
                                         .DynId = TRUE,
                                         .TxFrames = CANTP_TABLE(dynamic),
                                         .Tx = CANTP_TABLE(specific) };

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

/* Compare the public values with the R26-11 table independently of the
 * symbolic Det expectations in the frame tests. @see SWS_CanTp_00352 */
static void test_runtime_errors(void)
{
    TEST_ASSERT_EQUAL_UINT(0x70u, CANTP_E_PADDING);
    TEST_ASSERT_EQUAL_UINT(0x90u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_EQUAL_UINT(0xA0u, CANTP_E_OPER_NOT_SUPPORTED);
    TEST_ASSERT_EQUAL_UINT(0xB0u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT(0xC0u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT(0xD0u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT(0xD1u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT(0xD2u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT(0xD3u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT(0xD4u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT(0xD5u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT(0xD6u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT(0xD7u, CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED);
    TEST_ASSERT_EQUAL_UINT(0xD8u, CANTP_E_FC_OVERFLOW_RECEIVED);
    TEST_ASSERT_EQUAL_UINT(0xD9u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT(0xDAu, CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED);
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

#if (CANTP_READ_PARAMETER_API) == STD_ON
/* Local handle two names the second row. Handle one is a PduR
 * callback only. The functional FD row has no CF deadline. */
static void test_parameters(void)
{
    uint16 value = 0xA55Au;
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ReadParameter(2u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(0xA55Au, value);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    CanTp_Init(&mixed);
    /* Different nonzero defaults catch a fixed result or a row mix-up
     * even when the write service and its RAM are compiled out. */
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(3u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(1u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(2u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(17u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(2u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(0xF8u, value);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(2u, TP_STMIN, 0x7Fu));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(2u, TP_BS, 255u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(2u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(0x7Fu, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(2u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(255u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(3u, value);
    CanTp_Shutdown();
    CanTp_Init(&mixed);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(2u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(17u, value);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    value = 0xA55Au;
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ReadParameter(1u, TP_BS, &value));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ReadParameter(2u, TP_BC, &value));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ReadParameter(2u, TP_BS, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT16(0xA55Au, value);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
}
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */

/* ADR-21/22. The last FC reverses the pair correctly but sets bit 29. */
static const CanTp_FrameType wrong_bus = { 5u, AOSAR_CAN_FD_FLAG | 0x123u, 8u,
                                           FALSE };
static const CanTp_FrameType same_pair = { 5u, 0x98DA3412u, 8u, FALSE };
static const CanTp_FrameType reserved_bit = { 5u, 0xB8DA1234u, 8u, FALSE };

static void init_mismatched_fc(const CanTp_FrameType *flow)
{
    static const CanTp_FrameType data[1] = { { 4u, 0x98DA3412u, 8u, FALSE } };
    static CanTp_RxNSduType input[1];
    static CanTp_ConfigType bad;
    if (flow == &wrong_bus) {
        bad = mixed;
    } else {
        bad = classical;
        input[0] = receivers[0];
        input[0].Link.Format = CANTP_NORMALFIXED;
        bad.Rx = (CanTp_RxTableType)CANTP_TABLE(input);
        bad.RxFrames = (CanTp_FrameTableType)CANTP_TABLE(data);
    }
    bad.TxFrames.Items = flow;
    CanTp_Init(&bad);
}

#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
static void test_rejection(void)
{
    CanTp_Shutdown();
    cantp_check_rejection(0u, 0u);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(0u, TP_BS, 1u));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    CanTp_Init(NULL_PTR);
    TEST_ASSERT_EQUAL(CANTP_OFF, CanTp_Runtime.State);
    CanTp_Init(&staged);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL(CANTP_OFF, CanTp_Runtime.State);
    TEST_ASSERT_NULL(CanTp_Runtime.Config);
    check_idle();
    CanTp_Init(&mixed);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_BS, 7u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_STMIN, 0xF1u));
    /* The wire code is valid, but the gap alone reaches 90% of N_Cr.
     * The readback below must still return the preceding 100 us. */
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(0u, TP_STMIN, 9u));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(1u, TP_BS, 5u));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(0u, TP_BC, 5u));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(0u, TP_BS, 256u));
    const uint16 reserved[4] = { 0x80u, 0xF0u, 0xFAu, 0x100u };
    for (uint32 i = 0u; i < 4u; ++i) {
        TEST_ASSERT_EQUAL(E_NOT_OK,
                          CanTp_ChangeParameter(0u, TP_STMIN, reserved[i]));
    }
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    CanTp_ChannelType *first = &CanTp_Runtime.Channels[0];
    first->Tx.Active = TRUE;
    first->Tx.RemainingUs = 1001u;
    /* ADR-29. Each alias is confined to Rx. Even the independent Tx
     * must keep its state and deadline after each rejected replacement. */
    CanTp_RxNSduType inputs[2] = { receivers[0], receivers[1] };
    CanTp_FrameType frames[2] = { incoming[0], incoming[1] };
    CanTp_ConfigType alias = mixed;
    alias.Rx.Items = inputs;
    alias.RxFrames.Items = frames;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&alias));
    inputs[1].Link.Id = inputs[0].Link.Id;
    CanTp_Init(&alias);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    inputs[1] = receivers[1];
    inputs[1].Link.CallbackId = inputs[0].Link.CallbackId;
    CanTp_Init(&alias);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    inputs[1] = receivers[1];
    frames[1].LSduRId = frames[0].LSduRId;
    CanTp_Init(&alias);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_TRUE(first->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    init_mismatched_fc(&wrong_bus);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_TRUE(first->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    init_mismatched_fc(&same_pair);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_TRUE(first->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    init_mismatched_fc(&reserved_bit);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_TRUE(first->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    /* Local ID zero exists in the borrowed layout but has no linked
     * route. Even a confirmation must leave the seeded deadline intact. */
    cantp_check_rejection(0u, 0u);
    TEST_ASSERT_TRUE(first->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    static const CanTp_ConfigType bad_period = { .ChannelCount = 1u,
                                                 .TxFrames =
                                                     CANTP_TABLE(outgoing),
                                                 .Tx = CANTP_TABLE(senders) };
    Aosar_TpBindingType projected[1];
    TEST_ASSERT_FALSE(Aosar_CheckCanTp(&staged, NULL_PTR, 0u, projected, 1u));
    CanTp_Init(&staged);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    CanTp_Init(&bad_period);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    /* All channels fit, but a third row cannot borrow an existing
     * parameter slot in the standalone two-slot host build. */
    static const CanTp_RxNSduType extra[3] = {
        { .Link = { .Length = 6u,
                    .Format = CANTP_EXTENDED,
                    .NSa = { 0u, TRUE },
                    .NTa = { 0u, TRUE } } },
        { .Link = { .Id = 1u,
                    .CallbackId = 1u,
                    .Length = 6u,
                    .Format = CANTP_EXTENDED,
                    .NSa = { 0u, TRUE },
                    .NTa = { 1u, TRUE } } },
        { .Link = { .Id = 2u,
                    .CallbackId = 2u,
                    .Length = 7u,
                    .Channel = 1u,
                    .DataFrame = 1u } }
    };
    static const CanTp_ConfigType too_many = { .PeriodUs = 1000u,
                                               .ChannelCount = 2u,
                                               .FlexibleDataRate = TRUE,
                                               .RxFrames =
                                                   CANTP_TABLE(incoming),
                                               .Rx = CANTP_TABLE(extra) };
    Aosar_TpBindingType rows[3];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&too_many, rows, 3u, NULL_PTR, 0u));
    CanTp_Init(&too_many);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    CanTp_ConfigType bad = mixed;
    /* Combined N_Br and N_Ar plus two scheduling delays reach exactly
     * 90% of the peer budget. Rejection must preserve the live deadline. */
    bad.JitterUs = 2500u;
    CanTp_Init(&bad);
    TEST_ASSERT_EQUAL_PTR(&mixed, CanTp_Runtime.Config);
    TEST_ASSERT_EQUAL_UINT32(1001u, first->Tx.RemainingUs);
    bad = mixed;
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
#if ((CANTP_CHANGE_PARAMETER_API) == STD_ON) && \
    ((CANTP_READ_PARAMETER_API) == STD_ON)
    /* Neither malformed requests nor failed reinitialization reset RAM. */
    uint16 value = 0u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(7u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(0xF1u, value);
#endif /* Both parameter services */
}
#else
/* Set by the reverse-frame probes before replacing a live table. */
static boolean check_replacement;

/* A valid replacement retires the last slot. An invalid one must
 * preserve the live configuration and deadline through the Det hook. */
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    if (check_replacement &&
        ((CanTp_Runtime.State != CANTP_ON) ||
         (CanTp_Runtime.Config != &mixed) ||
         !CanTp_Runtime.Channels[0].Tx.Active ||
         (CanTp_Runtime.Channels[0].Tx.RemainingUs != 1001u))) {
        return E_NOT_OK;
    }
    if ((error == CANTP_E_ALREADY_INITIALIZED) &&
        CanTp_Runtime.Channels[1].Rx.Active) {
        return E_NOT_OK;
    }
    return host_det_print(module, instance, api, error);
}

/* A normal return fails the subprocess test. Only the expected Det
 * report followed by the platform stop satisfies the contract. */
static int trigger_error(const char *mode)
{
    static const Det_HookType hooks[1] = { &observe_stop };
    static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    Det_Init(&config);
    Det_Start();
    CanTp_MainFunction();
    if (strncmp(mode, "off_", 4u) == 0) {
        cantp_probe_service(&mode[4], 0u, 0u);
    } else if (strncmp(mode, "id_", 3u) == 0) {
        CanTp_Init(&mixed);
        cantp_probe_service(&mode[3], 0u, 0u);
    } else if (strncmp(mode, "change_", 7u) == 0) {
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
        if (strcmp(mode, "change_off") == 0) {
            (void)CanTp_ChangeParameter(2u, TP_BS, 0u);
            return 1;
        }
        CanTp_Init(&mixed);
        if (strcmp(mode, "change_id") == 0) {
            (void)CanTp_ChangeParameter(1u, TP_BS, 0u);
        } else if (strcmp(mode, "change_type") == 0) {
            (void)CanTp_ChangeParameter(2u, TP_BC, 0u);
        } else if (strcmp(mode, "change_bs") == 0) {
            (void)CanTp_ChangeParameter(2u, TP_BS, 256u);
        } else if (strcmp(mode, "change_gap") == 0) {
            (void)CanTp_ChangeParameter(0u, TP_STMIN, 9u);
        } else {
            (void)CanTp_ChangeParameter(2u, TP_STMIN, 0x80u);
        }
#else
        return 77;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    } else if (strncmp(mode, "read_", 5u) == 0) {
#if (CANTP_READ_PARAMETER_API) == STD_ON
        uint16 value = 0u;
        if (strcmp(mode, "read_off") == 0) {
            (void)CanTp_ReadParameter(2u, TP_BS, &value);
            return 1;
        }
        CanTp_Init(&mixed);
        if (strcmp(mode, "read_id") == 0) {
            (void)CanTp_ReadParameter(1u, TP_BS, &value);
        } else if (strcmp(mode, "read_type") == 0) {
            (void)CanTp_ReadParameter(2u, TP_BC, &value);
        } else {
            (void)CanTp_ReadParameter(2u, TP_BS, NULL_PTR);
        }
#else
        return 77;
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
    } else if (strcmp(mode, "specific") == 0) {
        CanTp_Init(&staged);
    } else if ((strcmp(mode, "fc_bus") == 0) ||
               (strcmp(mode, "fc_pair") == 0) ||
               (strcmp(mode, "fc_width") == 0)) {
        CanTp_Init(&mixed);
        CanTp_Runtime.Channels[0].Tx.Active = TRUE;
        CanTp_Runtime.Channels[0].Tx.RemainingUs = 1001u;
        check_replacement = TRUE;
        if (strcmp(mode, "fc_bus") == 0) {
            init_mismatched_fc(&wrong_bus);
        } else if (strcmp(mode, "fc_pair") == 0) {
            init_mismatched_fc(&same_pair);
        } else {
            init_mismatched_fc(&reserved_bit);
        }
    } else if (strcmp(mode, "null") == 0) {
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
    return 1;
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */

int main(int argc, char **argv)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (argc == 2) {
        return trigger_error(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_power_up);
    RUN_TEST(test_runtime_errors);
    RUN_TEST(test_tick_and_reset);
#if (CANTP_READ_PARAMETER_API) == STD_ON
    RUN_TEST(test_parameters);
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_rejection);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    return UNITY_END();
}
