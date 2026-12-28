/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_tp_tx.c
 * @brief Buffered TP transmission through PduR and a serial CanTp peer.
 */
#include "Com_Cfg.h"
#include "PduR_Cfg.h"
#include "CanTp.h"
/* CanTp.h alone must honor both ECU switches before declaring services. */
#if ((CANTP_CHANGE_PARAMETER_API) != STD_OFF) || \
    ((CANTP_READ_PARAMETER_API) != STD_OFF)
#error "Unexpected CanTp receiver parameter API"
#endif /* Tx-only CanTp peer */
#include "Com.h"
#include "Com_Config.h"
#include "Com_GroupConfig.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Dem.h"
#include "Det.h"
#include "PduR.h"
#include "PduR_Com.h"
#include "PduR_CanTp.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Platform_Types.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "host_det.h"
#include "host_schm.h"
#include "CanTp_Config.h"
#include "check_cantp.h"
#include "tp_routes.h"
#include "unity.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum
{
    STREAM,
    CYCLE,
    REPEAT,
    MARKED,
    DISABLED
};
enum
{
    FLAG = 1,
    TAIL,
    PERIODIC_VALUE,
    EVENT,
    MARK,
    UNUSED_VALUE
};
enum
{
    RETURN_REPEAT,
    RETURN_STREAM,
    RETURN_MARKED,
    RETURN_DISABLED,
    RETURN_CYCLE
};

/* Lower IDs deliberately differ from both source and return IDs. */
enum
{
    LOWER_CYCLE,
    LOWER_DISABLED,
    LOWER_MARKED,
    LOWER_REPEAT,
    LOWER_STREAM = 5
};

const PduIdType PduR_RxDestinations[PDUR_RX_ROUTE_COUNT] = { 0u };
const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;
const PduR_TpTxRouteType PduR_TpTxRoutes[PDUR_TP_TX_ROUTE_COUNT] = {
    { LOWER_MARKED, TRUE, FALSE },
    { LOWER_REPEAT, TRUE, FALSE },
    { LOWER_STREAM, TRUE, TRUE },
    { LOWER_CYCLE, TRUE, FALSE },
    { LOWER_DISABLED, FALSE, FALSE }
};
const PduIdType PduR_TpTxConfirmations[PDUR_TP_TX_ROUTE_COUNT] = {
    REPEAT, STREAM, MARKED, DISABLED, CYCLE
};
const Com_RxIPduConfigType Com_RxIPdus[COM_RX_IPDU_COUNT] = {
    { .Layout = { 1u, 0u, 1u, COM_NORMAL } }
};
const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;
const Com_SignalIdType Com_RxSignalRefs[COM_RX_SIGNAL_COUNT] = { 0u };
const Com_SignalConfigType Com_RxSignalConfigs[COM_RX_SIGNAL_COUNT] = {
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR }
};
const Com_IpduGroupConfigType Com_IpduGroups[COM_IPDU_GROUP_COUNT] = {
    { COM_GROUP_TX, 0u, 4u }, { COM_GROUP_TX, 4u, 2u }
};
const PduIdType Com_IpduGroupMembers[COM_IPDU_GROUP_REF_COUNT] = {
    STREAM, REPEAT, MARKED, DISABLED, CYCLE, MARKED
};
static const Com_MetaDataValueType initial = { { 7u, 0u, 8u, 0u, 9u } };
static const Com_MetaDataConfigType address = {
    0u,
    &initial,
    { COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16, COM_ADDRESS_EXTENSION_8 }
};
static const Com_TxModeConfigType silent = { .Mode = COM_NONE };
const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT] = {
    { .Layout = { 520u, 0u, 2u, COM_TP },
      .PduRId = 2u,
      .TpSlot = 1u,
      .CalloutSlot = 1u,
      .MetaData = &address,
      .TpAddressLength = 5u,
      .CancelOnTimeout = TRUE,
      .MinimumDelayTicks = 3u,
      .FirstTimeoutTicks = 6u,
      .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT,
      .ModeFalse = &silent },
    { .Layout = { 8u, 2u, 1u, COM_TP },
      .PduRId = 3u,
      .TpSlot = 2u,
      .MinimumDelayTicks = 3u,
      .ModeTrue = { .Mode = COM_PERIODIC, .PeriodTicks = 2u } },
    { .Layout = { 8u, 3u, 1u, COM_TP },
      .PduRId = 1u,
      .TpSlot = 3u,
      .ModeTrue = { .Mode = COM_DIRECT,
                    .NumberOfRepetitions = 2u,
                    .RepetitionPeriodTicks = 2u },
      .ModeFalse = &silent,
      .FirstTimeoutTicks = 10u },
    { .Layout = { 72u, 4u, 1u, COM_TP },
      .PduRId = 0u,
      .TpSlot = 4u,
      .UnusedAreasDefault = 0xB5u,
      .ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION },
    { .Layout = { 8u, 5u, 1u, COM_TP }, .PduRId = 4u, .TpSlot = 5u }
};
static const Com_ArrayConfigType tail = { .Length = 512u };
static const Com_TxTimeoutNotificationType timeout_binding = {
    COM_TX_TIMEOUT_CALLBACK_COUNT - 1u, 42u
};
/* The callback sees user handles 20 through 23, independent of PduR. */
static const Com_TxNotificationType stream_ack = { 0u, 20u };
static const Com_TxNotificationType cycle_ack = { 0u, 21u };
static const Com_TxNotificationType repeat_ack = { 0u, 22u };
static const Com_TxNotificationType marked_ack = { 0u, 23u };
static void stopped(CbkHandleIdType handle);
const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = {
    FLAG, TAIL, PERIODIC_VALUE, EVENT, MARK, UNUSED_VALUE
};
const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 1u, NULL_PTR },
      .HasUpdateBit = TRUE,
      .UpdateBitPosition = 56u,
      .TransferProperty = COM_TRIGGERED,
      .TimeoutTicks = 9u,
      .TimeoutEvent = 65535u,
      .TimeoutNotification = &timeout_binding,
      .AckNotification = &stream_ack,
      .ErrorCallback = &stopped,
      .ErrorHandle = 10u },
    { .Layout = { 64u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &tail },
      .TimeoutTicks = 4u,
      .TimeoutEvent = 1u },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 3u, NULL_PTR },
      .AckNotification = &cycle_ack },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 4u, NULL_PTR },
      .TransferProperty = COM_TRIGGERED_ON_CHANGE,
      .ErrorCallback = &stopped,
      .ErrorHandle = 12u,
      .AckNotification = &repeat_ack,
      .TimeoutTicks = 10u,
      .TimeoutEvent = 23u },
    { .Layout = { 0u, 4u, COM_LITTLE_ENDIAN, COM_UINT8, 6u, NULL_PTR },
      .TransferProperty = COM_TRIGGERED,
      .HasUpdateBit = TRUE,
      .UpdateBitPosition = 568u,
      .ErrorCallback = &stopped,
      .AckNotification = &marked_ack,
      .ErrorHandle = 11u },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 6u, NULL_PTR } }
};

/* TP-04. The peer returns a separate PduR handle. N-SDU 4 is unused. */
const Aosar_TpBindingType Aosar_TpTxBindings[CANTP_TX_NSDU_COUNT] = {
    [LOWER_CYCLE] = { RETURN_CYCLE, 8u, 0u, 8u, AOSAR_TP_RX_FC },
    [LOWER_DISABLED] = { RETURN_DISABLED, 8u, 0u, 12u, AOSAR_TP_NO_FC },
    [LOWER_MARKED] = { RETURN_MARKED, 72u, 0u, 64u, AOSAR_TP_RX_FC },
    [LOWER_REPEAT] = { RETURN_REPEAT, 8u, 0u, 8u, AOSAR_TP_RX_FC },
    [LOWER_STREAM] = { RETURN_STREAM, 520u, 5u, 64u, AOSAR_TP_RX_FC }
};

/* TP-02. Only STREAM asks Com to cancel on timeout. Use the permuted
 * return handles to check that Tc is read from its own N-SDU. */
static void test_cantp_cancellation(void)
{
    const CanTp_FrameType fc[4] = { { 4u, 0x345u, 8u, FALSE },
                                    { 1u, 0x346u, 8u, FALSE },
                                    { 2u, 0x40000123u, 8u, FALSE },
                                    { 3u, 0xD8CE0102u, 8u, TRUE } };
    const CanTp_FrameType data[4] = { { 5u, 0x456u, 8u, FALSE },
                                      { 2u, 0x40000457u, 12u, FALSE },
                                      { 0u, 0x40000321u, 64u, FALSE },
                                      { 1u, 0xD8CE0201u, 64u, TRUE } };
    CanTp_TxNSduType routes[5] = { { .Link = { .Id = LOWER_STREAM,
                                               .CallbackId = RETURN_STREAM,
                                               .Length = 520u,
                                               .DataFrame = 3u,
                                               .FcSlot = 4u,
                                               .Format = CANTP_MIXED29BIT,
                                               .NSa = { 0u, TRUE },
                                               .NAe = { 0u, TRUE },
                                               .Generic = TRUE },
                                     .Tc = TRUE },
                                   { .Link = { .Id = LOWER_REPEAT,
                                               .CallbackId = RETURN_REPEAT,
                                               .Length = 8u,
                                               .FcSlot = 2u } },
                                   { .Link = { .Id = LOWER_MARKED,
                                               .CallbackId = RETURN_MARKED,
                                               .Length = 72u,
                                               .DataFrame = 2u,
                                               .FcSlot = 3u } },
                                   { .Link = { .Id = LOWER_DISABLED,
                                               .CallbackId = RETURN_DISABLED,
                                               .Length = 8u,
                                               .DataFrame = 1u } },
                                   { .Link = { .Id = LOWER_CYCLE,
                                               .CallbackId = RETURN_CYCLE,
                                               .Length = 8u,
                                               .FcSlot = 1u } } };
    for (uint32 i = 0u; i < 5u; ++i) {
        routes[i].NasUs = 1000u;
        routes[i].NbsUs = 10000u;
        routes[i].NcsUs = 2000u;
        routes[i].PeerNcrUs = 10000u;
    }
    const CanTp_ConfigType cfg = { .PeriodUs = 1000u,
                                   .ChannelCount = 1u,
                                   .FlexibleDataRate = TRUE,
                                   .DynId = TRUE,
                                   .GenericConnections = TRUE,
                                   .RxFrames = CANTP_TABLE(fc),
                                   .TxFrames = CANTP_TABLE(data),
                                   .Tx = CANTP_TABLE(routes) };
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    routes[0].Tc = FALSE;
    routes[1].Tc = TRUE;
    TEST_ASSERT_FALSE(valid_cantp_routes(&cfg));
    routes[0].Tc = TRUE;
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    routes[0].Link.CallbackId = PDUR_TP_TX_ROUTE_COUNT;
    TEST_ASSERT_FALSE(valid_cantp_routes(&cfg));
}

static void test_return_ids(void)
{
    /* In-range and unique, but STREAM and MARKED would exchange sessions. */
    const PduIdType swapped[PDUR_TP_TX_ROUTE_COUNT] = { REPEAT, MARKED, STREAM,
                                                        DISABLED, CYCLE };
    TEST_ASSERT_FALSE(valid_tp_tx(Aosar_TpTxBindings, swapped));
    Aosar_TpBindingType peers[CANTP_TX_NSDU_COUNT];
    (void)memcpy(peers, Aosar_TpTxBindings, sizeof(peers));
    /* An unreferenced N-SDU must not share STREAM's return handle. */
    peers[4] = peers[LOWER_STREAM];
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
    /* Clearing only the length leaves a stale binding in spare slot 4. */
    peers[4].Length = 0u;
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
    peers[4] = Aosar_TpTxBindings[4];
    peers[4].FrameBytes = 8u;
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
    peers[4] = Aosar_TpTxBindings[4];
    peers[4].FlowControl = AOSAR_TP_RX_FC;
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
    peers[4] = Aosar_TpTxBindings[4];
    peers[LOWER_STREAM].FlowControl = AOSAR_TP_NO_FC;
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
    peers[LOWER_STREAM].FlowControl = AOSAR_TP_TX_FC;
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
    peers[LOWER_STREAM] = Aosar_TpTxBindings[LOWER_STREAM];
    peers[LOWER_STREAM].AddressBytes = 4u;
    TEST_ASSERT_FALSE(valid_tp_tx(peers, PduR_TpTxConfirmations));
}

/* Select one reentrant write for the next successful confirmation. */
typedef enum
{
    NO_RESEND,  /**< Default after setup or a reentrant write. */
    ACK_RESEND, /**< Rewrite STREAM or MARKED in the user callback. */
    DEM_RESEND, /**< Rewrite STREAM on the accepted PREPASSED report. */
    DEM_RESTART /**< Restart the group before the Dem write. */
} ResendAction;

/* Record values only. CanTp borrows the descriptor during submission. */
static struct
{
    unsigned sends
        [CANTP_TX_NSDU_COUNT]; /**< Attempts per lower N-SDU, including rejections. */
    unsigned hooks;            /**< STREAM entry and submission calls. */
    unsigned veto; /**< One-based hook invocation to reject, zero for none. */
    unsigned cancels;  /**< Requests reaching CanTp. */
    unsigned timeouts; /**< STREAM timeout notifications. */
    unsigned passed;   /**< PREPASSED reports for the two STREAM signals. */
    unsigned failed;   /**< PREFAILED reports for the two STREAM signals. */
    unsigned repeats;  /**< REPEAT successes, including intermediate ones. */
    unsigned repeat_failures; /**< REPEAT deadline expiries. */
    size_t
        reports_at_timeout; /**< Det records visible in the timeout callback. */
    unsigned acks[4];    /**< Success counts indexed by user handle minus 20. */
    ResendAction resend; /**< One write from a user or Dem callback. */
    unsigned errors[3];  /**< Last group stop notifications by handle. */
    boolean trigger_on_timeout; /**< Queue a distinct address after expiry. */
    boolean reject;             /**< Reject the lower submission immediately. */
    boolean write_in_hook;  /**< Queue a new trigger after sampling STREAM. */
    boolean inline_success; /**< Confirm STREAM or REPEAT before returning. */
    boolean cancel;         /**< Accept cancellation and fail STREAM inline. */
    PduLengthType length;   /**< Latest submitted STREAM length in bytes. */
    uint8 hook_extension;   /**< N_AE from the last hook, reset per test. */
    uint8 address[5]; /**< Copied TP address, independent of caller storage. */
} peer;

static void tick(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        Com_MainFunctionTx_Host();
    }
}

static void send(Com_SignalIdType id, uint8 value)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(id, &value));
}

/* Every failed request must preserve the caller's available-byte output. */
static void copy(PduIdType id, uint8 *bytes, PduLengthType length,
                 const RetryInfoType *retry, BufReq_ReturnType expected,
                 PduLengthType remaining)
{
    PduInfoType part = { bytes, NULL_PTR, length };
    PduLengthType space = 999u;
    TEST_ASSERT_EQUAL_INT(expected,
                          PduR_CanTpCopyTxData(id, &part, retry, &space));
    TEST_ASSERT_EQUAL_UINT32((expected == BUFREQ_OK) ? remaining : 999u, space);
}

Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_LESS_THAN_UINT16(CANTP_TX_NSDU_COUNT, TxPduId);
    ++peer.sends[TxPduId];
    if (TxPduId == LOWER_STREAM) {
        peer.length = PduInfoPtr->SduLength;
        TEST_ASSERT_NOT_NULL(PduInfoPtr->MetaDataPtr);
        (void)memcpy(peer.address, PduInfoPtr->MetaDataPtr,
                     sizeof(peer.address));
        if (peer.inline_success) {
            uint8 bytes[8];
            copy(RETURN_STREAM, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
            TEST_ASSERT_BITS_HIGH(1u, bytes[7]);
            PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
            TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
        }
    } else if ((TxPduId == LOWER_REPEAT) && peer.inline_success) {
        uint8 bytes[8];
        copy(Aosar_TpTxBindings[TxPduId].CallbackId, bytes, sizeof(bytes),
             NULL_PTR, BUFREQ_OK, 0u);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(PduInfoPtr->SduDataPtr, bytes,
                                      sizeof(bytes));
        PduR_CanTpTxConfirmation(Aosar_TpTxBindings[TxPduId].CallbackId, E_OK);
    }
    return peer.reject ? E_NOT_OK : E_OK;
}

Std_ReturnType CanTp_CancelTransmit(PduIdType TxPduId)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(LOWER_STREAM, TxPduId);
    ++peer.cancels;
    if (peer.cancel) {
        PduR_CanTpTxConfirmation(Aosar_TpTxBindings[TxPduId].CallbackId,
                                 E_NOT_OK);
        return E_OK;
    }
    return E_NOT_OK;
}

/* Reject the first event. The second has no timeout callback of its own. */
Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    const boolean passed = EventStatus == DEM_EVENT_STATUS_PREPASSED;
    TEST_ASSERT_TRUE(passed || (EventStatus == DEM_EVENT_STATUS_PREFAILED));
    if (EventId == 23u) {
        if (passed) {
            ++peer.repeats;
        } else {
            ++peer.repeat_failures;
        }
        return E_OK;
    }
    unsigned *reports = passed ? &peer.passed : &peer.failed;
    TEST_ASSERT_EQUAL_UINT16(((*reports % 2u) == 0u) ? 65535u : 1u, EventId);
    if (!passed) {
        TEST_ASSERT_EQUAL_UINT((*reports / 2u) + 1u, peer.timeouts);
    } else if ((EventId == 1u) &&
               ((peer.resend == DEM_RESEND) || (peer.resend == DEM_RESTART))) {
        /* A synchronous BSW monitor callback may start a new activation. */
        const boolean restart = peer.resend == DEM_RESTART;
        peer.resend = NO_RESEND;
        if (restart) {
            Com_IpduGroupStop(0u);
            Com_IpduGroupStart(0u, TRUE);
        }
        send(FLAG, 9u);
    }
    ++(*reports);
    return (EventId == 65535u) ? E_NOT_OK : E_OK;
}

static boolean hook(PduIdType id, PduInfoType *info)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(STREAM, id);
    /* Both the preview and submission borrow a full Mixed 29 address. */
    TEST_ASSERT_NOT_NULL(info->MetaDataPtr);
    peer.hook_extension = info->MetaDataPtr[4];
    info->SduDataPtr[0] ^= 0x80u;
    if (peer.write_in_hook) {
        send(FLAG, 0x43u);
    }
    ++peer.hooks;
    return peer.hooks != peer.veto;
}

static void expired(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(42u, handle);
    peer.reports_at_timeout = host_det_count();
    ++peer.timeouts;
    if (peer.trigger_on_timeout) {
        const uint8 next[] = { 9u, 0u, 8u, 0u, 7u };
        TEST_ASSERT_EQUAL_UINT8(E_OK,
                                Com_TriggerIPDUSendWithMetaData(STREAM, next));
    }
}

static void acknowledged(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((handle >= 20u) && (handle <= 23u));
    ++peer.acks[handle - 20u];
    if (peer.resend == ACK_RESEND) {
        /* The old TP snapshot must already be released inside the ack. */
        const PduIdType id = (handle == 23u) ? RETURN_MARKED : RETURN_STREAM;
        copy(id, NULL_PTR, 0u, NULL_PTR, BUFREQ_E_NOT_OK, 0u);
        peer.resend = NO_RESEND;
        send((handle == 23u) ? MARK : FLAG, 9u);
    }
}

const Com_TxAckCallbackType Com_TxAckCallbacks[COM_TX_ACK_CALLBACK_COUNT] = {
    &acknowledged
};

static void stopped(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((handle >= 10u) && (handle <= 12u));
    ++peer.errors[handle - 10u];
}

const Com_TxIpduCalloutType Com_TxIpduCallouts[COM_TX_CALLOUT_COUNT] = {
    &hook
};

#ifdef AOSAR_TEST_FULL_TIMEOUT_TABLE
static void unexpected_timeout(CbkHandleIdType handle)
{
    (void)handle;
    TEST_FAIL_MESSAGE("Timeout dispatched to a lower slot");
}

/* Three runs of 1 + 4 + ... + 16384 populate every earlier slot.
 * Use C99 initializers without compiler-specific range designators. */
#define SLOT_1     &unexpected_timeout
#define SLOT_4     SLOT_1, SLOT_1, SLOT_1, SLOT_1
#define SLOT_16    SLOT_4, SLOT_4, SLOT_4, SLOT_4
#define SLOT_64    SLOT_16, SLOT_16, SLOT_16, SLOT_16
#define SLOT_256   SLOT_64, SLOT_64, SLOT_64, SLOT_64
#define SLOT_1024  SLOT_256, SLOT_256, SLOT_256, SLOT_256
#define SLOT_4096  SLOT_1024, SLOT_1024, SLOT_1024, SLOT_1024
#define SLOT_16384 SLOT_4096, SLOT_4096, SLOT_4096, SLOT_4096
#define LOWER_SLOTS \
    SLOT_16384, SLOT_4096, SLOT_1024, SLOT_256, SLOT_64, SLOT_16, SLOT_4, SLOT_1
#endif /* defined(AOSAR_TEST_FULL_TIMEOUT_TABLE) */

const Com_TxTimeoutCallbackType
    Com_TxTimeoutCallbacks[COM_TX_TIMEOUT_CALLBACK_COUNT] = {
#ifdef AOSAR_TEST_FULL_TIMEOUT_TABLE
        LOWER_SLOTS, LOWER_SLOTS, LOWER_SLOTS,
#endif /* defined(AOSAR_TEST_FULL_TIMEOUT_TABLE) */
        &expired
    };

#ifdef AOSAR_TEST_FULL_TIMEOUT_TABLE
/* TP-30. A shortened count must not hide a missing last function.
 * Keep the copy off the stack and leave the application table intact. */
static void test_last_timeout_binding(void)
{
    static Com_TxTimeoutCallbackType slots[COM_TX_TIMEOUT_CALLBACK_COUNT];
    (void)memcpy(slots, Com_TxTimeoutCallbacks, sizeof(slots));
    slots[COM_TX_TIMEOUT_CALLBACK_COUNT - 1u] = NULL;
    TEST_ASSERT_TRUE(
        Com_CallbacksBound(slots, COM_TX_TIMEOUT_CALLBACK_COUNT - 1u));
    TEST_ASSERT_FALSE(Com_CallbacksBound(slots, COM_TX_TIMEOUT_CALLBACK_COUNT));
}
#endif /* defined(AOSAR_TEST_FULL_TIMEOUT_TABLE) */

void setUp(void)
{
    (void)memset(&peer, 0, sizeof(peer));
    host_schm_reset();
    host_det_clear();
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_INT(COM_INIT, Com_GetStatus());
    /* Keep Com_Init's image so later layout checks cannot mask corruption. */
    Com_IpduGroupStart(0u, FALSE);
}

void tearDown(void)
{
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

/* Each validation needs fresh assignment flags and a fresh TP budget. */
static boolean valid_tp_layout(const Com_TxIPduConfigType *ipdu,
                               uint32 *timeoutTicks)
{
    uint8 occupied[COM_TX_TP_MAX_LENGTH];
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };
    Com_LayoutCheckType check = { .Occupied = occupied,
                                  .MaskBytes = sizeof(occupied),
                                  .TpCapacity = COM_TX_TP_BYTES };
    return Com_ValidateTxLayout(ipdu, assigned, &check, timeoutTicks);
}

/* TP-02. A legal address size also needs a metadata binding. */
static boolean valid_layout(uint8 length_bytes,
                            const Com_MetaDataConfigType *item)
{
    Com_TxIPduConfigType ipdu = Com_TxIPdus[STREAM];
    uint32 timeoutTicks = 0u;
    ipdu.TpAddressLength = length_bytes;
    ipdu.MetaData = item;
    return valid_tp_layout(&ipdu, &timeoutTicks);
}

/* A first interval alone cannot enable TP cancellation. */
static void test_cancel_requires_monitoring(void)
{
    Com_TxIPduConfigType ipdu = Com_TxIPdus[CYCLE];
    uint32 timeoutTicks = 1u;
    ipdu.FirstTimeoutTicks = 6u;
    TEST_ASSERT_TRUE(valid_tp_layout(&ipdu, &timeoutTicks));
    TEST_ASSERT_EQUAL_UINT32(0u, timeoutTicks);
    ipdu.CancelOnTimeout = TRUE;
    TEST_ASSERT_FALSE(valid_tp_layout(&ipdu, &timeoutTicks));

    /* STREAM enables cancellation with a monitored dynamic tail. */
    TEST_ASSERT_TRUE(valid_tp_layout(&Com_TxIPdus[STREAM], &timeoutTicks));
    TEST_ASSERT_EQUAL_UINT32(4u, timeoutTicks);

    /* A positive period alone cannot give CanIf a cancellation service.
     * Check only the frame layout, not the fixture's TP-only source map. */
    ipdu = Com_TxIPdus[REPEAT];
    ipdu.Layout.Type = COM_NORMAL;
    ipdu.TpSlot = 0u;
    TEST_ASSERT_TRUE(valid_tp_layout(&ipdu, &timeoutTicks));
    TEST_ASSERT_EQUAL_UINT32(10u, timeoutTicks);
    ipdu.CancelOnTimeout = TRUE;
    TEST_ASSERT_FALSE(valid_tp_layout(&ipdu, &timeoutTicks));
}

/* Address items use the little-endian host order. The extension is a
 * standalone byte, never part of the preceding 16-bit target. */
static void test_default_address(void)
{
    Com_MetaDataValueType value = { { 255u, 0u, 255u, 0u, 255u } };
    Com_MetaDataConfigType item = address;
    item.DefaultValue = &value;
    TEST_ASSERT_TRUE(valid_layout(5u, &item));
    value.Bytes[0] = 0u;
    value.Bytes[1] = 1u;
    TEST_ASSERT_FALSE(valid_layout(5u, &item));
    item.Items[0] = COM_TARGET_ADDRESS_16;
    item.Items[1] = COM_NO_ITEM;
    item.Items[2] = COM_NO_ITEM;
    TEST_ASSERT_FALSE(valid_layout(2u, &item));
    item.Items[0] = COM_ADDRESS_EXTENSION_8;
    TEST_ASSERT_TRUE(valid_layout(1u, &item));
    value.Bytes[1] = 0u;
    value.Bytes[2] = 0u;
    value.Bytes[3] = 1u;
    item.Items[0] = COM_TARGET_ADDRESS_16;
    TEST_ASSERT_TRUE(valid_layout(2u, &item));
    item = address;
    item.DefaultValue = &value;
    TEST_ASSERT_FALSE(valid_layout(5u, &item));
    item.Items[2] = COM_NO_ITEM;
    TEST_ASSERT_FALSE(valid_layout(4u, &item));
    value.Bytes[3] = 0u;
    TEST_ASSERT_TRUE(valid_layout(4u, &item));
    item.DefaultValue = NULL_PTR;
    TEST_ASSERT_FALSE(valid_layout(4u, &item));
}

/* Compare the common item check against the additional Tx width limit.
 * Write each candidate in native byte order, including unused bytes. */
static void test_address_widths(void)
{
    Com_MetaDataValueType value = { { 0u } };
    Com_MetaDataConfigType item = address;
    item.DefaultValue = &value;
    Com_TxIPduConfigType row = Com_TxIPdus[STREAM];
    row.MetaData = &item;
    for (uint8 width = 0u; width <= 5u; ++width) {
        row.TpAddressLength = width;
        item.Items[0] = (width == 1u)   ? COM_ADDRESS_EXTENSION_8
                        : (width == 2u) ? COM_TARGET_ADDRESS_16
                                        : COM_SOURCE_ADDRESS_16;
        item.Items[1] = (width >= 4u) ? COM_TARGET_ADDRESS_16 : COM_NO_ITEM;
        item.Items[2] = (width == 5u) ? COM_ADDRESS_EXTENSION_8 : COM_NO_ITEM;
        const boolean shape = (width != 0u) && (width != 3u);
        for (uint32 offset = 0u; offset <= 2u; offset += 2u) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
            const uint32 low = offset;
            const uint32 high = offset + 1u;
#else
            const uint32 low = offset + 1u;
            const uint32 high = offset;
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
            value = (Com_MetaDataValueType){ { 0u, 0u, 0u, 0u, 0xC3u } };
            for (uint32 n = 0u; n <= UINT16_MAX; ++n) {
                value.Bytes[low] = (uint8)(n & 0xFFu);
                value.Bytes[high] = (uint8)(n >> 8u);
                const boolean fits = (width < (offset + 2u)) || (n <= 255u);
                TEST_ASSERT_EQUAL(shape,
                                  Com_ValidateTpAddress(TRUE, &item, width));
                TEST_ASSERT_EQUAL(shape && fits, Com_ValidateTxAddress(&row));
            }
        }
    }
}

/* ADR-17. This ECU has TP only on Tx. The NORMAL receive path
 * still shares its item representation with the TP sender. Validate
 * each candidate with a fresh layout pass, before slot assignment. */
static void test_frame_items(void)
{
    Com_RxIPduConfigType input = Com_RxIPdus[0];
    Com_MetaDataConfigType item = address;
    input.MetaData = &item;
    item.Items[2] = COM_NO_ITEM;
    Com_RxLayoutStateType state = { 0 };
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&input, 1u, &state));
    item.Items[0] = COM_CAN_ID_32;
    state = (Com_RxLayoutStateType){ 0 };
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&input, 1u, &state));
    item.Items[1] = COM_NO_ITEM;
    state = (Com_RxLayoutStateType){ 0 };
    TEST_ASSERT_TRUE(Com_ValidateRxIPdu(&input, 1u, &state));

    /* Reuse the cycle signal in a frame layout to exercise Tx as well. */
    Com_TxIPduConfigType output = Com_TxIPdus[CYCLE];
    output.Layout.Type = COM_NORMAL;
    output.TpSlot = 0u;
    output.MetaData = &item;
    uint32 timeoutTicks = 1u;
    boolean assigned[COM_TX_SIGNAL_COUNT] = { [0] = FALSE };
    TEST_ASSERT_TRUE(Com_ValidateTxIPdu(&output, assigned, &timeoutTicks));
    TEST_ASSERT_EQUAL_UINT32(0u, timeoutTicks);
    (void)memset(assigned, 0, sizeof(assigned));
    item.Items[0] = COM_SOURCE_ADDRESS_16;
    item.Items[1] = COM_TARGET_ADDRESS_16;
    TEST_ASSERT_FALSE(Com_ValidateTxIPdu(&output, assigned, &timeoutTicks));
}

static void test_address_layout(void)
{
    TEST_ASSERT_TRUE(valid_layout(0u, NULL_PTR));
    /* ADR-17. Check the unused suffix as well as equal-width items. */
    Com_MetaDataConfigType item = address;
    TEST_ASSERT_FALSE(valid_layout(4u, &item));
    item.Items[2] = COM_NO_ITEM;
    TEST_ASSERT_TRUE(valid_layout(4u, &item));
    TEST_ASSERT_FALSE(valid_layout(5u, &item));
    item.Items[0] = COM_TARGET_ADDRESS_16;
    item.Items[1] = COM_SOURCE_ADDRESS_16;
    TEST_ASSERT_FALSE(valid_layout(4u, &item));
    item.Items[1] = COM_NO_ITEM;
    TEST_ASSERT_TRUE(valid_layout(2u, &item));
    item.Items[0] = COM_ADDRESS_EXTENSION_8;
    TEST_ASSERT_TRUE(valid_layout(1u, &item));
    item.Items[0] = COM_CAN_ID_32;
    TEST_ASSERT_FALSE(valid_layout(4u, &item));
    item.Items[0] = COM_NO_ITEM;
    TEST_ASSERT_FALSE(valid_layout(4u, &item));
    TEST_ASSERT_TRUE(valid_layout(5u, &address));
    TEST_ASSERT_FALSE(valid_layout(0u, &address));
    TEST_ASSERT_FALSE(valid_layout(3u, &address));
    TEST_ASSERT_FALSE(valid_layout(6u, &address));
    TEST_ASSERT_FALSE(valid_layout(5u, NULL_PTR));
}

/* TP-17/18/29. The first fragment ends before the update bit. */
static void test_frozen(void)
{
    uint8 payload[512];
    for (unsigned i = 0u; i < sizeof(payload); ++i) {
        payload[i] = (uint8)i;
    }
    uint8 persistent[] = { 1u, 0u, 2u, 0u, 3u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignalWithMetaData(TAIL, payload,
                                                                sizeof(payload),
                                                                persistent));
    send(FLAG, 0x12u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT32(520u, peer.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(persistent, peer.address,
                                  sizeof(peer.address));
    uint8 frame[521];
    copy(RETURN_STREAM, frame, 6u, NULL_PTR, BUFREQ_OK, 514u);
    TEST_ASSERT_EQUAL_HEX8(0x92u, frame[0]);
    const uint8 replacement[] = { 9u, 0u, 5u, 0u, 4u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignalWithMetaData(
                                      TAIL, &payload[1], 3u, replacement));
    frame[6] = 0x5Au;
    copy(RETURN_STREAM, &frame[6], 515u, NULL_PTR, BUFREQ_E_BUSY, 0u);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, frame[6]);
    copy(RETURN_STREAM, &frame[6], 514u, NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_BITS_HIGH(1u, frame[7]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, &frame[8], sizeof(payload));
    TEST_ASSERT_EQUAL_UINT(1u, peer.hooks);
    /* Acceptance alone clears the live bit, even on later failure. */
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(3u);
    TEST_ASSERT_EQUAL_UINT32(11u, peer.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(replacement, peer.address,
                                  sizeof(peer.address));
    copy(RETURN_STREAM, frame, 11u, NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_BITS_LOW(1u, frame[7]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&payload[1], &frame[8], 3u);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
}

/* DIAG-05. Only this host test injects an undefined retry state
 * (MISRA C:2025 R10.5). A valid retry beyond the retained window is
 * a session error and never takes the development stop. */
static void reject_retry_state(void)
{
    /* NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) */
    const RetryInfoType bad = { (TpDataStateType)3u, 0u };
    const size_t before = host_schm_entry_count();
    copy(RETURN_STREAM, NULL_PTR, 0u, &bad, BUFREQ_E_NOT_OK, 0u);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    uint8 byte = 0x5Au;
    copy(RETURN_STREAM, &byte, 1u, &bad, BUFREQ_E_NOT_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, byte);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
}

/* TP-18..20. A failed combined rewind and copy cannot commit the rewind. */
static void test_retry_window(void)
{
    const RetryInfoType pending = { TP_CONFPENDING, 0u };
    const RetryInfoType confirmed = { TP_DATACONF, 0u };
    RetryInfoType rewind_bytes = { TP_DATARETRY, 4u };
    uint8 bytes[9];
    uint8 saved[4];
    send(FLAG, 0x31u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(initial.Bytes, peer.address,
                                  sizeof(peer.address));
    copy(RETURN_STREAM, saved, 4u, &pending, BUFREQ_OK, 4u);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    reject_retry_state();
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    copy(RETURN_STREAM, bytes, 9u, &rewind_bytes, BUFREQ_E_BUSY, 0u);
    copy(RETURN_STREAM, NULL_PTR, 0u, &pending, BUFREQ_OK, 4u);
    copy(RETURN_STREAM, bytes, 4u, &rewind_bytes, BUFREQ_OK, 4u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, bytes, 4u);
    copy(RETURN_STREAM, NULL_PTR, 0u, &confirmed, BUFREQ_OK, 4u);
    rewind_bytes.TxTpDataCnt = 1u;
    copy(RETURN_STREAM, bytes, 1u, &rewind_bytes, BUFREQ_E_NOT_OK, 0u);
    copy(RETURN_STREAM, bytes, 4u, &pending, BUFREQ_OK, 0u);
    rewind_bytes.TxTpDataCnt = 0xFFFFFFFFu;
    copy(RETURN_STREAM, NULL_PTR, 0u, &rewind_bytes, BUFREQ_E_NOT_OK, 0u);
    rewind_bytes.TxTpDataCnt = 1u;
    copy(RETURN_STREAM, NULL_PTR, 0u, &rewind_bytes, BUFREQ_OK, 1u);
    copy(RETURN_STREAM, bytes, 1u, NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_BITS_HIGH(1u, bytes[0]);
    copy(RETURN_STREAM, bytes, 1u, &rewind_bytes, BUFREQ_E_NOT_OK, 0u);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    copy(RETURN_STREAM, NULL_PTR, 0u, NULL_PTR, BUFREQ_E_NOT_OK, 0u);
}

/* DIAG-04. Every skipped I-PDU reports once, also with DET disabled. */
static void check_skipped(size_t index)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(50u, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_HEX8(0x19u, event->api_id);
    TEST_ASSERT_EQUAL_HEX8(0x05u, event->error_id);
}

/* TP-21. A skipped period consumes a slot on the original grid. */
static void test_overlap(void)
{
    Com_IpduGroupStart(1u, TRUE);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_CYCLE]);
    TEST_ASSERT_EQUAL_UINT(1u, host_det_count());
    check_skipped(0u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[1]);
    PduR_CanTpTxConfirmation(RETURN_CYCLE, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[1]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_CYCLE]);
    PduR_CanTpTxConfirmation(RETURN_CYCLE, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.acks[1]);
}

/* DIAG-04. T7 expires STREAM while both the T4 periodic transfer and
 * T5 event are still active. The skipped slots precede the timeout
 * notification and leave both snapshots owned by their first submissions. */
static void test_simultaneous_skips(void)
{
    peer.cancel = TRUE;
    send(FLAG, 0x31u);
    tick(3u);
    Com_IpduGroupStart(1u, TRUE);
    tick(1u);
    send(EVENT, 1u);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT(0u, peer.timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.cancels);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(2u, peer.reports_at_timeout);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
    check_skipped(0u);
    check_skipped(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_CYCLE]);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_REPEAT]);
    uint8 byte;
    copy(RETURN_CYCLE, &byte, 1u, NULL_PTR, BUFREQ_OK, 7u);
    TEST_ASSERT_EQUAL_HEX8(3u, byte);
    copy(RETURN_REPEAT, &byte, 1u, NULL_PTR, BUFREQ_OK, 7u);
    TEST_ASSERT_EQUAL_HEX8(1u, byte);
    PduR_CanTpTxConfirmation(RETURN_CYCLE, E_OK);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[1]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);

    /* T8 resumes the periodic grid and T9/T11 finish the event. */
    send(FLAG, 0x32u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_CYCLE]);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_REPEAT]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    PduR_CanTpTxConfirmation(RETURN_CYCLE, E_OK);
    Com_IpduGroupStop(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
    TEST_ASSERT_EQUAL_UINT(2u, peer.acks[1]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_REPEAT]);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_REPEAT]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_REPEAT]);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[2]);
    TEST_ASSERT_EQUAL_UINT(2u, host_det_count());
}

/* TP-22/23/25. NONE retains explicit work. Only an unexpired MDT reloads. */
static void test_explicit(void)
{
    const uint8 bytes[] = { 3u, 4u, 5u };
    const uint8 persistent[] = { 3u, 0u, 4u, 0u, 5u };
    const uint8 replacement[] = { 6u, 0u, 7u, 0u, 8u };
    uint8 temporary[] = { 6u, 0u, 7u, 0u, 8u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignalWithMetaData(
                                      TAIL, bytes, sizeof(bytes), persistent));
    Com_SwitchIpduTxMode(STREAM, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(persistent, peer.address,
                                  sizeof(peer.address));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(STREAM, temporary));
    TEST_ASSERT_EQUAL_UINT8(temporary[4], peer.hook_extension);
    temporary[0] = 0u;
    temporary[4] = 0u;
    /* An entry veto cannot replace the pending temporary address. */
    peer.veto = peer.hooks + 1u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerIPDUSend(STREAM));
    tick(1u);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_STREAM]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(replacement, peer.address,
                                  sizeof(peer.address));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(persistent, peer.address,
                                  sizeof(peer.address));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(1u);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_NOT_OK);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(4u, peer.sends[LOWER_STREAM]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
}

/* TP-24. Entry edits are disposable and neither veto queues a retry. */
static void test_veto(void)
{
    peer.veto = 1u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerIPDUSend(STREAM));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.hooks);
    peer.veto = 3u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.hooks);
    TEST_ASSERT_EQUAL_UINT(0u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(1u);
    uint8 first;
    copy(RETURN_STREAM, &first, 1u, NULL_PTR, BUFREQ_OK, 7u);
    TEST_ASSERT_EQUAL_HEX8(0x81u, first);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
}

/* TP-26/28. The old result cannot credit the replacement sequence. */
static void test_sequence(void)
{
    send(EVENT, 4u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.sends[LOWER_REPEAT]);
    send(EVENT, 1u);
    tick(1u);
    Com_SwitchIpduTxMode(REPEAT, FALSE);
    Com_SwitchIpduTxMode(REPEAT, TRUE);
    send(EVENT, 2u);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    TEST_ASSERT_EQUAL_UINT(1u, peer.repeats);
    peer.inline_success = TRUE;
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_REPEAT]);
    send(EVENT, 2u);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_REPEAT]);
    TEST_ASSERT_EQUAL_UINT(3u, peer.repeats);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(4u, peer.sends[LOWER_REPEAT]);
    tick(6u);
    TEST_ASSERT_EQUAL_UINT(4u, peer.sends[LOWER_REPEAT]);
    TEST_ASSERT_EQUAL_UINT(4u, peer.repeats);
    TEST_ASSERT_EQUAL_UINT(0u, peer.repeat_failures);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[2]);
    TEST_ASSERT_EQUAL_UINT(0u, host_det_count());
}

/* TP-26. Two successes before T10 cannot prevent expiry. A late result
 * releases the third image without credit. A new event needs all three. */
static void check_partial_expiry(Std_ReturnType result)
{
    send(EVENT, 1u);
    tick(1u);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.repeats);
    tick(2u);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.repeats);
    tick(6u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_REPEAT]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.repeat_failures);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.repeat_failures);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    tick(2u);
    PduR_CanTpTxConfirmation(RETURN_REPEAT, result);
    TEST_ASSERT_EQUAL_UINT(1u, peer.repeat_failures);
    TEST_ASSERT_EQUAL_UINT(2u, peer.repeats);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.cancels);
    send(EVENT, 2u);
    peer.inline_success = TRUE;
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(4u, peer.repeats);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[2]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(6u, peer.sends[LOWER_REPEAT]);
    TEST_ASSERT_EQUAL_UINT(5u, peer.repeats);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[2]);
    tick(10u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.repeat_failures);
}

static void test_late_repeat_success(void)
{
    check_partial_expiry(E_OK);
}

static void test_late_repeat_failure(void)
{
    check_partial_expiry(E_NOT_OK);
}

/* Stop after one to three successes. Only the last may arrive inline. */
static void stop_after_successes(unsigned count, boolean inlineLast)
{
    const unsigned prior = peer.acks[2];
    send(EVENT, 0x52u);
    for (unsigned n = 0u; n < count; ++n) {
        const unsigned before = peer.sends[LOWER_REPEAT];
        peer.inline_success = inlineLast && ((n + 1u) == count);
        tick((n == 0u) ? 1u : 2u);
        TEST_ASSERT_EQUAL_UINT(before + 1u, peer.sends[LOWER_REPEAT]);
        if (!peer.inline_success) {
            TEST_ASSERT_EQUAL_UINT(prior, peer.acks[2]);
            PduR_CanTpTxConfirmation(RETURN_REPEAT, E_OK);
        }
        TEST_ASSERT_EQUAL_UINT((n == 2u) ? prior + 1u : prior, peer.acks[2]);
    }
    Com_IpduGroupStop(0u);
}

/* TP-26/32. Only the third success confirms the user's DIRECT request.
 * Check both inline and asynchronous intermediate and final results. */
static void test_sequence_stop(void)
{
    stop_after_successes(1u, TRUE);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[2]);
    Com_IpduGroupStart(0u, TRUE);
    stop_after_successes(2u, FALSE);
    TEST_ASSERT_EQUAL_UINT(2u, peer.errors[2]);
    Com_IpduGroupStart(0u, TRUE);
    stop_after_successes(3u, FALSE);
    TEST_ASSERT_EQUAL_UINT(2u, peer.errors[2]);
    Com_IpduGroupStart(0u, TRUE);
    stop_after_successes(3u, TRUE);
    TEST_ASSERT_EQUAL_UINT(2u, peer.errors[2]);
}

/* TP-25/30/31. T1 starts the deadline. T5 starts a new MDT but keeps
 * T7 as the deadline. The expiry callback's address belongs to a later tick. */
static void test_cancel_release(void)
{
    const uint8 waiting[] = { 1u, 0u, 3u, 0u, 5u };
    const uint8 next[] = { 9u, 0u, 8u, 0u, 7u };
    send(FLAG, 1u);
    tick(1u);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_NOT_OK);
    tick(3u);
    send(FLAG, 2u);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(STREAM, waiting));
    peer.cancel = TRUE;
    peer.trigger_on_timeout = TRUE;
    TEST_ASSERT_EQUAL_UINT(0u, peer.failed);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.failed);
    TEST_ASSERT_EQUAL_UINT(0u, peer.passed);
    TEST_ASSERT_EQUAL_UINT(1u, peer.cancels);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    /* SWS_Com_00812 releases the postponed request in this same tick. */
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(waiting, peer.address, sizeof(peer.address));
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(4u, peer.sends[LOWER_STREAM]);
#else
    /* SWS_Com_00775 expires the old request before the callback. */
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_STREAM]);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(next, peer.address, sizeof(peer.address));
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
}

#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
/* TP-27/30. A refused cancellation leaves the accepted snapshot readable. */
static void test_retry_deadline(void)
{
    peer.reject = TRUE;
    send(FLAG, 0x11u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT32(8u, peer.length);
    peer.reject = FALSE;
    const uint8 next[3] = { 1u, 5u, 9u };
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(TAIL, next, 3u));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT32(11u, peer.length);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.timeouts);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, peer.cancels);
    uint8 bytes[11];
    copy(RETURN_STREAM, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_BITS_HIGH(1u, bytes[7]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(next, &bytes[8], 3u);
    tick(7u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, peer.cancels);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_NOT_OK);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
}

/* TP-23/27. Keep the temporary address on Retry while sampling new data. */
static void test_retry_address(void)
{
    const uint8 bytes[] = { 6u, 7u };
    const uint8 next[] = { 6u, 0u, 7u, 0u, 8u };
    const uint8 override[] = { 0x10u, 0u, 0x20u, 0u, 0x30u };
    peer.reject = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(STREAM, override));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    peer.reject = FALSE;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(TAIL, bytes, sizeof(bytes), next));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    TEST_ASSERT_EQUAL_UINT32(10u, peer.length);
    TEST_ASSERT_EQUAL_UINT8(override[4], peer.hook_extension);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(override, peer.address, sizeof(peer.address));
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(STREAM));
    tick(3u);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(next, peer.address, sizeof(peer.address));
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.acks[0]);
}

#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */

/* The initial byte repeats through the second TP chunk. Signal data
 * and the cleared update bit at position 568 take precedence. */
static void test_tp_initial_image(void)
{
    uint8 bytes[64];
    Com_IpduGroupStop(0u);
    Com_IpduGroupStart(0u, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(MARKED));
    tick(1u);
    copy(RETURN_MARKED, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 8u);
    TEST_ASSERT_EQUAL_HEX8(0xB6u, bytes[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xB5u, &bytes[1], 63u);
    copy(RETURN_MARKED, bytes, 8u, NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xB5u, bytes, 7u);
    TEST_ASSERT_EQUAL_HEX8(0xB4u, bytes[7]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
}

/* Two groups share MARKED. The second activation must not reset the
 * payload. Rewind only bytes still pending across the 64-byte boundary. */
static void test_shared_marked_restart(void)
{
    uint8 bytes[72];
    const RetryInfoType pending = { TP_CONFPENDING, 0u };
    const RetryInfoType whole = { TP_DATARETRY, 65u };
    const RetryInfoType partial = { TP_DATARETRY, 9u };

    send(MARK, 0xCu);
    Com_IpduGroupStart(1u, TRUE);
    Com_IpduGroupStop(0u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_MARKED]);
    copy(RETURN_MARKED, bytes, 65u, &pending, BUFREQ_OK, 7u);
    TEST_ASSERT_EQUAL_HEX8(0xBCu, bytes[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xB5u, &bytes[1], 64u);
    (void)memset(bytes, 0, sizeof(bytes));
    copy(RETURN_MARKED, bytes, 65u, &whole, BUFREQ_OK, 7u);
    TEST_ASSERT_EQUAL_HEX8(0xBCu, bytes[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xB5u, &bytes[1], 64u);
    copy(RETURN_MARKED, bytes, 16u, &partial, BUFREQ_OK, 0u);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xB5u, bytes, 16u);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_NOT_OK);

    /* The last stop and a preserving restart release the update bit. */
    Com_IpduGroupStop(1u);
    Com_IpduGroupStart(0u, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(MARKED));
    tick(1u);
    copy(RETURN_MARKED, bytes, 71u, NULL_PTR, BUFREQ_OK, 1u);
    copy(RETURN_MARKED, &bytes[71], 1u, NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0xBCu, bytes[0]);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xB5u, &bytes[1], 70u);
    TEST_ASSERT_EQUAL_HEX8(0xB4u, bytes[71]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
}

/* TP-28/29. A negative result keeps the bit without retrying the transfer. */
static void test_confirmation_bit(void)
{
    send(MARK, 9u);
    for (unsigned i = 0u; i < 3u; ++i) {
        if (i != 0u) {
            TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(MARKED));
        }
        tick(1u);
        uint8 data[64];
        copy(RETURN_MARKED, data, 64u, NULL_PTR, BUFREQ_OK, 8u);
        TEST_ASSERT_EQUAL_HEX8(0xB9u, data[0]);
        copy(RETURN_MARKED, data, 8u, NULL_PTR, BUFREQ_OK, 0u);
        TEST_ASSERT_EQUAL_HEX8((i == 2u) ? 0xB4u : 0xB5u, data[7]);
        PduR_CanTpTxConfirmation(RETURN_MARKED, (i == 0u) ? E_NOT_OK : E_OK);
        tick(1u);
        TEST_ASSERT_EQUAL_UINT(i + 1u, peer.sends[LOWER_MARKED]);
    }
}

/* SWS_Com_00879, SWS_Com_00445. Confirm on the last tick before the
 * six-tick first deadline. Then the four-tick tail beats the nine-tick
 * flag even though only the flag triggers and owns the notification. */
static void test_tp_shortest_window(void)
{
    send(FLAG, 0x31u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_STREAM]);
    tick(5u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(0u, peer.cancels);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.passed);
    tick(3u);
    send(FLAG, 0x42u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(0u, peer.cancels);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, peer.cancels);
    TEST_ASSERT_EQUAL_UINT(2u, peer.failed);
    /* A refused cancellation keeps the submitted image until confirmation. */
    uint8 bytes[8];
    TEST_ASSERT_EQUAL_UINT32(sizeof(bytes), peer.length);
    copy(RETURN_STREAM, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0xC2u, bytes[0]);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(1u, peer.cancels);
    /* Late success releases the image with no running deadline. */
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.passed);
    TEST_ASSERT_EQUAL_UINT(2u, peer.failed);
}

/* TP-30/31. Source 2 maps to CanTp 5, return 1 maps to Com 0. */
static void test_cancel(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComCancelTransmit(4u));
    TEST_ASSERT_EQUAL_UINT(0u, peer.cancels);
    send(FLAG, 0x52u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, PduR_ComCancelTransmit(2u));
    peer.cancel = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, PduR_ComCancelTransmit(2u));
    copy(RETURN_STREAM, NULL_PTR, 0u, NULL_PTR, BUFREQ_E_NOT_OK, 0u);
    send(FLAG, 0x53u);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    tick(6u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(3u, peer.cancels);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    copy(RETURN_STREAM, NULL_PTR, 0u, NULL_PTR, BUFREQ_E_NOT_OK, 0u);
    tick(7u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.timeouts);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    send(FLAG, 0x54u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_STREAM]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
}

/* TP-32. Only the last stop drains. New writes survive the stale result. */
static void test_stop(void)
{
    Com_IpduGroupStart(1u, TRUE);
    send(MARK, 7u);
    send(FLAG, 6u);
    tick(1u);
    uint8 bytes[72];
    copy(RETURN_STREAM, bytes, 2u, NULL_PTR, BUFREQ_OK, 6u);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[0]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.errors[1]);
    copy(RETURN_STREAM, bytes, 1u, NULL_PTR, BUFREQ_E_NOT_OK, 0u);
    copy(RETURN_MARKED, bytes, 1u, NULL_PTR, BUFREQ_OK, 71u);
    TEST_ASSERT_EQUAL_HEX8(0xB7u, bytes[0]);
    Com_IpduGroupStop(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[1]);
    Com_IpduGroupStart(0u, TRUE);
    send(MARK, 8u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_MARKED]);
    copy(RETURN_MARKED, bytes, 1u, NULL_PTR, BUFREQ_E_NOT_OK, 0u);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_NOT_OK);
    PduR_CanTpTxConfirmation(RETURN_CYCLE, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[3]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_MARKED]);
    copy(RETURN_MARKED, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0xB8u, bytes[0]);
    TEST_ASSERT_BITS_HIGH(1u, bytes[71]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
    tick(7u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.timeouts);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[1]);
}

/* TP-32. An unsuccessful result releases the session. A successful new
 * submission can still confirm the previously failed user write. */
static void test_stop_after_failure(void)
{
    send(MARK, 6u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_MARKED]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_NOT_OK);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[1]);

    Com_IpduGroupStart(0u, TRUE);
    send(MARK, 7u);
    tick(1u);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(MARKED));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, peer.sends[LOWER_MARKED]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[3]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[3]);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[1]);
}

/* TP-28/29. Both inline callbacks can rewrite STREAM. Finish the old
 * Transmit clearing first. A fresh activation must not inherit MDT. */
static void check_inline_update(ResendAction action)
{
    uint8 bytes[8];
    peer.inline_success = TRUE;
    peer.resend = action;
    send(FLAG, 7u);
    tick(1u);
    TEST_ASSERT_EQUAL_INT(NO_RESEND, peer.resend);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
    TEST_ASSERT_EQUAL_UINT(2u, peer.passed);
    peer.inline_success = FALSE;
    if (action != DEM_RESTART) {
        tick(2u);
        TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_STREAM]);
    }
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_STREAM]);
    copy(RETURN_STREAM, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0x89u, bytes[0]);
    TEST_ASSERT_BITS_HIGH(1u, bytes[7]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.acks[0]);
    TEST_ASSERT_EQUAL_UINT(4u, peer.passed);
    TEST_ASSERT_EQUAL_UINT(0u, peer.failed);
}

static void test_inline_ack_update(void)
{
    check_inline_update(ACK_RESEND);
}

static void test_inline_dem_update(void)
{
    check_inline_update(DEM_RESEND);
}

static void test_inline_dem_restart(void)
{
    check_inline_update(DEM_RESTART);
}

/* TP-29. The callback can write the next image immediately. The previous
 * confirmation must leave its update bit set and a duplicate earns no ack. */
static void test_ack_resubmission(void)
{
    uint8 bytes[72];
    peer.resend = ACK_RESEND;
    send(MARK, 7u);
    tick(1u);
    copy(RETURN_MARKED, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0xB7u, bytes[0]);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[3]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[3]);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, peer.sends[LOWER_MARKED]);
    copy(RETURN_MARKED, bytes, sizeof(bytes), NULL_PTR, BUFREQ_OK, 0u);
    TEST_ASSERT_EQUAL_HEX8(0xB9u, bytes[0]);
    TEST_ASSERT_BITS_HIGH(1u, bytes[71]);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
    PduR_CanTpTxConfirmation(RETURN_MARKED, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, peer.acks[3]);
}

/* TP-32. The old result covers only the write sampled before the hook. */
static void test_pending_stop(void)
{
    send(FLAG, 0x21u);
    peer.write_in_hook = TRUE;
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(0u, peer.acks[0]);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.errors[0]);
    TEST_ASSERT_EQUAL_UINT(1u, peer.acks[0]);
}

#if (COM_DEV_ERROR_DETECT) == STD_OFF
/* Invalid requests leave both the caller's result and the session untouched. */
static void test_rejections(void)
{
    uint8 byte = 0x5Au;
    PduLengthType remaining = 99u;
    PduInfoType part = { NULL_PTR, NULL_PTR, 1u };
    send(FLAG, 7u);
    tick(1u);
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_CopyTxData(STREAM, &part, NULL_PTR, &remaining));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        Com_CopyTxData(STREAM, NULL_PTR, NULL_PTR, &remaining));
    part.SduDataPtr = &byte;
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_CopyTxData(STREAM, &part, NULL_PTR, NULL_PTR));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        Com_CopyTxData(COM_TX_IPDU_COUNT, &part, NULL_PTR, &remaining));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(STREAM, &part));
    Com_TxConfirmation(STREAM, E_OK);
    PduR_CanTpTxConfirmation(RETURN_STREAM, 2u);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, byte);
    TEST_ASSERT_EQUAL_UINT32(99u, remaining);
    copy(RETURN_STREAM, &byte, 1u, NULL_PTR, BUFREQ_OK, 7u);
    TEST_ASSERT_EQUAL_HEX8(0x87u, byte);
    PduR_CanTpTxConfirmation(RETURN_STREAM, E_OK);
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_CopyTxData(STREAM, &part, NULL_PTR, &remaining));
    TEST_ASSERT_EQUAL_UINT32(99u, remaining);
    Com_Init(NULL_PTR);
}
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */

#if (PDUR_DEV_ERROR_DETECT) == STD_OFF
static void test_missing_address(void)
{
    uint8 bytes[8] = { 0u };
    const PduInfoType info = { bytes, NULL_PTR, sizeof(bytes) };
    TEST_ASSERT_EQUAL_UINT8(
        E_NOT_OK, PduR_ComTransmit(Com_TxIPdus[STREAM].PduRId, &info));
    TEST_ASSERT_EQUAL_UINT(0u, peer.sends[LOWER_STREAM]);
}
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_OFF */

#if (COM_DEV_ERROR_DETECT) == STD_ON
/* DIAG-05. Start a real session before injecting the invalid retry. */
static void test_retry_state_stop(void)
{
    send(FLAG, 0x31u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, peer.sends[LOWER_STREAM]);
    reject_retry_state();
}
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */

int main(int argc, char **argv)
{
    if (!valid_tp_tx(Aosar_TpTxBindings, PduR_TpTxConfirmations)) {
        return 1;
    }
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        PduLengthType space;
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "uninit") == 0) {
            (void)Com_CopyTxData(STREAM, NULL_PTR, NULL_PTR, &space);
        }
        PduR_Init(NULL_PTR);
#if (COM_DEV_ERROR_DETECT) == STD_ON
        if (strcmp(argv[1], "retry-state") == 0) {
            UNITY_BEGIN();
            RUN_TEST(test_retry_state_stop);
            return UNITY_END();
        }
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */
        Com_Init(NULL_PTR);
        if (strcmp(argv[1], "address") == 0) {
            uint8 bytes[8] = { 0u };
            const PduInfoType info = { bytes, NULL_PTR, sizeof(bytes) };
            (void)PduR_ComTransmit(Com_TxIPdus[STREAM].PduRId, &info);
        } else if (strcmp(argv[1], "callback") == 0) {
            PduR_CanTpTxConfirmation(PDUR_TP_TX_ROUTE_COUNT, E_OK);
        } else if (strcmp(argv[1], "outcome") == 0) {
            PduR_CanTpTxConfirmation(RETURN_STREAM, 2u);
        } else if (strcmp(argv[1], "copy") == 0) {
            (void)Com_CopyTxData(STREAM, NULL_PTR, NULL_PTR, &space);
        } else {
            Com_TpTxConfirmation(COM_TX_IPDU_COUNT, E_OK);
        }
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    Det_Init(&host_det_config);
    Det_Start();
    PduR_Init(NULL_PTR);
    UNITY_BEGIN();
#ifdef AOSAR_TEST_FULL_TIMEOUT_TABLE
    RUN_TEST(test_last_timeout_binding);
#endif /* defined(AOSAR_TEST_FULL_TIMEOUT_TABLE) */
    RUN_TEST(test_return_ids);
    RUN_TEST(test_cantp_cancellation);
    RUN_TEST(test_cancel_requires_monitoring);
#if (PDUR_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_missing_address);
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_OFF */
    RUN_TEST(test_frame_items);
    RUN_TEST(test_address_layout);
    RUN_TEST(test_default_address);
    RUN_TEST(test_address_widths);
    RUN_TEST(test_frozen);
    RUN_TEST(test_retry_window);
    RUN_TEST(test_overlap);
    RUN_TEST(test_simultaneous_skips);
    RUN_TEST(test_explicit);
    RUN_TEST(test_veto);
    RUN_TEST(test_sequence);
    RUN_TEST(test_late_repeat_success);
    RUN_TEST(test_late_repeat_failure);
    RUN_TEST(test_sequence_stop);
    RUN_TEST(test_cancel_release);
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    RUN_TEST(test_retry_deadline);
    RUN_TEST(test_retry_address);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    RUN_TEST(test_tp_initial_image);
    RUN_TEST(test_shared_marked_restart);
    RUN_TEST(test_confirmation_bit);
    RUN_TEST(test_tp_shortest_window);
    RUN_TEST(test_cancel);
    RUN_TEST(test_stop);
    RUN_TEST(test_stop_after_failure);
    RUN_TEST(test_pending_stop);
    RUN_TEST(test_ack_resubmission);
    RUN_TEST(test_inline_ack_update);
    RUN_TEST(test_inline_dem_update);
    RUN_TEST(test_inline_dem_restart);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_rejections);
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    return UNITY_END();
}
