/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_frames.c
 * @brief Exercise transport routing with a synchronous Com peer.
 */
#include "Aosar_HostCan.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "CanSM_CanIf.h"
#include "CanTp.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "Platform_Types.h"
#include "PduR.h"
#include "PduR_Com.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "SchM_CanTp.h"
#include "Std_Types.h"
#include "cantp_service.h"
#include "check_cantp.h"
#include "host_det.h"
#include "tp_frames.h"
#include "unity.h"
#if defined(TEST_SEV_ALL) || defined(TEST_SEV_SN) || defined(TEST_SEV_EMPTY)
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) != STD_ON
#error Missing CanTp security event test configuration
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING */
#endif /* Enabled test profiles */
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
#include "IdsM.h"
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */

#include <stddef.h>
#include <string.h>

/* Distinguish local N-SDU IDs, callback IDs, frame slots and CanIf IDs.
 * Frame zero is FD. The first TP source and callback slot are Classical. */
/* This controlled peer also reuses the functional PF in physical
 * timing tests that bypass the ECU checker. Use the stack and static
 * configuration cases for physical PF evidence. */
#define FD_ID (AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG | 0x18CD0000u)
const PduIdType PduR_RxDestinations[2] = { 0u, 1u };
const uint32 PduR_RxDestinationCount = 2u;
const PduIdType PduR_TxDestinations[2] = { 0u, 1u };
const PduIdType PduR_TxConfirmations[2] = { 0u, 1u };
const PduR_TpTxRouteType PduR_TpTxRoutes[2] = { { 3u, TRUE, FALSE },
                                                { 1u, TRUE, TRUE } };
const PduIdType PduR_TpTxConfirmations[2] = { 3u, 2u };
const PduR_TpRxRouteType PduR_TpRxRoutes[2] = { { 3u, TRUE }, { 2u, FALSE } };
const PduIdType LSduR_RxDestinations[2] = { 0u, 1u };
const uint32 LSduR_RxDestinationCount = 2u;
const PduIdType LSduR_TxDestinations[2] = { 0u, 1u };
const PduIdType LSduR_TxConfirmations[2] = { 0u, 1u };
const PduIdType LSduR_TpRxDestinations[2] = { 1u, 0u };
const PduIdType LSduR_TpTxDestinations[2] = { 3u, 2u };
const PduIdType LSduR_TpTxConfirmations[2] = { 1u, 0u };

/* The controlled ECU and both filter copies have two IF and two TP
 * entries. Keep the extent independent of other ECUs' header defaults. */
#define FRAME_RX_COUNT 4u
const CanIf_RxPduConfigType CanIf_RxPdus[FRAME_RX_COUNT] = {
    { .CanId = 1u, .MinLength = 1u },
    { .CanId = 2u, .MinLength = 1u, .LSduRId = 1u },
    { .CanId = FD_ID,
      .MinLength = 1u,
      .LSduRId = 3u,
      .Match = CANIF_RX_MASK,
      .MaskOrUpper = 0xDFFF0000u,
      .UseCanId32 = TRUE },
    { .CanId = 0x321u, .MinLength = 1u, .LSduRId = 2u }
};
const uint32 CanIf_RxPduCount = FRAME_RX_COUNT;
const CanIf_TxPduConfigType CanIf_TxPdus[4] = {
    { .CanId = 1u, .Hth = CANIF_HTH, .Length = 1u },
    { .CanId = 2u, .Hth = CANIF_HTH, .Length = 1u, .ConfirmationId = 1u },
    { .CanId = FD_ID,
      .Hth = CANIF_HTH,
      .Length = 64u,
      .ConfirmationId = 3u,
      .UseCanId32 = TRUE,
      .CanIdMask = 0xFFFF0000u },
    { .CanId = 0x321u, .Hth = CANIF_HTH, .Length = 8u, .ConfirmationId = 2u }
};

static const CanTp_FrameType frames[2] = { { 1u, FD_ID, 64u, TRUE },
                                           { 0u, 0x321u, 8u, FALSE } };
static const CanTp_RxNSduType rx[2] = { { .Link = { .Id = 3u,
                                                    .CallbackId = 1u,
                                                    .Length = 7u,
                                                    .Functional = TRUE,
                                                    .DataFrame = 1u,
                                                    .Padding = TRUE } },
                                        { .Link = { .Id = 1u,
                                                    .Length = 61u,
                                                    .Channel = 1u,
                                                    .Generic = TRUE,
                                                    .Format = CANTP_MIXED29BIT,
                                                    .NTa = { 0u, TRUE },
                                                    .NAe = { 0u, TRUE },
                                                    .Functional = TRUE } } };
static const CanTp_TxNSduType tx[2] = { { .Link = { .Id = 3u,
                                                    .CallbackId = 1u,
                                                    .Length = 7u,
                                                    .Functional = TRUE,
                                                    .DataFrame = 1u,
                                                    .Padding = TRUE },
                                          .NasUs = 2000u,
                                          .NcsUs = 3000u,
                                          .Tc = TRUE },
                                        { .Link = { .Id = 1u,
                                                    .Length = 61u,
                                                    .Channel = 1u,
                                                    .Generic = TRUE,
                                                    .Format = CANTP_MIXED29BIT,
                                                    .NSa = { 0u, TRUE },
                                                    .NAe = { 0u, TRUE },
                                                    .Functional = TRUE },
                                          .NasUs = 2000u,
                                          .NcsUs = 3000u } };
const CanTp_ConfigType CanTp_Config = { .ChannelCount = 2u,
                                        .PeriodUs = 1000u,
                                        .PaddingByte = 0xA5u,
                                        .FlexibleDataRate = TRUE,
                                        .GenericConnections = TRUE,
                                        .DynId = TRUE,
                                        .RxFrames = CANTP_TABLE(frames),
                                        .TxFrames = CANTP_TABLE(frames),
                                        .Rx = CANTP_TABLE(rx),
                                        .Tx = CANTP_TABLE(tx) };

/* ADR-71. Each Com I-PDU owns its payload until its next accepted offer. */
typedef struct
{
    uint8 Bytes[160];      /**< Storage for the longest segmented message. */
    PduLengthType Length;  /**< Accepted SDU bytes, zero before first grant. */
    uint32 Copied;         /**< Bytes committed since this offer. */
    boolean Indicated;     /**< TRUE after the sole terminal callback. */
    Std_ReturnType Result; /**< Upper result, valid after indication. */
} RxBuffer;

/* One observation record per test, never retaining borrowed pointers. */
typedef struct
{
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    boolean
        ChangeOnFailure; /**< Try to change the grant in the old indication. */
    uint32 IndicationsAtChange;  /**< Upper completions before the Det hook. */
    Std_ReturnType ChangeResult; /**< Parameter result inside the Det hook. */
#endif                           /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    Std_ReturnType CancelResult; /**< Result of the synchronous cancellation. */
    boolean CancelOnCopy;        /**< Cancel through PduR on the next copy. */
    boolean ResubmitOnCancel;    /**< Reuse the cancelled ID with a busy SF. */
    uint32 ConfirmationsAtCancel; /**< Tx results before the hook returns. */
    PduIdType CancelTxId;         /**< Local Tx N-SDU for the N_Cr hook. */
    uint32 Copies;                /**< Tx attempts including BUSY. */
    uint32 Confirmations;         /**< Final N-SDU results. */
    uint32 Reports; /**< Unchecked IdsM calls, including reports of ID zero. */
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    IdsM_SecurityEventIdType FirstEvent; /**< First unchecked local ID. */
    IdsM_SecurityEventIdType
        LastEvent; /**< Last local ID when Reports is nonzero. */
    size_t
        DiagnosticsAtFirstReport; /**< Det count at the first unchecked ID. */
    size_t DiagnosticsAtReport;   /**< Det reports recorded before IdsM. */
    uint32 ConfirmationsAtReport; /**< Tx completions at the last report. */
    uint32 IndicationsAtReport;   /**< Rx completions at the last report. */
#endif                  /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    uint32 Injected;    /**< Frames passed to CanIf by receive() since setUp. */
    uint32 Offers;      /**< Rx buffer requests. */
    boolean CheckTimer; /**< Check timing on separate receive channels. */
    uint32 ExpectedUs;  /**< Rx budget in us, zero on SF, last CF or no FC. */
    uint32 Queries;     /**< Zero-length capacity polls. */
    uint32 Writes;      /**< Successful or rejected Rx copies. */
    uint32 Indications; /**< Final reception results. */
    uint32 RxFailures;  /**< Timeouts among overlap indications. */
    boolean Overlap;    /**< Allow two live offers, one per Com ID. */
    boolean ChangedGrants; /**< Override both BS and STmin before the FFs. */
    RxBuffer Rx[2]; /**< Index 0 for Com 2 (Classic), 1 for Com 3 (FD). */
    size_t DetAtIndication;   /**< Det reports before the last Rx result. */
    PduIdType TxId;           /**< Com confirmation ID. */
    PduIdType RxId;           /**< Com ID of the last accepted offer. */
    Std_ReturnType TxResult;  /**< Last Tx status. */
    Std_ReturnType RxResult;  /**< Last Rx status. */
    Std_ReturnType RxAtOffer; /**< Prior Rx result at offer, initially E_OK. */
    uint32 TotalBytes;  /**< Frozen length of the sole active Tx request. */
    boolean TxFirst[2]; /**< Opposite sender runs before this Rx row. */
    uint8 LatePci;  /**< Zero selects a Tx result or marks injection done. */
    boolean LateFd; /**< Route a late FC to the Mixed 29 sender. */
    uint32 SuppliedBytes; /**< Successful bytes since the last Tx result. */
    uint8 TxMarker; /**< Add 0x80 on retry or 0x40 after expiry, else zero. */
    BufReq_ReturnType Supply; /**< Next CopyTxData result. */
    BufReq_ReturnType Offer;  /**< Next StartOfReception result. */
    BufReq_ReturnType Write;  /**< Next CopyRxData result. */
    PduLengthType Capacity;   /**< Offered bytes. */
    uint8 Address[5];         /**< Mixed 29 tuple copied at the offer. */
    boolean Chain; /**< Submit FD from the Classical completion once. */
} Peer;

/** @brief Reset between tests on the serial host. */
static Peer peer;

#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
void IdsM_ReportSecurityEvent(IdsM_SecurityEventIdType securityEventId,
                              const uint8 *contextData, uint16 contextDataSize,
                              uint16 contextDataVersion, uint16 count,
                              const IdsM_TimestampDataType *timestamp)
{
    TEST_ASSERT_NULL(contextData);
    TEST_ASSERT_EQUAL_UINT16(0u, contextDataSize);
    TEST_ASSERT_EQUAL_UINT16(1u, contextDataVersion);
    TEST_ASSERT_EQUAL_UINT16(1u, count);
    TEST_ASSERT_NULL(timestamp);
    if (peer.Reports == 0u) {
        peer.FirstEvent = securityEventId;
        peer.DiagnosticsAtFirstReport = host_det_count();
    }
    peer.DiagnosticsAtReport = host_det_count();
    peer.ConfirmationsAtReport = peer.Confirmations;
    peer.IndicationsAtReport = peer.Indications;
    ++peer.Reports;
    peer.LastEvent = securityEventId;
}

/* Consume one decision at its protocol boundary. An unbound event
 * must leave the recorder silent even when Det reports an error. */
static void check_event_at(IdsM_SecurityEventIdType id, uint32 indications)
{
#if defined(TEST_SEV_ALL)
    const uint32 expected = 1u;
#elif defined(TEST_SEV_SN)
    const uint32 expected = (id == IdsMConf_IdsMEvent_Sequence) ? 1u : 0u;
#else
    const uint32 expected = 0u;
#endif /* TEST_SEV_ALL */
    TEST_ASSERT_EQUAL_UINT32(expected, peer.Reports);
    if (peer.Reports != 0u) {
        TEST_ASSERT_EQUAL_UINT16(id, peer.FirstEvent);
        TEST_ASSERT_EQUAL_UINT32(indications, peer.IndicationsAtReport);
    }
    peer.Reports = 0u;
}

static void check_event(IdsM_SecurityEventIdType id)
{
    check_event_at(id, peer.Indications);
}

/* At the limit, both the Rx indication and Det must precede IdsM. */
static void check_wait_event(void)
{
    if (peer.Reports != 0u) {
        TEST_ASSERT_EQUAL_size_t(host_det_count(), peer.DiagnosticsAtReport);
    }
    check_event(IdsMConf_IdsMEvent_Wait);
}

/* All abort diagnostics precede IdsM. The failed N-SDU must still
 * be awaiting its PduR confirmation when the event arrives. */
static void check_tx_event(IdsM_SecurityEventIdType id, uint32 prior)
{
    if (peer.Reports != 0u) {
        TEST_ASSERT_EQUAL_size_t(host_det_count(), peer.DiagnosticsAtReport);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.ConfirmationsAtReport);
    }
    check_event(id);
}
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */

void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    (void)ControllerId;
    (void)ControllerMode;
}
void CanSM_ControllerBusOff(uint8 ControllerId)
{
    (void)ControllerId;
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    (void)TxPduId;
    (void)result;
    TEST_FAIL_MESSAGE("TP confirmation escaped to IF");
}
void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    (void)RxPduId;
    (void)PduInfoPtr;
    TEST_FAIL_MESSAGE("TP frame escaped to IF");
}

/* Set the length before PduR can ask for the first segment inline.
 * Rejected duplicates bypass this helper and keep the original cursor. */
static void submit(PduIdType id, const PduInfoType *request)
{
    peer.TotalBytes = request->SduLength;
    peer.SuppliedBytes = 0u;
    TEST_ASSERT_EQUAL(E_OK, PduR_ComTransmit(id, request));
}

BufReq_ReturnType Com_CopyTxData(PduIdType id, const PduInfoType *info,
                                 const RetryInfoType *retry,
                                 PduLengthType *availableDataPtr)
{
    TEST_ASSERT_NULL(retry);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    ++peer.Copies;
    if (peer.Supply == BUFREQ_OK) {
        TEST_ASSERT_TRUE(info->SduLength <=
                         (peer.TotalBytes - peer.SuppliedBytes));
        for (uint32 i = 0u; i < info->SduLength; ++i) {
            info->SduDataPtr[i] =
                (uint8)(peer.SuppliedBytes + i + id + peer.TxMarker);
        }
        peer.SuppliedBytes += info->SduLength;
        *availableDataPtr = peer.TotalBytes - peer.SuppliedBytes;
        if (peer.CancelOnCopy) {
            peer.CancelOnCopy = FALSE;
            peer.CancelResult = PduR_ComCancelTransmit(id);
            if (peer.ResubmitOnCancel) {
                /* The old CF copy succeeded. Only the replacement SF is
                 * busy. Its address must survive this callback. */
                uint8 address[5] = { 0u, 0u, 0u, 0u, 0x67u };
                const PduInfoType next = { .SduLength = 2u,
                                           .MetaDataPtr = (id == 3u)
                                                              ? address
                                                              : NULL_PTR };
                const uint32 copies = peer.Copies;
                peer.Supply = BUFREQ_E_BUSY;
                submit(id, &next);
                /* The outer CF must unwind before the first SF copy. */
                TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
                return BUFREQ_OK;
            }
        }
    }
    return peer.Supply;
}
void Com_TpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    if (result == E_OK) {
        TEST_ASSERT_EQUAL_UINT32(peer.TotalBytes, peer.SuppliedBytes);
    }
    ++peer.Confirmations;
    peer.TxId = id;
    peer.TxResult = result;
    if (peer.Chain) {
        peer.Chain = FALSE;
        uint8 address[5] = { 0u };
        const PduInfoType next = { .SduLength = 8u, .MetaDataPtr = address };
        submit(3u, &next);
    }
}

/**
 * @brief Check phase and remaining time on an active receiver.
 * @param[in] channelIndex Receive channel, 0 for Classic or 1 for FD.
 * @param[in] phase Expected phase before a CF or inside an upper callback.
 * @param[in] remainingUs Microseconds left, zero if no timer is active.
 */
static void check_rx_timer(uint32 channelIndex, CanTp_RxPhaseType phase,
                           uint32 remainingUs)
{
    TEST_ASSERT_TRUE(channelIndex < 2u);
    const CanTp_ChannelType *channel = &CanTp_Runtime.Channels[channelIndex];
    TEST_ASSERT_TRUE(channel->Rx.Active);
    TEST_ASSERT_EQUAL(phase, channel->Receiver.Phase);
    TEST_ASSERT_FALSE(channel->Receiver.Due);
    TEST_ASSERT_EQUAL_UINT32(remainingUs, channel->Rx.RemainingUs);
}

/**
 * @brief Check that no receive deadline survived a terminal decision.
 * @param[in] channelIndex Receive channel, 0 for Classic or 1 for FD.
 */
static void check_idle_rx(uint32 channelIndex)
{
    TEST_ASSERT_TRUE(channelIndex < 2u);
    const CanTp_ChannelType *channel = &CanTp_Runtime.Channels[channelIndex];
    TEST_ASSERT_FALSE(channel->Rx.Active);
    TEST_ASSERT_FALSE(channel->Receiver.Due);
    TEST_ASSERT_EQUAL_UINT32(0u, channel->Rx.RemainingUs);
}

/**
 * @brief Map a Com callback to its buffer, even on a shared channel.
 * @param[in] id Com I-PDU ID, 2 for Classic or 3 for Mixed 29.
 * @retval 0 Classic buffer.
 * @retval 1 FD buffer.
 */
static uint32 rx_slot(PduIdType id)
{
    TEST_ASSERT_TRUE((id == 2u) || (id == 3u));
    return (id == 2u) ? 0u : 1u;
}

/**
 * @brief Select the accepted offer for a copy or terminal indication.
 * @param[in] id Com I-PDU ID, 2 for Classic or 3 for Mixed 29.
 * @return Non-null fixture storage borrowed until the next offer or reset.
 */
static RxBuffer *active_rx(PduIdType id)
{
    if (!peer.Overlap) {
        TEST_ASSERT_EQUAL_UINT16(peer.RxId, id);
    }
    RxBuffer *buffer = &peer.Rx[rx_slot(id)];
    TEST_ASSERT_TRUE(buffer->Length != 0u);
    TEST_ASSERT_FALSE(buffer->Indicated);
    return buffer;
}

/**
 * @brief Inspect the last accepted offer in a single-receiver test.
 * @return Non-null fixture storage borrowed until the next offer or reset.
 */
static const RxBuffer *last_rx(void)
{
    return &peer.Rx[rx_slot(peer.RxId)];
}

/* ADR-59. A check after receive() would see the next timer instead.
 * Only enable CheckTimer when the buffer slots match the Rx channels.
 * @see SWS_CanTp_00166, SWS_CanTp_00312 */
static void check_timer_at_entry(PduIdType id)
{
    if (peer.CheckTimer) {
        check_rx_timer(rx_slot(id), CANTP_RX_DELIVER, peer.ExpectedUs);
    }
}

BufReq_ReturnType Com_StartOfReception(PduIdType id, const PduInfoType *info,
                                       PduLengthType TpSduLength,
                                       PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    check_timer_at_entry(id);
    ++peer.Offers;
    peer.RxAtOffer = peer.RxResult;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    if (id == 2u) {
        /* The FF or SF owns its row before this synchronous offer. */
        TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(3u, TP_BS, 1u));
    }
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    /* Com ID 2 maps to N-SDU 3. A live SF cannot be cancelled and
     * must not produce the idle-connection diagnostic. */
    if ((id == 2u) && (TpSduLength == info->SduLength)) {
        TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(3u));
    }
    TEST_ASSERT_TRUE(info->SduLength <= TpSduLength);
    if (id == 3u) {
        TEST_ASSERT_NOT_NULL(info->MetaDataPtr);
    } else {
        TEST_ASSERT_NULL(info->MetaDataPtr);
    }
    /* A refused FF on the other channel owns no upper buffer. */
    if (peer.Offer == BUFREQ_OK) {
        RxBuffer *buffer = &peer.Rx[rx_slot(id)];
        if (peer.Overlap) {
            if (buffer->Indicated) {
                /* Only the failed grant can be reused for a new SF. */
                TEST_ASSERT_EQUAL(E_NOT_OK, buffer->Result);
                TEST_ASSERT_EQUAL_UINT32(1u, TpSduLength);
            } else {
                TEST_ASSERT_EQUAL_UINT32(0u, buffer->Length);
                TEST_ASSERT_EQUAL_UINT32((id == 2u) ? 14u : 29u, TpSduLength);
            }
        }
        TEST_ASSERT_TRUE((buffer->Length == 0u) || buffer->Indicated);
        TEST_ASSERT_TRUE(peer.Capacity <= sizeof(buffer->Bytes));
        peer.RxId = id;
        buffer->Copied = 0u;
        buffer->Length = TpSduLength;
        buffer->Indicated = FALSE;
        if (id == 3u) {
            (void)memcpy(peer.Address, info->MetaDataPtr, sizeof(peer.Address));
        }
        *bufferSizePtr = peer.Capacity;
    }
    return peer.Offer;
}
BufReq_ReturnType Com_CopyRxData(PduIdType id, const PduInfoType *info,
                                 PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    check_timer_at_entry(id);
    RxBuffer *buffer = active_rx(id);
    const uint32 copied = buffer->Copied;
    TEST_ASSERT_NULL(info->MetaDataPtr);
    TEST_ASSERT_TRUE(copied <= peer.Capacity);
    if (info->SduLength == 0u) {
        TEST_ASSERT_NULL(info->SduDataPtr);
        ++peer.Queries;
    } else {
        ++peer.Writes;
        if (peer.Write == BUFREQ_OK) {
            TEST_ASSERT_NOT_NULL(info->SduDataPtr);
            TEST_ASSERT_TRUE(copied <= buffer->Length);
            TEST_ASSERT_TRUE(info->SduLength <= buffer->Length - copied);
            TEST_ASSERT_TRUE(info->SduLength <= peer.Capacity - copied);
            TEST_ASSERT_TRUE(copied <= sizeof(buffer->Bytes));
            TEST_ASSERT_TRUE(info->SduLength <= sizeof(buffer->Bytes) - copied);
            (void)memcpy(&buffer->Bytes[copied], info->SduDataPtr,
                         info->SduLength);
            buffer->Copied += info->SduLength;
        }
    }
    if (peer.Write == BUFREQ_OK) {
        *bufferSizePtr = peer.Capacity - buffer->Copied;
    }
    return peer.Write;
}
void Com_TpRxIndication(PduIdType id, Std_ReturnType result)
{
    RxBuffer *buffer = active_rx(id);
    if (result == E_OK) {
        TEST_ASSERT_EQUAL_UINT32(buffer->Length, buffer->Copied);
    } else {
        TEST_ASSERT_EQUAL(E_NOT_OK, result);
        if (peer.Overlap) {
            /* Only earlier failures may have emitted diagnostics. */
            TEST_ASSERT_EQUAL_size_t(2u * peer.RxFailures, host_det_count());
            ++peer.RxFailures;
        }
    }
    if (peer.CheckTimer) {
        check_idle_rx(rx_slot(id));
    }
    buffer->Indicated = TRUE;
    buffer->Result = result;
    peer.DetAtIndication = host_det_count();
    ++peer.Indications;
    peer.RxResult = result;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    if (peer.ChangeOnFailure && (result == E_NOT_OK)) {
        peer.ChangeResult = CanTp_ChangeParameter(3u, TP_BS, 0u);
    }
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
}

void setUp(void)
{
    const Peer ready = { .Capacity = 64u };
    peer = ready;
    host_det_clear();
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    /* Unity aborts the next assertion after a failure. Finish cleanup
     * first so the next case cannot trip the repeated Init diagnostic. */
    const Std_ReturnType stopped = CanIf_SetControllerMode(0u, CAN_CS_STOPPED);
    CanTp_Shutdown();
    CanIf_DeInit();
    Can_DeInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, stopped);
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void receive(Can_IdType id, uint8 *bytes, uint32 size)
{
    const Can_HwType mailbox = { .CanId = id };
    const PduInfoType pdu = { .SduDataPtr = bytes, .SduLength = size };
    ++peer.Injected;
    CanIf_RxIndication(&mailbox, &pdu);
}

static void check_report(size_t index, uint8 service, uint8 error)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANTP_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(service, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(error, event->error_id);
}

/* Each SF padding error or valid functional FF adds one Det diagnostic
 * before its optional IdsM report. Neither ends the current reception.
 * @see SWS_CanTp_00345, SWS_CanTp_00093, SWS_CanTp_00381, SWS_CanTp_00383 */
static void check_rx_frame_error(size_t index, uint8 error)
{
    check_report(index, 0x42u, error);
    TEST_ASSERT_EQUAL_size_t(index + 1u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    if (peer.Reports != 0u) {
        TEST_ASSERT_EQUAL_size_t(host_det_count(), peer.DiagnosticsAtReport);
    }
    check_event((error == CANTP_E_PADDING) ? IdsMConf_IdsMEvent_Padding
                                           : IdsMConf_IdsMEvent_Functional);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

/* Keep timer values in route order even when Tx channels are swapped. */
typedef struct
{
    uint32 classicUs; /**< Classical CAN interval in microseconds. */
    uint32 fdUs;      /**< CAN FD interval in microseconds. */
} TimerPair;

static const TimerPair default_nas = { 2000u, 2000u };

/* The queue-enabled profile swaps Tx channels but keeps the same two
 * frame handles. Each FC then competes with data from another channel.
 * Change timing, WAIT limits and padding only while CanTp is off. */
static void configure_transport(uint32 period_us, uint16 classic_waits,
                                uint16 fd_waits, boolean classic_padding,
                                boolean fd_padding, uint32 classic_ncs_us,
                                TimerPair nas)
{
    static CanTp_TxNSduType outputs[2] = {
        { .Link = { .Id = 3u,
                    .CallbackId = 1u,
                    .Length = 128u,
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
                    .Channel = 1u,
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
                    .FcSlot = 2u,
                    .DataFrame = 1u,
                    .Padding = TRUE },
          .NbsUs = 4000u,
          .PeerNcrUs = 150000u, /* Allow the 127 ms fallback test. */
          .Tc = TRUE },
        { .Link = { .Id = 1u,
                    .Length = 160u,
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF
                    .Channel = 1u,
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF */
                    .Generic = TRUE,
                    .Format = CANTP_MIXED29BIT,
                    .NSa = { 0u, TRUE },
                    .NAe = { 0u, TRUE },
                    .FcSlot = 1u },
          .NbsUs = 4000u,
          .PeerNcrUs = 10000u,
          .NcsUs = 3000u,
          .Tc = TRUE }
    };
    static CanTp_RxNSduType inputs[2] = { { .Link = { .Id = 3u,
                                                      .CallbackId = 1u,
                                                      .Length = 128u,
                                                      .DataFrame = 1u,
                                                      .FcSlot = 2u,
                                                      .Padding = TRUE },
                                            .Bs = 1u,
                                            .STmin = 0xF1u,
                                            .NarUs = 2000u,
                                            .NbrUs = 4000u,
                                            .NcrUs = 3000u,
                                            .PeerNbsUs = 10000u },
                                          { .Link = { .Id = 1u,
                                                      .Length = 160u,
                                                      .Channel = 1u,
                                                      .Generic = TRUE,
                                                      .Format =
                                                          CANTP_MIXED29BIT,
                                                      .NTa = { 0u, TRUE },
                                                      .NAe = { 0u, TRUE },
                                                      .FcSlot = 1u },
                                            .Bs = 2u,
                                            .STmin = 1u,
                                            .NarUs = 2000u,
                                            .NbrUs = 4000u,
                                            .NcrUs = 3000u,
                                            .PeerNbsUs = 10000u } };
    static CanTp_ConfigType cfg = { .ChannelCount = 2u,
                                    .PaddingByte = 0xA5u,
                                    .FlexibleDataRate = TRUE,
                                    .GenericConnections = TRUE,
                                    .DynId = TRUE,
                                    .RxFrames = CANTP_TABLE(frames),
                                    .TxFrames = CANTP_TABLE(frames),
                                    .Rx = CANTP_TABLE(inputs),
                                    .Tx = CANTP_TABLE(outputs) };
    CanTp_Shutdown();
    peer.TxFirst[0] = outputs[1].Link.Channel < inputs[0].Link.Channel;
    peer.TxFirst[1] = outputs[0].Link.Channel < inputs[1].Link.Channel;
    cfg.PeriodUs = period_us;
    outputs[0].NasUs = nas.classicUs;
    outputs[1].NasUs = nas.fdUs;
    outputs[0].NcsUs = classic_ncs_us;
    inputs[0].Link.Padding = classic_padding;
    inputs[1].Link.Padding = fd_padding;
    inputs[0].WftMax = classic_waits;
    inputs[1].WftMax = fd_waits;
    CanTp_Init(&cfg);
    peer.Capacity = sizeof(peer.Rx[0].Bytes);
}

static void configure_segmented(uint32 period_us, uint16 classic_waits,
                                uint16 fd_waits)
{
    configure_transport(period_us, classic_waits, fd_waits, TRUE, FALSE, 3000u,
                        default_nas);
}

static void segmented(void)
{
    configure_segmented(1000u, 1u, 0u);
}

static void ticks(uint32 count)
{
    for (uint32 i = 0u; i < count; ++i) {
        CanTp_MainFunction();
    }
}

static void first(uint8 total)
{
    uint8 data[8] = { 0x10u, total, 1u, 2u, 3u, 4u, 5u, 6u };
    receive(0x321u, data, 8u);
}

static void check_fc(uint8 status, uint8 bs, uint8 stmin)
{
    Aosar_HostCanFrameType frame;
    const uint8 expected[8] = { status, bs,    stmin, 0xA5u,
                                0xA5u,  0xA5u, 0xA5u, 0xA5u };
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, 8u);
}

static void complete_fc(uint8 status)
{
    check_fc(status, 1u, (uint8)(peer.ChangedGrants ? 0xF2u : 0xF1u));
}

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/* A terminal diagnostic may set the next grant only after Com has
 * received the old failure. Capture the order outside Unity assertions. */
static Std_ReturnType change_on_error(uint16 module, uint8 instance,
                                      uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x42u) &&
        (error == CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED)) {
        peer.IndicationsAtChange = peer.Indications;
        peer.ChangeResult = CanTp_ChangeParameter(3u, TP_BS, 2u);
    }
    return E_OK;
}

static void test_parameter_recovery(void)
{
    static const Det_HookType hooks[1] = { &change_on_error };
    static const Det_ConfigType cfg = { NULL_PTR, 0u, hooks, 1u };
    segmented();
    first(14u);
    complete_fc(0x30u);
    uint8 wrong[8] = { 0x22u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    Det_Init(&cfg);
    Det_Start();
    receive(0x321u, wrong, 8u);
    Det_Init(&host_det_config);
    Det_Start();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.IndicationsAtChange);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL(E_OK, peer.ChangeResult);
    first(14u);
    check_fc(0x30u, 2u, 0xF1u);
}

/* TP-36. The second FF already owns the row while the old Com
 * indication runs. A rejected write must not change the new CTS. */
static void test_parameter_restart(void)
{
    segmented();
    first(14u);
    complete_fc(0x30u);
    peer.ChangeOnFailure = TRUE;
    first(15u);
    peer.ChangeOnFailure = FALSE;
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.ChangeResult);
    TEST_ASSERT_EQUAL_UINT32(15u, last_rx()->Length);
    check_report(0u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(3u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_BS, 0u));
}

/* TP-36. The first CF fits, but unlimited BS needs both CFs.
 * Keep the grant unchanged through polling, confirmation and delivery. */
static void test_parameter_block(void)
{
    configure_segmented(1000u, 2u, 0u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_BS, 0u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_STMIN, 2u));
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* A three millisecond gap would already reach N_Cr. */
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(3u, TP_STMIN, 3u));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    peer.Capacity = 13u;
    first(14u);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(3u, TP_BS, 1u));
    CanTp_MainFunction();
    CanTp_MainFunction();
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    check_fc(0x31u, 0u, 2u);
    peer.Capacity = 14u;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(3u, TP_STMIN, 0u));
    check_fc(0x30u, 0u, 2u);
    uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(3u, TP_BS, 1u));
#if (CANTP_READ_PARAMETER_API) == STD_ON
    uint16 value = 0xFFFFu;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(3u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(0u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(3u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(2u, value);
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
    cf[0] = 0x22u;
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_BS, 255u));
    first(14u);
    check_fc(0x30u, 255u, 2u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(3u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_STMIN, 0u));
    segmented();
    first(8u);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
}

/* A generic FD row serves different address pairs. Both blocks of
 * both transfers must use the same local parameters and reverse ID. */
static void test_parameter_addresses(void)
{
    segmented();
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(1u, TP_BS, 1u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(1u, TP_STMIN, 0xF9u));
    uint8 ff[12] = { 0x56u, 0x10u, 29u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };
    const uint8 fc[4] = { 0x56u, 0x30u, 1u, 0xF9u };
    for (uint32 i = 0u; i < 2u; ++i) {
        const Can_IdType id = FD_ID | (0x3412u + i);
        receive(id, ff, 12u);
        uint8 cf[12] = { 0x56u, 0x21u, 10u, 11u, 12u, 13u,
                         14u,   15u,   16u, 17u, 18u, 19u };
        for (uint32 j = 0u; j < 2u; ++j) {
            Aosar_HostCanFrameType frame;
            TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
            TEST_ASSERT_EQUAL_UINT32(FD_ID | (0x1234u + (i * 256u)),
                                     frame.CanId);
            TEST_ASSERT_EQUAL_UINT8(4u, frame.Length);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(fc, frame.Data, 4u);
            TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(1u, TP_BS, 2u));
            receive(id, cf, 12u);
            cf[1] = 0x22u;
        }
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    }
    first(8u);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

/**
 * @brief Check an incrementing prefix or complete message byte by byte.
 * @param[in] buffer Non-null fixture record borrowed for this check.
 * @param[in] length Expected byte count, at most 160.
 * @param[in] firstByte Initial marker, 1 or 0x81. Markers fit in a byte.
 */
static void check_incrementing_payload(const RxBuffer *buffer, uint32 length,
                                       uint32 firstByte)
{
    TEST_ASSERT_NOT_NULL(buffer);
    TEST_ASSERT_TRUE(length <= sizeof(buffer->Bytes));
    TEST_ASSERT_TRUE(firstByte <= (256u - length));
    TEST_ASSERT_EQUAL_UINT32(length, buffer->Copied);
    for (uint32 i = 0u; i < length; ++i) {
        TEST_ASSERT_EQUAL_UINT8(firstByte + i, buffer->Bytes[i]);
    }
}

/* TP-33, TP-35. A block ending with the last CF needs no further FC. */
static void test_classic_blocks(void)
{
    segmented();
    const uint8 sizes[5] = { 8u, 12u, 13u, 14u, 125u };
    for (uint32 i = 0u; i < 5u; ++i) {
        first(sizes[i]);
        uint8 sn = 1u;
        for (uint32 base = 6u; base < sizes[i]; base += 7u) {
            TEST_ASSERT_EQUAL_UINT32(i, peer.Indications);
            complete_fc(0x30u);
            uint8 data[8];
            data[0] = (uint8)(0x20u | sn);
            for (uint32 j = 1u; j < 8u; ++j) {
                data[j] = (uint8)(base + j);
            }
            receive(0x321u, data, 8u);
            sn = (uint8)((sn + 1u) % 16u);
        }
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
        check_incrementing_payload(last_rx(), sizes[i], 1u);
    }
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    /* SEV-09. The 125-byte transfer includes the legal SN 15 to 0 wrap. */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* SEV-13. A malformed FF cannot displace the receiver. Each valid
 * replacement fails its predecessor before the next upper offer. */
static void test_fixed_restart(void)
{
    segmented();
    first(14u);
    complete_fc(0x30u);
    first(7u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    first(8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxAtOffer);
    complete_fc(0x30u);
    check_report(0u, 0x42u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Unexpected);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    uint8 cf[8] = { 0x21u, 7u, 8u, 0u, 0u, 0u, 0u, 0u };
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(8u, last_rx()->Bytes[7]);

    first(14u);
    complete_fc(0x30u);
    uint8 sf[8] = { 1u, 42u, 0u, 0u, 0u, 0u, 0u, 0u };
    receive(0x321u, sf, 8u);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxAtOffer);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    check_report(1u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    /* The replacement SF completes synchronously after the event. */
    check_event_at(IdsMConf_IdsMEvent_Unexpected, 3u);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
/**
 * @brief Check Det before both IdsM calls and consume the bound events.
 * @param[in] cf TRUE for wrong SN then padding, FALSE for padding then
 *     unexpected arrival. Only wrong SN is bound in the SN-only build.
 */
static void check_combined_events(boolean cf)
{
    const IdsM_SecurityEventIdType first_id =
        cf ? IdsMConf_IdsMEvent_Sequence : IdsMConf_IdsMEvent_Padding;
    if (peer.Reports != 0u) {
        TEST_ASSERT_EQUAL_size_t(host_det_count(),
                                 peer.DiagnosticsAtFirstReport);
        TEST_ASSERT_EQUAL_size_t(host_det_count(), peer.DiagnosticsAtReport);
    }
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT16(first_id, peer.FirstEvent);
    TEST_ASSERT_EQUAL_UINT16(cf ? IdsMConf_IdsMEvent_Padding
                                : IdsMConf_IdsMEvent_Unexpected,
                             peer.LastEvent);
    TEST_ASSERT_EQUAL_UINT32(peer.Indications, peer.IndicationsAtReport);
    peer.Reports = 0u;
#else
    check_event(first_id);
#endif /* TEST_SEV_ALL */
}
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */

/**
 * @brief Confirm CTS with three bytes left and a three-tick N_Cr.
 * @param[in] fd TRUE for a 64-byte Mixed 29 FF, FALSE for Classical CAN.
 */
static void start_final_block(boolean fd)
{
    uint8 ff[64] = { 0u };
    const uint32 offset = fd ? 1u : 0u;
    Aosar_HostCanFrameType frame;
    if (fd) {
        ff[0] = 0x56u;
    }
    ff[offset] = 0x10u;
    ff[offset + 1u] = fd ? 64u : 9u;
    receive(fd ? (FD_ID | 0x3412u) : 0x321u, ff, fd ? 64u : 8u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x30u, frame.Data[offset]);
    TEST_ASSERT_EQUAL_UINT32(fd ? 61u : 6u, last_rx()->Copied);
}

/* SEV-15/16. Check isolated padding errors with an idle SF and an
 * in-order last CF before combining causes in the following tests. */
static void check_rx_padding(boolean fd, boolean padding, boolean short_frame)
{
    const Can_IdType id = fd ? (FD_ID | 0x3412u) : 0x321u;
    const uint32 offset = fd ? 1u : 0u;
    const uint32 size = short_frame ? (offset + 4u) : 8u;
    const uint32 total = fd ? 64u : 9u;
    const boolean reject = padding && short_frame;
    uint8 data[8] = { 0u };
    Aosar_HostCanFrameType frame;
    host_det_clear();
    configure_transport(1000u, 1u, 0u, padding, padding, 3000u, default_nas);
    const uint32 offers = peer.Offers;
    const uint32 indications = peer.Indications;
    if (fd) {
        data[0] = 0x56u;
    }
    data[offset] = 3u;
    data[offset + 3u] = 42u;
    receive(id, data, size);
    if (reject) {
        TEST_ASSERT_EQUAL_UINT32(offers, peer.Offers);
        TEST_ASSERT_EQUAL_UINT32(indications, peer.Indications);
        check_rx_frame_error(0u, CANTP_E_PADDING);
    } else {
        TEST_ASSERT_EQUAL_UINT32(offers + 1u, peer.Offers);
        TEST_ASSERT_EQUAL_UINT32(indications + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
        TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[2]);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    const uint32 before = peer.Indications;
    start_final_block(fd);
    data[offset] = 0x21u;
    receive(id, data, size);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Indications);
    if (reject) {
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
        TEST_ASSERT_EQUAL_UINT32(total - 3u, last_rx()->Copied);
        check_report(1u, 0x42u, CANTP_E_PADDING);
        check_report(2u, 0x42u, CANTP_E_COM);
        TEST_ASSERT_EQUAL_size_t(3u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        check_event(IdsMConf_IdsMEvent_Padding);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    } else {
        TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
        TEST_ASSERT_EQUAL_UINT32(total, last_rx()->Copied);
        TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[total - 1u]);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    }
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

static void test_rx_padding(void)
{
    /* For each bus, reject a short frame, then accept it with padding
     * disabled and accept the padded version with padding enabled. */
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        const boolean fd = bus != 0u;
        check_rx_padding(fd, TRUE, TRUE);
        check_rx_padding(fd, FALSE, TRUE);
        check_rx_padding(fd, TRUE, FALSE);
    }
}

/* SEV-13/14/15. Missing payload cannot start an SF. A complete short
 * SF also qualifies as unexpected, but neither may restart N_Cr. */
static void test_unexpected_short_sf(void)
{
    configure_transport(1000u, 1u, 0u, TRUE, TRUE, 3000u, default_nas);
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        const boolean fd = bus != 0u;
        const Can_IdType id = fd ? (FD_ID | 0x3412u) : 0x321u;
        uint8 sf[3] = { 0x56u, 2u, 42u };
        host_det_clear();
        start_final_block(fd);
        ticks(2u);
        if (fd) {
            /* A complete SF from another source has only a padding error. */
            uint8 other[3] = { 0x56u, 1u, 42u };
            receive(FD_ID | 0x3413u, other, 3u);
            check_rx_frame_error(0u, CANTP_E_PADDING);
            host_det_clear();
        }
        receive(id, fd ? sf : &sf[1], fd ? 3u : 2u);
        check_rx_frame_error(0u, CANTP_E_PADDING);
        sf[1] = 1u;
        receive(id, fd ? sf : &sf[1], fd ? 3u : 2u);
        check_report(1u, 0x42u, CANTP_E_PADDING);
        TEST_ASSERT_EQUAL_size_t(2u, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(bus + 1u, peer.Offers);
        TEST_ASSERT_EQUAL_UINT32(bus, peer.Indications);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        check_combined_events(FALSE);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
        ticks(1u);
        TEST_ASSERT_EQUAL_UINT32(bus + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
        check_report(2u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
        check_report(3u, 0x06u, CANTP_E_RX_COM);
        TEST_ASSERT_EQUAL_size_t(4u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        check_event(IdsMConf_IdsMEvent_Cr);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    }
}

/* SEV-09/16. Both a forward gap and a stale SN on a short final CF
 * abort once. PduR must see the failure before either Det diagnostic. */
static void test_short_final_wrong_sn(void)
{
    configure_transport(1000u, 1u, 0u, TRUE, TRUE, 3000u, default_nas);
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        const boolean fd = bus != 0u;
        for (uint32 sn = 0u; sn <= 2u; sn += 2u) {
            uint8 cf[5] = { 0x56u, (uint8)(0x20u | sn), 1u, 2u, 3u };
            host_det_clear();
            start_final_block(fd);
            const uint32 before = peer.Indications;
            const uint32 writes = peer.Writes;
            receive(fd ? (FD_ID | 0x3412u) : 0x321u, fd ? cf : &cf[1],
                    fd ? 5u : 4u);
            TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Indications);
            TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
            TEST_ASSERT_EQUAL_size_t(0u, peer.DetAtIndication);
            TEST_ASSERT_EQUAL_UINT32(writes, peer.Writes);
            check_report(0u, 0x42u,
                         (sn == 0u)
                             ? CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED
                             : CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED);
            check_report(1u, 0x42u, CANTP_E_PADDING);
            check_report(2u, 0x42u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
            check_combined_events(TRUE);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
            ticks(3u);
            TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Indications);
            TEST_ASSERT_EQUAL_size_t(3u, host_det_count());
            TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
        }
    }
}

/* TP-38. WFTmax is local. WAIT and CTS keep BS 2 and the live STmin. */
static void check_fd_grant(uint8 status)
{
    Aosar_HostCanFrameType frame;
    const uint8 expected[4] = { 0x56u, status, 2u,
                                (uint8)(peer.ChangedGrants ? 0xF9u : 1u) };
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(4u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, 4u);
}

/* TP-34, TP-36. Use a 12-byte FF on a 64-byte route. Match both the
 * dynamic CAN address pair and N_AE, then reverse only the pair for FC. */
static void test_mixed_blocks(void)
{
    segmented();
    const Can_IdType id = FD_ID | 0x3412u;
    uint8 ff[12] = { 0x56u, 0x10u, 29u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };
    receive(id, ff, 12u);
    Aosar_HostCanFrameType frame;
    check_fd_grant(0x30u);
    TEST_ASSERT_EQUAL_UINT8(0x56u, peer.Address[4]);
    /* SEV-14. Even a matching address must not restart this generic
     * transfer. Different source, target and N_AE are independent. */
    uint8 sf[3] = { 0x56u, 1u, 42u };
    receive(FD_ID | 0x3413u, sf, 3u);
    receive(FD_ID | 0x3512u, ff, 12u);
    sf[0] = 0x55u;
    receive(id, sf, 3u);
    sf[0] = 0x56u;
    receive(id, ff, 7u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    receive(id, ff, 12u);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Unexpected);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    receive(id, sf, 3u);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Unexpected);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    uint8 cf[12] = { 0x55u, 0x21u, 10u, 11u, 12u, 13u,
                     14u,   15u,   16u, 17u, 18u, 19u };
    receive(id, cf, 12u);
    cf[0] = 0x56u;
    receive(FD_ID | 0x3413u, cf, 12u);
    receive(id, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Writes);
    receive(id, cf, 12u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    cf[1] = 0x22u;
    cf[11] = 29u;
    receive(id, cf, 12u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT8(29u, last_rx()->Bytes[28]);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* The capacity poll at a block boundary cannot overtake an unconfirmed
 * WAIT. Replenishing just the remaining byte suffices for the last CTS. */
static void test_wait(void)
{
    configure_segmented(1000u, 2u, 0u);
    peer.Capacity = 13u;
    first(14u);
    complete_fc(0x30u);
    uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    receive(0x321u, cf, 8u);
    CanTp_MainFunction();
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    CanTp_MainFunction();
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    peer.Capacity = 14u;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Queries);
    complete_fc(0x31u);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Queries);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(3u));
    cf[0] = 0x22u;
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
}

/* SEV-05/18. Delay the first WAIT confirmation by one N_Ar tick.
 * Both N_Br polls must occur after confirmation. */
static void reach_second_wait(void)
{
    const size_t prior = host_det_count();
    const uint32 queries = peer.Queries;
    Aosar_HostCanFrameType frame;
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(queries + 1u, peer.Queries);
    ticks(1u);
    TEST_ASSERT_EQUAL_size_t(prior + 1u, host_det_count());
    check_report(prior, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT32(queries + 2u, peer.Queries);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(queries + 2u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    complete_fc(0x31u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_size_t(prior + 1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(queries + 3u, peer.Queries);
    ticks(1u);
    TEST_ASSERT_EQUAL_size_t(prior + 2u, host_det_count());
    check_report(prior + 1u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT32(queries + 4u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_wait_window(void)
{
    configure_segmented(1000u, 2u, 0u);
    peer.Capacity = 6u;
    first(14u);
    ticks(2u);
    complete_fc(0x31u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    /* A CTS grants exactly one CF. Its confirmation resets the streak
     * while the last payload byte still needs another block. */
    peer.Capacity = 13u;
    ticks(1u);
    complete_fc(0x30u);
    uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    receive(0x321u, cf, sizeof(cf));
    reach_second_wait();
    complete_fc(0x31u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_size_t(4u, host_det_count());
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    check_report(3u, 0x40u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_wait_event();
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

/* ECUC_CanTp_00251. Exercise the full counter without retaining
 * thousands of N_Br diagnostics in the bounded host recorder. */
static void check_wait_max(boolean fd)
{
    configure_segmented(1000u, fd ? 0u : 65535u, fd ? 65535u : 0u);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    if (fd) {
        uint8 ff[12] = { 0x56u, 0x10u, 29u };
        peer.Capacity = 9u;
        receive(FD_ID | 0x3412u, ff, sizeof(ff));
    } else {
        peer.Capacity = 6u;
        first(14u);
    }
    for (uint32 i = 1u; i < 65535u; ++i) {
        ticks(2u);
        TEST_ASSERT_EQUAL_size_t(1u, host_det_count());
        host_det_clear();
    }
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(2u * 65535u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_size_t(2u, host_det_count());
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_size_t(1u, peer.DetAtIndication);
    check_report(1u, 0x40u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_wait_event();
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

static void test_wait_max(void)
{
    check_wait_max(FALSE);
}

static void test_fd_wait_max(void)
{
    check_wait_max(TRUE);
}

static void test_wait_failure(void)
{
    configure_segmented(1000u, 2u, 0u);
    peer.Capacity = 6u;
    first(14u);
    reach_second_wait();
    /* Bus-off fails the outstanding WAIT through the normal callbacks. */
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    check_report(2u, 0x40u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
}

/* A cancelled reception no longer owns the pending terminal WAIT. */
static void test_wait_cancel(void)
{
    segmented();
    peer.Capacity = 6u;
    first(14u);
    ticks(2u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(3u));
    complete_fc(0x31u);
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_size_t(1u, host_det_count());
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* SEV-06. The Classical limit is one and the FD limit is zero. */
static void test_wait_limit(void)
{
    segmented();
    peer.Capacity = 6u;
    first(14u);
    ticks(3u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    /* Space returns while WAIT is in flight. At the limit its successful
     * confirmation must still end Rx before another poll can send CTS. */
    peer.Capacity = 14u;
    complete_fc(0x31u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_size_t(1u, peer.DetAtIndication);
    check_report(1u, 0x40u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_wait_event();
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_size_t(2u, host_det_count());
    peer.Capacity = 6u;
    /* The FD channel permits no WAIT at all. */
    uint8 ff[8] = { 0x56u, 0x10u, 12u, 1u, 2u, 3u, 4u, 5u };
    receive(FD_ID, ff, 8u);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_size_t(2u, peer.DetAtIndication);
    check_report(2u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    check_report(3u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_size_t(4u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_wait_event();
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* A late confirmation cannot open a new block. The next CTS gets a
 * full N_Ar even when the shared slot was released on the last tick. */
static void test_rx_deadlines(void)
{
    segmented();
    first(14u);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    check_report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    first(14u);
    CanTp_MainFunction();
    complete_fc(0x30u);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    complete_fc(0x30u);
    CanTp_MainFunction();
    CanTp_MainFunction();
    uint8 short_cf[3] = { 0x21u, 7u, 8u };
    receive(0x321u, short_cf, 3u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    check_report(2u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    check_report(3u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
}

/* SEV-01/03/09. Each dropped or swapped sequence terminates a distinct
 * session. Only a bound WRONG_SN may reach the recorder. */
static void check_sequence_error(uint32 index, uint8 error)
{
    check_report(index, 0x42u, error);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Sequence);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

/* TP-40/44. Stop after CF14 or CF15 on both buses. Mixed 29
 * carries one fewer byte per frame and needs a new CTS every second CF. */
static void reach_wrap(boolean fd, boolean before_wrap)
{
    const uint32 last = before_wrap ? 14u : 15u;
    const Can_IdType id = fd ? (FD_ID | 0x3412u) : 0x321u;
    uint8 data[8] = { 0x56u, 0x10u, 101u };
    if (fd) {
        receive(id, data, 8u);
        check_fd_grant(0x30u);
    } else {
        first(118u);
        complete_fc(0x30u);
    }
    for (uint32 sn = 1u; sn <= last; ++sn) {
        data[fd ? 1u : 0u] = (uint8)(0x20u | sn);
        receive(id, data, 8u);
        if (!fd) {
            complete_fc(0x30u);
        } else if ((sn % 2u) == 0u) {
            check_fd_grant(0x30u);
        } else {
            /* The second CF still belongs to the current block. */
        }
    }
    const uint32 copied = fd ? (5u + (6u * last)) : (6u + (7u * last));
    TEST_ASSERT_EQUAL_UINT32(copied, last_rx()->Copied);
}

/* TP-44. With SN 15 due, a gap of 1 through 15 appears as SN 0
 * through 14. Inject it one tick before N_Cr expiry. Repeat with
 * SN zero due immediately after the wrap. The expected CF arriving
 * after the abort cannot write data or trigger another indication.
 * @see SWS_CanTp_00314, SWS_CanTp_00367, SWS_CanTp_00368 */
static void check_wrap_errors(boolean fd, boolean before_wrap)
{
    const Can_IdType id = fd ? (FD_ID | 0x3412u) : 0x321u;
    const uint32 offset = fd ? 1u : 0u;
    uint8 cf[8] = { 0x56u };
    for (uint8 gap = 1u; gap <= 15u; ++gap) {
        host_det_clear();
        const uint32 before = peer.Indications;
        reach_wrap(fd, before_wrap);
        const uint8 sn = before_wrap ? (uint8)(gap - 1u) : gap;
        if (before_wrap) {
            ticks(2u);
        }
        TEST_ASSERT_EQUAL_UINT32(before, peer.Indications);
        TEST_ASSERT_EQUAL_size_t(0u, host_det_count());
        const uint32 writes = peer.Writes;
        cf[offset] = (uint8)(0x20u | sn);
        receive(id, cf, 8u);
        TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
        TEST_ASSERT_EQUAL_size_t(0u, peer.DetAtIndication);
        check_sequence_error(
            0u, (gap <= 7u) ? CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED
                            : CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED);
        check_report(1u, 0x42u, CANTP_E_COM);
#if defined(TEST_SEV_ALL)
        TEST_ASSERT_EQUAL(CANTP_ON, CanTp_Runtime.State);
#endif /* TEST_SEV_ALL */
        cf[offset] = before_wrap ? 0x2Fu : 0x20u;
        receive(id, cf, 8u);
        ticks(3u);
        TEST_ASSERT_EQUAL_UINT32(writes, peer.Writes);
        TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Indications);
        TEST_ASSERT_EQUAL_size_t(2u, host_det_count());
    }
}

/* TP-40. A wrong SN ends only this reception. Without another Init,
 * expire a fresh N_Cr and then complete a valid wrap on the same route.
 * @see SWS_CanTp_00008, SWS_CanTp_00367, SWS_CanTp_00368 */
static void test_sequence_wrap(void)
{
    segmented();
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        const boolean fd = bus != 0u;
        const Can_IdType id = fd ? (FD_ID | 0x3412u) : 0x321u;
        const uint32 offset = fd ? 1u : 0u;
        uint8 cf[8] = { 0x56u, 0u, 0u, 0u, 0u, 0u, 0u, 0xABu };
        check_wrap_errors(fd, TRUE);
        check_wrap_errors(fd, FALSE);
        host_det_clear();
        const uint32 before = peer.Indications;
        start_final_block(fd);
        ticks(2u);
        TEST_ASSERT_EQUAL_UINT32(before, peer.Indications);
        ticks(1u);
        TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
        check_report(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
        check_report(1u, 0x06u, CANTP_E_RX_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        check_event(IdsMConf_IdsMEvent_Cr);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
#if defined(TEST_SEV_ALL)
        TEST_ASSERT_EQUAL(CANTP_ON, CanTp_Runtime.State);
#endif /* TEST_SEV_ALL */
        reach_wrap(fd, FALSE);
        cf[offset] = 0x20u;
        receive(id, cf, 8u);
        TEST_ASSERT_EQUAL_UINT32(before + 2u, peer.Indications);
        TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
        const RxBuffer *payload = last_rx();
        TEST_ASSERT_EQUAL_UINT32(fd ? 101u : 118u, payload->Copied);
        TEST_ASSERT_EQUAL_UINT8(0xABu, payload->Bytes[payload->Copied - 1u]);
        TEST_ASSERT_EQUAL_size_t(2u, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    }
}

static void test_wrong_cf(void)
{
    segmented();
    uint8 cf[8] = { 0x22u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    first(14u);
    complete_fc(0x30u);
    receive(0x321u, cf, 8u);
    check_sequence_error(0u, CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED);
    TEST_ASSERT_EQUAL_UINT32(6u, last_rx()->Copied);
    first(14u);
    complete_fc(0x30u);
    cf[0] = 0x21u;
    receive(0x321u, cf, 8u);
    complete_fc(0x30u);
    receive(0x321u, cf, 8u);
    check_sequence_error(2u, CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED);
    TEST_ASSERT_EQUAL_UINT32(13u, last_rx()->Copied);
    first(8u);
    complete_fc(0x30u);
    receive(0x321u, cf, 3u);
    check_report(4u, 0x42u, CANTP_E_PADDING);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    check_report(5u, 0x42u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Padding);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    /* An early CF2 is outside the final slot even with padding on. */
    first(14u);
    complete_fc(0x30u);
    cf[0] = 0x22u;
    receive(0x321u, cf, 2u);
    check_sequence_error(6u, CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED);
    check_report(7u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Indications);
    /* A short unpadded CF2 arriving before the full CF1 still has
     * a readable SN and must abort immediately. */
    uint8 ff[8] = { 0x56u, 0x10u, 12u, 1u, 2u, 3u, 4u, 5u };
    receive(FD_ID, ff, 8u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    uint8 last[3] = { 0x56u, 0x22u, 12u };
    receive(FD_ID, last, 3u);
    check_sequence_error(8u, CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED);
    TEST_ASSERT_EQUAL_UINT32(5u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
}

static void missing_address(void)
{
    uint8 data[8] = { 0x56u, 0x10u, 12u, 1u, 2u, 3u, 4u, 5u };
    const PduInfoType missing = { .SduDataPtr = data, .SduLength = 8u };
    CanTp_RxIndication(0u, &missing);
}

static void test_ff_refusal(void)
{
    segmented();
    first(7u);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* The sparse handle zero and an absent CAN_ID_32 must be
     * rejected even without the development stop. */
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(0u));
    missing_address();
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    uint8 invalid[8] = { 0x10u, 0u, 0u, 0u, 0x0Fu, 0xFFu, 1u, 2u };
    receive(0x321u, invalid, 7u);
    receive(0x321u, invalid, 8u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Offers);
    peer.Offer = BUFREQ_E_NOT_OK;
    first(14u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    peer.Offer = BUFREQ_E_OVFL;
    first(129u);
    complete_fc(0x32u);
    check_report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    first(129u);
    peer.Offer = BUFREQ_OK;
    first(8u);
    complete_fc(0x32u);
    check_report(1u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Writes);
    CanTp_MainFunction();
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    uint8 sf[8] = { 1u, 42u };
    receive(0x321u, sf, 8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
}

static void test_rx_failures(void)
{
    segmented();
    peer.Capacity = 5u;
    first(14u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Writes);
    peer.Capacity = 6u;
    first(14u);
    peer.Write = BUFREQ_E_NOT_OK;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    peer.Write = BUFREQ_OK;
    peer.Capacity = 14u;
    first(14u);
    complete_fc(0x30u);
    peer.Write = BUFREQ_E_NOT_OK;
    uint8 cf[8] = { 0x21u };
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    peer.Write = BUFREQ_OK;
    first(14u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(3u));
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    first(14u);
    TEST_ASSERT_EQUAL_UINT32(5u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    first(14u);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    TEST_ASSERT_EQUAL_UINT32(6u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
}

/* Both data and FC use the Classical slot. A BUSY upper producer holds
 * it until cancellation, but never submitted a frame to confirm. */
static void test_shared_slot(void)
{
    segmented();
    const PduInfoType request = { .SduLength = 2u };
    peer.Supply = BUFREQ_E_BUSY;
    submit(2u, &request);
    first(14u);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    first(14u);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(3u));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
}

/* Extended FC targets the sender. Mixed 11 echoes N_AE. Use a
 * separate configuration per prefix on the same fixed Com route. */
static void test_prefixes(void)
{
    static const CanTp_RxNSduType inputs[2] = {
        { .Link = { .Id = 3u,
                    .CallbackId = 1u,
                    .Length = 11u,
                    .DataFrame = 1u,
                    .FcSlot = 2u,
                    .Format = CANTP_EXTENDED,
                    .NSa = { 0x12u, TRUE },
                    .NTa = { 0x34u, TRUE } },
          .Bs = 255u,
          .STmin = 127u,
          .NarUs = 2000u,
          .NbrUs = 4000u,
          .NcrUs = 3000u,
          .PeerNbsUs = 10000u },
        { .Link = { .Id = 3u,
                    .CallbackId = 1u,
                    .Length = 11u,
                    .DataFrame = 1u,
                    .FcSlot = 2u,
                    .Format = CANTP_MIXED,
                    .NAe = { 0x56u, TRUE } },
          .Bs = 255u,
          .STmin = 0xF9u,
          .NarUs = 2000u,
          .NbrUs = 4000u,
          .NcrUs = 3000u,
          .PeerNbsUs = 10000u }
    };
    /* Send the reverse test after receiving, using the same connection
     * key and frame slots. Only rebind while the module is off. */
    static CanTp_TxNSduType output[1] = {
        { .NasUs = 2000u, .NbsUs = 4000u, .NcsUs = 3000u, .PeerNcrUs = 10000u }
    };
    static CanTp_ConfigType cfg = { .ChannelCount = 1u,
                                    .PeriodUs = 1000u,
                                    .FlexibleDataRate = TRUE,
                                    .DynId = TRUE, /* Spare CAN_ID_32 slot. */
                                    .RxFrames = CANTP_TABLE(frames),
                                    .TxFrames = CANTP_TABLE(frames),
                                    .Tx = CANTP_TABLE(output),
                                    .Rx = { .Count = 1u } };
    const uint8 prefixes[2] = { 0x34u, 0x56u };
    const uint8 targets[2] = { 0x12u, 0x56u };
    const uint8 separation[2] = { 127u, 0xF9u };
    for (uint32 i = 0u; i < 2u; ++i) {
        CanTp_Shutdown();
        cfg.Rx.Items = &inputs[i];
        output[0].Link = inputs[i].Link;
        CanTp_Init(&cfg);
        uint8 ff[8] = { prefixes[i], 0x10u, 11u, 1u, 2u, 3u, 4u, 5u };
        receive(0x321u, ff, 8u);
        Aosar_HostCanFrameType frame;
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(4u, frame.Length);
        uint8 fc[4] = { targets[i], 0x30u, 255u, separation[i] };
        TEST_ASSERT_EQUAL_UINT8_ARRAY(fc, frame.Data, 4u);
        uint8 cf[8] = { prefixes[i], 0x21u, 6u, 7u, 8u, 9u, 10u, 11u };
        receive(0x321u, cf, 8u);
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
        TEST_ASSERT_EQUAL_UINT8(11u, last_rx()->Bytes[10]);

        const PduInfoType request = { .SduLength = 11u };
        submit(2u, &request);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(prefixes[i], frame.Data[0]);
        TEST_ASSERT_EQUAL_UINT8(0x10u, frame.Data[1]);
        fc[0] = 0x77u;
        receive(0x321u, fc, 4u);
        TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
        fc[0] = targets[i];
        receive(0x321u, fc, 4u);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(prefixes[i], frame.Data[0]);
        TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[1]);
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.Confirmations);
        TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    }
}

/* The runtime report is synchronous. Cancel only the live reception
 * that triggered N_Br, without recursively issuing another report. */
static Std_ReturnType cancel_on_timeout(uint16 module, uint8 instance,
                                        uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        (error == CANTP_E_CANTPNBR_TIMEOUT_OCCURRED)) {
        peer.CancelResult = CanTp_CancelReceive(3u);
    }
    return E_OK;
}

static void test_cancel_at_wait(void)
{
    static const Det_HookType hooks[1] = { &cancel_on_timeout };
    static const Det_ConfigType cfg = { NULL_PTR, 0u, hooks, 1u };
    segmented();
    peer.Capacity = 6u;
    peer.CancelResult = E_NOT_OK;
    first(14u);
    Det_Init(&cfg);
    Det_Start();
    CanTp_MainFunction();
    CanTp_MainFunction();
    Det_Init(&host_det_config);
    Det_Start();
    TEST_ASSERT_EQUAL(E_OK, peer.CancelResult);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
}

/* Releasing the shared frame does not restore revoked upper capacity.
 * The zero-length poll must happen before submitting the queued CTS. */
static void test_shared_capacity(void)
{
    segmented();
    const PduInfoType request = { .SduLength = 2u };
    submit(2u, &request);
    first(14u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Writes);
    peer.Write = BUFREQ_E_NOT_OK;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(2u, frame.Data[0]);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Queries);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
}

/* The next SN is already due for validation while CTS awaits confirmation.
 * A correct early CF must not advance the payload. */
static void test_duplicate_at_boundary(void)
{
    segmented();
    first(14u);
    complete_fc(0x30u);
    uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    receive(0x321u, cf, 8u);
    cf[0] = 0x22u;
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(13u, last_rx()->Copied);
    cf[0] = 0x21u;
    receive(0x321u, cf, 8u);
    /* The duplicate ends Rx before Det and before the outstanding CTS
     * confirms. Only the FF and the first CF reached the upper buffer. */
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_size_t(0u, peer.DetAtIndication);
    TEST_ASSERT_EQUAL_UINT32(13u, last_rx()->Copied);
    check_sequence_error(0u, CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED);
    check_report(1u, 0x42u, CANTP_E_COM);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    cf[0] = 0x22u;
    receive(0x321u, cf, 8u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(13u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);

    /* Three bytes remain, but the first CTS is still in flight. Only
     * the preceding reception's two Det reports may precede this failure.
     * The short CF must neither append data nor trigger padding. */
    first(9u);
    receive(0x321u, cf, 4u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_size_t(2u, peer.DetAtIndication);
    TEST_ASSERT_EQUAL_UINT32(6u, last_rx()->Copied);
    check_sequence_error(2u, CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED);
    check_report(3u, 0x42u, CANTP_E_COM);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL_size_t(4u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* One byte beyond the Mixed 29 route. Keep the original peer and
 * extension observable when the FC is deferred. */
static void oversized_fd_first(Can_IdType address, uint8 extension)
{
    uint8 ff[8] = { extension, 0x10u, 161u, 1u, 2u, 3u, 4u, 5u };
    receive(FD_ID | address, ff, sizeof(ff));
}

/* A refused generic FF must not block a new source. Its OVFLW still
 * needs independent N_Ar supervision and its own address on the bus. */
static void test_overflow_lifetime(void)
{
    segmented();
    peer.Offer = BUFREQ_E_OVFL;
    oversized_fd_first(0x3412u, 0x56u);
    peer.Offer = BUFREQ_OK;
    uint8 sf[3] = { 0x56u, 1u, 42u };
    receive(FD_ID | 0x3423u, sf, 3u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    CanTp_MainFunction();
    check_report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(0x32u, frame.Data[1]);
    check_report(2u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    /* Only local N_Ar expired. Sending OVFLW cannot report NO_BUFFER. */
    check_event(IdsMConf_IdsMEvent_Ar);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

/* TP-36. Data occupies the FC slot until the last N_Br tick. A new
 * SF owns the only upper buffer. The refused FF still needs its reply.
 * @see SWS_CanTp_00318, SWS_CanTp_00248, SWS_CanTp_00332 */
static void check_queued_overflow(boolean fd)
{
    segmented();
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 2u,
                                  .MetaDataPtr = fd ? address : NULL_PTR };
    submit(fd ? 3u : 2u, &request);
    peer.Offer = BUFREQ_E_OVFL;
    if (fd) {
        oversized_fd_first(0x3412u, 0x56u);
    } else {
        first(129u);
    }
    CanTp_MainFunction();
    peer.Offer = BUFREQ_OK;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    /* The refused FF owns no live grant. Its reply must retain the
     * original values after the next reception's defaults change. */
    const PduIdType id = fd ? 1u : 3u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(id, TP_BS, 5u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(id, TP_STMIN, 0u));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    if (fd) {
        uint8 sf[3] = { 0x67u, 1u, 42u };
        receive(FD_ID | 0x3423u, sf, sizeof(sf));
    } else {
        uint8 sf[8] = { 1u, 42u, 0u, 0u, 0u, 0u, 0u, 0u };
        receive(0x321u, sf, sizeof(sf));
    }
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    /* The lower confirmation frees the slot between ticks. A new Tx
     * must not overtake the reply, even on its last eligible tick. */
    peer.Supply = BUFREQ_E_BUSY;
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(fd ? 3u : 2u, &request));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    CanTp_MainFunction();
    if (fd) {
        const uint8 expected[4] = { 0x56u, 0x32u, 2u, 1u };
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(4u, frame.Length);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, sizeof(expected));
    } else {
        complete_fc(0x32u);
    }
    ticks(2u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    check_report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    /* SEV-10. A locally transmitted OVFLW is not a peer refusal. */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_queued_overflow(void)
{
    check_queued_overflow(FALSE);
}

static void test_fd_queued_overflow(void)
{
    check_queued_overflow(TRUE);
}

/* TP-36. DATA_BUSY holds the slot without submitting a frame. Its
 * N_Cs and the first N_Br expire together, even across Tx channels. */
typedef enum
{
    DATA_BEFORE_SECOND_FF,
    DATA_AFTER_SECOND_FF,
    DATA_BUSY
} data_release;

/* Use distinct Mixed addresses and change the grant between FFs so
 * both the destination and the order of the replies are observable.
 * @see SWS_CanTp_00318, SWS_CanTp_00332, SWS_CanTp_00365, SWS_CanTp_00370 */
static void check_overflow_pair(boolean fd, data_release release)
{
    segmented();
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 2u,
                                  .MetaDataPtr = fd ? address : NULL_PTR };
    if (release == DATA_BUSY) {
        peer.Supply = BUFREQ_E_BUSY;
    }
    submit(fd ? 3u : 2u, &request);
    if (release == DATA_BUSY) {
        ticks(1u);
    }
    peer.Offer = BUFREQ_E_OVFL;
    Aosar_HostCanFrameType frame;
    if (fd) {
        oversized_fd_first(0x3412u, 0x56u);
    } else {
        first(129u);
    }
    ticks(1u);
    if (release == DATA_BEFORE_SECOND_FF) {
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    }
    const uint8 bs = fd ? 2u : 1u;
    const uint8 gap = fd ? 1u : 0xF1u;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const PduIdType rx_nsdu_id = fd ? 1u : 3u;
    const uint8 next_bs = 5u;
    const uint8 next_gap = 0u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(rx_nsdu_id, TP_BS, next_bs));
    TEST_ASSERT_EQUAL(E_OK,
                      CanTp_ChangeParameter(rx_nsdu_id, TP_STMIN, next_gap));
#else
    const uint8 next_bs = bs;
    const uint8 next_gap = gap;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    if (fd) {
        oversized_fd_first(0x3423u, 0x67u);
    } else {
        first(130u);
    }
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    if (release == DATA_AFTER_SECOND_FF) {
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    }
    /* At the first deadline the second reply still has one tick. */
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    const uint32 prior = (release == DATA_BUSY) ? 2u : 0u;
    if (release == DATA_BUSY) {
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
        check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
        check_report(1u, 0x06u, CANTP_E_TX_COM);
    } else {
        TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    }
    for (uint32 i = 0u; i < 2u; ++i) {
        const uint8 block = (i == 0u) ? bs : next_bs;
        const uint8 stmin = (i == 0u) ? gap : next_gap;
        if (fd) {
            const uint8 expected[4] = { (i == 0u) ? 0x56u : 0x67u, 0x32u, block,
                                        stmin };
            const Can_IdType target = (i == 0u) ? 0x1234u : 0x2334u;
            TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
            TEST_ASSERT_EQUAL_UINT32(FD_ID | target, frame.CanId);
            TEST_ASSERT_EQUAL_UINT8(4u, frame.Length);
            TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data,
                                          sizeof(expected));
        } else {
            check_fc(0x32u, block, stmin);
        }
        check_report(prior + i, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
        ticks(1u);
    }
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(prior + 2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_overflow_pair(void)
{
    check_overflow_pair(FALSE, DATA_BEFORE_SECOND_FF);
}

static void test_fd_overflow_pair(void)
{
    check_overflow_pair(TRUE, DATA_BEFORE_SECOND_FF);
}

static void test_blocked_overflow_pair(void)
{
    check_overflow_pair(FALSE, DATA_AFTER_SECOND_FF);
}

static void test_fd_blocked_overflow_pair(void)
{
    check_overflow_pair(TRUE, DATA_AFTER_SECOND_FF);
}

static void test_overflow_at_release(void)
{
    check_overflow_pair(FALSE, DATA_BUSY);
}

static void test_fd_overflow_at_release(void)
{
    check_overflow_pair(TRUE, DATA_BUSY);
}

/* The ninth refusal exceeds this channel's eight slots. The tenth
 * can reuse the oldest slot between ticks. Its reply must still get
 * the last N_Br opportunity, eight periods after the burst.
 * @see SWS_CanTp_00318, SWS_CanTp_00332 */
static void test_overflow_capacity(void)
{
    configure_segmented(250u, 1u, 0u);
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 2u, .MetaDataPtr = address };
    submit(3u, &request);
    peer.Offer = BUFREQ_E_OVFL;
    for (uint8 i = 1u; i <= 9u; ++i) {
        oversized_fd_first(0x3412u, i);
    }
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    check_report(0u, 0x42u, CANTP_E_COM);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    oversized_fd_first(0x3412u, 10u);
    const uint8 extensions[9] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 10u };
    for (uint32 i = 0u; i < 9u; ++i) {
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(extensions[i], frame.Data[0]);
        TEST_ASSERT_EQUAL_UINT8(0x32u, frame.Data[1]);
        check_report(i + 1u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
        ticks(1u);
    }
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(10u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(10u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
}

/* Hold both handles in CopyTxData. A full Mixed 29 burst leaves the
 * Classical channel independent, even with Tx channels interchanged.
 * Release the Classical handle before tick one and FD before tick two.
 * The last FD reply has one of ten N_Br ticks left at submission.
 * @see SWS_CanTp_00122, SWS_CanTp_00248, SWS_CanTp_00318, SWS_CanTp_00362 */
static void test_overflow_isolation(void)
{
    configure_segmented(200u, 1u, 0u);
    uint8 address[5] = { 0u };
    const PduInfoType classic = { .SduLength = 2u };
    const PduInfoType fd = { .SduLength = 2u, .MetaDataPtr = address };
    peer.Supply = BUFREQ_E_BUSY;
    submit(2u, &classic);
    submit(3u, &fd);
    peer.Offer = BUFREQ_E_OVFL;
    for (uint8 i = 1u; i <= 8u; ++i) {
        oversized_fd_first(0x3412u, i);
    }
    first(129u);
    TEST_ASSERT_EQUAL_UINT32(9u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    ticks(1u);
    complete_fc(0x32u);
    check_report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(3u));
    Aosar_HostCanFrameType frame;
    for (uint8 i = 1u; i < 8u; ++i) {
        ticks(1u);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(i, frame.Data[0]);
        TEST_ASSERT_EQUAL_UINT8(0x32u, frame.Data[1]);
        check_report(i, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    }
    /* Submit at tick nine. Only the next ten ticks count towards
     * N_Ar. A late confirmation releases the frame, never an Rx grant. */
    ticks(1u);
    ticks(9u);
    TEST_ASSERT_EQUAL_UINT32(8u, host_det_count());
    ticks(1u);
    check_report(8u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    check_report(9u, 0x06u, CANTP_E_RX_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Ar);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x32u, frame.Data[1]);
    check_report(10u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(11u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
}

/**
 * @brief Offer both FFs without a reverse FC, checking each return.
 * @param[in] offer Upper result, OK, NOT_OK or OVFL.
 * @note ADR-71. The SF-only host binding leaves N_Br inactive even at
 *       StartOfReception. Only an accepted offer needs a final indication.
 * @see SWS_CanTp_00079, SWS_CanTp_00081, SWS_CanTp_00166,
 *      SWS_CanTp_00318, ECUC_CanTp_00259
 */
static void offer_without_fc(BufReq_ReturnType offer)
{
    peer.Offer = offer;
    for (uint32 i = 0u; i < 2u; ++i) {
        const uint32 offers = peer.Offers;
        const uint32 indications = peer.Indications;
        const size_t reports = host_det_count();
        if (i == 0u) {
            first(8u);
        } else {
            oversized_fd_first(0x3412u, 0x56u);
        }
        check_idle_rx(0u);
        check_idle_rx(1u);
        TEST_ASSERT_EQUAL_UINT32(offers + 1u, peer.Offers);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Writes);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
        if (offer == BUFREQ_OK) {
            TEST_ASSERT_EQUAL_UINT32(indications + 1u, peer.Indications);
            TEST_ASSERT_EQUAL_UINT32((i == 0u) ? 8u : 161u, peer.Rx[i].Length);
            TEST_ASSERT_TRUE(peer.Rx[i].Indicated);
            TEST_ASSERT_EQUAL(E_NOT_OK, peer.Rx[i].Result);
            TEST_ASSERT_EQUAL_size_t(reports, peer.DetAtIndication);
        } else {
            TEST_ASSERT_EQUAL_UINT32(indications, peer.Indications);
        }
        if (offer == BUFREQ_E_NOT_OK) {
            TEST_ASSERT_EQUAL_size_t(reports, host_det_count());
        } else {
            check_report(reports, 0x42u, CANTP_E_COM);
            TEST_ASSERT_EQUAL_size_t(reports + 1u, host_det_count());
        }
        Aosar_HostCanFrameType frame;
        TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    }
}

/**
 * @brief Check two physical SF-only routes through FF failure and SF reuse.
 * @param[in] keepBudgets TRUE to retain nonzero N_Ar and N_Br settings.
 * @note Without an FC slot neither budget may start a timer.
 * @see SWS_CanTp_00166, SWS_CanTp_00318, ECUC_CanTp_00259
 */
static void check_first_without_fc(boolean keepBudgets)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    CanTp_Shutdown();
    cfg = CanTp_Config;
    inputs[0] = rx[0];
    inputs[1] = rx[1];
    inputs[0].Link.Functional = FALSE;
    inputs[1].Link.Functional = FALSE;
    inputs[1].Link.Length = 6u;
    if (keepBudgets) {
        /* An unconditional N_Br start would expose 1700 or 2250 us. */
        inputs[0].NarUs = 2000u;
        inputs[0].NbrUs = 3700u;
        inputs[1].NarUs = 2000u;
        inputs[1].NbrUs = 4250u;
    }
    cfg.Rx.Items = inputs;
    CanTp_Init(&cfg);
    TEST_ASSERT_TRUE(CanTp_Runtime.Config == &cfg);
    peer.CheckTimer = TRUE;
    peer.ExpectedUs = 0u;
    offer_without_fc(BUFREQ_E_NOT_OK);
    offer_without_fc(BUFREQ_E_OVFL);
    offer_without_fc(BUFREQ_OK);
    /* No orphaned FC, poll or timeout may affect the next SF. */
    ticks(4u);
    uint8 sf[3] = { 0x56u, 1u, 42u };
    receive(FD_ID | 0x3412u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(7u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    uint8 classic[8] = { 1u, 0x5Au, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u };
    receive(0x321u, classic, sizeof(classic));
    TEST_ASSERT_EQUAL_UINT32(8u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Writes);
    TEST_ASSERT_EQUAL(E_OK, peer.Rx[0].Result);
    TEST_ASSERT_EQUAL(E_OK, peer.Rx[1].Result);
    TEST_ASSERT_EQUAL_UINT8(0x5Au, peer.Rx[0].Bytes[0]);
    TEST_ASSERT_EQUAL_UINT8(42u, peer.Rx[1].Bytes[0]);
    check_idle_rx(0u);
    check_idle_rx(1u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

static void test_first_without_fc(void)
{
    check_first_without_fc(FALSE);
    tearDown();
    setUp();
    check_first_without_fc(TRUE);
}

/* Release the handle between ticks. A second FF needs its own CTS,
 * but the older refusal has only one N_Br tick left.
 * @see SWS_CanTp_00318, SWS_CanTp_00224, SWS_CanTp_00248 */
static void test_overflow_before_cts(void)
{
    segmented();
    const PduInfoType request = { .SduLength = 2u };
    submit(2u, &request);
    peer.Offer = BUFREQ_E_OVFL;
    first(129u);
    ticks(1u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    peer.Offer = BUFREQ_OK;
    first(8u);
    ticks(1u);
    complete_fc(0x32u);
    ticks(1u);
    complete_fc(0x30u);
    uint8 cf[8] = { 0x21u, 7u, 8u, 0u, 0u, 0u, 0u, 0u };
    receive(0x321u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(8u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    check_report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
}

#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF
/* Both channels release their own copy reservations at N_Cs expiry.
 * Reverse the refusal order to expose global FIFO mailbox arbitration. */
static void test_overflow_release_order(void)
{
    segmented();
    uint8 address[5] = { 0u };
    const PduInfoType classic = { .SduLength = 2u };
    const PduInfoType fd = { .SduLength = 2u, .MetaDataPtr = address };
    peer.Supply = BUFREQ_E_BUSY;
    submit(2u, &classic);
    submit(3u, &fd);
    ticks(2u);
    peer.Offer = BUFREQ_E_OVFL;
    oversized_fd_first(0x3412u, 0x56u);
    first(129u);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    complete_fc(0x32u);
    check_report(4u, 0x06u, CANTP_E_COM);
    check_report(5u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(6u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
}
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF */

/* Reserve the Classical slot without occupying the CAN mailbox,
 * then refuse a first frame that needs the same slot for its reply. */
static void hold_classic_overflow(void)
{
    segmented();
    const PduInfoType request = { .SduLength = 2u };
    peer.Supply = BUFREQ_E_BUSY;
    submit(2u, &request);
    peer.Offer = BUFREQ_E_OVFL;
    first(129u);
}

/* BUSY outlasts only the first N_Br. Cancellation frees the slot in
 * time for the second reply, without reviving the expired one. */
static void test_overflow_slot_expiry(void)
{
    hold_classic_overflow();
    ticks(1u);
    /* A revived first reply would still carry BS 1. */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const uint8 next_bs = 5u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_BS, next_bs));
#else
    const uint8 next_bs = 1u;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    first(130u);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ticks(1u);
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    ticks(1u);
    check_fc(0x32u, next_bs, 0xF1u);
    check_report(2u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    ticks(2u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* TP-33 and TP-36. The Com peer starts at byte two for this route.
 * Confirm the FF before returning so that N_Bs starts at tick zero. */
static void start_tx(uint8 total)
{
    const PduInfoType request = { .SduLength = total };
    const uint8 expected[8] = { 0x10u, total, 2u, 3u, 4u, 5u, 6u, 7u };
    Aosar_HostCanFrameType frame;
    submit(2u, &request);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, 8u);
}

static void flow(uint8 pci, uint8 block, uint8 separation)
{
    uint8 fc[8] = { pci, block, separation, 0u, 0u, 0u, 0u, 0u };
    receive(0x321u, fc, 8u);
}

/* TP-33. On this functional pair the eighth byte requires a forbidden
 * FF. Neither direction may acquire another Com buffer.
 * @see SWS_CanTp_00093 */
static void test_functional_classic(void)
{
    /* Conflicting bytes check that CopyTxData supplies the payload and
     * the ECU fixes the ID. Check CanTp_Address separately for reads
     * of the pointer fields themselves on the specific path.
     * @see SWS_CanTp_00225, SWS_CanTp_00299 */
    uint8 unused[8] = { 0u };
    PduInfoType request = { .SduDataPtr = unused,
                            .MetaDataPtr = unused,
                            .SduLength = 7u };
    Aosar_HostCanFrameType frame;
    submit(2u, &request);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    const uint8 expected[7] = { 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    TEST_ASSERT_EQUAL_UINT32(0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(7u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, &frame.Data[1], sizeof(expected));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    receive(frame.CanId, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), last_rx()->Length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, last_rx()->Bytes, sizeof(expected));
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    request.SduLength = 8u;
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(2u, &request));
    /* SEV-17. Neither the valid SF nor a local rejection qualifies. */
    first(7u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    first(8u);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Functional);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_report(0u, 0x49u, CANTP_E_INVALID_TATYPE);
    check_report(1u, 0x42u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
}

/* TP-36. Both directions of the duplex session are active, with no
 * mailbox result outstanding. Shutdown must not notify either peer.
 * @see SWS_CanTp_00200 */
static void test_silent_shutdown(void)
{
    segmented();
    start_tx(14u);
    first(14u);
    complete_fc(0x30u);
    TEST_ASSERT_EQUAL_UINT32(6u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    CanTp_Shutdown();
    ticks(4u);
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* A WAIT extends only N_Bs. The next CTS changes both BS and STmin.
 * Include the time already spent waiting since the last CF result. */
static void test_tx_blocks(void)
{
    segmented();
    start_tx(28u);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    /* Sharing the numeric ID with an active sender does not lock Rx. */
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_BS, 0u));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    /* The frame is free but the channel still waits for its first FC. */
    const PduInfoType duplicate = { .SduLength = 8u };
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(2u, &duplicate));
    ticks(3u);
    flow(0x31u, 0u, 0x80u);
    ticks(3u);
    flow(0x31u, 0u, 0x80u);
    ticks(3u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    flow(0x30u, 1u, 1u);
    flow(0x32u, 0u, 0u); /* Unexpected before the first CF result. */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Data[1]);
    ticks(1u);
    flow(0x30u, 2u, 3u);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Copies);
    ticks(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x22u, frame.Data[0]);
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    ticks(1u);
    /* CF3 is eligible exactly at N_Cs. Its submission starts a fresh
     * two-tick N_As. A confirmation one tick later must still succeed. */
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    ticks(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x23u, frame.Data[0]);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    flow(0x30u, 0u, 0xF9u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    const uint8 last[8] = {
        0x24u, 29u, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(last, frame.Data, 8u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* BS zero and 255 both allow these full and partial final blocks.
 * No extra FC or upper confirmation is needed at an exact boundary. */
static void test_tx_lengths(void)
{
    segmented();
    static const uint8 lengths[5] = { 8u, 12u, 13u, 14u, 128u };
    for (uint32 i = 0u; i < 5u; ++i) {
        start_tx(lengths[i]);
        flow(0x30u, i == 2u ? 1u : (i == 4u ? 255u : 0u), 0u);
        for (uint32 pos = 6u; pos < lengths[i]; pos += 7u) {
            if (pos > 6u) {
                ticks(1u);
            }
            Aosar_HostCanFrameType frame;
            TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
            TEST_ASSERT_EQUAL_UINT8(0x20u | (((pos + 1u) / 7u) % 16u),
                                    frame.Data[0]);
            for (uint32 j = 0u; j < 7u; ++j) {
                TEST_ASSERT_EQUAL_UINT8((pos + j) < lengths[i] ? pos + j + 2u
                                                               : 0xA5u,
                                        frame.Data[j + 1u]);
            }
        }
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.Confirmations);
        TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* A reserved STmin remains at 127 ms across CTS changes. Inline
 * confirmations must not recursively submit the following frame. */
static void test_tx_separation(void)
{
    configure_transport(1000u, 1u, 0u, TRUE, FALSE, 127000u, default_nas);
    start_tx(27u);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    flow(0x30u, 2u, 0x80u);
    ticks(126u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Copies);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    flow(0x30u, 1u, 0u);
    ticks(126u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* Mixed 29. The FF carries 61 bytes, leaving one full CF and a
 * final byte. Reverse only the address pair for incoming FC. */
static void start_fd_tx(void)
{
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
    uint8 tuple[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
#else
    uint8 tuple[5] = { 0u, 0x12u, 0u, 0x34u, 0x56u };
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    const PduInfoType request = { .SduLength = 124u, .MetaDataPtr = tuple };
    submit(3u, &request);
    /* Overwrite both address items regardless of platform byte order. */
    (void)memset(tuple, 0, sizeof(tuple));
    uint8 fc[4] = { 0x56u, 0x30u, 0u, 1u };
    receive(FD_ID | 0x1234u, fc, 4u); /* Too early, FF still pending. */
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x3412u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(0x56u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x10u, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT8(124u, frame.Data[2]);
}

/* TP-36. Channel zero can grant CTS just as the FD data confirmation
 * frees channel one's FC handle. Different handles share one mailbox.
 * The later channel's lower rejection must not start an N_Ar timeout.
 * @see SWS_CanTp_00224, SWS_CanTp_00248, SWS_CanTp_00318, SWS_CanTp_00229 */
static void test_overflow_channel_order(void)
{
    segmented();
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    /* FD Tx is also on channel zero. CF2 becomes eligible on the CTS
     * tick but still has N_Cs budget to wait for its own handle. */
    start_fd_tx();
    uint8 fc[4] = { 0x56u, 0x30u, 0u, 1u };
    receive(FD_ID | 0x1234u, fc, sizeof(fc));
#else
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 2u, .MetaDataPtr = address };
    submit(3u, &request);
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    peer.Offer = BUFREQ_E_OVFL;
    oversized_fd_first(0x3412u, 0x56u);
    peer.Offer = BUFREQ_OK;
    peer.Capacity = 6u; /* Only the Classical FF fits until the next poll. */
    first(8u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[1]);
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    peer.Capacity = 8u;
    ticks(1u);
    complete_fc(0x30u);
    check_report(0u, 0x06u, CANTP_E_COM);
    uint8 cf[8] = { 0x21u, 7u, 8u, 0u, 0u, 0u, 0u, 0u };
    receive(0x321u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(8u, last_rx()->Copied);
    ticks(1u);
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x22u, frame.Data[1]);
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void tx_flow(boolean fd, uint8 pci)
{
    if (fd) {
        uint8 fc[4] = { 0x56u, pci, 1u, 0u };
        receive(FD_ID | 0x1234u, fc, sizeof(fc));
    } else {
        flow(pci, 1u, 0u);
    }
}

/* Wrong address pair, wrong N_AE and missing STmin must all be
 * ignored before the complete, matching FC. */
static void ignored_fd_flows(uint8 pci)
{
    uint8 fc[4] = { 0x56u, pci, 0u, 1u };
    receive(FD_ID | 0x3412u, fc, 4u);
    fc[0] = 0x57u;
    receive(FD_ID | 0x1234u, fc, 4u);
    fc[0] = 0x56u;
    receive(FD_ID | 0x1234u, fc, 3u);
}

/* SEV-10/11. Only the complete, matching FC terminates the request. */
static void check_flow_status(boolean fd, uint8 pci)
{
    host_det_clear();
    const uint32 before = peer.Confirmations;
    if (fd) {
        start_fd_tx();
        ignored_fd_flows(pci);
    } else {
        start_tx(14u);
    }
    TEST_ASSERT_EQUAL_UINT32(before, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    const uint32 copies = peer.Copies;
    tx_flow(fd, pci);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(fd ? 3u : 2u, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    if (pci == 0x32u) {
        check_report(0u, 0x42u, CANTP_E_FC_OVERFLOW_RECEIVED);
        check_report(1u, 0x42u, CANTP_E_COM);
        TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    } else {
        check_report(0u, 0x42u, CANTP_E_COM);
        TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    }
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_tx_event((pci == 0x32u) ? IdsMConf_IdsMEvent_Overflow
                                  : IdsMConf_IdsMEvent_Status,
                   before);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    tx_flow(fd, pci);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_flow_status(void)
{
    segmented();
    for (uint8 pci = 0x32u; pci <= 0x3Fu; ++pci) {
        check_flow_status(FALSE, pci);
        check_flow_status(TRUE, pci);
    }
}

/* SEV-18. Missing padding always aborts. Only a complete Normal
 * PCI identifies a peer status independently of that error. */
static void check_short_flow(uint8 pci, uint8 lengthBytes)
{
    const boolean complete = lengthBytes >= 3u;
    uint8 fc[8] = { pci, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
    host_det_clear();
    const uint32 before = peer.Confirmations;
    start_tx(14u);
    const uint32 copies = peer.Copies;
    receive(0x321u, fc, lengthBytes);
    check_report(0u, 0x42u, CANTP_E_PADDING);
    if (complete && (pci == 0x32u)) {
        check_report(1u, 0x42u, CANTP_E_FC_OVERFLOW_RECEIVED);
        check_report(2u, 0x42u, CANTP_E_COM);
        TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
    } else {
        check_report(1u, 0x42u, CANTP_E_COM);
        TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    }
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    if (complete && (pci >= 0x32u)) {
        check_tx_event((pci == 0x32u) ? IdsMConf_IdsMEvent_Overflow
                                      : IdsMConf_IdsMEvent_Status,
                       before);
    }
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_short_flow(void)
{
    segmented();
    for (uint8 lengthBytes = 1u; lengthBytes < 8u; ++lengthBytes) {
        for (uint8 pci = 0x30u; pci <= 0x3Fu; ++pci) {
            check_short_flow(pci, lengthBytes);
        }
    }
}

/* SEV-12. With BS one, CF1 confirmation arms a fresh N_Bs. A WAIT
 * just before expiry renews all four ticks without another copy. */
static void check_flow_timeout(boolean fd, boolean boundary, boolean renew)
{
    host_det_clear();
    const uint32 before = peer.Confirmations;
    if (fd) {
        start_fd_tx();
    } else {
        start_tx(14u);
    }
    if (boundary) {
        ticks(3u);
        tx_flow(fd, 0x30u);
        Aosar_HostCanFrameType frame;
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(fd ? 64u : 8u, frame.Length);
        TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[fd ? 1u : 0u]);
    }
    const uint32 copies = peer.Copies;
    if (renew) {
        ticks(3u);
        tx_flow(fd, 0x31u);
    }
    ticks(3u);
    TEST_ASSERT_EQUAL_UINT32(before, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(fd ? 3u : 2u, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_tx_event(IdsMConf_IdsMEvent_Bs, before);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    tx_flow(fd, 0x30u);
    tx_flow(fd, 0x31u);
    ticks(4u);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_flow_timeout(void)
{
    segmented();
    for (uint32 run = 0u; run < 2u; ++run) {
        const boolean renew = run != 0u;
        check_flow_timeout(FALSE, FALSE, renew);
        check_flow_timeout(FALSE, TRUE, renew);
        check_flow_timeout(TRUE, FALSE, renew);
        check_flow_timeout(TRUE, TRUE, renew);
    }
}

static void test_peer_wait(void)
{
    segmented();
    start_tx(14u);
    ticks(3u);
    flow(0x31u, 255u, 127u);
    ticks(3u);
    flow(0x31u, 255u, 127u);
    /* SEV-06. Peer WAITs renew N_Bs and never count against local WFTmax. */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    ticks(3u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    check_report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_tx_event(IdsMConf_IdsMEvent_Bs, 0u);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

/* A rejected CF and a negative CF result each close only one SDU.
 * A late confirmation cannot turn failure into success. */
static void test_tx_lower_failure(void)
{
    segmented();
    start_tx(14u);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    flow(0x30u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    start_tx(14u);
    flow(0x30u, 0u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    CanTp_TxConfirmation(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(1u, 0x40u, CANTP_E_COM);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
}

static void test_tx_busy(void)
{
    segmented();
    start_tx(14u);
    peer.Supply = BUFREQ_E_BUSY;
    flow(0x30u, 1u, 0u);
    ticks(1u);
    peer.Supply = BUFREQ_OK;
    ticks(1u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Data[1]);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    peer.Supply = BUFREQ_E_BUSY;
    flow(0x30u, 0u, 0u);
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(7u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    peer.Supply = BUFREQ_OK;
    start_tx(14u);
    peer.Supply = BUFREQ_E_NOT_OK;
    flow(0x30u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(2u, 0x42u, CANTP_E_COM);
    /* Neither N_Cs nor a copy refusal carries an invalid FC status. */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* The next CF is eligible at CF1 confirmation for STmin zero.
 * With a three-tick N_Cs, recovery succeeds at tick two only. */
static void test_tx_zero_gap(void)
{
    segmented();
    Aosar_HostCanFrameType frame;
    start_tx(14u);
    flow(0x30u, 0u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    peer.Supply = BUFREQ_E_BUSY;
    ticks(1u);
    peer.Supply = BUFREQ_OK;
    ticks(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x22u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);

    start_tx(14u);
    flow(0x30u, 2u, 0u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    peer.Supply = BUFREQ_E_BUSY;
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    peer.Supply = BUFREQ_OK;
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
}

/* Both kinds of contention end the SDU once without submitting CF2. */
static void check_cf_timeout(uint32 copies)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* Confirm CF1 with a 2 ms gap before the last byte on either bus. */
static void start_cf_gap(boolean fd)
{
    if (fd) {
        start_fd_tx();
        uint8 fc[4] = { 0x56u, 0x30u, 0u, 2u };
        receive(FD_ID | 0x1234u, fc, sizeof(fc));
    } else {
        start_tx(14u);
        flow(0x30u, 0u, 2u);
    }
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[fd ? 1u : 0u]);
}

/* TP-36. STmin consumes two of three N_Cs ticks. A BUSY first fetch
 * cannot be retried on tick three, even if Com is ready by then.
 * @see SWS_CanTp_00167, SWS_CanTp_00184, SWS_CanTp_00280 */
static void check_cf_budget(boolean fd)
{
    segmented();
    start_cf_gap(fd);
    peer.Supply = BUFREQ_E_BUSY;
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Copies);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    peer.Supply = BUFREQ_OK;
    ticks(1u);
    check_cf_timeout(3u);
}

static void test_classic_cf_budget(void)
{
    check_cf_budget(FALSE);
}

static void test_fd_cf_budget(void)
{
    check_cf_budget(TRUE);
}

/* TP-42. At 700 us per tick, STmin releases CF2 on tick three.
 * A retry on tick four either succeeds and starts a fresh N_As or
 * stays BUSY until N_Cs expires on tick five.
 * @see SWS_CanTp_00164, SWS_CanTp_00300, ECUC_CanTp_00263, ECUC_CanTp_00265 */
static void check_fractional_cf(boolean fd, boolean ready_on_retry)
{
    const Peer ready = { 0 };
    peer = ready;
    host_det_clear();
    configure_segmented(700u, 1u, 0u);
    start_cf_gap(fd);
    peer.Supply = BUFREQ_E_BUSY;
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Copies);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    if (ready_on_retry) {
        peer.Supply = BUFREQ_OK;
    }
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    if (!ready_on_retry) {
        peer.Supply = BUFREQ_OK;
        ticks(1u);
        check_cf_timeout(4u);
        return;
    }
    ticks(2u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x22u, frame.Data[fd ? 1u : 0u]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(fd ? 3u : 2u, peer.TxId);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_fractional_cf(void)
{
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        check_fractional_cf(bus != 0u, FALSE);
        check_fractional_cf(bus != 0u, TRUE);
    }
}

/* WAIT ages the gap but not the next N_Cs. After CTS the remaining
 * two ticks of STmin and one tick of contention exhaust the budget.
 * @see SWS_CanTp_00248, SWS_CanTp_00315, SWS_CanTp_00280 */
static void test_cf_shared_budget(void)
{
    segmented();
    start_tx(14u);
    flow(0x30u, 1u, 0u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    ticks(2u);
    flow(0x31u, 0u, 0u);
    ticks(2u);
    flow(0x30u, 0u, 6u);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Copies);
    first(13u); /* The local CTS owns the shared handle at eligibility. */
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    complete_fc(0x30u);
    ticks(1u);
    check_cf_timeout(2u);
}

/* Rx runs first after both deadlines have reached zero. Deliver the
 * late event during the synchronous N_Br report, before Tx dispatch. */
static Std_ReturnType deliver_at_expiry(uint16 module, uint8 instance,
                                        uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        (error == CANTP_E_CANTPNBR_TIMEOUT_OCCURRED)) {
        if (peer.LatePci == 0u) {
            Aosar_HostCanFrameType frame;
            TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
            TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[0]);
            /* N_As expiry stays pending after the frame is released. */
            peer.CancelResult = CanTp_CancelTransmit(3u);
            peer.ConfirmationsAtCancel = peer.Confirmations;
        } else {
            tx_flow(peer.LateFd, peer.LatePci);
            peer.LatePci = 0u;
        }
    }
    return E_OK;
}

static void test_tx_expiry(void)
{
    /* Both senders have the same N_Bs. The N_As control uses the
     * Classical data confirmation instead of a peer FC. */
    const struct
    {
        uint8 Pci;  /**< Late FC byte or zero for the N_As control. */
        boolean Fd; /**< TRUE selects the Mixed 29 sender. */
    } events[] = { { 0x31u, FALSE },
                   { 0x30u, FALSE },
                   { 0u, FALSE },
                   { 0x31u, TRUE },
                   { 0x30u, TRUE } };
    const Det_HookType hooks[2] = { host_det_config.RuntimeErrorCallouts[0],
                                    &deliver_at_expiry };
    const Det_ConfigType cfg = { NULL_PTR, 0u, hooks, 2u };
    /* Keep the single local WAIT below its own reporting limit. */
    configure_segmented(1000u, 2u, 0u);
    for (uint32 i = 0u; i < (sizeof(events) / sizeof(events[0])); ++i) {
        const boolean data = events[i].Pci == 0u;
        peer.LatePci = events[i].Pci;
        peer.LateFd = events[i].Fd;
        if (peer.LateFd) {
            start_fd_tx();
        } else {
            start_tx(13u);
        }
        if (data) {
            flow(0x30u, 0u, 0u);
        } else {
            ticks(2u);
        }
        const uint32 before = peer.Copies;
        peer.Capacity = 6u;
        first(14u);
        Det_Init(&cfg);
        Det_Start();
        ticks(2u);
        Det_Init(&host_det_config);
        Det_Start();
        /* Release the local WAIT before checking the late CTS or WAIT
         * injected on the expiry tick. Only N_Bs qualifies here. */
        complete_fc(0x31u);
        TEST_ASSERT_EQUAL_UINT8(0u, peer.LatePci);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        if (!data) {
            check_tx_event(IdsMConf_IdsMEvent_Bs, i);
        }
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
        TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(3u));
        if (data) {
            TEST_ASSERT_EQUAL(E_NOT_OK, peer.CancelResult);
            TEST_ASSERT_EQUAL_UINT32(i, peer.ConfirmationsAtCancel);
        }
        TEST_ASSERT_EQUAL_UINT32(before, peer.Copies);
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.Confirmations);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
        check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        check_report(1u, 0x06u,
                     data ? CANTP_E_CANTPNAS_TIMEOUT_OCCURRED
                          : CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
        check_report(2u, 0x06u, CANTP_E_TX_COM);
        TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
        TEST_ASSERT_FALSE(host_det_overflowed());
        host_det_clear();
    }
}

/* Keep the hook list alive through teardown. Probes that assert inside
 * these hooks run in separate processes to isolate Det's recursion guard. */
static void tick_with_hook(Det_HookType hook)
{
    static Det_HookType hooks[2] = { NULL, NULL };
    const Det_ConfigType cfg = { NULL_PTR, 0u, hooks, 2u };
    hooks[0] = host_det_config.RuntimeErrorCallouts[0];
    hooks[1] = hook;
    Det_Init(&cfg);
    Det_Start();
    ticks(1u);
    Det_Init(&host_det_config);
    Det_Start();
}

/* Inject one more refusal while the first confirmation owns its slot. */
static Std_ReturnType refuse_on_confirmation(uint16 module, uint8 instance,
                                             uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x40u) &&
        (error == CANTP_E_FC_OVERFLOW_TRANSMITTED) && (peer.Offers == 2u)) {
        first(131u);
    }
    return E_OK;
}

/* Inline confirmations can drain both old replies at their deadline.
 * The third FF received by the hook belongs to the next period. */
static void test_inline_overflow(void)
{
    hold_classic_overflow();
    first(130u);
    ticks(1u);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    tick_with_hook(&refuse_on_confirmation);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
    for (uint32 i = 0u; i < 3u; ++i) {
        check_report(i, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
}

/* Rx runs before Tx on the expiry tick. Record the result here and
 * assert outside Det so a failed test cannot strand its recursion guard. */
static Std_ReturnType cancel_tx_at_expiry(uint16 module, uint8 instance,
                                          uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        (error == CANTP_E_CANTPNCR_TIMEOUT_OCCURRED)) {
        peer.CancelResult = CanTp_CancelTransmit(peer.CancelTxId);
        peer.ConfirmationsAtCancel = peer.Confirmations;
    }
    return E_OK;
}

/* TP-36. The simultaneous N_Cr report must not replace the pending
 * Tx timeout with a successful cancellation. Both sessions fail once.
 * @see SWS_CanTp_00229, SWS_CanTp_00361, SWS_CanTp_00363, SWS_CanTp_00365 */
static void check_tx_expiry(PduIdType tx_id, uint8 error)
{
    peer.CancelTxId = tx_id;
    peer.CancelResult = E_OK; /* A missing hook must fail the result check. */
    const uint32 copies = peer.Copies;
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    tick_with_hook(&cancel_tx_at_expiry);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.CancelResult);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.ConfirmationsAtCancel);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    check_report(2u, 0x06u, error);
    check_report(3u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
}

/* Start the two-tick FD N_As one tick into the Classical N_Cr.
 * The overdue result only releases the FD slot for the next request.
 * @see SWS_CanTp_00075 */
static void test_cancel_at_nas(void)
{
    segmented();
    first(14u);
    complete_fc(0x30u);
    ticks(1u);
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 61u, .MetaDataPtr = address };
    submit(3u, &request);
    ticks(1u);
    check_tx_expiry(1u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT16(3u, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(3u, &request));
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    submit(3u, &request);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
}

static void test_cancel_at_nbs(void)
{
    segmented();
    start_tx(13u);
    ticks(1u); /* Three of four N_Bs ticks remain when N_Cr starts. */
    first(14u);
    complete_fc(0x30u);
    ticks(2u);
    check_tx_expiry(3u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
}

static void test_cancel_at_ncs(void)
{
    segmented();
    start_tx(13u);
    first(14u);
    complete_fc(0x30u);
    /* BUSY keeps the granted CF pending for the same three ticks as N_Cr. */
    peer.Supply = BUFREQ_E_BUSY;
    flow(0x30u, 0u, 0u);
    ticks(2u);
    check_tx_expiry(3u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
}

/* A four-tick gap cannot fit in three ticks. The simultaneous N_Cr
 * hook cannot cancel the expired N_Cs or cause an early CF. */
static void test_cancel_at_gap_expiry(void)
{
    segmented();
    start_tx(14u);
    flow(0x30u, 0u, 4u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    first(14u);
    complete_fc(0x30u);
    ticks(2u);
    check_tx_expiry(3u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    ticks(1u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
}

/* A live N_Bs and a nonzero STmin gap both allow cancellation.
 * @see SWS_CanTp_00255, SWS_CanTp_00256 */
static void test_cancel_before_expiry(void)
{
    segmented();
    start_tx(14u);
    ticks(3u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(3u));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    start_tx(14u);
    flow(0x30u, 0u, 5u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[0]);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(3u));
    ticks(5u);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* With zero STmin the first fetch of CF2 is due one tick after CF1.
 * Use one tick of N_Cs for cancellation alone. With three ticks the
 * replacement SF can retry its first BUSY copy on the following tick.
 * The old CF must never reach the bus, even when its copy succeeds.
 * @see SWS_CanTp_00167, SWS_CanTp_00243, SWS_CanTp_00255 */
static void check_cancel_on_copy(boolean fd, boolean resubmit)
{
    configure_segmented(resubmit ? 1000u : 3000u, 1u, 0u);
    Aosar_HostCanFrameType frame;
    if (fd) {
        uint8 address[5] = { 0u };
        const PduInfoType request = { .SduLength = 124u,
                                      .MetaDataPtr = address };
        submit(3u, &request);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
        uint8 fc[4] = { 0u, 0x30u, 0u, 0u };
        receive(FD_ID, fc, sizeof(fc));
    } else {
        start_tx(14u);
        flow(0x30u, 0u, 0u);
    }
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[fd ? 1u : 0u]);
    peer.CancelOnCopy = TRUE;
    peer.ResubmitOnCancel = resubmit;
    peer.CancelResult = E_NOT_OK;
    ticks(1u);
    /* Drain any unexpected frame so later tests start idle. */
    const boolean sent = Aosar_HostCanComplete(&frame);
    TEST_ASSERT_EQUAL(E_OK, peer.CancelResult);
    TEST_ASSERT_FALSE(sent);
    TEST_ASSERT_EQUAL_UINT32(resubmit ? 4u : 3u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(fd ? 3u : 2u, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    if (resubmit) {
        const uint32 offset = fd ? 1u : 0u;
        peer.Supply = BUFREQ_OK;
        ticks(1u);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT32(fd ? FD_ID : 0x321u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(fd ? 4u : 8u, frame.Length);
        if (fd) {
            TEST_ASSERT_EQUAL_UINT8(0x67u, frame.Data[0]);
        }
        TEST_ASSERT_EQUAL_UINT8(2u, frame.Data[offset]);
        TEST_ASSERT_EQUAL_UINT8(fd ? 3u : 2u, frame.Data[offset + 1u]);
        TEST_ASSERT_EQUAL_UINT8(fd ? 4u : 3u, frame.Data[offset + 2u]);
        TEST_ASSERT_EQUAL_UINT32(5u, peer.Copies);
        TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
        TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_cancel_on_classic_copy(void)
{
    check_cancel_on_copy(FALSE, FALSE);
}

static void test_cancel_on_fd_copy(void)
{
    check_cancel_on_copy(TRUE, FALSE);
}

static void test_resubmit_on_classic_copy(void)
{
    check_cancel_on_copy(FALSE, TRUE);
}

static void test_resubmit_on_fd_copy(void)
{
    check_cancel_on_copy(TRUE, TRUE);
}

/* Submit a full Mixed 29 CF with the requested sequence number. */
static void fd_cf(uint8 sn)
{
    uint8 cf[12] = {
        0x56u, (uint8)(0x20u | sn), 10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u,
        19u
    };
    receive(FD_ID | 0x3412u, cf, sizeof(cf));
}

static void complete_fd_flow(uint8 status)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x1234u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(4u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(0x56u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(status, frame.Data[1]);
}

/* A busy Classical data owner cannot hold up the second FD reply.
 * Reset before the Classical reply's last tick must discard it. */
static void test_overflow_handles(void)
{
    hold_classic_overflow();
    oversized_fd_first(0x3412u, 0x56u);
    oversized_fd_first(0x3412u, 0x56u);
    complete_fd_flow(0x32u);
    ticks(1u);
    complete_fd_flow(0x32u);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    /* A second reset in Init would hide missing shutdown cleanup. */
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(1u, CanTp_Runtime.Overflow.Count);
    TEST_ASSERT_EQUAL_UINT32(1u, CanTp_Runtime.Overflow.Due);
#endif /* TEST_SEV_ALL */
    CanTp_Shutdown();
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(0u, CanTp_Runtime.Overflow.Count);
    TEST_ASSERT_EQUAL_UINT32(0u, CanTp_Runtime.Overflow.Due);
#endif /* TEST_SEV_ALL */
    CanTp_Init(&CanTp_Config);
    ticks(2u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    check_report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    check_report(1u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
}

/* Nine initial bytes leave exactly two full CFs on this Mixed 29 route. */
static void start_fd_block(void)
{
    uint8 ff[12] = { 0x56u, 0x10u, 29u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };
    receive(FD_ID | 0x3412u, ff, sizeof(ff));
}

/* TP-36. Start the two-tick N_Br one tick after a BUSY three-tick
 * N_Cs. No data frame reached CanIf. The final poll must submit CTS
 * or WAIT on the shared handle regardless of channel order.
 * @see SWS_CanTp_00224, SWS_CanTp_00341, SWS_CanTp_00248, SWS_CanTp_00280 */
static void check_shared_deadline(boolean fd, boolean wait)
{
    configure_segmented(1000u, 2u, 2u);
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 2u,
                                  .MetaDataPtr = fd ? address : NULL_PTR };
    peer.Supply = BUFREQ_E_BUSY;
    submit(fd ? 3u : 2u, &request);
    ticks(1u);
    if (wait) {
        peer.Capacity = fd ? 9u : 6u; /* Only the FF payload fits. */
    }
    if (fd) {
        start_fd_block();
    } else {
        first(13u);
    }
    ticks(1u);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Queries);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    /* The Tx timeout must leave the submitted FC awaiting confirmation.
     * Only queued FD places the Tx channel before the Rx channel. */
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(fd ? 3u : 2u, &request));
    const boolean txFirst = fd && ((CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON);
    const size_t txIndex = (wait && !txFirst) ? 1u : 0u;
    check_report(txIndex, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(txIndex + 1u, 0x06u, CANTP_E_TX_COM);
    if (wait) {
        check_report(txFirst ? 2u : 0u, 0x06u,
                     CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        if (fd) {
            complete_fd_flow(0x31u);
        } else {
            complete_fc(0x31u);
        }
        peer.Capacity = sizeof(peer.Rx[0].Bytes);
        ticks(1u);
        TEST_ASSERT_EQUAL_UINT32(3u, peer.Queries);
    }
    if (fd) {
        complete_fd_flow(0x30u);
        fd_cf(1u);
        fd_cf(2u);
    } else {
        complete_fc(0x30u);
        uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
        receive(0x321u, cf, sizeof(cf));
    }
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(fd ? 29u : 13u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(wait ? 3u : 2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_shared_cts_deadline(void)
{
    check_shared_deadline(FALSE, FALSE);
}

static void test_shared_wait_deadline(void)
{
    check_shared_deadline(FALSE, TRUE);
}

static void test_fd_shared_cts_deadline(void)
{
    check_shared_deadline(TRUE, FALSE);
}

static void test_fd_shared_wait_deadline(void)
{
    check_shared_deadline(TRUE, TRUE);
}

/* TP-36. Both FC deadlines coincide with the BUSY copy's N_Cs.
 * With queueing off, Rx must release its own channel's reservation
 * before draining OVFLW. With queueing on, Tx on channel zero runs
 * first. In both cases inline OVFLW confirmation must allow CTS.
 * @see SWS_CanTp_00318, SWS_CanTp_00224, SWS_CanTp_00248, SWS_CanTp_00280 */
static void test_fd_release_before_cts(void)
{
    segmented();
    uint8 address[5] = { 0u };
    const PduInfoType request = { .SduLength = 2u, .MetaDataPtr = address };
    peer.Supply = BUFREQ_E_BUSY;
    submit(3u, &request);
    ticks(1u);
    peer.Offer = BUFREQ_E_OVFL;
    oversized_fd_first(0x3412u, 0x56u);
    peer.Offer = BUFREQ_OK;
    start_fd_block();
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    check_report(2u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
#else
    check_report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    check_report(1u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(2u, 0x06u, CANTP_E_TX_COM);
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    /* Completing both CFs proves the inline CTS advanced Rx to data. */
    fd_cf(1u);
    fd_cf(2u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(29u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
}

/* TP-38. One byte short of a complete block. A confirmed CTS between
 * two WAITs must reset the streak even on the last one-byte block.
 * @see SWS_CanTp_00223, SWS_CanTp_00325, ECUC_CanTp_00251 */
static void test_fd_wait_window(void)
{
    configure_segmented(1000u, 0u, 2u);
    peer.Capacity = 9u;
    uint8 ff[12] = { 0x56u, 0x10u, 30u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };
    receive(FD_ID | 0x3412u, ff, sizeof(ff));
    ticks(1u);
    peer.Capacity = 28u;
    ticks(1u);
    check_fd_grant(0x31u);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    peer.Capacity = 29u;
    ticks(1u);
    check_fd_grant(0x30u);
    fd_cf(1u);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Queries);
    fd_cf(2u);
    TEST_ASSERT_EQUAL_UINT32(29u, last_rx()->Copied);
    ticks(2u);
    check_fd_grant(0x31u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    check_report(1u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    peer.Capacity = 30u;
    ticks(1u);
    check_fd_grant(0x30u);
    uint8 last[3] = { 0x56u, 0x23u, 30u };
    receive(FD_ID | 0x3412u, last, sizeof(last));
    TEST_ASSERT_EQUAL_UINT32(6u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(30u, last_rx()->Bytes[29]);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* Independent CF gaps on each bus. Zero means no main function call. */
typedef struct
{
    uint32 oddTicks;  /**< Main cycles before each odd CF, 0 to 2. */
    uint32 evenTicks; /**< Main cycles before each even CF, 0 to 2. */
} CfWaits;

/**
 * @brief Check the remaining N_Cr before a CF can reload or clear it.
 * @param[in] channelIndex Receive channel, 0 for Classic or 1 for FD.
 * @param[in] gapTicks Cycles since CTS confirmation or prior CF, 0 to 2.
 * @param[in] ncrUs Configured N_Cr in microseconds, above the elapsed time.
 * @see SWS_CanTp_00312, ECUC_CanTp_00279
 */
static void check_cf_wait(uint32 channelIndex, uint32 gapTicks, uint32 ncrUs)
{
    TEST_ASSERT_TRUE(gapTicks <= 2u);
    const uint32 elapsedUs = gapTicks * 1000u;
    TEST_ASSERT_TRUE(ncrUs > elapsedUs);
    ticks(gapTicks);
    check_rx_timer(channelIndex, CANTP_RX_DATA, ncrUs - elapsedUs);
    /* The other route has either not started or already completed. */
    const uint32 otherIndex = (channelIndex == 0u) ? 1u : 0u;
    const CanTp_ChannelType *other = &CanTp_Runtime.Channels[otherIndex];
    TEST_ASSERT_FALSE(other->Rx.Active);
    TEST_ASSERT_EQUAL_UINT32(0u, other->Rx.RemainingUs);
}

/* ADR-68/69. All expire on tick three. Swapping the midpoint pair
 * changes the remaining time by just one microsecond. */
static const TimerPair ncr_pairs[] = {
    { 3000u, 3000u }, { 2001u, 2999u }, { 2999u, 2001u },
    { 2500u, 2501u }, { 2501u, 2500u },
};

/**
 * @brief Install independent receive budgets while CanTp is off.
 * @param[in] br Local N_Br intervals, each plus 2000 us for N_Ar.
 * @param[in] cr N_Cr intervals for Classic and FD.
 */
static void configure_timer_pair(TimerPair br, TimerPair cr)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    const CanTp_RxTableType table = CANTP_TABLE(inputs);
    segmented();
    TEST_ASSERT_NOT_NULL(CanTp_Runtime.Config);
    cfg = *CanTp_Runtime.Config;
    CanTp_Shutdown();
    TEST_ASSERT_EQUAL_UINT32(table.Count, cfg.Rx.Count);
    TEST_ASSERT_NOT_NULL(cfg.Rx.Items);
    (void)memcpy(inputs, cfg.Rx.Items, sizeof(inputs));
    cfg.Rx = table;
    inputs[0].NbrUs = 2000u + br.classicUs;
    inputs[1].NbrUs = 2000u + br.fdUs;
    inputs[0].NcrUs = cr.classicUs;
    inputs[1].NcrUs = cr.fdUs;
    if (peer.ChangedGrants) {
        /* Keep both BS defaults distinct from the live values 1 and 2. */
        inputs[0].Bs = 4u;
        inputs[1].Bs = 5u;
    }
    CanTp_Init(&cfg);
    TEST_ASSERT_TRUE(CanTp_Runtime.Config == &cfg);
    TEST_ASSERT_EQUAL_UINT32(2u, cfg.ChannelCount);
}

/* A valid Classic CF1, also used to probe a closed receiver. */
static void classic_cf1(void)
{
    uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    receive(0x321u, cf, sizeof(cf));
}

/* The fourteenth byte ends the message. Padding must stay below Com. */
static void classic_cf2(void)
{
    uint8 tail[8] = { 0x22u, 14u, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u };
    receive(0x321u, tail, sizeof(tail));
}

/**
 * @brief Check raw timers at rejected and accepted FF offers and each
 *        copy on both buses. No poll is needed with room for all blocks.
 * @param[in] br Local N_Br intervals for the two routes.
 * @param[in] cr N_Cr intervals for the two routes.
 * @param[in] length Mixed 29 payload size in bytes, 10 to 160.
 * @param[in] classicWaits Cycles after the first and second Classic CTS.
 * @param[in] fdWaits Cycles after each FD CTS and each in-block CF.
 * @note ADR-59 to ADR-69. Both rows add 2000 microseconds for N_Ar.
 * @see SWS_CanTp_00166, SWS_CanTp_00312, ECUC_CanTp_00245
 */
static void check_timer_pair(TimerPair br, TimerPair cr, uint8 length,
                             CfWaits classicWaits, CfWaits fdWaits)
{
    configure_timer_pair(br, cr);
    peer.CheckTimer = TRUE;

    /* BS 1. CF1 ends a block and CF2 ends the message. */
    peer.ExpectedUs = br.classicUs;
    peer.Offer = BUFREQ_E_NOT_OK;
    first(14u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Writes);
    peer.Offer = BUFREQ_OK;
    first(14u);
    complete_fc(0x30u);
    check_cf_wait(0u, classicWaits.oddTicks, cr.classicUs);
    classic_cf1();
    complete_fc(0x30u);
    check_cf_wait(0u, classicWaits.evenTicks, cr.classicUs);
    peer.ExpectedUs = 0u;
    classic_cf2();
    check_incrementing_payload(last_rx(), 14u, 1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);

    /* With nine FF bytes, ceil((length - 9) / 10) is length / 10.
     * Mixed 29, BS 2. CF16 wraps to SN 0 at 160 bytes. */
    TEST_ASSERT_TRUE((length >= 10u) && (length <= 160u));
    const uint32 cfCount = (uint32)length / 10u;
    const Can_IdType id = FD_ID | 0x3412u;
    uint8 ff[12] = { 0x56u, 0x10u, length, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };
    peer.ExpectedUs = br.fdUs;
    peer.Offer = BUFREQ_E_NOT_OK;
    receive(id, ff, sizeof(ff));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Writes);
    peer.Offer = BUFREQ_OK;
    receive(id, ff, sizeof(ff));
    Aosar_HostCanFrameType frame;
    for (uint32 sn = 1u; sn <= cfCount; ++sn) {
        const boolean blockEnd = ((sn % 2u) == 0u);
        if (blockEnd) {
            TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
        } else {
            check_fd_grant(0x30u);
        }
        check_cf_wait(1u, blockEnd ? fdWaits.evenTicks : fdWaits.oddTicks,
                      cr.fdUs);
        peer.ExpectedUs = blockEnd ? br.fdUs : cr.fdUs;
        if (sn == cfCount) {
            peer.ExpectedUs = 0u;
        }
        const uint32 offset = 9u + ((sn - 1u) * 10u);
        const uint32 count = (sn == cfCount) ? ((uint32)length - offset) : 10u;
        uint8 data[12] = { 0x56u, (uint8)(0x20u | (sn & 0x0Fu)) };
        for (uint32 j = 0u; j < count; ++j) {
            data[2u + j] = (uint8)(offset + j + 1u);
        }
        /* The address and PCI leave six bytes at DLC 8. Longer tails
         * use DLC 9. Only the declared payload may reach the peer. */
        receive(id, data, (count > 6u) ? 12u : (count + 2u));
        TEST_ASSERT_EQUAL_UINT32(offset + count, last_rx()->Copied);
        TEST_ASSERT_EQUAL_UINT32((sn == cfCount) ? 2u : 1u, peer.Indications);
    }
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    check_incrementing_payload(last_rx(), length, 1u);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(4u + cfCount, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/**
 * @brief Check distinct CF waits for one pair of budgets per route.
 * @param[in] br Local N_Br intervals for Classic and FD.
 * @param[in] cr Independent N_Cr intervals for Classic and FD.
 */
static void check_cf_gaps(TimerPair br, TimerPair cr)
{
    /* Classic always has two CFs. With only FD CF1 the alternating
     * rows would repeat a fixed wait. CF2 first occurs at 20 bytes. */
    static const CfWaits waits[] = { { 0u, 0u }, { 0u, 1u }, { 0u, 2u },
                                     { 1u, 0u }, { 1u, 1u }, { 1u, 2u },
                                     { 2u, 0u }, { 2u, 1u }, { 2u, 2u } };
    const size_t count = sizeof(waits) / sizeof(waits[0]);
    for (size_t j = 0u; j < count; ++j) {
        const CfWaits fd = waits[j];
        const uint32 minBytes = (fd.oddTicks == fd.evenTicks) ? 10u : 20u;
        for (uint32 n = minBytes; n <= 160u; ++n) {
            for (size_t k = 0u; k < count; ++k) {
                setUp();
                check_timer_pair(br, cr, (uint8)n, waits[k], fd);
                tearDown();
            }
        }
    }
}

static void test_timer_at_upper_entry(void)
{
    static const TimerPair br[] = { { 1700u, 2250u }, { 2250u, 1700u },
                                    { 1001u, 1999u }, { 1999u, 1001u },
                                    { 999u, 2001u },  { 2001u, 999u },
                                    { 1000u, 2000u }, { 2000u, 1000u } };
#if defined(TEST_NCR_MIDPOINT)
    const size_t count = sizeof(ncr_pairs) / sizeof(ncr_pairs[0]);
#else
    /* Limit only the large gap grid to the three ADR-68 rows. */
    const size_t count = 3u;
#endif /* TEST_NCR_MIDPOINT */
    /* Each gap starts with a fresh peer. Restore Unity's fixture last. */
    tearDown();
    for (size_t i = 0u; i < (sizeof(br) / sizeof(br[0])); ++i) {
        for (size_t j = 0u; j < count; ++j) {
            check_cf_gaps(br[i], ncr_pairs[j]);
        }
    }
    setUp();
}

/* Bind both receivers to channel zero. A physical row has reverse FC.
 * A functional row requires a padded SF. */
static void configure_shared_rx(boolean classic_physical, boolean fd_physical)
{
    /* Keep borrowed tables alive until shutdown. Rebind only while off. */
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    CanTp_Shutdown();
    cfg = CanTp_Config;
    inputs[0] = rx[0];
    inputs[1] = rx[1];
    inputs[1].Link.Channel = 0u;
    inputs[1].Link.Padding = !fd_physical;
    for (uint32 i = 0u; i < 2u; ++i) {
        if ((i == 0u) ? classic_physical : fd_physical) {
            CanTp_RxNSduType *row = &inputs[i];
            row->Link.Functional = FALSE;
            row->Link.Length = 61u;
            row->Link.FcSlot = (uint32)row->Link.DataFrame + 1u;
            row->NarUs = 2000u;
            row->NbrUs = 4000u;
            row->NcrUs = 3000u;
            row->PeerNbsUs = 10000u;
        }
    }
    cfg.Rx.Items = inputs;
    CanTp_Init(&cfg);
}

static void offer_sf(boolean fd)
{
    if (fd) {
        uint8 sf[3] = { 0x56u, 1u, 42u };
        receive(FD_ID | 0x3412u, sf, sizeof(sf));
    } else {
        uint8 sf[8] = { 1u, 42u };
        receive(0x321u, sf, sizeof(sf));
    }
}

static void offer_ff(boolean fd)
{
    if (fd) {
        start_fd_block();
    } else {
        first(13u);
    }
}

static void offer_cf(boolean fd)
{
    if (fd) {
        fd_cf(1u);
    } else {
        uint8 cf[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
        receive(0x321u, cf, sizeof(cf));
    }
}

static void confirm_shared_cts(boolean fd)
{
    if (fd) {
        complete_fd_flow(0x30u);
    } else {
        check_fc(0x30u, 0u, 0u);
    }
}

/* TP-37. Both physical rows can start a reception. While one owns
 * the channel, only its CF after CTS confirmation may copy bytes.
 * @see SWS_CanTp_00124, SWS_CanTp_00287, SWS_CanTp_00288, SWS_CanTp_00057 */
static void check_shared_owner(boolean fd)
{
    configure_shared_rx(TRUE, TRUE);
    offer_ff(fd);
    offer_ff(!fd);
    offer_cf(fd);
    TEST_ASSERT_EQUAL_UINT32(fd ? 9u : 6u, last_rx()->Copied);
    confirm_shared_cts(fd);
    ticks(2u);
    offer_sf(!fd);
    offer_ff(!fd);
    offer_cf(!fd);
    /* No local sender is waiting for a grant on this connection. */
    for (uint8 pci = 0x30u; pci <= 0x32u; ++pci) {
        tx_flow(fd, pci);
    }
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT16(fd ? 3u : 2u, peer.RxId);
    TEST_ASSERT_EQUAL_UINT32(fd ? 9u : 6u, last_rx()->Copied);
    offer_cf(fd);
    if (fd) {
        fd_cf(2u);
    }
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(fd ? 29u : 13u, last_rx()->Copied);
    offer_sf(!fd);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT16(fd ? 2u : 3u, peer.RxId);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);

    /* Reverse ownership. Valid traffic from the previous owner cannot
     * restart N_Cr on the last tick of the new reception. */
    offer_ff(!fd);
    confirm_shared_cts(!fd);
    ticks(2u);
    offer_sf(fd);
    offer_ff(fd);
    offer_cf(fd);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(fd ? 6u : 9u, last_rx()->Copied);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT16(fd ? 2u : 3u, peer.RxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Cr);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

static void test_classic_owner(void)
{
    check_shared_owner(FALSE);
}

static void test_fd_owner(void)
{
    check_shared_owner(TRUE);
}

/* TP-37. Use the same numeric Rx and Tx ID in their respective
 * directions. Neither an unrelated PCI nor a new Rx may renew N_Bs.
 * @see SWS_CanTp_00057, SWS_CanTp_00008, SWS_CanTp_00287 */
static void check_arrivals(boolean fd)
{
    segmented();
    offer_cf(fd);
    for (uint8 pci = 0x30u; pci <= 0x32u; ++pci) {
        tx_flow(fd, pci);
    }
    tx_flow(fd, 0x40u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Offers);
    if (fd) {
        start_fd_tx();
    } else {
        start_tx(14u);
    }
    ticks(1u);
    offer_cf(fd);
    offer_sf(fd);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    ticks(1u);
    offer_ff(fd);
    if (fd) {
        complete_fd_flow(0x30u);
    } else {
        complete_fc(0x30u);
    }
    /* Start N_Cr two ticks after N_Bs. Inject unknown PCI one tick
     * before each deadline, first on the reverse address, then data. */
    ticks(1u);
    tx_flow(fd, 0x40u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    check_report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_tx_event(IdsMConf_IdsMEvent_Bs, 0u);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    if (fd) {
        uint8 unknown[3] = { 0x56u, 0xF0u, 0u };
        receive(FD_ID | 0x3412u, unknown, sizeof(unknown));
    } else {
        flow(0xF0u, 0u, 0u);
    }
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    check_report(2u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    check_report(3u, 0x06u, CANTP_E_RX_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Cr);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    offer_sf(fd);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
}

static void test_classic_arrivals(void)
{
    check_arrivals(FALSE);
}

static void test_fd_arrivals(void)
{
    check_arrivals(TRUE);
}

/* SEV-15/17. Classical errors cannot refresh the Mixed 29 deadline.
 * One tick remains when both frames arrive. */
static void test_shared_rx_events(void)
{
    configure_shared_rx(FALSE, TRUE);
    start_fd_block();
    complete_fd_flow(0x30u);
    ticks(2u);
    uint8 sf[2] = { 1u, 42u };
    receive(0x321u, sf, 2u);
    check_rx_frame_error(0u, CANTP_E_PADDING);
    first(8u);
    check_rx_frame_error(1u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_EQUAL_UINT32(9u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    check_report(2u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    check_report(3u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Cr);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
}

/* SEV-15/17. Inject FD errors before and after the Classical CTS
 * confirmation. A padded functional SF must stay silent in between. */
static void test_shared_fd_errors(void)
{
    configure_shared_rx(TRUE, FALSE);
    first(8u);
    uint8 sf[8] = { 0x56u, 1u, 42u, 0u, 0u, 0u, 0u, 0u };
    receive(FD_ID | 0x3412u, sf, 3u);
    /* Drain the mailbox before asserting so failures stay local. */
    check_fc(0x30u, 0u, 0u);
    check_rx_frame_error(0u, CANTP_E_PADDING);
    receive(FD_ID | 0x3412u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    start_fd_block();
    check_rx_frame_error(1u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    uint8 cf[8] = { 0x21u, 7u, 8u, 0u, 0u, 0u, 0u, 0u };
    receive(0x321u, cf, sizeof(cf));
    const uint8 expected[8] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, last_rx()->Bytes, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* SEV-05. Inline confirmation ends Rx before returning to the scheduler.
 * The next reception starts a fresh WAIT count on the same channel. */
static void test_fd_inline_wait(void)
{
    configure_segmented(1000u, 0u, 2u);
    peer.Capacity = 9u;
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    for (uint32 run = 0u; run < 2u; ++run) {
        start_fd_block();
        ticks(2u);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
        TEST_ASSERT_EQUAL_UINT32(run, peer.Indications);
        ticks(2u);
        TEST_ASSERT_EQUAL_UINT32(run + 1u, peer.Indications);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
        TEST_ASSERT_EQUAL_size_t(3u, host_det_count());
        check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        check_report(1u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        TEST_ASSERT_EQUAL_size_t(2u, peer.DetAtIndication);
        check_report(2u, 0x40u, CANTP_E_COM);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        check_wait_event();
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
        host_det_clear();
    }
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

/* SEV-09. After SN 1 the receiver expects SN 2. Neither stale SN 0 nor
 * the expected one arriving after the abort may reach CopyRxData. */
static void test_fd_reorder(void)
{
    segmented();
    start_fd_block();
    complete_fd_flow(0x30u);
    fd_cf(1u);
    fd_cf(0u);
    check_sequence_error(0u, CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED);
    check_report(1u, 0x42u, CANTP_E_COM);
    fd_cf(2u);
    TEST_ASSERT_EQUAL_UINT32(19u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

/* SEV-07/TP-42. Withhold confirmation through N_Ar. An OVFLW has
 * only a frame owner, so it cannot produce an upper failure.
 * @see SWS_CanTp_00311, SWS_CanTp_00318, ECUC_CanTp_00245, ECUC_CanTp_00277 */
static void check_fc_deadlines(uint32 period_us, uint32 phase_ticks)
{
    configure_segmented(period_us, 1u, 1u);
    uint32 failures = 0u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        for (uint8 status = 0x30u; status <= 0x32u; ++status) {
            host_det_clear();
            peer.Offer = (status == 0x32u) ? BUFREQ_E_OVFL : BUFREQ_OK;
            peer.Capacity = (status == 0x31u) ? 9u : 29u;
            if (bus == 0u) {
                first(14u);
            } else {
                start_fd_block();
            }
            if (status == 0x31u) {
                const uint32 queries = peer.Queries;
                ticks(phase_ticks - 1u);
                TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
                ticks(1u);
                TEST_ASSERT_EQUAL_UINT32(queries + phase_ticks, peer.Queries);
                TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
                check_report(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
                host_det_clear();
            }
            ticks(phase_ticks - 1u);
            TEST_ASSERT_EQUAL_UINT32(failures, peer.Indications);
            TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
            TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
            ticks(1u);
            check_report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
            check_report(1u, 0x06u, CANTP_E_RX_COM);
            if (status != 0x32u) {
                ++failures;
                TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
            }
            TEST_ASSERT_EQUAL_UINT32(failures, peer.Indications);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
            check_event(IdsMConf_IdsMEvent_Ar);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
            if (bus == 0u) {
                complete_fc(status);
            } else {
                complete_fd_flow(status);
            }
            ticks(2u);
            TEST_ASSERT_EQUAL_UINT32(failures, peer.Indications);
            if (status == 0x32u) {
                check_report(2u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
            }
            TEST_ASSERT_EQUAL_UINT32((status == 0x32u) ? 3u : 2u,
                                     host_det_count());
            TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
        }
    }
}

static void test_fc_deadlines(void)
{
    check_fc_deadlines(1000u, 2u);
}

static void test_fractional_fc(void)
{
    check_fc_deadlines(700u, 3u);
}

/* The old OVFLW reaches N_Ar while the same sender's new reception
 * still has one N_Br tick. Only the new FF owns an upper buffer.
 * @see SWS_CanTp_00311, SWS_CanTp_00318, SWS_Com_00818 */
static void check_overflow_restart(boolean fd)
{
    segmented();
    peer.Offer = BUFREQ_E_OVFL;
    if (fd) {
        start_fd_block();
    } else {
        first(8u);
    }
    ticks(1u);
    peer.Offer = BUFREQ_OK;
    if (fd) {
        start_fd_block();
    } else {
        first(8u);
    }
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ticks(1u);
    check_report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Ar);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    if (fd) {
        complete_fd_flow(0x32u);
    } else {
        complete_fc(0x32u);
    }
    check_report(2u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Queries);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    if (fd) {
        complete_fd_flow(0x30u);
        fd_cf(1u);
        fd_cf(2u);
    } else {
        complete_fc(0x30u);
        uint8 cf[8] = { 0x21u, 7u, 8u, 0u, 0u, 0u, 0u, 0u };
        receive(0x321u, cf, sizeof(cf));
    }
    ticks(3u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(fd ? 29u : 8u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
}

static void test_overflow_restart(void)
{
    check_overflow_restart(FALSE);
}

static void test_fd_overflow_restart(void)
{
    check_overflow_restart(TRUE);
}

/**
 * @brief Verify expiry from CTS or the last mid-block CF. Late data
 *        cannot deliver another result or overwrite the old prefix.
 * @param[in] cr N_Cr intervals between 2001 and 3000 us on both routes.
 * @note SEV-03/08 and ADR-68 use the same expiry and diagnostic checks.
 * @see SWS_CanTp_00312, SWS_CanTp_00313, SWS_CanTp_00366, ECUC_CanTp_00279
 */
static void check_timeout_selection(TimerPair cr)
{
    const TimerPair br = { 2000u, 2000u };
    configure_timer_pair(br, cr);
    for (uint32 run = 0u; run < 3u; ++run) {
        host_det_clear();
        uint32 prefixBytes;
        if (run == 0u) {
            first(14u);
            prefixBytes = 6u;
            complete_fc(0x30u);
        } else {
            start_fd_block();
            complete_fd_flow(0x30u);
            prefixBytes = 9u;
            if (run == 2u) {
                check_cf_wait(1u, 2u, cr.fdUs);
                fd_cf(1u);
                prefixBytes = 19u;
            }
        }
        /* Keep the same baseline through expiry and the late CF. */
        check_incrementing_payload(last_rx(), prefixBytes, 1u);
        const uint32 writes = peer.Writes;
        const boolean classic = (run == 0u);
        check_cf_wait(classic ? 0u : 1u, 2u, classic ? cr.classicUs : cr.fdUs);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(run, peer.Indications);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
        /* SEV-14. Ignoring a matching SF or FF must not renew N_Cr. */
        if (run != 0u) {
            if (run == 1u) {
                start_fd_block();
            } else {
                uint8 sf[3] = { 0x56u, 1u, 42u };
                receive(FD_ID | 0x3412u, sf, 3u);
            }
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
            check_event(IdsMConf_IdsMEvent_Unexpected);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
        }
        TEST_ASSERT_EQUAL_UINT32(run, peer.Indications);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        ticks(1u);
        /* Release the upper buffer before either Det report. */
        TEST_ASSERT_EQUAL_size_t(0u, peer.DetAtIndication);
        check_report(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
        check_report(1u, 0x06u, CANTP_E_RX_COM);
        TEST_ASSERT_EQUAL_UINT32(run + 1u, peer.Indications);
        TEST_ASSERT_EQUAL_UINT16(classic ? 2u : 3u, peer.RxId);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
        if (peer.Reports != 0u) {
            TEST_ASSERT_EQUAL_size_t(2u, peer.DiagnosticsAtFirstReport);
        }
        check_event(IdsMConf_IdsMEvent_Cr);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
        if (run == 0u) {
            classic_cf1();
        } else {
            fd_cf((run == 2u) ? 2u : 1u);
        }
        check_incrementing_payload(last_rx(), prefixBytes, 1u);
        TEST_ASSERT_EQUAL_UINT32(run + 1u, peer.Offers);
        TEST_ASSERT_EQUAL_UINT32(writes, peer.Writes);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
        TEST_ASSERT_EQUAL_UINT32(run + 1u, peer.Indications);
        TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    }
}

static void test_timeout_selection(void)
{
    for (size_t i = 0u; i < (sizeof(ncr_pairs) / sizeof(ncr_pairs[0])); ++i) {
        if (i != 0u) {
            tearDown();
            setUp();
        }
        check_timeout_selection(ncr_pairs[i]);
    }
}

/* Local N_Br budgets in microseconds for the two FFs and Classic CF1. */
static const TimerPair overlap_br = { 1700u, 2250u };

/**
 * @brief Deliver the Mixed 29 FF or a CF with a distinct payload.
 * @param[in] sn Zero for FF, 1 or 2 for the corresponding CF.
 * @note Bytes 0x81 to 0x9D distinguish this route from Classic 1 to 14.
 */
static void overlap_fd(uint32 sn)
{
    uint8 mixedFrames[3][12] = { { 0x56u, 0x10u, 29u, 0x81u, 0x82u, 0x83u,
                                   0x84u, 0x85u, 0x86u, 0x87u, 0x88u, 0x89u },
                                 { 0x56u, 0x21u, 0x8Au, 0x8Bu, 0x8Cu, 0x8Du,
                                   0x8Eu, 0x8Fu, 0x90u, 0x91u, 0x92u, 0x93u },
                                 { 0x56u, 0x22u, 0x94u, 0x95u, 0x96u, 0x97u,
                                   0x98u, 0x99u, 0x9Au, 0x9Bu, 0x9Cu, 0x9Du } };
    TEST_ASSERT_TRUE(sn <= 2u);
    receive(FD_ID | 0x3412u, mixedFrames[sn], sizeof(mixedFrames[sn]));
}

/**
 * @brief Check a prefix or complete message in its own Com buffer.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classic.
 * @param[in] length Expected bytes, up to 29 for FD or 14 for Classic.
 */
static void check_overlap_bytes(boolean fd, uint32 length)
{
    check_incrementing_payload(&peer.Rx[fd ? 1u : 0u], length, fd ? 0x81u : 1u);
}

/**
 * @brief Accept one FF and confirm its CTS before starting the CF wait.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 * @see SWS_CanTp_00166, SWS_CanTp_00312
 */
static void start_cf_wait(boolean fd)
{
    peer.ExpectedUs = fd ? overlap_br.fdUs : overlap_br.classicUs;
    if (fd) {
        overlap_fd(0u);
        check_fd_grant(0x30u);
    } else {
        first(14u);
        complete_fc(0x30u);
    }
    check_overlap_bytes(fd, fd ? 9u : 6u);
}

/**
 * @brief Start two CF waits on separate routes of the segmented ECU.
 * @param[in] cr N_Cr intervals, 2001 to 4001 us.
 * @param[in] fdFirst TRUE to confirm the FD CTS first.
 * @param[in] gapTicks Main cycles between confirmations, 0 to 2.
 */
static void start_overlap(TimerPair cr, boolean fdFirst, uint32 gapTicks)
{
    configure_timer_pair(overlap_br, cr);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    if (peer.ChangedGrants) {
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_BS, 1u));
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(1u, TP_BS, 2u));
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(3u, TP_STMIN, 0xF2u));
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(1u, TP_STMIN, 0xF9u));
    }
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    peer.Overlap = TRUE;
    peer.CheckTimer = TRUE;
    peer.Capacity = 29u; /* Exactly one full FD message per grant. */
    start_cf_wait(fdFirst);
    check_cf_wait(fdFirst ? 1u : 0u, gapTicks,
                  fdFirst ? cr.fdUs : cr.classicUs);
    start_cf_wait(!fdFirst);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
}

/**
 * @brief CF1 ends the Classic block but stays inside the FD block.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 * @param[in] cr N_Cr intervals, 2001 to 4001 us.
 * @see SWS_CanTp_00166, SWS_CanTp_00312
 */
static void copy_overlap_cf1(boolean fd, TimerPair cr)
{
    peer.ExpectedUs = fd ? cr.fdUs : overlap_br.classicUs;
    if (fd) {
        overlap_fd(1u);
    } else {
        classic_cf1();
        complete_fc(0x30u);
    }
    TEST_ASSERT_FALSE(peer.Rx[fd ? 1u : 0u].Indicated);
    check_overlap_bytes(fd, fd ? 19u : 13u);
    check_rx_timer(fd ? 1u : 0u, CANTP_RX_DATA, fd ? cr.fdUs : cr.classicUs);
}

/**
 * @brief Deliver CF2 to a live or already retired receiver.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 */
static void deliver_cf2(boolean fd)
{
    peer.ExpectedUs = 0u;
    if (fd) {
        overlap_fd(2u);
    } else {
        classic_cf2();
    }
}

/**
 * @brief Deliver the last CF and require this receiver to finish once.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 */
static void finish_overlap(boolean fd)
{
    deliver_cf2(fd);
    const uint32 index = fd ? 1u : 0u;
    TEST_ASSERT_TRUE(peer.Rx[index].Indicated);
    TEST_ASSERT_EQUAL(E_OK, peer.Rx[index].Result);
    check_idle_rx(index);
    check_overlap_bytes(fd, fd ? 29u : 14u);
}

/**
 * @brief Check a receiver since its last N_Cr start.
 * @param[in] channelIndex Channel 0 for Classic or 1 for FD.
 * @param[in] budgetUs N_Cr from 2001 to 4001 microseconds.
 * @param[in] elapsedUs Time since the CTS confirmation or CF1, 0 to 10000 us.
 * @see SWS_CanTp_00312, SWS_CanTp_00313, ECUC_CanTp_00279
 */
static void check_overlap_timer(uint32 channelIndex, uint32 budgetUs,
                                uint32 elapsedUs)
{
    TEST_ASSERT_TRUE(channelIndex < 2u);
    if (elapsedUs < budgetUs) {
        TEST_ASSERT_FALSE(peer.Rx[channelIndex].Indicated);
        check_rx_timer(channelIndex, CANTP_RX_DATA, budgetUs - elapsedUs);
    } else {
        TEST_ASSERT_TRUE(peer.Rx[channelIndex].Indicated);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.Rx[channelIndex].Result);
        check_idle_rx(channelIndex);
    }
}

typedef struct
{
    uint32 offers;   /**< Two FFs, plus one SF if a grant was reused. */
    uint32 writes;   /**< Copies on both routes, 2 to 6. */
    uint32 failures; /**< N_Cr failures so far, 0 to 2. */
    uint32 atReport; /**< Indications at the last timeout, 0 if none. */
} OverlapCounts;

/**
 * @brief Check diagnostics and upper calls before and after late data.
 * @param[in] expected Cumulative counts for the two receivers.
 * @see SWS_CanTp_00313, SWS_CanTp_00366
 */
static void check_overlap_counts(OverlapCounts expected)
{
    const uint32 failures = expected.failures;
    TEST_ASSERT_EQUAL_UINT32(failures, peer.RxFailures);
    TEST_ASSERT_EQUAL_UINT32(expected.offers, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(expected.writes, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Queries);
    TEST_ASSERT_EQUAL_size_t(2u * failures, host_det_count());
    for (uint32 i = 0u; i < 2u; ++i) {
        if (peer.Rx[i].Indicated) {
            check_idle_rx(i);
        }
    }
    for (size_t i = 0u; i < failures; ++i) {
        check_report(2u * i, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
        check_report((2u * i) + 1u, 0x06u, CANTP_E_RX_COM);
    }
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(failures, peer.Reports);
    if (peer.Reports != 0u) {
        TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Cr, peer.FirstEvent);
        TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Cr, peer.LastEvent);
        TEST_ASSERT_EQUAL_size_t(2u, peer.DiagnosticsAtFirstReport);
        TEST_ASSERT_EQUAL_size_t(host_det_count(), peer.DiagnosticsAtReport);
        TEST_ASSERT_EQUAL_UINT32(expected.atReport, peer.IndicationsAtReport);
    }
#else
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
#endif /* TEST_SEV_ALL */
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/**
 * @brief Check the initial two grants when timeouts precede any success.
 * @param[in] failures N_Cr failures so far, 0 to 2.
 * @param[in] writes Expected copies on both routes, 2 to 6.
 */
static void check_overlap_reports(uint32 failures, uint32 writes)
{
    const OverlapCounts expected = { .offers = 2u,
                                     .writes = writes,
                                     .failures = failures,
                                     .atReport = failures };
    check_overlap_counts(expected);
}

/**
 * @brief Check both receivers before and after a late CF.
 * @param[in] cr Configured N_Cr values, 2001 to 4001 us.
 * @param[in] elapsed Time since the last grant or CF1, 0 to 10000 us.
 * @param[in] waitCf2 TRUE when both CF1 payloads were already copied.
 */
static void check_overlap_state(TimerPair cr, TimerPair elapsed,
                                boolean waitCf2)
{
    check_overlap_timer(0u, cr.classicUs, elapsed.classicUs);
    check_overlap_timer(1u, cr.fdUs, elapsed.fdUs);
    check_overlap_bytes(FALSE, waitCf2 ? 13u : 6u);
    check_overlap_bytes(TRUE, waitCf2 ? 19u : 9u);
    check_overlap_reports(peer.Indications, waitCf2 ? 4u : 2u);
}

/**
 * @brief A late or duplicate CF2 must not change the live route's timer.
 * @param[in] fd TRUE if FD is still waiting, FALSE for Classic.
 * @param[in] budgetUs N_Cr on the live route, 2001 to 4001 us.
 * @param[in] elapsedUs Time from CF1 or CTS, less than budgetUs.
 */
static void probe_late_cf2(boolean fd, uint32 budgetUs, uint32 elapsedUs)
{
    const uint32 live = fd ? 1u : 0u;
    const uint32 priorFrames = peer.Injected;
    TEST_ASSERT_TRUE(elapsedUs < budgetUs);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    check_overlap_timer(live, budgetUs, elapsedUs);
    deliver_cf2(!fd);
    TEST_ASSERT_EQUAL_UINT32(priorFrames + 1u, peer.Injected);
    check_overlap_timer(live, budgetUs, elapsedUs);
    check_overlap_bytes(fd, fd ? 19u : 13u);
}

typedef enum
{
    BOTH_EXPIRE,   /**< Withhold the same CF on both routes. */
    FINISH_NOW,    /**< Finish on the first expiry tick. */
    FINISH_LAST,   /**< Last live tick, success first for paired CF2 repeats. */
    LATE_FIRST,    /**< Last live tick, repeat the timed-out CF2 first. */
    RELOAD_EXPIRES /**< Deliver both CF2s after the second timeout. */
} OverlapEnd;

/**
 * @brief Finish or expire the route that survived the first timeout.
 * @param[in] cr Independent Classic and FD budgets, 2001 to 4001 us.
 * @param[in] waitCf2 TRUE if both routes already received CF1.
 * @param[in] end Completion and replay order, or RELOAD_EXPIRES.
 * @param[in] elapsed Ages of the two waits in microseconds at first expiry.
 * @note Only a survivor waiting for CF1 can reload its N_Cr here.
 * @see SWS_CanTp_00166, SWS_CanTp_00312, SWS_CanTp_00313
 */
static void check_survivor(TimerPair cr, boolean waitCf2, OverlapEnd end,
                           TimerPair elapsed)
{
    const boolean fd = peer.Rx[0].Indicated;
    /* check_overlap_state already validated this exact prefix. */
    const uint32 prefixBytes = peer.Rx[fd ? 0u : 1u].Copied;
    const uint32 writes = waitCf2 ? 4u : 3u;
    uint32 priorUs = fd ? elapsed.fdUs : elapsed.classicUs;
    if (!waitCf2) {
        copy_overlap_cf1(fd, cr);
        priorUs = 0u;
        check_overlap_reports(1u, writes);
    }
    if (end != FINISH_NOW) {
        const uint32 budgetUs = fd ? cr.fdUs : cr.classicUs;
        /* A CF1 copied before the timeout has already spent part of N_Cr. */
        TEST_ASSERT_TRUE(priorUs < budgetUs);
        /* Exercise every live tick, including a single microsecond left. */
        for (uint32 ageUs = priorUs + 1000u; ageUs < budgetUs; ageUs += 1000u) {
            ticks(1u);
            probe_late_cf2(fd, budgetUs, ageUs);
            check_overlap_bytes(!fd, prefixBytes);
            check_overlap_reports(1u, writes);
        }
    }
    if (end == RELOAD_EXPIRES) {
        ticks(1u);
        TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.Rx[fd ? 1u : 0u].Result);
        check_overlap_reports(2u, writes);
        check_overlap_bytes(!fd, prefixBytes);
        check_overlap_bytes(fd, fd ? 19u : 13u);
        deliver_cf2(FALSE);
        deliver_cf2(TRUE);
        check_overlap_reports(2u, writes);
    } else {
        finish_overlap(fd);
        if (waitCf2 && (end != FINISH_NOW)) {
            /* Both receivers are closed. Check each replay separately. */
            const boolean repeatFd = (end == LATE_FIRST) ? !fd : fd;
            deliver_cf2(repeatFd);
            check_overlap_reports(1u, writes + 1u);
            deliver_cf2(!repeatFd);
            check_overlap_reports(1u, writes + 1u);
        }
    }
    ticks(6u);
    check_overlap_bytes(!fd, prefixBytes);
    if (end == RELOAD_EXPIRES) {
        check_overlap_bytes(fd, fd ? 19u : 13u);
        check_overlap_reports(2u, writes);
    } else {
        check_overlap_bytes(fd, fd ? 29u : 14u);
        check_overlap_reports(1u, writes + 1u);
    }
}

/**
 * @brief Replay the first CF missed by a timed-out receiver.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classic.
 * @param[in] waitCf2 TRUE if CF1 was already copied.
 */
static void replay_missed_cf(boolean fd, boolean waitCf2)
{
    if (waitCf2) {
        deliver_cf2(fd);
    } else if (fd) {
        overlap_fd(1u);
    } else {
        classic_cf1();
    }
}

/**
 * @brief Start both routes together, then reload each N_Cr independently.
 * @param[in] cr Classic and FD budgets, 2001 to 4001 us.
 * @param[in] fdFirst TRUE when FD gets the first CF1.
 * @param[in] gapTicks Cycles between CF1s, 0 to 4 while both waits are live.
 * @see SWS_CanTp_00312
 */
static void stagger_cf1(TimerPair cr, boolean fdFirst, uint32 gapTicks)
{
    /* Classic needs a new CTS. FD reloads inside its block. */
    start_overlap(cr, !fdFirst, 0u);
    copy_overlap_cf1(fdFirst, cr);
    ticks(gapTicks);
    const uint32 gapUs = gapTicks * 1000u;
    check_overlap_timer(0u, cr.classicUs, gapUs);
    check_overlap_timer(1u, cr.fdUs, gapUs);
    copy_overlap_cf1(!fdFirst, cr);
    check_overlap_timer(fdFirst ? 1u : 0u, fdFirst ? cr.fdUs : cr.classicUs,
                        gapUs);
}

/**
 * @brief Round positive confirmation and CF waits up to 1 ms ticks.
 * @param[in] budgetUs N_As or N_Cr, 2000 to 4001 microseconds.
 * @return First expiry tick, 2 to 5. Exact multiples keep their tick.
 */
static uint32 expiry_tick(uint32 budgetUs)
{
    return ((budgetUs - 1u) / 1000u) + 1u;
}

/**
 * @brief Count ticks between expiries independently of arrival order.
 * @param[in] cr Classic and FD budgets, 2001 to 4001 us.
 * @param[in] fdFirst TRUE when the FD wait starts first.
 * @param[in] gapTicks Separation of CTS confirmations or CF1s, 0 to 4.
 * @return Absolute difference in expiry ticks, zero for a joint timeout.
 */
static uint32 deadline_gap(TimerPair cr, boolean fdFirst, uint32 gapTicks)
{
    const uint32 classicDueTick =
        expiry_tick(cr.classicUs) + (fdFirst ? gapTicks : 0u);
    const uint32 fdDueTick = expiry_tick(cr.fdUs) + (fdFirst ? 0u : gapTicks);
    return (classicDueTick < fdDueTick) ? (fdDueTick - classicDueTick)
                                        : (classicDueTick - fdDueTick);
}

/**
 * @brief Overlap N_Cr before CF1 or before CF2.
 * @param[in] cr Independent Classic and FD budgets, 2001 to 4001 us.
 * @param[in] fdFirst TRUE if FD starts the selected wait first.
 * @param[in] gapTicks Cycles between starts, 0 to 2 for CTS or 0 to 4 for CF1.
 * @param[in] waitCf2 TRUE to stagger CF1s instead of the initial CTSs.
 * @param[in] end Expected outcome after the first timeout.
 * @see SWS_CanTp_00313, SWS_CanTp_00366
 */
static void check_overlapping_ncr(TimerPair cr, boolean fdFirst,
                                  uint32 gapTicks, boolean waitCf2,
                                  OverlapEnd end)
{
    setUp();
    const uint32 gapUs = gapTicks * 1000u;
    TimerPair elapsed = { fdFirst ? 0u : gapUs, fdFirst ? gapUs : 0u };
    if (waitCf2) {
        stagger_cf1(cr, fdFirst, gapTicks);
    } else {
        start_overlap(cr, fdFirst, gapTicks);
    }
    check_overlap_state(cr, elapsed, waitCf2);

    /* Include one idle tick beyond the latest possible expiry. */
    for (uint32 tick = 0u; tick < 6u; ++tick) {
        const boolean classicDone = peer.Rx[0].Indicated;
        const boolean fdDone = peer.Rx[1].Indicated;
        ticks(1u);
        elapsed.classicUs += 1000u;
        elapsed.fdUs += 1000u;
        check_overlap_state(cr, elapsed, waitCf2);

        /* Waiting a tick could mask a change within the last millisecond. */
        if (!classicDone && peer.Rx[0].Indicated) {
            replay_missed_cf(FALSE, waitCf2);
            check_overlap_state(cr, elapsed, waitCf2);
        }
        if (!fdDone && peer.Rx[1].Indicated) {
            replay_missed_cf(TRUE, waitCf2);
            check_overlap_state(cr, elapsed, waitCf2);
        }
        if ((end != BOTH_EXPIRE) && (peer.Indications == 1u)) {
            check_survivor(cr, waitCf2, end, elapsed);
            break;
        }
    }
    if (waitCf2) {
        uint32 expectedFrames = 6u; /* One FF, CF1 and CF2 per route. */
        if ((end == FINISH_LAST) || (end == LATE_FIRST)) {
            /* Four frames before expiry, one late CF2 per remaining tick,
             * one successful CF2 and two repeats after completion. */
            expectedFrames = 7u + deadline_gap(cr, fdFirst, gapTicks);
        }
        TEST_ASSERT_EQUAL_UINT32(expectedFrames, peer.Injected);
    }
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    tearDown();
}

/**
 * @brief Limit the gap or rejection age to ticks with two live waits.
 * @param[in] cr Classic and FD budgets starting together, 2001 to 4001 us.
 * @return First expiry tick, 3 to 5, excluded from the live interval.
 */
static uint32 first_overlap_expiry(TimerPair cr)
{
    return expiry_tick((cr.classicUs < cr.fdUs) ? cr.classicUs : cr.fdUs);
}

/**
 * @brief A staggered expiry leaves one receiver that can still finish.
 * @param[in] cr Independent N_Cr values, 2001 to 4001 us.
 * @param[in] fdFirst TRUE when FD starts first.
 * @param[in] gapTicks Cycles between starts, 0 to 4 before either expiry.
 * @return Number of last-tick finishes after both CF1s, zero or one.
 */
static uint32 check_deadline_order(TimerPair cr, boolean fdFirst,
                                   uint32 gapTicks)
{
    const boolean staggered = deadline_gap(cr, fdFirst, gapTicks) != 0u;
    uint32 lastCases = 0u;
    check_overlapping_ncr(cr, fdFirst, gapTicks, TRUE, BOTH_EXPIRE);
    if (staggered) {
        check_overlapping_ncr(cr, fdFirst, gapTicks, TRUE, FINISH_NOW);
        const OverlapEnd order = (gapTicks <= 2u) ? LATE_FIRST : FINISH_LAST;
        check_overlapping_ncr(cr, fdFirst, gapTicks, TRUE, order);
        ++lastCases;
    }
    /* ADR-75 extends CF1 spacing. The original CTS gaps stay at 0..2. */
    if (gapTicks <= 2u) {
        check_overlapping_ncr(cr, fdFirst, gapTicks, FALSE, BOTH_EXPIRE);
        if (staggered) {
            check_overlapping_ncr(cr, fdFirst, gapTicks, FALSE, FINISH_NOW);
            check_overlapping_ncr(cr, fdFirst, gapTicks, FALSE, FINISH_LAST);
            check_overlapping_ncr(cr, fdFirst, gapTicks, FALSE, RELOAD_EXPIRES);
        }
    }
    return lastCases;
}

/* ADR-70 to ADR-77. N_Cr in us, spanning expiry ticks three to five. */
static const uint32 overlap_cr_us[] = { 2001u, 2499u, 2500u, 2501u, 2999u,
                                        3000u, 3001u, 3999u, 4000u, 4001u };
static const size_t overlap_count =
    sizeof(overlap_cr_us) / sizeof(overlap_cr_us[0]);

static void test_overlapping_ncr(void)
{
    /* Only distinct expiry ticks leave a receiver that can finish. */
    uint32 lastCases = 0u;
    tearDown();
    for (size_t i = 0u; i < overlap_count; ++i) {
        for (size_t j = 0u; j < overlap_count; ++j) {
            const TimerPair cr = { overlap_cr_us[i], overlap_cr_us[j] };
            const uint32 dueTick = first_overlap_expiry(cr);
            for (uint32 gapTicks = 0u; gapTicks < dueTick; ++gapTicks) {
                lastCases += check_deadline_order(cr, FALSE, gapTicks);
                lastCases += check_deadline_order(cr, TRUE, gapTicks);
            }
        }
    }
    TEST_ASSERT_EQUAL_UINT32(488u, lastCases);
    setUp();
}

/**
 * @brief Repeat the first final CF on every live tick of the other route.
 * @param[in] cr Independent N_Cr budgets from 2001 to 4001 us.
 * @param[in] doneFd TRUE to finish FD first, FALSE for Classic.
 * @param[in] elapsed Ages since each CF1, both below their own N_Cr.
 * @param[in] expire TRUE to withhold the other CF2 through its deadline.
 * @see SWS_CanTp_00057, SWS_CanTp_00312, SWS_CanTp_00313
 */
static void replay_final_cf(TimerPair cr, boolean doneFd, TimerPair elapsed,
                            boolean expire)
{
    const OverlapCounts afterExpiry = {
        .offers = 2u, .writes = 5u, .failures = 1u, .atReport = 2u
    };
    const uint32 liveUs = doneFd ? cr.classicUs : cr.fdUs;
    const uint32 firstUs = doneFd ? elapsed.classicUs : elapsed.fdUs;
    check_overlap_state(cr, elapsed, TRUE);
    finish_overlap(doneFd);
    uint32 ageUs = firstUs;
    for (; ageUs < liveUs; ageUs += 1000u) {
        if (ageUs != firstUs) {
            ticks(1u);
        }
        probe_late_cf2(!doneFd, liveUs, ageUs);
        check_overlap_bytes(doneFd, doneFd ? 29u : 14u);
        check_overlap_reports(0u, 5u);
    }
    if (expire) {
        ticks(1u);
        check_overlap_timer(doneFd ? 0u : 1u, liveUs, ageUs);
        TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
        check_overlap_counts(afterExpiry);
        deliver_cf2(doneFd);
        deliver_cf2(!doneFd);
    } else {
        finish_overlap(!doneFd);
    }
    ticks(6u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    check_overlap_bytes(doneFd, doneFd ? 29u : 14u);
    if (expire) {
        check_overlap_bytes(!doneFd, doneFd ? 13u : 19u);
        check_overlap_counts(afterExpiry);
    } else {
        check_overlap_bytes(!doneFd, doneFd ? 14u : 29u);
        check_overlap_reports(0u, 6u);
    }
}

typedef enum
{
    REUSE_CLASSIC, /**< Reuse the expired Classic route. */
    REUSE_MIXED,   /**< Reuse the original Mixed 29 address. */
    REUSE_CHANGED  /**< Change both node addresses and N_AE on Mixed 29. */
} ReuseRoute;

/* ADR-74. Count the missed CF separately on each side of the new SF. */
typedef struct
{
    uint32 beforeSf; /**< Zero or one replay before the SF at expiry. */
    uint32 afterSf;  /**< Zero or one replay after the SF on the same tick. */
} ReplayCounts;

/**
 * @brief Check the replacement SF and the single prior timeout.
 * @param[in] route Expired route and replacement address selection.
 * @param[in] writes Total copies including the replacement, 3 to 6.
 */
static void check_reused_sf(ReuseRoute route, uint32 writes)
{
    const uint32 slot = (route == REUSE_CLASSIC) ? 0u : 1u;
    const RxBuffer *const buffer = &peer.Rx[slot];
    const OverlapCounts expected = {
        .offers = 3u, .writes = writes, .failures = 1u, .atReport = 1u
    };
    check_overlap_counts(expected);
    TEST_ASSERT_TRUE(buffer->Indicated);
    TEST_ASSERT_EQUAL(E_OK, buffer->Result);
    TEST_ASSERT_EQUAL_UINT32(1u, buffer->Length);
    TEST_ASSERT_EQUAL_UINT32(1u, buffer->Copied);
    TEST_ASSERT_EQUAL_UINT8(42u, buffer->Bytes[0]);
    if (route != REUSE_CLASSIC) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        const uint8 original[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
        const uint8 changed[5] = { 0x65u, 0u, 0x87u, 0u, 0x82u };
#else
        const uint8 original[5] = { 0u, 0x12u, 0u, 0x34u, 0x56u };
        const uint8 changed[5] = { 0u, 0x65u, 0u, 0x87u, 0x82u };
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
        TEST_ASSERT_EQUAL_UINT8_ARRAY(
            (route == REUSE_CHANGED) ? changed : original, peer.Address, 5u);
    }
}

/**
 * @brief Reuse the failed grant on its expiry tick with the other N_Cr live.
 * @param[in] route Classic or Mixed 29 at the original or changed address.
 * @param[in] shortUs Budget expiring on tick three or four, 2001 to 4000 us.
 * @param[in] longUs Budget expiring on tick four or five, 3001 to 4001 us.
 * @param[in] mode Bits 0 and 1 supply CF1 on the short and long routes.
 *                 Bit 2 starts FD first. Range 0 to 7.
 * @param[in] replay Missed CF injections around the SF on the expiry tick.
 * @see SWS_CanTp_00057, SWS_CanTp_00313, SWS_CanTp_00366
 */
static void reuse_on_timeout(ReuseRoute route, uint32 shortUs, uint32 longUs,
                             uint32 mode, ReplayCounts replay)
{
    const boolean fd = route != REUSE_CLASSIC;
    const boolean shortCf1 = (mode & 1u) != 0u;
    const boolean longCf1 = (mode & 2u) != 0u;
    const uint32 dueUs = expiry_tick(shortUs) * 1000u;
    const uint32 live = fd ? 0u : 1u;
    const TimerPair cr = { fd ? longUs : shortUs, fd ? shortUs : longUs };
    uint32 writes = 2u;
    setUp();
    start_overlap(cr, (mode & 4u) != 0u, 0u);
    if (shortCf1) {
        copy_overlap_cf1(fd, cr);
        ++writes;
    }
    if (longCf1) {
        copy_overlap_cf1(!fd, cr);
        ++writes;
    }
    const uint32 prefix = peer.Rx[1u - live].Copied;
    for (uint32 ageUs = 1000u; ageUs <= dueUs; ageUs += 1000u) {
        ticks(1u);
        check_overlap_timer(1u - live, shortUs, ageUs);
        check_overlap_timer(live, longUs, ageUs);
        check_overlap_reports((ageUs == dueUs) ? 1u : 0u, writes);
    }
    check_overlap_bytes(fd, prefix);
    /* Ignored CFs leave no upper callback. Check the input count too. */
    uint32 expectedFrames = peer.Injected + replay.beforeSf;
    if (replay.beforeSf != 0u) {
        replay_missed_cf(fd, shortCf1);
        check_overlap_reports(1u, writes);
        check_overlap_bytes(fd, prefix);
        check_overlap_timer(live, longUs, dueUs);
    }

    TEST_ASSERT_EQUAL_UINT32(expectedFrames, peer.Injected);
    peer.ExpectedUs = 0u;
    if (route == REUSE_CHANGED) {
        uint8 sf[3] = { 0x82u, 1u, 42u };
        receive(FD_ID | 0x8765u, sf, sizeof(sf));
    } else {
        offer_sf(fd);
    }
    ++writes;
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    check_reused_sf(route, writes);
    expectedFrames += 1u + replay.afterSf;
    if (replay.afterSf != 0u) {
        check_overlap_timer(live, longUs, dueUs);
        replay_missed_cf(fd, shortCf1);
        check_reused_sf(route, writes);
    }
    TEST_ASSERT_EQUAL_UINT32(expectedFrames, peer.Injected);
    /* Only a missed CF1 needs a separate CF2 probe on the expiry tick. */
    expectedFrames += shortCf1 ? 0u : 1u;
    for (uint32 ageUs = dueUs; ageUs < longUs; ageUs += 1000u) {
        if (ageUs != dueUs) {
            ticks(1u);
            ++expectedFrames;
        }
        check_overlap_timer(live, longUs, ageUs);
        if (!shortCf1 || (ageUs != dueUs)) {
            deliver_cf2(fd);
            check_overlap_timer(live, longUs, ageUs);
            check_reused_sf(route, writes);
        }
        TEST_ASSERT_EQUAL_UINT32(expectedFrames, peer.Injected);
    }
    if (!longCf1) {
        copy_overlap_cf1(!fd, cr);
        ++writes;
    }
    finish_overlap(!fd);
    ticks(6u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    check_reused_sf(route, writes + 1u);
    check_overlap_bytes(!fd, fd ? 14u : 29u);
    tearDown();
}

static void test_reuse_on_timeout(void)
{
    /* ADR-74. Three replay orders for each of the 27 expiry pairs. */
    static const ReplayCounts orders[] = { { 1u, 0u }, { 0u, 1u }, { 1u, 1u } };
    const size_t orderCount = sizeof(orders) / sizeof(orders[0]);
    uint32 cases = 0u;
    tearDown();
    for (size_t i = 0u; i < overlap_count; ++i) {
        for (size_t j = 0u; j < overlap_count; ++j) {
            const uint32 shortUs = overlap_cr_us[i];
            const uint32 longUs = overlap_cr_us[j];
            if (expiry_tick(shortUs) >= expiry_tick(longUs)) {
                continue;
            }
            for (size_t k = 0u; k < orderCount; ++k) {
                for (uint32 mode = 0u; mode < 8u; ++mode) {
                    reuse_on_timeout(REUSE_CLASSIC, shortUs, longUs, mode,
                                     orders[k]);
                    reuse_on_timeout(REUSE_MIXED, shortUs, longUs, mode,
                                     orders[k]);
                    reuse_on_timeout(REUSE_CHANGED, shortUs, longUs, mode,
                                     orders[k]);
                    cases += 3u;
                }
            }
        }
    }
    TEST_ASSERT_EQUAL_UINT32(1944u, cases);
    setUp();
}

#if (CANTP_READ_PARAMETER_API) == STD_ON
/**
 * @brief Read both live parameters after rejecting a replacement table.
 * @param[in] id Rx N-SDU 3 for Classic or 1 for Mixed 29.
 * @param[in] bs Expected frames per block, 1 or 2.
 * @param[in] stmin Configured or changed STmin code, 1 or 0xF1 to 0xF9.
 * @see SWS_CanTp_00323
 */
static void check_overlap_parameters(PduIdType id, uint16 bs, uint16 stmin)
{
    uint16 value = 0u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(id, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(bs, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(id, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(stmin, value);
}

/** @brief Require the same grants during and after both receptions. */
static void check_live_grants(void)
{
    check_overlap_parameters(3u, 1u,
                             (uint16)(peer.ChangedGrants ? 0xF2u : 0xF1u));
    check_overlap_parameters(1u, 2u, (uint16)(peer.ChangedGrants ? 0xF9u : 1u));
}
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */

/**
 * @brief Reject a single invalid Rx or Tx row without restarting either wait.
 * @param[in] candidate Non-null static test configuration, borrowed in Init.
 * @param[in] cr Active Classic and FD N_Cr values, 2001 to 4001 us.
 * @param[in] ageUs Time since both CF1s, 0 to 4000 us before either expiry.
 * @see SWS_CanTp_00147, ECUC_CanTp_00245, ECUC_CanTp_00279
 */
static void reject_overlap_budget(const CanTp_ConfigType *candidate,
                                  TimerPair cr, uint32 ageUs)
{
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(candidate));
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* With DET on, a failed Init stops the process. */
    const CanTp_ConfigType *const active = CanTp_Runtime.Config;
    CanTp_Init(candidate);
    TEST_ASSERT_TRUE(CanTp_Runtime.Config == active);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
#if (CANTP_READ_PARAMETER_API) == STD_ON
    check_live_grants();
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
    check_overlap_timer(0u, cr.classicUs, ageUs);
    check_overlap_timer(1u, cr.fdUs, ageUs);
    check_overlap_bytes(FALSE, 13u);
    check_overlap_bytes(TRUE, 19u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    check_overlap_reports(0u, 4u);
}

/**
 * @brief Replace each Rx row independently while both grants are live.
 * @param[in] cr Active N_Cr budgets, 2001 to 4001 us.
 * @param[in] ageUs Time since both CF1s, 0 to 4000 us.
 */
static void check_rx_candidates(TimerPair cr, uint32 ageUs)
{
    static CanTp_ConfigType candidate;
    static CanTp_RxNSduType rows[2];
    const CanTp_RxTableType replacement = CANTP_TABLE(rows);
    TEST_ASSERT_NOT_NULL(CanTp_Runtime.Config);
    candidate = *CanTp_Runtime.Config;
    TEST_ASSERT_EQUAL_UINT32(replacement.Count, candidate.Rx.Count);
    TEST_ASSERT_NOT_NULL(candidate.Rx.Items);
    (void)memcpy(rows, candidate.Rx.Items, sizeof(rows));
    candidate.Rx = replacement;
    for (uint32 i = 0u; i < replacement.Count; ++i) {
        const CanTp_RxNSduType saved = rows[i];
        /* STmin of 100 or 1000 us must be strictly below 90% of N_Cr. */
        rows[i].NcrUs = (i == 0u) ? 112u : 1112u;
        TEST_ASSERT_TRUE(CanTp_ValidateChannels(&candidate));
        --rows[i].NcrUs;
        reject_overlap_budget(&candidate, cr, ageUs);
        rows[i] = saved;
        /* 7 + 2 ticks for N_Br + N_Ar. Reject exact equality. */
        rows[i].NbrUs = 9000u;
        rows[i].PeerNbsUs = 10001u;
        TEST_ASSERT_TRUE(CanTp_ValidateChannels(&candidate));
        --rows[i].PeerNbsUs;
        reject_overlap_budget(&candidate, cr, ageUs);
        /* Repeat the rejected budget with visibly different parameters. */
        rows[i].Bs = 0u;
        rows[i].STmin = 0u;
        reject_overlap_budget(&candidate, cr, ageUs);
        rows[i] = saved;
    }
}

/**
 * @brief Reject one Tx row at a time without disturbing either reception.
 * @param[in] cr Active N_Cr budgets, 2001 to 4001 us.
 * @param[in] ageUs Time since both CF1s, 0 to 4000 us.
 * @param[in] jitterUs Extra time for each local timer, 0 or 1 us.
 * @see SWS_CanTp_00147, ECUC_CanTp_00263, ECUC_CanTp_00265
 */
static void check_tx_candidates(TimerPair cr, uint32 ageUs, uint32 jitterUs)
{
    /* Round N_Cs and N_As separately. At a 1 ms period the total is
     * five, six or seven ticks and must stay below 90% of peer N_Cr. */
    static const struct
    {
        uint32 ncsUs;  /**< Copy budget in microseconds. */
        uint32 nasUs;  /**< Confirmation budget in microseconds. */
        uint32 peerUs; /**< Smallest accepted peer N_Cr in microseconds. */
        uint32 jitterPeerUs; /**< Same limit with 1 us on each timer. */
    } limits[] = { { 3000u, 2000u, 5556u, 5558u },
                   { 3000u, 2001u, 6667u, 6669u },
                   { 3001u, 2000u, 6667u, 6669u },
                   { 3001u, 2001u, 7778u, 7781u } };
    static CanTp_ConfigType candidate;
    static CanTp_TxNSduType rows[2];
    const CanTp_TxTableType replacement = CANTP_TABLE(rows);
    TEST_ASSERT_NOT_NULL(CanTp_Runtime.Config);
    candidate = *CanTp_Runtime.Config;
    TEST_ASSERT_EQUAL_UINT32(replacement.Count, candidate.Tx.Count);
    TEST_ASSERT_NOT_NULL(candidate.Tx.Items);
    (void)memcpy(rows, candidate.Tx.Items, sizeof(rows));
    candidate.Tx = replacement;
    candidate.JitterUs = jitterUs;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&candidate));
    for (uint32 i = 0u; i < replacement.Count; ++i) {
        const CanTp_TxNSduType saved = rows[i];
        for (size_t j = 0u; j < sizeof(limits) / sizeof(limits[0]); ++j) {
            rows[i].NcsUs = limits[j].ncsUs;
            rows[i].NasUs = limits[j].nasUs;
            rows[i].PeerNcrUs =
                (jitterUs == 0u) ? limits[j].peerUs : limits[j].jitterPeerUs;
            TEST_ASSERT_TRUE(CanTp_ValidateChannels(&candidate));
            --rows[i].PeerNcrUs;
            reject_overlap_budget(&candidate, cr, ageUs);
        }
        /* Isolate zero budgets from the peer limit and from each other. */
        rows[i] = saved;
        rows[i].NasUs = 0u;
        reject_overlap_budget(&candidate, cr, ageUs);
        rows[i] = saved;
        rows[i].NcsUs = 0u;
        reject_overlap_budget(&candidate, cr, ageUs);
        rows[i] = saved;
    }
}

typedef enum
{
    RX_BUDGET, /**< Replace each Rx row with FD arriving first. */
    TX_BUDGET, /**< Replace each Tx row at joint expiries without jitter. */
    TX_JITTER  /**< Charge 1 us per timer at joint and separate expiries. */
} BudgetCase;

/**
 * @brief Check both CF2 waits through rejected changes and first expiry.
 * @param[in] cr Independent Classic and FD budgets, 2001 to 4001 us.
 * @param[in] ageTicks Cycles from CF1 to rejection, 0 to 4.
 * @param[in] scenario Candidate rows and jitter to check.
 * @see SWS_CanTp_00302, SWS_CanTp_00303, SWS_CanTp_00323
 */
static void check_live_budgets(TimerPair cr, uint32 ageTicks,
                               BudgetCase scenario)
{
    const uint32 dueTick = first_overlap_expiry(cr);
    const boolean fdFirst = scenario == RX_BUDGET;
    setUp();
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    peer.ChangedGrants = TRUE;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    start_overlap(cr, fdFirst, 0u);
    copy_overlap_cf1(fdFirst, cr);
    copy_overlap_cf1(!fdFirst, cr);
    ticks(ageTicks);
    if (scenario == RX_BUDGET) {
        check_rx_candidates(cr, ageTicks * 1000u);
    } else {
        check_tx_candidates(cr, ageTicks * 1000u,
                            (scenario == TX_JITTER) ? 1u : 0u);
    }
    /* No failure or diagnostic may precede the original deadline. */
    for (uint32 tick = ageTicks + 1u; tick <= dueTick; ++tick) {
        ticks(1u);
        const TimerPair elapsed = { tick * 1000u, tick * 1000u };
        check_overlap_state(cr, elapsed, TRUE);
    }
    const TimerPair atDeadline = { dueTick * 1000u, dueTick * 1000u };
    const uint32 separationTicks = deadline_gap(cr, fdFirst, 0u);
    if (separationTicks == 0u) {
        /* Different raw budgets can expire together. Both grants are gone
         * before either late CF2 arrives, even with 1 us left at rejection. */
        TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
        deliver_cf2(fdFirst);
        TEST_ASSERT_EQUAL_UINT32(5u, peer.Injected);
        check_overlap_state(cr, atDeadline, TRUE);
        deliver_cf2(!fdFirst);
        TEST_ASSERT_EQUAL_UINT32(6u, peer.Injected);
        check_overlap_state(cr, atDeadline, TRUE);
        ticks(6u);
        check_overlap_reports(2u, 4u);
        check_overlap_bytes(FALSE, 13u);
        check_overlap_bytes(TRUE, 19u);
    } else if (scenario == TX_JITTER) {
        TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
        deliver_cf2(peer.Rx[1].Indicated);
        check_overlap_state(cr, atDeadline, TRUE);
        check_survivor(cr, TRUE, FINISH_LAST, atDeadline);
        TEST_ASSERT_EQUAL_UINT32(7u + separationTicks, peer.Injected);
    } else {
        check_survivor(cr, TRUE, FINISH_NOW, atDeadline);
    }
#if (CANTP_READ_PARAMETER_API) == STD_ON
    check_live_grants();
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    tearDown();
}

static void test_live_budgets(void)
{
    /* ADR-77. Exercise both jittered Tx rows at every live rejection age. */
    uint32 rxCases = 0u;
    uint32 txCases = 0u;
    uint32 jitterCases = 0u;
    tearDown();
    for (size_t i = 0u; i < overlap_count; ++i) {
        for (size_t j = 0u; j < overlap_count; ++j) {
            const TimerPair cr = { overlap_cr_us[i], overlap_cr_us[j] };
            const uint32 dueTick = first_overlap_expiry(cr);
            const boolean joint = deadline_gap(cr, FALSE, 0u) == 0u;
            for (uint32 ageTicks = 0u; ageTicks < dueTick; ++ageTicks) {
                check_live_budgets(cr, ageTicks, RX_BUDGET);
                ++rxCases;
                check_live_budgets(cr, ageTicks, TX_JITTER);
                ++jitterCases;
                if (joint) {
                    check_live_budgets(cr, ageTicks, TX_BUDGET);
                    ++txCases;
                }
            }
        }
    }
    TEST_ASSERT_EQUAL_UINT32(317u, rxCases);
    TEST_ASSERT_EQUAL_UINT32(149u, txCases);
    TEST_ASSERT_EQUAL_UINT32(317u, jitterCases);
    setUp();
}

/**
 * @brief Replay the first completed route's CF2 until the other deadline.
 * @param[in] cr Independent N_Cr budgets, 2001 to 4001 us.
 * @param[in] fdFirst TRUE for FD CF1 first.
 * @param[in] gapTicks Cycles between CF1s, 0 to 4 before either expiry.
 * @return Number of cases run for this CF1 order and spacing.
 */
static uint32 check_replays(TimerPair cr, boolean fdFirst, uint32 gapTicks)
{
    const uint32 gapUs = gapTicks * 1000u;
    const uint32 classicGap = fdFirst ? 0u : gapUs;
    const uint32 fdGap = fdFirst ? gapUs : 0u;
    uint32 cases = 0u;
    /* Choose the first CF2 independently of CF1 order, even at zero gap. */
    for (uint32 ageUs = 0u;
         ((classicGap + ageUs) < cr.classicUs) && ((fdGap + ageUs) < cr.fdUs);
         ageUs += 1000u) {
        const TimerPair elapsed = { classicGap + ageUs, fdGap + ageUs };
        for (uint32 mode = 0u; mode < 4u; ++mode) {
            const boolean doneFd = (mode & 2u) != 0u;
            setUp();
            stagger_cf1(cr, fdFirst, gapTicks);
            ticks(ageUs / 1000u);
            replay_final_cf(cr, doneFd, elapsed, (mode & 1u) != 0u);
            tearDown();
            ++cases;
        }
    }
    return cases;
}

static void test_repeated_final_cf(void)
{
    uint32 cases = 0u;
    tearDown();
    for (size_t i = 0u; i < overlap_count; ++i) {
        for (size_t j = 0u; j < overlap_count; ++j) {
            const TimerPair cr = { overlap_cr_us[i], overlap_cr_us[j] };
            const uint32 dueTick = first_overlap_expiry(cr);
            for (uint32 gapTicks = 0u; gapTicks < dueTick; ++gapTicks) {
                cases += check_replays(cr, FALSE, gapTicks);
                cases += check_replays(cr, TRUE, gapTicks);
            }
        }
    }
    TEST_ASSERT_EQUAL_UINT32(5856u, cases);
    setUp();
}

/**
 * @brief Select the lead bus independently for the FF, CF1 and CF2.
 * @param[in] cr N_Cr budgets, each expiring on the third tick.
 * @param[in] gapTicks Main cycles between CTS confirmations, 0 to 2.
 * @param[in] order Bits 0, 1 and 2 select FD first in the corresponding pair.
 * @param[in] firstFinalTicks Cycles from CF1 to the earlier CF2, 0 to 2.
 */
static void check_interleaved(TimerPair cr, uint32 gapTicks, uint32 order,
                              uint32 firstFinalTicks)
{
    const boolean fdFirst = (order & 1u) != 0u;
    const boolean fdMiddle = (order & 2u) != 0u;
    const boolean fdLast = (order & 4u) != 0u;
    start_overlap(cr, fdFirst, gapTicks);
    /* Send both CF1s two ticks after the first grant. A reload on
     * either route must leave the other route's remaining time intact. */
    const uint32 laterTicks = 2u - gapTicks;
    const uint32 laterUs = laterTicks * 1000u;
    ticks(laterTicks);
    const uint32 classicUs = cr.classicUs - (fdFirst ? laterUs : 2000u);
    const uint32 fdUs = cr.fdUs - (fdFirst ? 2000u : laterUs);
    check_rx_timer(0u, CANTP_RX_DATA, classicUs);
    check_rx_timer(1u, CANTP_RX_DATA, fdUs);
    copy_overlap_cf1(fdMiddle, cr);
    check_rx_timer(fdMiddle ? 0u : 1u, CANTP_RX_DATA,
                   fdMiddle ? classicUs : fdUs);
    copy_overlap_cf1(!fdMiddle, cr);
    check_rx_timer(fdMiddle ? 1u : 0u, CANTP_RX_DATA,
                   fdMiddle ? cr.fdUs : cr.classicUs);
    const uint32 ageUs = firstFinalTicks * 1000u;
    const TimerPair elapsed = { ageUs, ageUs };
    ticks(firstFinalTicks);
    replay_final_cf(cr, fdLast, elapsed, FALSE);
}

static void test_interleaved_reception(void)
{
    tearDown();
    for (size_t i = 0u; i < (sizeof(ncr_pairs) / sizeof(ncr_pairs[0])); ++i) {
        for (uint32 gapTicks = 0u; gapTicks <= 2u; ++gapTicks) {
            for (uint32 order = 0u; order < 8u; ++order) {
                for (uint32 firstTicks = 0u; firstTicks <= 2u; ++firstTicks) {
                    setUp();
                    check_interleaved(ncr_pairs[i], gapTicks, order,
                                      firstTicks);
                    tearDown();
                }
            }
        }
    }
    setUp();
}

#if defined(TEST_SEV_ALL)
/* SEV-04 checks the reporting boundary directly. Protocol triggers
 * have separate acceptance cases and need not share Det codes. */
static void check_binding(CanTp_SecurityEventType event, uint16 expected)
{
    peer.Reports = 0u;
    CanTp_ReportSecurityEvent(event);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT16(expected, peer.LastEvent);
}

static void test_event_bindings(void)
{
    check_binding(CANTP_SEV_WFT_OVRN, IdsMConf_IdsMEvent_Wait);
    check_binding(CANTP_SEV_TIMEOUT_A, IdsMConf_IdsMEvent_Ar);
    check_binding(CANTP_SEV_TIMEOUT_CR, IdsMConf_IdsMEvent_Cr);
    check_binding(CANTP_SEV_WRONG_SN, IdsMConf_IdsMEvent_Sequence);
    check_binding(CANTP_SEV_NO_BUFFER, IdsMConf_IdsMEvent_Overflow);
    check_binding(CANTP_SEV_INVALID_FS, IdsMConf_IdsMEvent_Status);
    check_binding(CANTP_SEV_TIMEOUT_BS, IdsMConf_IdsMEvent_Bs);
    check_binding(CANTP_SEV_UNEXP_PDU, IdsMConf_IdsMEvent_Unexpected);
    check_binding(CANTP_SEV_PADDING, IdsMConf_IdsMEvent_Padding);
    check_binding(CANTP_SEV_INVALID_TATYPE, IdsMConf_IdsMEvent_Functional);
}
#endif /* TEST_SEV_ALL */

/* Dispatch follows channel order, with Rx first on a shared channel. */
static void check_expiry_reports(boolean fd_rx, uint8 rx_error)
{
    const boolean tx_first = peer.TxFirst[fd_rx ? 1u : 0u];
    const uint32 rx_index = tx_first ? 2u : 0u;
    const uint32 tx_index = tx_first ? 0u : 2u;
    check_report(rx_index, 0x06u, rx_error);
    check_report(rx_index + 1u, 0x06u, CANTP_E_RX_COM);
    check_report(tx_index, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    check_report(tx_index + 1u, 0x06u, CANTP_E_TX_COM);
#if defined(TEST_SEV_ALL)
    const IdsM_SecurityEventIdType timeout =
        (rx_error == CANTP_E_CANTPNAR_TIMEOUT_OCCURRED) ? IdsMConf_IdsMEvent_Ar
                                                        : IdsMConf_IdsMEvent_Cr;
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT16(tx_first ? IdsMConf_IdsMEvent_Bs : timeout,
                             peer.FirstEvent);
    TEST_ASSERT_EQUAL_UINT16(tx_first ? timeout : IdsMConf_IdsMEvent_Bs,
                             peer.LastEvent);
    peer.Reports = 0u;
#endif /* TEST_SEV_ALL */
}

/* Both timers have reached zero. Depending on the channel mapping, the
 * N_Bs hook delivers the FD event before or after Rx dispatch. */
static Std_ReturnType deliver_rx_at_expiry(uint16 module, uint8 instance,
                                           uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        (error == CANTP_E_CANTPNBS_TIMEOUT_OCCURRED)) {
        if (peer.LatePci == 0x30u) {
            complete_fd_flow(0x30u);
        } else {
            fd_cf(1u);
        }
        peer.LatePci = 0u;
    }
    return E_OK;
}

/* TP-36. Align N_Ar (two ticks) or N_Cr (three) with N_Bs (four).
 * The FD deadline wins even when the hook delivers a valid frame.
 * @see SWS_CanTp_00311, SWS_CanTp_00313, SWS_CanTp_00362, SWS_CanTp_00366 */
static void check_rx_expiry(boolean awaiting_cts)
{
    segmented();
    start_tx(13u);
    ticks(awaiting_cts ? 2u : 1u);
    uint8 ff[12] = { 0x56u, 0x10u, 19u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };
    receive(FD_ID | 0x3412u, ff, sizeof(ff));
    if (awaiting_cts) {
        peer.LatePci = 0x30u;
    } else {
        complete_fd_flow(0x30u);
        peer.LatePci = 0x21u;
        ticks(1u);
    }
    ticks(1u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    tick_with_hook(&deliver_rx_at_expiry);
    TEST_ASSERT_EQUAL_UINT8(0u, peer.LatePci);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(9u, last_rx()->Copied);
    check_expiry_reports(TRUE, awaiting_cts
                                   ? CANTP_E_CANTPNAR_TIMEOUT_OCCURRED
                                   : CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);

    /* Reuse the same slot and deliver both events one tick before
     * expiry. Neither a stale owner nor a stale timer may survive. */
    receive(FD_ID | 0x3412u, ff, sizeof(ff));
    ticks(1u);
    complete_fd_flow(0x30u);
    ticks(2u);
    fd_cf(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(19u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
}

static void test_late_cts_confirmation(void)
{
    check_rx_expiry(TRUE);
}

static void test_late_cf(void)
{
    check_rx_expiry(FALSE);
}

/* SEV-19. Only the receiver's own timeout may inject the new SF.
 * Use the original callback row to select its bus and the same N_AI.
 * @see SWS_CanTp_00374, SWS_CanTp_00375, SWS_CanTp_00380 */
static Std_ReturnType replace_timed_out_rx(uint16 module, uint8 instance,
                                           uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        ((error == CANTP_E_CANTPNAR_TIMEOUT_OCCURRED) ||
         (error == CANTP_E_CANTPNCR_TIMEOUT_OCCURRED))) {
        if (peer.RxId == 3u) {
            uint8 sf[3] = { 0x56u, 1u, 42u };
            receive(FD_ID | 0x3412u, sf, sizeof(sf));
        } else {
            uint8 sf[8] = { 1u, 42u, 0u, 0u, 0u, 0u, 0u, 0u };
            receive(0x321u, sf, sizeof(sf));
        }
    }
    return E_OK;
}

static void confirm_rx_cts(boolean fd_rx)
{
    if (fd_rx) {
        complete_fd_flow(0x30u);
    } else {
        complete_fc(0x30u);
    }
}

typedef struct
{
    uint32 period_us; /**< Simulated main function period in microseconds. */
    uint32 bs_ticks;  /**< Calls until the 4 ms N_Bs expires. */
    uint32 ar_ticks;  /**< Calls until the 2 ms N_Ar expires. */
    uint32 cr_ticks;  /**< Calls until the 3 ms N_Cr expires. */
} joint_expiry;

/* Swap buses to cover both orders and the shared-channel case.
 * TP-42. Align N_Ar or N_Cr with N_Bs after rounding each deadline.
 * @see SWS_CanTp_00379, SWS_CanTp_00164, ECUC_CanTp_00264, ECUC_CanTp_00279 */
static void check_joint_expiry(boolean fd_rx, uint8 rx_error,
                               const joint_expiry *timing)
{
    const boolean awaiting_cts = rx_error == CANTP_E_CANTPNAR_TIMEOUT_OCCURRED;
    const uint32 rx_ticks = awaiting_cts ? timing->ar_ticks : timing->cr_ticks;
    const Peer ready = { 0 };
    peer = ready;
    host_det_clear();
    configure_segmented(timing->period_us, 1u, 0u);
    if (fd_rx) {
        start_tx(13u);
    } else {
        start_fd_tx();
    }
    ticks(timing->bs_ticks - rx_ticks);
    if (fd_rx) {
        start_fd_block();
    } else {
        first(14u);
    }
    if (!awaiting_cts) {
        confirm_rx_cts(fd_rx);
    }
    ticks(rx_ticks - 1u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    tick_with_hook(&replace_timed_out_rx);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(fd_rx ? 2u : 3u, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT16(fd_rx ? 3u : 2u, peer.RxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxAtOffer);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(1u, last_rx()->Copied);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    check_expiry_reports(fd_rx, rx_error);
    /* A late CTS confirmation may release its slot only. */
    if (awaiting_cts) {
        confirm_rx_cts(fd_rx);
    }
    ticks(timing->bs_ticks);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
}

static void test_joint_expiry(void)
{
    static const joint_expiry cases[] = { { 1000u, 4u, 2u, 3u },
                                          { 700u, 6u, 3u, 5u } };
    for (uint32 i = 0u; i < (sizeof(cases) / sizeof(cases[0])); ++i) {
        const joint_expiry *const timing = &cases[i];
        check_joint_expiry(FALSE, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED, timing);
        check_joint_expiry(FALSE, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED, timing);
        check_joint_expiry(TRUE, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED, timing);
        check_joint_expiry(TRUE, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED, timing);
    }
}

/* An expired Classical reception cannot be cancelled. A new SF on
 * that connection must still get its own successful indication.
 * @see SWS_CanTp_00124, SWS_CanTp_00313 */
static Std_ReturnType restart_at_expiry(uint16 module, uint8 instance,
                                        uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        (error == CANTP_E_CANTPNAR_TIMEOUT_OCCURRED)) {
        peer.CancelResult = CanTp_CancelReceive(3u);
        uint8 sf[8] = { 1u, 42u, 0u, 0u, 0u, 0u, 0u, 0u };
        receive(0x321u, sf, sizeof(sf));
    }
    return E_OK;
}

/* The independent OVFLW deadline fires before channel dispatch.
 * Its N_Ar and the Classical N_Cr both expire on tick three. */
static void test_restart_at_expiry(void)
{
    segmented();
    first(14u);
    complete_fc(0x30u);
    ticks(1u);
    peer.Offer = BUFREQ_E_OVFL;
    oversized_fd_first(0x3412u, 0x56u);
    peer.Offer = BUFREQ_OK;
    ticks(1u);
    tick_with_hook(&restart_at_expiry);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.CancelResult);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxAtOffer);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT8(42u, last_rx()->Bytes[0]);
    check_report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_RX_COM);
    check_report(2u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    check_report(3u, 0x06u, CANTP_E_RX_COM);
#if defined(TEST_SEV_ALL)
    /* The OVFLW expiry hook replaced the expired Rx. Its latched
     * N_Cr still follows N_Ar, after both upper indications. */
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Reports);
    TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Ar, peer.FirstEvent);
    TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Cr, peer.LastEvent);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.IndicationsAtReport);
#endif /* TEST_SEV_ALL */
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x32u, frame.Data[1]);
    check_report(4u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(5u, host_det_count());
#if defined(TEST_SEV_ALL)
    /* Late OVFLW confirmation releases the slot without a third event. */
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Reports);
#endif /* TEST_SEV_ALL */
}

/* Local CTS owns the same slot as the outgoing CF. Neither the
 * cancellation nor the remote grant may release the pending CTS. */
static void test_tx_shared(void)
{
    segmented();
    start_tx(14u);
    first(13u);
    flow(0x30u, 0u, 0u);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    complete_fc(0x30u);
    uint8 last[8] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u, 13u };
    receive(0x321u, last, 8u);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    start_tx(14u);
    flow(0x30u, 0u, 0u);
    ticks(2u);
    check_report(0u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
}

static void test_tx_address(void)
{
    segmented();
    start_fd_tx();
    Aosar_HostCanFrameType frame;
    uint8 fc[4] = { 0x56u, 0x30u, 0u, 1u };
    ignored_fd_flows(0x30u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Copies);
    receive(FD_ID | 0x1234u, fc, 4u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(64u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[1]);
    ticks(1u);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x3412u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
    TEST_ASSERT_EQUAL_UINT8(0x56u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x22u, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT8(126u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* Idle is a runtime error even with development checks off. Neither
 * request owns an upper session to complete.
 * @see SWS_CanTp_00254, SWS_CanTp_00260, SWS_CanTp_00352 */
static void test_idle_cancellation(void)
{
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(3u));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(3u));
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    check_report(0u, 0x4Au, CANTP_E_OPER_NOT_SUPPORTED);
    check_report(1u, 0x4Cu, CANTP_E_OPER_NOT_SUPPORTED);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
}

static void test_classic(void)
{
    const PduInfoType request = { .SduLength = 3u };
    Aosar_HostCanFrameType frame;
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* Exercise all five services while off, then the holes in the
     * initialized tables. The round trip below proves recovery.
     * @see SWS_CanTp_00031, SWS_CanTp_00293 */
    CanTp_Shutdown();
    cantp_check_rejection(3u, 1u);
    CanTp_Init(&CanTp_Config);
    cantp_check_rejection(0u, 2u);
    /* Use valid local handles without metadata. A null descriptor must
     * leave the peer idle and the same route usable for the round trip.
     * @see SWS_CanTp_00321, SWS_CanTp_00322 */
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(3u, NULL_PTR));
    CanTp_RxIndication(1u, NULL_PTR);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    submit(2u, &request);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    /* An invalid cancellation or confirmation must leave the pending
     * frame owned until the host supplies the real confirmation. */
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(0u));
    CanTp_TxConfirmation(2u, E_NOT_OK);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    const uint8 expected[8] = { 3u, 2u, 3u, 4u, 0xA5u, 0xA5u, 0xA5u, 0xA5u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, 8u);
    TEST_ASSERT_EQUAL_UINT32(0x321u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(2u, peer.TxId);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    receive(frame.CanId, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL_UINT16(2u, peer.RxId);
    TEST_ASSERT_EQUAL_UINT32(3u, last_rx()->Length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&expected[1], last_rx()->Bytes, 3u);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_fd(void)
{
    /* Two uint16 address items in platform order and a nonzero N_AE. */
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
    uint8 tuple[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
#else
    uint8 tuple[5] = { 0u, 0x12u, 0u, 0x34u, 0x56u };
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    PduInfoType request = { .MetaDataPtr = tuple };
    Aosar_HostCanFrameType frame;
    for (uint32 length = 1u; length <= 61u; ++length) {
        request.SduLength = length;
        submit(3u, &request);
        if (length == 1u) {
            /* Com ID 3 maps to Tx N-SDU 1 with cancellation disabled.
             * @see SWS_CanTp_00242, ECUC_CanTp_00282 */
            TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComCancelTransmit(3u));
            TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
            /* A duplicate is rejected before the missing address can
             * trigger DET. The original FD frame retains its tuple. */
            const PduInfoType duplicate = { .SduLength = 1u };
            TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(1u, &duplicate));
        }
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        TEST_ASSERT_EQUAL_UINT32(FD_ID | 0x3412u, frame.CanId);
        TEST_ASSERT_EQUAL_UINT8(0x56u, frame.Data[0]);
        TEST_ASSERT_EQUAL_UINT8(length <= 6u ? length : 0u, frame.Data[1]);
        const uint32 start = length <= 6u ? 2u : 3u;
        if (start == 3u) {
            TEST_ASSERT_EQUAL_UINT8(length, frame.Data[2]);
        }
        const uint32 used = length + start;
        static const uint8 dlc[8] = { 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
        uint32 wire = used;
        for (uint32 i = 1u; i < 8u; ++i) {
            if ((used > dlc[i - 1u]) && (used <= dlc[i])) {
                wire = dlc[i];
            }
        }
        TEST_ASSERT_EQUAL_UINT8(wire, frame.Length);
        for (uint32 i = used; i < wire; ++i) {
            TEST_ASSERT_EQUAL_UINT8(0xA5u, frame.Data[i]);
        }
        receive(frame.CanId, frame.Data, wire);
        TEST_ASSERT_EQUAL_UINT32(length, peer.Indications);
        TEST_ASSERT_EQUAL_UINT32(length, peer.Confirmations);
        TEST_ASSERT_EQUAL_UINT16(3u, peer.RxId);
        TEST_ASSERT_EQUAL_UINT16(3u, peer.TxId);
        TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
        TEST_ASSERT_EQUAL_UINT32(length, last_rx()->Length);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(tuple, peer.Address, 5u);
        for (uint32 i = 0u; i < length; ++i) {
            TEST_ASSERT_EQUAL_UINT8(i + 3u, last_rx()->Bytes[i]);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    request.SduLength = 62u;
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(3u, &request));
    check_report(0u, 0x49u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

static void test_rejection(void)
{
    uint8 data[12] = { 2u, 1u, 2u };
    receive(0x321u, data, 3u);
    check_report(0u, 0x42u, CANTP_E_PADDING);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Padding);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    receive(FD_ID, data, 12u);
    data[1] = 0u;
    data[2] = 10u;
    receive(FD_ID, data, 12u);
    data[2] = 6u;
    receive(FD_ID, data, 12u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    /* A functional FF is rejected before any upper buffer request. */
    data[1] = 0x10u;
    data[2] = 62u;
    receive(FD_ID, data, 12u);
    check_report(1u, 0x42u, CANTP_E_INVALID_TATYPE);
#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
    check_event(IdsMConf_IdsMEvent_Functional);
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING == STD_ON */
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    data[1] = 1u;
    receive(FD_ID, data, 4u);
    data[0] = 0u;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Offers);
    data[0] = 7u;
    peer.Offer = BUFREQ_E_NOT_OK;
    receive(0x321u, data, 8u);
    peer.Offer = BUFREQ_E_OVFL;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Offers);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Indications);
    peer.Offer = BUFREQ_OK;
    peer.Capacity = 6u;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Writes);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    peer.Capacity = 7u;
    peer.Write = BUFREQ_E_NOT_OK;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.RxResult);
    peer.Write = BUFREQ_OK;
    receive(0x321u, data, 8u);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Indications);
    TEST_ASSERT_EQUAL(E_OK, peer.RxResult);
}

static void test_deadlines(void)
{
    const PduInfoType request = { .SduLength = 7u };
    Aosar_HostCanFrameType frame;
    peer.Supply = BUFREQ_E_BUSY;
    submit(2u, &request);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    check_report(1u, 0x06u, CANTP_E_TX_COM);
    /* SEV-18. Neither local copy nor data confirmation expiry is FC loss. */
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    peer.Supply = BUFREQ_OK;
    submit(2u, &request);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(2u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    check_report(3u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(2u, &request));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    submit(2u, &request);
    TEST_ASSERT_EQUAL(E_OK, PduR_ComCancelTransmit(2u));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Confirmations);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Confirmations);
}

/* A BUSY request created in a timeout callback must wait until the
 * next main period, even when its channel follows the expiring one. */
static void test_callback_tick(void)
{
    const PduInfoType request = { .SduLength = 1u };
    peer.Chain = TRUE;
    peer.Supply = BUFREQ_E_BUSY;
    submit(2u, &request);
    CanTp_MainFunction();
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(4u, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(3u, peer.TxId);
}

static void test_inline_and_busy(void)
{
    uint8 address[5] = { 0u, 0u, 0u, 0u, 0x45u };
    const PduInfoType request = { .SduLength = 7u, .MetaDataPtr = address };
    Aosar_HostCanFrameType frame;
    peer.Supply = BUFREQ_E_BUSY;
    submit(3u, &request);
    address[4] = 0x67u;
    peer.Supply = BUFREQ_OK;
    CanTp_MainFunction();
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT8(0x45u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    submit(2u, &request);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE));
    submit(2u, &request);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
}

/* Swap just the transport destination or mask. A valid CanIf row alone
 * cannot prove that the confirmation returns to the same local frame. */
static void test_paths(void)
{
    TEST_ASSERT_TRUE(valid_tp_input(&CanTp_Config, 0u, CanIf_RxPdus, 3u));
    TEST_ASSERT_TRUE(valid_tp_input(&CanTp_Config, 1u, CanIf_RxPdus, 2u));
    CanIf_RxPduConfigType filters[FRAME_RX_COUNT];
    (void)memcpy(filters, CanIf_RxPdus, sizeof(filters));
    /* ADR-17/19. Keep the LSduR route unchanged while removing
     * the item or changing only one of the two frame flags. */
    filters[2].UseCanId32 = FALSE;
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 1u, filters, 2u));
    filters[2] = CanIf_RxPdus[2];
    filters[2].CanId ^= AOSAR_CAN_EXTENDED_FLAG;
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 1u, filters, 2u));
    filters[2] = CanIf_RxPdus[2];
    filters[2].CanId ^= AOSAR_CAN_FD_FLAG;
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 1u, filters, 2u));
    filters[2] = CanIf_RxPdus[2];
    filters[2].MaskOrUpper |= 1u;
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 1u, filters, 2u));
    /* The generic route must also receive peers outside its defaults. */
    filters[2] = CanIf_RxPdus[2];
    filters[0].CanId = FD_ID | 0x3412u;
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 1u, filters, 2u));
    filters[0].Match = CANIF_RX_RANGE;
    filters[0].CanId = FD_ID - 1u;
    filters[0].MaskOrUpper = (FD_ID & AOSAR_CAN_EXTENDED_ID_MAX) + 1u;
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 1u, filters, 2u));
    TEST_ASSERT_FALSE(valid_tp_input(&CanTp_Config, 0u, CanIf_RxPdus, 2u));
    TEST_ASSERT_TRUE(valid_tp_outputs(&CanTp_Config.TxFrames));
    CanTp_FrameType wrong[2] = { frames[0], frames[1] };
    const CanTp_FrameTableType table = CANTP_TABLE(wrong);
    wrong[0].CanId32 = FALSE;
    TEST_ASSERT_FALSE(valid_tp_outputs(&table));
    wrong[0] = frames[0];
    wrong[0].LSduRId = 0u;
    TEST_ASSERT_FALSE(valid_tp_outputs(&table));
    /* ADR-31. Keep the matching FD filter and corrupt only the Rx slot.
     * Then keep the entire Tx confirmation path and change only the ID. */
    CanTp_ConfigType cfg = CanTp_Config;
    cfg.RxFrames = table;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, 1u, CanIf_RxPdus, 2u));
    wrong[0] = frames[0];
    TEST_ASSERT_TRUE(valid_tp_input(&cfg, 1u, CanIf_RxPdus, 2u));
    wrong[0].CanId ^= 0x10000u;
    TEST_ASSERT_FALSE(valid_tp_outputs(&table));
    wrong[0] = frames[0];
    wrong[0].Length = 48u;
    TEST_ASSERT_FALSE(valid_tp_outputs(&table));
}

/* ADR-16. This check uses only the static projection. Two senders
 * reach TA 0x34. An incoming FC on the same handle targets the local
 * data source, so its pair must be checked in the opposite direction. */
static void test_peer_mask(void)
{
    CanTp_RxNSduType inputs[2] = { { .Link = { .Length = 7u,
                                               .Format = CANTP_NORMALFIXED,
                                               .NSa = { 0x12u, TRUE },
                                               .NTa = { 0x34u, TRUE } } },
                                   { .Link = { .Id = 1u,
                                               .CallbackId = 1u,
                                               .Length = 7u,
                                               .Format = CANTP_NORMALFIXED,
                                               .NSa = { 0x56u, TRUE },
                                               .NTa = { 0x34u, TRUE } } } };
    CanTp_TxNSduType outputs[1] = { { .Link = { .Length = 8u,
                                                .Format = CANTP_NORMALFIXED,
                                                .FcSlot = 1u,
                                                .NSa = { 0x34u, TRUE },
                                                .NTa = { 0x78u, TRUE } },
                                      .NasUs = 2000u,
                                      .NcsUs = 3000u,
                                      .NbsUs = 4000u,
                                      .PeerNcrUs = 10000u } };
    const CanTp_FrameType data[2] = { { 1u, 0x98DA0000u, 8u, TRUE },
                                      frames[1] };
    const CanTp_ConfigType cfg = { .PeriodUs = 1000u,
                                   .ChannelCount = 1u,
                                   .DynId = TRUE,
                                   .Rx = CANTP_TABLE(inputs),
                                   .Tx = CANTP_TABLE(outputs),
                                   .RxFrames = CANTP_TABLE(data),
                                   .TxFrames = CANTP_TABLE(data) };
    Aosar_TpBindingType projected_rx[2];
    Aosar_TpBindingType projected_tx[1];
    TEST_ASSERT_TRUE(
        Aosar_CheckCanTp(&cfg, projected_rx, 2u, projected_tx, 1u));
    CanIf_RxPduConfigType filters[FRAME_RX_COUNT];
    (void)memcpy(filters, CanIf_RxPdus, sizeof(filters));
    filters[2].CanId = 0x98DA3412u;
    filters[2].MaskOrUpper = 0xDFFFFF00u;
    TEST_ASSERT_TRUE(valid_tp_input(&cfg, 1u, filters, 2u));
    /* A more specific mask on this HRH can steal just the second peer. */
    filters[0].Match = CANIF_RX_MASK;
    filters[0].MaskOrUpper = 0xDFFFFFFFu;
    filters[0].CanId = 0x98DA3456u;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, 1u, filters, 2u));
    filters[0].CanId = 0x98DA3457u;
    TEST_ASSERT_TRUE(valid_tp_input(&cfg, 1u, filters, 2u));
    outputs[0].Link.NSa.Value = 0x78u;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, 1u, filters, 2u));
    outputs[0].Link.NSa.Value = 0x34u;
    inputs[1].Link.NTa.Value = 0x78u;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, 1u, filters, 2u));
    inputs[1].Link.NTa.Value = 0x34u;
    filters[2].MaskOrUpper = 0xDFFFFFFFu;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, 1u, filters, 2u));
    filters[2].MaskOrUpper = 0xDFFF0000u;
    TEST_ASSERT_TRUE(valid_tp_input(&cfg, 1u, filters, 2u));
    /* Unreferenced dynamic frames cannot narrow either address byte. */
    CanTp_ConfigType spare = cfg;
    spare.Rx.Count = 0u;
    spare.Rx.Items = NULL_PTR;
    outputs[0].Link.FcSlot = 0u;
    outputs[0].Link.Length = 7u;
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&spare, NULL_PTR, 0u, projected_tx, 1u));
    filters[2].MaskOrUpper = 0xDFFFFF00u;
    TEST_ASSERT_FALSE(valid_tp_input(&spare, 1u, filters, 2u));
    outputs[0].Link.FcSlot = 1u;
    outputs[0].Link.Length = 8u;
    filters[2].MaskOrUpper = 0xDFFE0000u;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, 1u, filters, 2u));
}

/* ADR-23/29. The local ID space has four slots, the PduR and LSduR
 * tables have two. Each bound applies independently in each direction.
 * @see SWS_CanTp_00147, ECUC_CanTp_00301, ECUC_CanTp_00268 */
static void test_route_bounds(void)
{
    CanTp_RxNSduType inputs[2] = { rx[0], rx[1] };
    CanTp_TxNSduType outputs[2] = { tx[0], tx[1] };
    CanTp_FrameType incoming[2] = { frames[0], frames[1] };
    CanTp_FrameType outgoing[2] = { frames[0], frames[1] };
    CanTp_ConfigType cfg = CanTp_Config;
    cfg.Rx = (CanTp_RxTableType)CANTP_TABLE(inputs);
    cfg.Tx = (CanTp_TxTableType)CANTP_TABLE(outputs);
    cfg.RxFrames = (CanTp_FrameTableType)CANTP_TABLE(incoming);
    cfg.TxFrames = (CanTp_FrameTableType)CANTP_TABLE(outgoing);
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
    for (uint32 i = 0u; i < 2u; ++i) {
        CanTp_ConnectionType *const links[2] = { &inputs[i].Link,
                                                 &outputs[i].Link };
        CanTp_FrameType *const routes[2] = { &incoming[i], &outgoing[i] };
        for (uint32 j = 0u; j < 2u; ++j) {
            CanTp_ConnectionType *link = links[j];
            const CanTp_ConnectionType *other =
                (j == 0u) ? &rx[1u - i].Link : &tx[1u - i].Link;
            const CanTp_ConnectionType saved = *link;
            link->CallbackId = 2u;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
            *link = saved;
            link->Id = 4u;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
            *link = saved;
            routes[j]->LSduRId = 2u;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
            routes[j]->LSduRId = frames[1u - i].LSduRId;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
            *routes[j] = frames[i];
            link->Id = other->Id;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
            *link = saved;
            link->CallbackId = other->CallbackId;
            TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
            *link = saved;
            TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
        }
    }
}

/* ADR-74. Wire layout for a single SF or the FF, CF1 and CF2 of
 * a 14-byte Classic or 124-byte Mixed 29 transmission. */
typedef struct
{
    uint8 length;    /**< CAN data length in bytes, including any padding. */
    uint8 pci;       /**< First PCI byte, after N_AE on Mixed 29. */
    uint8 offset;    /**< First payload index in the CAN data field. */
    uint8 bytes;     /**< Payload byte count, excluding any padding. */
    uint8 firstByte; /**< Initial Com byte before adding the retry marker. */
} DataLayout;

/**
 * @brief Check the transmitted address, PCI and every supplied byte.
 * @param[in] frame Non-null borrowed frame drained from the host mailbox.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 * @param[in] stage Original SF, FF, CF1 or CF2, numbered 0 to 3.
 * @param[in] marker Zero for the original, 0x80 or 0x40 for a new SF.
 * @see SWS_CanTp_00355, ECUC_CanTp_00286
 */
static void check_data_frame(const Aosar_HostCanFrameType *frame, boolean fd,
                             uint32 stage, uint8 marker)
{
    static const DataLayout classic[4] = { { 8u, 7u, 1u, 7u, 2u },
                                           { 8u, 0x10u, 2u, 6u, 2u },
                                           { 8u, 0x21u, 1u, 7u, 8u },
                                           { 8u, 0x22u, 1u, 1u, 15u } };
    static const DataLayout mixed[4] = { { 12u, 0u, 3u, 8u, 3u },
                                         { 64u, 0x10u, 3u, 61u, 3u },
                                         { 64u, 0x21u, 2u, 62u, 64u },
                                         { 3u, 0x22u, 2u, 1u, 126u } };
    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_TRUE(stage <= 3u);
    const uint32 row = (marker == 0u) ? stage : 0u;
    const DataLayout *const layout = fd ? &mixed[row] : &classic[row];
    const uint32 fdId = (stage == 0u) ? FD_ID : (FD_ID | 0x3412u);
    TEST_ASSERT_EQUAL_UINT32(fd ? fdId : 0x321u, frame->CanId);
    TEST_ASSERT_EQUAL_UINT8(layout->length, frame->Length);
    TEST_ASSERT_TRUE(frame->Length >= 3u);
    TEST_ASSERT_TRUE(frame->Length <= sizeof(frame->Data));
    TEST_ASSERT_TRUE(layout->offset <= frame->Length);
    TEST_ASSERT_TRUE(layout->bytes <= ((uint32)frame->Length - layout->offset));
    TEST_ASSERT_EQUAL_UINT8(layout->pci, frame->Data[fd ? 1u : 0u]);
    if (fd) {
        TEST_ASSERT_EQUAL_UINT8(0x56u, frame->Data[0]);
        if (row == 0u) {
            TEST_ASSERT_EQUAL_UINT8(8u, frame->Data[2]);
        }
    }
    if (row == 1u) {
        TEST_ASSERT_EQUAL_UINT8(fd ? 124u : 14u, frame->Data[fd ? 2u : 1u]);
    }
    const uint32 firstByte = (uint32)layout->firstByte + marker;
    for (uint32 i = 0u; i < layout->bytes; ++i) {
        TEST_ASSERT_EQUAL_UINT8(firstByte + i, frame->Data[layout->offset + i]);
    }
}

typedef enum
{
    SF_IMMEDIATE, /**< Confirm the new SF on submission in the status sweep. */
    SF_ON_TIME,   /**< Confirm the new SF on a selected live tick. */
    SF_LATE_OK,   /**< Drain a late success after the new SF times out. */
    SF_LATE_FAIL  /**< Inject a late failure before draining the mailbox. */
} RetryMode;

/* ADR-75. The failed frame and the fresh SF each start a full N_As. */
typedef struct
{
    TimerPair nas;     /**< Per-route N_As, 2000 or 2001 us. */
    uint32 failTicks;  /**< Cycles before failure, 0 to 2 while N_As is live. */
    uint32 retryTicks; /**< Cycles to on-time SF confirmation, else zero. */
    RetryMode mode;    /**< Confirmation schedule for the new SF. */
} ConfirmationTiming;

/**
 * @brief Check the pending frame at submission and on every live tick.
 * @param[in] channel Non-null Tx channel borrowed for this wait.
 * @param[in] handle Tx frame handle, 0 for FD or 1 for Classic.
 * @param[in] nasUs Expected budget on this route, 2000 or 2001 us.
 * @param[in] waitTicks Cycles before confirmation, 0 to 2 before expiry.
 * @see ECUC_CanTp_00263, ECUC_CanTp_00286
 */
static void check_data_wait(const CanTp_ChannelType *channel, PduIdType handle,
                            uint32 nasUs, uint32 waitTicks)
{
    const uint32 copies = peer.Copies;
    const uint32 confirmations = peer.Confirmations;
    const size_t diagnostics = host_det_count();
    TEST_ASSERT_NOT_NULL(channel);
    TEST_ASSERT_TRUE(handle < 2u);
    for (uint32 tick = 0u; tick <= waitTicks; ++tick) {
        const uint32 elapsedUs = tick * 1000u;
        TEST_ASSERT_TRUE(elapsedUs < nasUs);
        if (tick != 0u) {
            ticks(1u);
        }
        TEST_ASSERT_TRUE(channel->Tx.Active);
        TEST_ASSERT_EQUAL(CANTP_TX_CONFIRM, channel->Sender.Phase);
        TEST_ASSERT_EQUAL_UINT32(nasUs - elapsedUs, channel->Tx.RemainingUs);
        TEST_ASSERT_EQUAL(CANTP_FRAME_BUSY, CanTp_Runtime.Frames[handle]);
        TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
        TEST_ASSERT_EQUAL_UINT32(confirmations, peer.Confirmations);
        TEST_ASSERT_EQUAL_size_t(diagnostics, host_det_count());
    }
}

/**
 * @brief Check the expired SF before and after a rejected transmission.
 * @param[in] channel Non-null Tx channel borrowed until the check returns.
 * @param[in] handle Busy Tx frame handle, 0 for FD or 1 for Classic.
 * @param[in] id Com confirmation ID, 3 for FD or 2 for Classic.
 * @param[in] copies Expected Com copies through the new SF, 2 to 4.
 * @see SWS_CanTp_00075, SWS_CanTp_00205, SWS_CanTp_00310, SWS_CanTp_00361
 */
static void check_expired_sf(const CanTp_ChannelType *channel, PduIdType handle,
                             PduIdType id, uint32 copies)
{
    TEST_ASSERT_NOT_NULL(channel);
    TEST_ASSERT_TRUE(handle < 2u);
    TEST_ASSERT_FALSE(channel->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(0u, channel->Tx.RemainingUs);
    TEST_ASSERT_EQUAL(CANTP_FRAME_BUSY, CanTp_Runtime.Frames[handle]);
    TEST_ASSERT_EQUAL_UINT16(id, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_EQUAL_size_t(3u, host_det_count());
    check_report(1u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    check_report(2u, 0x06u, CANTP_E_TX_COM);
}

/**
 * @brief Fail one pending data frame, drain its late success and retry.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 * @param[in] retry Non-null borrowed SF request on the same route.
 * @param[in] result Lower failure byte, 1 to 255.
 * @param[in] stage Pending SF, FF, CF1 or CF2, numbered 0 to 3.
 * @param[in] timing Route budgets and delays for the two confirmations.
 * @see SWS_CanTp_00076, SWS_CanTp_00215, SWS_CanTp_00090, SWS_CanTp_00355,
 * ECUC_CanTp_00263
 */
static void fail_data_frame(boolean fd, const PduInfoType *retry,
                            Std_ReturnType result, uint32 stage,
                            ConfirmationTiming timing)
{
    const PduIdType id = fd ? 3u : 2u;
    const PduIdType handle = (PduIdType)(fd ? 0u : 1u);
    const uint32 copies = (stage == 0u) ? 1u : stage;
    const uint32 nasUs = fd ? timing.nas.fdUs : timing.nas.classicUs;
    /* Queued transmissions can use the opposite channel. */
    const CanTp_ConfigType *const cfg = CanTp_Runtime.Config;
    TEST_ASSERT_NOT_NULL(retry);
    TEST_ASSERT_NOT_NULL(cfg);
    TEST_ASSERT_EQUAL_UINT32(2u, cfg->Tx.Count);
    TEST_ASSERT_NOT_NULL(cfg->Tx.Items);
    TEST_ASSERT_EQUAL_UINT32(timing.nas.classicUs, cfg->Tx.Items[0].NasUs);
    TEST_ASSERT_EQUAL_UINT32(timing.nas.fdUs, cfg->Tx.Items[1].NasUs);
    const uint32 slot = cfg->Tx.Items[fd ? 1u : 0u].Link.Channel;
    TEST_ASSERT_TRUE(slot < 2u);
    const CanTp_ChannelType *const channel = &CanTp_Runtime.Channels[slot];
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Confirmations);
    check_data_wait(channel, handle, nasUs, timing.failTicks);
    TEST_ASSERT_EQUAL_size_t(0u, host_det_count());
    CanTp_TxConfirmation(handle, result);
    /* The late success must not be needed to free the handle. */
    TEST_ASSERT_EQUAL(CANTP_FRAME_FREE, CanTp_Runtime.Frames[handle]);
    TEST_ASSERT_FALSE(channel->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(0u, channel->Tx.RemainingUs);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(id, peer.TxId);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x40u, CANTP_E_COM);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    check_data_frame(&frame, fd, stage, 0u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.Copies);
    /* A stale prefix from the failed transfer must not pass as new data. */
    peer.TxMarker = 0x80u;
    submit(id, retry);
    /* This online mailbox confirms only when the peer drains it. */
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.Copies);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    TEST_ASSERT_EQUAL_size_t(1u, host_det_count());
    const boolean expire =
        (timing.mode == SF_LATE_OK) || (timing.mode == SF_LATE_FAIL);
    const uint32 waitTicks =
        expire ? (expiry_tick(nasUs) - 1u) : timing.retryTicks;
    check_data_wait(channel, handle, nasUs, waitTicks);
    if (expire) {
        ticks(1u);
        check_expired_sf(channel, handle, id, copies + 1u);
        /* Bypass submit() to keep the Com cursor intact on rejection. */
        TEST_ASSERT_EQUAL(E_NOT_OK, PduR_ComTransmit(id, retry));
        check_expired_sf(channel, handle, id, copies + 1u);
        if (timing.mode == SF_LATE_FAIL) {
            CanTp_TxConfirmation(handle, E_NOT_OK);
            TEST_ASSERT_EQUAL(CANTP_FRAME_FREE, CanTp_Runtime.Frames[handle]);
        }
    }
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    check_data_frame(&frame, fd, stage, 0x80u);
    if (expire) {
        /* Only the late result releases the handle. Reuse it on this tick. */
        TEST_ASSERT_EQUAL(CANTP_FRAME_FREE, CanTp_Runtime.Frames[handle]);
        TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
        TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.Copies);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
        TEST_ASSERT_EQUAL_size_t(3u, host_det_count());
        peer.TxMarker = 0x40u;
        submit(id, retry);
        TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
        TEST_ASSERT_EQUAL_UINT32(copies + 2u, peer.Copies);
        check_data_wait(channel, handle, nasUs, 0u);
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        check_data_frame(&frame, fd, stage, 0x40u);
    }
    const uint32 results = expire ? 3u : 2u;
    TEST_ASSERT_FALSE(channel->Tx.Active);
    TEST_ASSERT_EQUAL_UINT32(0u, channel->Tx.RemainingUs);
    TEST_ASSERT_EQUAL(CANTP_FRAME_FREE, CanTp_Runtime.Frames[handle]);
    TEST_ASSERT_EQUAL_UINT32(results, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT16(id, peer.TxId);
    TEST_ASSERT_EQUAL(E_OK, peer.TxResult);
    ticks(6u);
    TEST_ASSERT_EQUAL_UINT32(results, peer.Confirmations);
    TEST_ASSERT_EQUAL_UINT32(copies + (expire ? 2u : 1u), peer.Copies);
    TEST_ASSERT_EQUAL_size_t(expire ? 3u : 1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.Reports);
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* ADR-72. Keep the functional SF checks separate from physical transfers. */
static void test_data_confirmation(void)
{
    static const Std_ReturnType failures[2] = { E_NOT_OK, 0xFFu };
    uint8 address[5] = { 0u, 0u, 0u, 0u, 0x56u };
    tearDown();
    for (uint32 i = 0u; i < 2u; ++i) {
        const boolean fd = i != 0u;
        const PduInfoType request = { .SduLength = fd ? 8u : 7u,
                                      .MetaDataPtr = fd ? address : NULL_PTR };
        for (size_t j = 0u; j < 2u; ++j) {
            for (uint32 delayTicks = 0u; delayTicks <= 1u; ++delayTicks) {
                const ConfirmationTiming timing = { default_nas, delayTicks,
                                                    delayTicks, SF_ON_TIME };
                setUp();
                submit(fd ? 3u : 2u, &request);
                fail_data_frame(fd, &request, failures[j], 0u, timing);
                tearDown();
            }
        }
    }
    setUp();
}

/**
 * @brief Fail the FF, first CF or final CF while N_As is live.
 * @param[in] fd TRUE for Mixed 29, FALSE for Classical CAN.
 * @param[in] result Lower failure byte, 1 to 255.
 * @param[in] stage Frame number, 1 for FF, 2 for CF1 or 3 for CF2.
 * @param[in] timing Route budgets and delays for the two confirmations.
 * @note Only E_NOT_OK is normative. Other bytes check host robustness.
 * @see SWS_CanTp_00355, ECUC_CanTp_00286
 */
static void fail_segment(boolean fd, Std_ReturnType result, uint32 stage,
                         ConfirmationTiming timing)
{
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
    uint8 tuple[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
#else
    uint8 tuple[5] = { 0u, 0x12u, 0u, 0x34u, 0x56u };
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    const PduInfoType request = { .SduLength = fd ? 124u : 14u,
                                  .MetaDataPtr = fd ? tuple : NULL_PTR };
    const PduInfoType retry = { .SduLength = fd ? 8u : 7u,
                                .MetaDataPtr = request.MetaDataPtr };
    setUp();
    configure_transport(1000u, 1u, 0u, TRUE, FALSE, 3000u, timing.nas);
    submit(fd ? 3u : 2u, &request);
    if (stage > 1u) {
        Aosar_HostCanFrameType frame;
        TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
        check_data_frame(&frame, fd, 1u, 0u);
        if (fd) {
            uint8 fc[4] = { 0x56u, 0x30u, 0u, 1u };
            receive(FD_ID | 0x1234u, fc, sizeof(fc));
        } else {
            flow(0x30u, 0u, 1u);
        }
        if (stage == 3u) {
            TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
            check_data_frame(&frame, fd, 2u, 0u);
            ticks(1u); /* STmin before the single remaining byte. */
        }
    }
    fail_data_frame(fd, &retry, result, stage, timing);
    tearDown();
}

/**
 * @brief Exercise both buses at each live FF, CF1 and CF2 failure tick.
 * @param[in] nas Route budgets of 2000 or 2001 microseconds.
 * @param[in] result Lower failure byte, 1 to 255.
 * @param[in] mode Immediate, all live ticks, or one of two late results.
 * @return Number of segmented transfers tested across both buses.
 * @see SWS_CanTp_00355, ECUC_CanTp_00263, ECUC_CanTp_00286
 */
static uint32 check_segment_delays(TimerPair nas, Std_ReturnType result,
                                   RetryMode mode)
{
    uint32 cases = 0u;
    for (uint32 bus = 0u; bus < 2u; ++bus) {
        const boolean fd = bus != 0u;
        const uint32 liveTicks = expiry_tick(fd ? nas.fdUs : nas.classicUs);
        const uint32 retryCount = (mode == SF_ON_TIME) ? liveTicks : 1u;
        for (uint32 stage = 1u; stage <= 3u; ++stage) {
            for (uint32 failTicks = 0u; failTicks < liveTicks; ++failTicks) {
                for (uint32 retryTicks = 0u; retryTicks < retryCount;
                     ++retryTicks) {
                    const ConfirmationTiming timing = { nas, failTicks,
                                                        retryTicks, mode };
                    fail_segment(fd, result, stage, timing);
                    ++cases;
                }
            }
        }
    }
    return cases;
}

static void test_segment_confirmation(void)
{
    uint32 cases = 0u;
    tearDown();
    for (uint32 status = 1u; status <= 255u; ++status) {
        cases += check_segment_delays(default_nas, (Std_ReturnType)status,
                                      SF_IMMEDIATE);
    }
    TEST_ASSERT_EQUAL_UINT32(3060u, cases);
    setUp();
}

static void test_route_confirmation(void)
{
    /* ADR-76. Each swap gives 2 x 2 and 3 x 3 independent confirmation
     * delays per stage. Only the 2001 us route is live on tick two. */
    static const TimerPair budgets[] = { { 2000u, 2001u }, { 2001u, 2000u } };
    uint32 cases = 0u;
    uint32 expired = 0u;
    tearDown();
    for (size_t i = 0u; i < sizeof(budgets) / sizeof(budgets[0]); ++i) {
        cases += check_segment_delays(budgets[i], E_NOT_OK, SF_ON_TIME);
        expired += check_segment_delays(budgets[i], E_NOT_OK, SF_LATE_OK);
        expired += check_segment_delays(budgets[i], E_NOT_OK, SF_LATE_FAIL);
    }
    TEST_ASSERT_EQUAL_UINT32(78u, cases);
    TEST_ASSERT_EQUAL_UINT32(60u, expired);
    setUp();
}

static void test_failure(void)
{
    const PduInfoType request = { .SduLength = 7u };
    peer.Supply = BUFREQ_E_NOT_OK;
    submit(2u, &request);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(0u, 0x49u, CANTP_E_COM);
    peer.Supply = BUFREQ_OK;
    submit(2u, &request);
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.TxResult);
    check_report(1u, 0x40u, CANTP_E_COM);
    CanTp_TxConfirmation(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.Confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(3u));
    check_report(2u, 0x4Cu, CANTP_E_OPER_NOT_SUPPORTED);
    /* Bus-off already stopped the controller. Restore the fixture. */
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
}

#if (CANTP_DEV_ERROR_DETECT) == STD_ON
/* The subprocess must stop on the requested service and error pair. */
static void trigger_error(const char *mode)
{
    static const Det_HookType hooks[1] = { &host_det_print };
    static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    const PduInfoType request = { .SduLength = 1u };
    Det_Init(&config);
    Det_Start();
    if (strncmp(mode, "off_", 4u) == 0) {
        cantp_probe_service(&mode[4], 3u, 1u);
        return;
    }
    CanTp_Init(&CanTp_Config);
    if (strncmp(mode, "id_", 3u) == 0) {
        cantp_probe_service(&mode[3], 0u, 2u);
    } else if (strcmp(mode, "tx_null") == 0) {
        /* Classical Tx N-SDU 3 and Rx frame 1 need no address metadata.
         * @see SWS_CanTp_00321, SWS_CanTp_00322 */
        (void)CanTp_Transmit(3u, NULL_PTR);
    } else if (strcmp(mode, "rx_null") == 0) {
        CanTp_RxIndication(1u, NULL_PTR);
    } else if (strcmp(mode, "rx_address") == 0) {
        missing_address();
    } else if (strcmp(mode, "metadata") == 0) {
        (void)CanTp_Transmit(1u, &request);
    } else {
        /* Unknown modes must fail without a matching Det report. */
    }
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

int main(int argc, char **argv)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (argc == 2) {
        trigger_error(argv[1]);
        return 1;
    }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    Det_Init(&host_det_config);
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    UNITY_BEGIN();
    /* A failed assertion inside Det would bypass its recursion guard
     * cleanup. Isolate each synchronous expiry probe from the rest. */
    if (argc == 3) {
        if (strcmp(argv[1], "expiry") != 0) {
            return 1;
        }
        if (strcmp(argv[2], "cts") == 0) {
            RUN_TEST(test_late_cts_confirmation);
        } else if (strcmp(argv[2], "cf") == 0) {
            RUN_TEST(test_late_cf);
        } else if (strcmp(argv[2], "joint") == 0) {
            RUN_TEST(test_joint_expiry);
        } else if (strcmp(argv[2], "restart") == 0) {
            RUN_TEST(test_restart_at_expiry);
        } else if (strcmp(argv[2], "overflow") == 0) {
            RUN_TEST(test_inline_overflow);
        } else {
            return 1;
        }
        return UNITY_END();
    }
    RUN_TEST(test_paths);
    RUN_TEST(test_route_bounds);
    RUN_TEST(test_peer_mask);
    RUN_TEST(test_data_confirmation);
    RUN_TEST(test_segment_confirmation);
    RUN_TEST(test_route_confirmation);
    RUN_TEST(test_failure);
    RUN_TEST(test_idle_cancellation);
    RUN_TEST(test_classic);
    RUN_TEST(test_functional_classic);
    RUN_TEST(test_silent_shutdown);
    RUN_TEST(test_tx_blocks);
    RUN_TEST(test_tx_lengths);
    RUN_TEST(test_tx_separation);
    RUN_TEST(test_peer_wait);
    RUN_TEST(test_flow_status);
    RUN_TEST(test_short_flow);
    RUN_TEST(test_flow_timeout);
    RUN_TEST(test_tx_lower_failure);
    RUN_TEST(test_tx_busy);
    RUN_TEST(test_tx_zero_gap);
    RUN_TEST(test_classic_cf_budget);
    RUN_TEST(test_fd_cf_budget);
    RUN_TEST(test_fractional_cf);
    RUN_TEST(test_cf_shared_budget);
    RUN_TEST(test_tx_expiry);
    RUN_TEST(test_cancel_at_nas);
    RUN_TEST(test_cancel_at_nbs);
    RUN_TEST(test_cancel_at_ncs);
    RUN_TEST(test_cancel_at_gap_expiry);
    RUN_TEST(test_cancel_before_expiry);
    RUN_TEST(test_cancel_on_classic_copy);
    RUN_TEST(test_cancel_on_fd_copy);
    RUN_TEST(test_resubmit_on_classic_copy);
    RUN_TEST(test_resubmit_on_fd_copy);
    RUN_TEST(test_tx_shared);
    RUN_TEST(test_tx_address);

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    RUN_TEST(test_parameter_recovery);
    RUN_TEST(test_parameter_restart);
    RUN_TEST(test_parameter_block);
    RUN_TEST(test_parameter_addresses);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    RUN_TEST(test_classic_blocks);
    RUN_TEST(test_fixed_restart);
    RUN_TEST(test_rx_padding);
    RUN_TEST(test_unexpected_short_sf);
    RUN_TEST(test_short_final_wrong_sn);
    RUN_TEST(test_shared_rx_events);
    RUN_TEST(test_shared_fd_errors);
    RUN_TEST(test_classic_owner);
    RUN_TEST(test_fd_owner);
    RUN_TEST(test_classic_arrivals);
    RUN_TEST(test_fd_arrivals);
    RUN_TEST(test_mixed_blocks);
    RUN_TEST(test_wait);
    RUN_TEST(test_wait_limit);
    RUN_TEST(test_wait_max);
    RUN_TEST(test_fd_wait_max);
    RUN_TEST(test_wait_window);
    RUN_TEST(test_fd_wait_window);
    RUN_TEST(test_timer_at_upper_entry);
    RUN_TEST(test_wait_failure);
    RUN_TEST(test_wait_cancel);
    RUN_TEST(test_fd_inline_wait);
    RUN_TEST(test_fd_reorder);
    RUN_TEST(test_fc_deadlines);
    RUN_TEST(test_fractional_fc);
    RUN_TEST(test_overflow_restart);
    RUN_TEST(test_fd_overflow_restart);
    RUN_TEST(test_rx_deadlines);
    RUN_TEST(test_wrong_cf);
    RUN_TEST(test_sequence_wrap);
    RUN_TEST(test_timeout_selection);
    RUN_TEST(test_overlapping_ncr);
    RUN_TEST(test_interleaved_reception);
    RUN_TEST(test_live_budgets);
    RUN_TEST(test_repeated_final_cf);
    RUN_TEST(test_reuse_on_timeout);
#if defined(TEST_SEV_ALL)
    RUN_TEST(test_event_bindings);
#endif /* TEST_SEV_ALL */
    RUN_TEST(test_shared_slot);
    RUN_TEST(test_shared_cts_deadline);
    RUN_TEST(test_shared_wait_deadline);
    RUN_TEST(test_fd_shared_cts_deadline);
    RUN_TEST(test_fd_shared_wait_deadline);
    RUN_TEST(test_cancel_at_wait);
    RUN_TEST(test_shared_capacity);
    RUN_TEST(test_duplicate_at_boundary);
    RUN_TEST(test_overflow_lifetime);
    RUN_TEST(test_queued_overflow);
    RUN_TEST(test_fd_queued_overflow);
    RUN_TEST(test_overflow_pair);
    RUN_TEST(test_fd_overflow_pair);
    RUN_TEST(test_blocked_overflow_pair);
    RUN_TEST(test_fd_blocked_overflow_pair);
    RUN_TEST(test_overflow_capacity);
    RUN_TEST(test_overflow_isolation);
    RUN_TEST(test_first_without_fc);
    RUN_TEST(test_overflow_handles);
    RUN_TEST(test_overflow_at_release);
    RUN_TEST(test_fd_overflow_at_release);
    RUN_TEST(test_overflow_before_cts);
    RUN_TEST(test_overflow_channel_order);
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF
    RUN_TEST(test_overflow_release_order);
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF */
    RUN_TEST(test_fd_release_before_cts);
    RUN_TEST(test_overflow_slot_expiry);
    RUN_TEST(test_prefixes);
    RUN_TEST(test_ff_refusal);
    RUN_TEST(test_rx_failures);
    RUN_TEST(test_fd);
    RUN_TEST(test_rejection);
    RUN_TEST(test_deadlines);
    RUN_TEST(test_callback_tick);
    RUN_TEST(test_inline_and_busy);
    return UNITY_END();
}
