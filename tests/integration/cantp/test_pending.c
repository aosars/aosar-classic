/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_pending.c
 * @brief Control frame ownership and callbacks around pending CanTp sends.
 */
#include "CanTp.h"
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#include "SchM_CanTp.h"
#include "Std_Types.h"
#include "host_det.h"
#include "unity.h"

#if defined(TEST_SEV_ALL)
#include "CanTp_Internal.h"
#include "IdsM.h"
#endif /* TEST_SEV_ALL */

#include <stddef.h>
#include <string.h>

/* Sparse request IDs deliberately differ from callback rows 0..4.
 * Row five exists only for the over-capacity initialization probe. */
enum
{
    FIRST = 61,
    SECOND = 49,
    THIRD = 33,
    FOURTH = 17,
    OTHER = 5
};
static const PduIdType ids[5] = { FIRST, SECOND, THIRD, FOURTH, OTHER };
static CanTp_FrameType incoming[6];
/* By default both Rx channels reply on frame zero. Frame four also
 * carries OTHER's FC on channel one, distinguished by its PCI. */
static const CanTp_RxNSduType rx[2] = {
    { .Link = { .Length = 12u, .DataFrame = 5u, .FcSlot = 1u },
      .NarUs = 3000u,
      .NbrUs = 6000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u },
    { .Link = { .Id = 1u,
                .CallbackId = 1u,
                .Channel = 1u,
                .Length = 12u,
                .DataFrame = 4u,
                .FcSlot = 1u },
      .NarUs = 3000u,
      .NbrUs = 6000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u }
};

/* Each serial case selects the frame format before Init. No ECU table
 * changes while the transport is running. */
static CanTp_FrameType frames[2];
static CanTp_TxNSduType tx[5];
static CanTp_TxNSduType extra[6];
const CanTp_ConfigType CanTp_Config = { .PeriodUs = 1000u,
                                        .ChannelCount = 2u,
                                        .FlexibleDataRate = TRUE,
                                        .GenericConnections = TRUE,
                                        .DynId = TRUE,
                                        .PaddingByte = 0xA5u,
                                        .RxFrames = CANTP_TABLE(incoming),
                                        .TxFrames = CANTP_TABLE(frames),
                                        .Rx = CANTP_TABLE(rx),
                                        .Tx = CANTP_TABLE(tx) };

/* Reset before every Init. The test task drives both peers synchronously. */
static struct
{
    uint32 remaining[5]; /**< Upper bytes still available per callback row. */
    uint32 copies[5];  /**< Segment requests per callback ID, including BUSY. */
    uint32 results[5]; /**< Terminal confirmations per callback ID. */
    Std_ReturnType last[5]; /**< Valid after the first confirmation. */
    uint32 writes;          /**< Lower attempts including FC and refusals. */
    PduIdType write_id;     /**< LSduR handle of the last attempt. */
    uint8 data[64];         /**< Last attempt, valid through size bytes. */
    uint32 size;            /**< Last wire length in bytes. */
    uint8 can_id[4];        /**< Last CAN_ID_32 item in host byte order. */
    BufReq_ReturnType copy_result; /**< Upper copy result for row one. */
    boolean refuse;       /**< Reject just the next lower submission. */
    boolean nested_rx;    /**< Offer one FF before confirming a local FC. */
    uint8 overflow_bs[5]; /**< Shared FC owners in submission order. */
    uint32 overflows;     /**< Recorded OVFLW attempts during forced refusal. */
    boolean reject_rx;    /**< Refuse both Rx rows until the next peer reset. */
    PduIdType offer_id;   /**< PduR destination of the latest Rx offer. */
    uint32 offers;        /**< StartOfReception calls including refusals. */
    uint32 rx_copies;     /**< Nonempty CopyRxData calls since reset. */
    uint8 rx_data[6];     /**< Payload of the most recent nonempty copy. */
    uint32 offer_bytes;   /**< Expected payload length at the next offer. */
    uint32 copy_bytes;    /**< Expected payload in a nonempty Rx copy. */
    boolean hold_block;   /**< Withhold CF space after the FF until cleared. */
    boolean queue_on_copy; /**< Submit SECOND during FIRST's first copy. */
    boolean inject;        /**< Queue a third row during the first result. */
    boolean cancel;        /**< Cancel B from the selected callback. */
    boolean
        check_promotion; /**< Check the promotion order only during SEV-20. */
    uint32 events;       /**< IdsM reports since last FC check or peer reset. */
    uint16 event_id;     /**< Last local ID, valid when events is nonzero. */
    boolean cancel_other; /**< Cancel channel one while confirming slot zero. */
    boolean cancel_rx;    /**< Cancel THIRD then Rx from SECOND's result. */
    boolean rx_timeout;   /**< Expect one Rx failure before timeout reports. */
    uint32 polls;         /**< Zero-length Rx capacity queries since reset. */
    boolean synchronous;  /**< Confirm within LSduR before return. */
    boolean submitting; /**< Detect recursive submissions from confirmation. */
    uint32 received;    /**< Completed Rx SDUs on the shared channel. */
} peer;

static void configure(void)
{
    peer.offer_bytes = 12u;
    peer.copy_bytes = 6u;
    const CanTp_FrameType classic = { 0u, 0x321u, 8u, FALSE };
    const CanTp_FrameType fd = { 1u, 0x40000322u, 64u, FALSE };
    for (uint16 i = 0u; i < 6u; ++i) {
        const CanTp_FrameType flow = { i, 0x410u + i, 8u, FALSE };
        incoming[i] = flow;
    }
    frames[0] = classic;
    frames[1] = fd;
    for (uint32 i = 0u; i < 5u; ++i) {
        const CanTp_TxNSduType row = { .Link = { .Id = ids[i],
                                                 .CallbackId = (PduIdType)i,
                                                 .Length = 4096u,
                                                 .FcSlot = i + 1u },
                                       .Tc = TRUE,
                                       .NasUs = 2000u,
                                       .NbsUs = 6000u,
                                       .NcsUs = 3000u,
                                       .PeerNcrUs = 7000u };
        tx[i] = row;
    }
    tx[4].Link.Channel = 1u;
    /* Six senders cannot own five callbacks. Rejection alone does not
     * distinguish the row limit from the duplicate callback check. */
    for (uint32 i = 0u; i < CanTp_Config.Tx.Count; ++i) {
        extra[i] = tx[i];
    }
    extra[5] = tx[0];
    extra[5].Link.Id = 71u;
    extra[5].Link.CallbackId = 0u;
    extra[5].Link.FcSlot = 0u;
    extra[5].Link.Length = 7u;
}

static void reset_peer(void)
{
    host_det_clear();
    (void)memset(&peer, 0, sizeof(peer));
    configure();
}

void setUp(void)
{
    reset_peer();
}

void tearDown(void)
{
    CanTp_Shutdown();
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static Std_ReturnType request(PduIdType id, uint32 length_bytes, uint8 *address)
{
    const PduInfoType info = { .MetaDataPtr = address,
                               .SduLength = length_bytes };
    /* The upper peer must publish the length before inline copies.
     * Rejected duplicates leave the accepted stream unchanged. */
    uint32 row = 0u;
    while ((row < 5u) && (ids[row] != id)) {
        ++row;
    }
    if (row == 5u) {
        return E_NOT_OK;
    }
    const uint32 saved = peer.remaining[row];
    peer.remaining[row] = length_bytes;
    const Std_ReturnType status = CanTp_Transmit(id, &info);
    if (status != E_OK) {
        peer.remaining[row] = saved;
    }
    return status;
}

static void send_one(PduIdType id)
{
    TEST_ASSERT_EQUAL(E_OK, request(id, 1u, NULL_PTR));
}

static void result(uint32 index, Std_ReturnType expected)
{
    TEST_ASSERT_EQUAL_UINT32(1u, peer.results[index]);
    TEST_ASSERT_EQUAL(expected, peer.last[index]);
}

static void report(uint32 index, uint8 service, uint8 error)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANTP_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(service, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(error, event->error_id);
}

#if defined(TEST_SEV_ALL)
/* SEV-20. Cancellation alone also succeeds for a queued B. Inspect
 * ownership before the hook can change it or notify the upper layer.
 * @see SWS_CanTp_00379, SWS_CanTp_00386 */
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
    ++peer.events;
    peer.event_id = securityEventId;
    /* Each short FC trial starts one FF. All Det reports, including
     * the extra overflow diagnostic, precede IdsM and then PduR. */
    const boolean overflow = securityEventId == IdsMConf_IdsMEvent_Overflow;
    if (overflow && peer.reject_rx) {
        /* ADR-26. Each looped-back refusal adds one Tx and two Rx
         * diagnostics before IdsM and the matching upper confirmation. */
        TEST_ASSERT_EQUAL_UINT32(3u * peer.events, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(peer.events - 1u,
                                 peer.results[0] + peer.results[4]);
    } else if (overflow || (securityEventId == IdsMConf_IdsMEvent_Status)) {
        TEST_ASSERT_EQUAL_UINT32(overflow ? 3u : 2u, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(peer.results[0] + 1u, peer.writes);
    } else {
        /* Other events are checked by the requesting scenario. */
    }
    if (peer.check_promotion) {
        TEST_ASSERT_EQUAL_UINT32(1u, peer.events);
        TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Bs, securityEventId);
        TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
        TEST_ASSERT_TRUE(CanTp_Runtime.Channels[0].Tx.Active);
        TEST_ASSERT_EQUAL_PTR(&tx[1], CanTp_Runtime.Channels[0].Sender.Sdu);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
        if (peer.cancel) {
            TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(SECOND));
            result(1u, E_NOT_OK);
        }
        TEST_ASSERT_EQUAL_UINT32(0u, peer.results[0]);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
        TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    }
}
#endif /* TEST_SEV_ALL */

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *remaining)
{
    TEST_ASSERT_TRUE(id < 5u);
    TEST_ASSERT_NULL(retry);
    if (peer.check_promotion && (id != 0u)) {
        /* No successor can pull bytes inside its predecessor's submit. */
        TEST_ASSERT_FALSE(peer.submitting);
        result(0u, E_NOT_OK);
        if (id == 2u) {
            result(1u, peer.cancel ? E_NOT_OK : E_OK);
        }
    }
    ++peer.copies[id];
    if (peer.queue_on_copy) {
        peer.queue_on_copy = FALSE;
        TEST_ASSERT_EQUAL_UINT16(0u, id);
        send_one(SECOND);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    }
    if ((id == 1u) && (peer.copy_result != BUFREQ_OK)) {
        return peer.copy_result;
    }
    (void)memset(info->SduDataPtr, (int)id, info->SduLength);
    TEST_ASSERT_TRUE(info->SduLength <= peer.remaining[id]);
    peer.remaining[id] -= info->SduLength;
    *remaining = peer.remaining[id];
    return BUFREQ_OK;
}

/* Offer the same 12-byte SDU with an eight-byte Classical FF or a
 * twelve-byte FD FF. Both require a reverse FC. */
static void receive_quota_ff(PduIdType id)
{
    uint8 ff[12] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u };
    TEST_ASSERT_TRUE((id == 4u) || (id == 5u));
    const uint32 size = (incoming[id].Length == 8u) ? 8u : 12u;
    const PduInfoType frame = { .SduDataPtr = ff, .SduLength = size };
    CanTp_RxIndication(id, &frame);
}

Std_ReturnType LSduR_CanTpTransmit(PduIdType id, const PduInfoType *info)
{
    TEST_ASSERT_FALSE(peer.submitting);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    if (peer.check_promotion) {
        TEST_ASSERT_EQUAL_UINT16(frames[tx[0].Link.DataFrame].LSduRId, id);
    }
    TEST_ASSERT_TRUE(info->SduLength <= sizeof(peer.data));
    if (peer.check_promotion && (peer.writes != 0u)) {
        /* The peer fills each SF with its callback row number. */
        TEST_ASSERT_EQUAL_UINT32(tx[0].Link.Padding ? 8u : 2u, info->SduLength);
        TEST_ASSERT_EQUAL_UINT8(1u, info->SduDataPtr[0]);
        const boolean second = (peer.writes == 1u) && !peer.cancel;
        TEST_ASSERT_EQUAL_UINT8(second ? 1u : 2u, info->SduDataPtr[1]);
    }
    ++peer.writes;
    peer.write_id = id;
    peer.size = info->SduLength;
    (void)memcpy(peer.data, info->SduDataPtr, peer.size);
    if (peer.reject_rx && (peer.data[0] == 0x32u)) {
        TEST_ASSERT_TRUE(peer.size >= 3u);
        TEST_ASSERT_TRUE(peer.overflows < sizeof(peer.overflow_bs));
        peer.overflow_bs[peer.overflows] = peer.data[1];
        ++peer.overflows;
    }
    /* LSduR routes a lower handle back to the CanTp confirmation slot. */
    const PduIdType slot = (id == frames[0].LSduRId) ? 0u : 1u;
    TEST_ASSERT_EQUAL_UINT16(id, frames[slot].LSduRId);
    if (frames[slot].CanId32) {
        TEST_ASSERT_NOT_NULL(info->MetaDataPtr);
        (void)memcpy(peer.can_id, info->MetaDataPtr, sizeof(peer.can_id));
    } else {
        TEST_ASSERT_NULL(info->MetaDataPtr);
    }
    if (peer.refuse) {
        peer.refuse = FALSE;
        return E_NOT_OK;
    }
    if (peer.synchronous) {
        peer.submitting = TRUE;
        if (peer.nested_rx) {
            peer.nested_rx = FALSE;
            receive_quota_ff(4u);
        }
        CanTp_TxConfirmation(slot, E_OK);
        peer.submitting = FALSE;
    }
    return E_OK;
}

/* PTX-17. Inspect THIRD before returning from either the data or failed
 * FC notification. Slot zero still belongs to the outer confirmation.
 * @see SWS_CanTp_00215, SWS_CanTp_00248 */
static void cancel_other_sender(void)
{
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(OTHER));
    if (tx[2].Link.DataFrame == 0u) {
        TEST_ASSERT_EQUAL_UINT32(0u, peer.results[2]);
    } else {
        result(2u, E_OK);
    }
}

void PduR_CanTpTxConfirmation(PduIdType id, Std_ReturnType status)
{
    TEST_ASSERT_TRUE(id < 5u);
    ++peer.results[id];
    peer.last[id] = status;
    if ((id == 1u) && peer.cancel_rx) {
        TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(THIRD));
        TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(0u));
        /* FOURTH owns the channel but cannot run inside this callback. */
        TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[3]);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.writes);
    }
    if ((id == 0u) && peer.cancel_other) {
        cancel_other_sender();
    }
    if ((id == 0u) && peer.inject) {
        send_one(THIRD);
        if (peer.cancel) {
            TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(SECOND));
        }
        TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    }
}

/* A real local FC holds frame zero while another connection is promoted. */
BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    TEST_ASSERT_EQUAL_UINT32(peer.offer_bytes, TpSduLength);
    ++peer.offers;
    peer.offer_id = id;
    if ((id == 1u) || peer.reject_rx) {
        return BUFREQ_E_OVFL;
    }
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    *bufferSizePtr = 12u;
    return BUFREQ_OK;
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *space)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    if (info->SduLength == 0u) {
        TEST_ASSERT_NULL(info->SduDataPtr);
        ++peer.polls;
    } else {
        TEST_ASSERT_EQUAL_UINT32(peer.copy_bytes, info->SduLength);
        TEST_ASSERT_NOT_NULL(info->SduDataPtr);
        TEST_ASSERT_TRUE(info->SduLength <= sizeof(peer.rx_data));
        (void)memcpy(peer.rx_data, info->SduDataPtr, info->SduLength);
        ++peer.rx_copies;
    }
    *space = peer.hold_block ? 0u : 6u;
    return BUFREQ_OK;
}

void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType status)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    if (peer.rx_timeout) {
        TEST_ASSERT_EQUAL(E_NOT_OK, status);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    } else if (peer.cancel_rx) {
        TEST_ASSERT_EQUAL(E_NOT_OK, status);
    } else if (peer.cancel_other) {
        TEST_ASSERT_EQUAL(E_NOT_OK, status);
        cancel_other_sender();
    } else {
        TEST_ASSERT_EQUAL(E_OK, status);
    }
    ++peer.received;
}

static void receive(PduIdType id, uint8 *bytes, uint32 size)
{
    const PduInfoType pdu = { .SduDataPtr = bytes, .SduLength = size };
    CanTp_RxIndication(id, &pdu);
}

/* PTX-04/11. Remove each possible position, then reuse the same links.
 * A one-byte payload identifies the actual callback row on the wire. */
static void test_fifo(void)
{
    CanTp_Init(&CanTp_Config);
    for (uint32 skip = 0u; skip < 4u; ++skip) {
        for (uint32 i = 0u; i < 4u; ++i) {
            send_one(ids[i]);
        }
        if (skip != 0u) {
            TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(ids[skip]));
        }
        for (uint32 i = 0u; i < 4u; ++i) {
            if ((skip == 0u) || (skip != i)) {
                TEST_ASSERT_EQUAL_UINT8(i, peer.data[1]);
                CanTp_TxConfirmation(0u, E_OK);
                CanTp_MainFunction();
                TEST_ASSERT_EQUAL(E_OK, peer.last[i]);
            } else {
                TEST_ASSERT_EQUAL(E_NOT_OK, peer.last[i]);
            }
            TEST_ASSERT_EQUAL_UINT32(skip + 1u, peer.results[i]);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(13u, peer.writes);
    send_one(FIRST);
    send_one(SECOND);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(SECOND));
    TEST_ASSERT_EQUAL_UINT32(5u, peer.results[1]);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.last[1]);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(SECOND));
    report(0u, 0x4Au, CANTP_E_OPER_NOT_SUPPORTED);
    CanTp_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(14u, peer.writes);
}

/* PTX-06/07/12. Each invalid attempt must leave the same sole pending
 * request in place, including a duplicate with a different target. */
static void test_rejections(void)
{
    tx[0].Link.Format = CANTP_EXTENDED;
    tx[0].Link.NSa.Present = TRUE;
    tx[0].Link.NTa.Present = TRUE;
    tx[0].Link.Generic = TRUE;
    tx[1].Link = tx[0].Link;
    tx[1].Link.Id = SECOND;
    tx[1].Link.CallbackId = 1u;
    tx[1].Link.FcSlot = 2u;
    tx[1].Tc = FALSE;
    tx[2].Link.Functional = TRUE;
    tx[2].Link.FcSlot = 0u;
    tx[2].Link.Length = 7u;
    tx[3].Link.Format = CANTP_EXTENDED;
    tx[3].Link.NSa.Present = TRUE;
    tx[3].Link.NTa.Present = TRUE;
    tx[3].Link.Generic = TRUE;
    CanTp_Init(&CanTp_Config);
    uint8 target[] = { 17u, 0u };
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 1u, target));
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, 1u, target));
    target[0] = 29u;
    TEST_ASSERT_EQUAL(E_NOT_OK, request(FIRST, 1u, target));
    TEST_ASSERT_EQUAL(E_NOT_OK, request(SECOND, 1u, target));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(SECOND));
    TEST_ASSERT_EQUAL(E_NOT_OK, request(THIRD, 0u, NULL_PTR));
    TEST_ASSERT_EQUAL(E_NOT_OK, request(THIRD, 8u, NULL_PTR));
    report(0u, 0x49u, CANTP_E_INVALID_TATYPE);
    TEST_ASSERT_EQUAL(E_NOT_OK, request(FOURTH, 4097u, target));
    target[1] = 1u;
    TEST_ASSERT_EQUAL(E_NOT_OK, request(FOURTH, 1u, target));
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL(E_NOT_OK, request(FOURTH, 1u, NULL_PTR));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(17u, peer.data[0]);
    CanTp_TxConfirmation(0u, E_OK);
    result(0u, E_OK);
    result(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
}

/* Only channel zero receives data in these cases. Reuse frame four
 * for OTHER's FD flow control without a second Classical CAN binding. */
static void init_fd_other(void)
{
    static CanTp_ConfigType cfg;
    cfg = CanTp_Config;
    cfg.Rx.Count = 1u;
    tx[4].Link.DataFrame = 1u;
    incoming[4].CanId |= AOSAR_CAN_FD_FLAG;
    CanTp_Init(&cfg);
}

/* PTX-03/05/15/16. A waits for CTS while the local receiver starts an
 * independent transfer. Its FC keeps the promoted B from copying. */
static void test_shared_budget(void)
{
    init_fd_other();
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 8u, NULL_PTR));
    CanTp_TxConfirmation(0u, E_OK);
    send_one(SECOND);
    send_one(THIRD);
    uint8 wait[] = { 0x31u, 0u, 0u };
    receive(0u, wait, sizeof(wait));
    send_one(OTHER);
    CanTp_TxConfirmation(1u, E_OK);
    result(4u, E_OK);
    for (uint8 i = 0u; i < 4u; ++i) {
        CanTp_MainFunction();
    }
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    uint8 ff[8] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
    receive(5u, ff, sizeof(ff));
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(FIRST));
    result(0u, E_NOT_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    CanTp_TxConfirmation(0u, E_OK);
    uint8 cf[] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    peer.copy_result = BUFREQ_E_BUSY;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    peer.copy_result = BUFREQ_OK;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[1]);
    result(1u, E_NOT_OK);
    report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT8(2u, peer.data[1]);
    CanTp_TxConfirmation(0u, E_OK);
    result(2u, E_OK);
}

/* PTX-15/16. N_As releases the connection, but its outstanding frame
 * still blocks a fresh owner on either channel until late confirmation. */
static void test_late_frame(void)
{
    CanTp_Init(&CanTp_Config);
    send_one(FIRST);
    send_one(SECOND);
    TEST_ASSERT_EQUAL(E_NOT_OK, request(OTHER, 1u, NULL_PTR));
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[0]);
    CanTp_MainFunction();
    result(0u, E_NOT_OK);
    report(0u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    CanTp_TxConfirmation(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[1]);
    CanTp_TxConfirmation(0u, E_OK);
    result(1u, E_OK);
    send_one(OTHER);
    CanTp_TxConfirmation(0u, E_OK);
    result(4u, E_OK);
}

static void check_bs_event(void)
{
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(1u, peer.events);
    TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Bs, peer.event_id);
#else
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
#endif /* TEST_SEV_ALL */
}

/* PTX-13/15. The N_Bs expiry dispatches exactly one successor, even
 * when its first LSduR call is rejected and the third confirms inline. */
static void test_flow_expiry(void)
{
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 8u, NULL_PTR));
    send_one(SECOND);
    send_one(THIRD);
    CanTp_TxConfirmation(0u, E_OK);
    for (uint8 i = 0u; i < 5u; ++i) {
        CanTp_MainFunction();
    }
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    peer.refuse = TRUE;
    peer.synchronous = TRUE;
    CanTp_MainFunction();
    report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_TX_COM);
    report(2u, 0x06u, CANTP_E_COM);
    check_bs_event();
    result(0u, E_NOT_OK);
    result(1u, E_NOT_OK);
    result(2u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
}

/* The frame stack uses Mixed 29 on FD. This peer also offers a
 * Normal FD link with padding and a full-length reverse frame. */
static void use_normal_fd(void)
{
    for (uint32 i = 0u; i < 3u; ++i) {
        tx[i].Link.DataFrame = 1u;
        tx[i].Link.Padding = TRUE;
        incoming[i].CanId |= AOSAR_CAN_FD_FLAG;
        incoming[i].Length = 64u;
    }
}

/* The prefixed FF carries five of eight bytes or 61 of 63 on FD.
 * CopyTxData fills each remaining byte with its callback row. */
static void check_shared_cf(boolean fd, uint8 prefix, uint8 row)
{
    const uint8 expected[5] = { prefix, 0x21u, row, row, row };
    const uint32 size = fd ? 4u : 5u;
    TEST_ASSERT_EQUAL_UINT32(size, peer.size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, peer.data, size);
}

/* ADR-24/26. Both senders share data and FC handles. */
static void share_senders(void)
{
    tx[0].Link.Format = CANTP_EXTENDED;
    tx[0].Link.NSa = (CanTp_AddressType){ 0u, TRUE };
    tx[0].Link.NTa = (CanTp_AddressType){ 1u, TRUE };
    tx[4].Link.DataFrame = tx[0].Link.DataFrame;
    tx[4].Link.FcSlot = tx[0].Link.FcSlot;
    tx[4].Link.Format = CANTP_MIXED;
    tx[4].Link.NAe = (CanTp_AddressType){ 255u, TRUE };
}

/* ADR-24. A grant for Mixed must pass the earlier Extended row. Only
 * the Extended source may grant its CF, never the target on the data frame.
 * @see SWS_CanTp_00094, SWS_CanTp_00283, SWS_CanTp_00328 */
static void check_shared_grants(boolean fd)
{
    if (fd) {
        use_normal_fd();
        tx[0].Link.Padding = FALSE;
    }
    const PduIdType slot = fd ? 1u : 0u;
    const uint32 length = fd ? 63u : 8u;
    share_senders();
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, length, NULL_PTR));
    CanTp_TxConfirmation(slot, E_OK);
    TEST_ASSERT_EQUAL(E_OK, request(OTHER, length, NULL_PTR));
    CanTp_TxConfirmation(slot, E_OK);
    uint8 grant[4] = { 1u, 0x30u, 0u, 0u };
    receive(0u, grant, sizeof(grant));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    grant[0] = 255u;
    receive(0u, grant, sizeof(grant));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    check_shared_cf(fd, 255u, 4u);
    CanTp_TxConfirmation(slot, E_OK);
    result(4u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[0]);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    grant[0] = 0u;
    receive(0u, grant, sizeof(grant));
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    check_shared_cf(fd, 1u, 0u);
    CanTp_TxConfirmation(slot, E_OK);
    result(0u, E_OK);
    result(4u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_shared_grants(void)
{
    check_shared_grants(FALSE);
    CanTp_Shutdown();
    reset_peer();
    check_shared_grants(TRUE);
}

/* PTX-20. Nest Transmit from CopyTxData, then CancelTransmit from the
 * first cancellation notice. The promoted SECOND must be cancellable
 * before copying. Only THIRD may transmit after the late confirmation.
 * @see SWS_CanTp_00212, SWS_CanTp_00246, SWS_CanTp_00386 */
static void check_nested_requests(boolean fd)
{
    if (fd) {
        use_normal_fd();
    }
    const PduIdType slot = fd ? 1u : 0u;
    CanTp_Init(&CanTp_Config);
    peer.queue_on_copy = TRUE;
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, fd ? 62u : 7u, NULL_PTR));
    TEST_ASSERT_FALSE(peer.queue_on_copy);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(fd ? 64u : 8u, peer.size);
    TEST_ASSERT_EQUAL_UINT8(fd ? 62u : 7u, peer.data[fd ? 1u : 0u]);
    TEST_ASSERT_EQUAL_UINT8(0u, peer.data[peer.size - 1u]);
    peer.inject = TRUE;
    peer.cancel = TRUE;
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(FIRST));
    result(0u, E_NOT_OK);
    result(1u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
    CanTp_TxConfirmation(slot, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[2]);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(2u, peer.data[1]);
    CanTp_TxConfirmation(slot, E_OK);
    result(0u, E_NOT_OK);
    result(1u, E_NOT_OK);
    result(2u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_nested_requests(void)
{
    check_nested_requests(FALSE);
    CanTp_Shutdown();
    reset_peer();
    check_nested_requests(TRUE);
}

/* PTX-19. Tc is off for this row. Neither cancellation nor a duplicate
 * may advance the stream or signal completion.
 * @see SWS_CanTp_00242, ECUC_CanTp_00282, SWS_CanTp_00206, SWS_CanTp_00287 */
static void reject_changes(uint32 row)
{
    const size_t reports = host_det_count();
    const uint32 copies = peer.copies[row];
    const uint32 writes = peer.writes;
    const uint32 remaining = peer.remaining[row];
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(ids[row]));
    TEST_ASSERT_EQUAL(E_NOT_OK, request(ids[row], 2u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(remaining, peer.remaining[row]);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies[row]);
    TEST_ASSERT_EQUAL_UINT32(writes, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[row]);
    TEST_ASSERT_EQUAL_size_t(reports, host_det_count());
}

static void init_disabled_cancel(boolean fd)
{
    if (fd) {
        use_normal_fd();
    }
    tx[0].Tc = FALSE;
    tx[1].Tc = FALSE;
    CanTp_Init(&CanTp_Config);
}

/* PTX-19. Keep FIRST queued behind SECOND through FF, N_Bs, two CFs
 * and a two-tick STmin. A third row still supports cancellation.
 * @see SWS_CanTp_00057, SWS_CanTp_00255, SWS_CanTp_00386 */
static void check_disabled_cancel(boolean fd)
{
    const PduIdType slot = fd ? 1u : 0u;
    init_disabled_cancel(fd);
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, fd ? 126u : 14u, NULL_PTR));
    TEST_ASSERT_EQUAL_HEX8(0x10u, peer.data[0]);
    send_one(FIRST);
    send_one(THIRD);
    reject_changes(1u);
    reject_changes(0u);
    /* A matching FC before FF confirmation cannot grant or abort Tx. */
    uint8 fc[8] = { 0x30u, 0u, 2u };
    for (uint8 pci = 0x30u; pci <= 0x32u; ++pci) {
        fc[0] = pci;
        receive(1u, fc, sizeof(fc));
    }
    CanTp_TxConfirmation(slot, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    reject_changes(1u);
    fc[0] = 0x30u;
    receive(1u, fc, sizeof(fc));
    TEST_ASSERT_EQUAL_HEX8(0x21u, peer.data[0]);
    reject_changes(1u);
    CanTp_TxConfirmation(slot, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    reject_changes(1u);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    TEST_ASSERT_EQUAL_HEX8(0x22u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.remaining[1]);
    reject_changes(1u);
    CanTp_TxConfirmation(slot, E_OK);
    result(1u, E_OK);
    /* FIRST is promoted, then owns an outstanding SF. */
    reject_changes(0u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[0]);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_HEX8(1u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT8(0u, peer.data[1]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[0]);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
    /* Keep THIRD pending until FIRST wins the slot to expose reordering. */
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(THIRD));
    result(2u, E_NOT_OK);
    reject_changes(0u);
    CanTp_TxConfirmation(slot, E_OK);
    CanTp_MainFunction();
    result(0u, E_OK);
    result(1u, E_OK);
    result(2u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_disabled_cancel(void)
{
    check_disabled_cancel(FALSE);
}

static void test_fd_disabled_cancel(void)
{
    check_disabled_cancel(TRUE);
}

/* PTX-16. SECOND holds the FC handle until tick three. Both channels
 * need it then, regardless of service order. The configured NbrUs
 * includes 3000 us for N_Ar. Keep the tables valid through tearDown.
 * @see SWS_CanTp_00386, SWS_CanTp_00248, SWS_CanTp_00280 */
static void start_promotion(boolean fd, boolean wait, PduIdType next_frame,
                            uint32 nbr_us, boolean rx_first, uint32 ncs_us)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType input[1];
    static CanTp_TxNSduType output[3];
    if (fd) {
        use_normal_fd();
    } else if (next_frame == 1u) {
        /* Only THIRD uses the independent FD handle and its reverse FC. */
        incoming[2].CanId |= AOSAR_CAN_FD_FLAG;
    } else {
        /* Both senders use the default Classical CAN handle. */
    }
    input[0] = rx[0];
    input[0].Link.Channel = rx_first ? 0u : 1u;
    input[0].Link.DataFrame = 0u;
    input[0].Link.FcSlot = fd ? 2u : 1u;
    input[0].WftMax = 2u;
    input[0].NbrUs = nbr_us;
    output[0] = tx[1];
    output[1] = tx[2];
    output[1].Link.DataFrame = next_frame;
    output[1].NcsUs = ncs_us;
    output[2] = tx[3];
    output[2].NcsUs = 1000u;
    for (uint32 i = 0u; i < 3u; ++i) {
        output[i].Link.Channel = rx_first ? 1u : 0u;
    }
    cfg = CanTp_Config;
    cfg.Rx = (CanTp_RxTableType)CANTP_TABLE(input);
    cfg.Tx = (CanTp_TxTableType)CANTP_TABLE(output);
    CanTp_Init(&cfg);
    peer.copy_result = BUFREQ_E_BUSY;
    peer.hold_block = TRUE;
    send_one(SECOND);
    TEST_ASSERT_EQUAL(E_OK, request(THIRD, fd ? 62u : 1u, NULL_PTR));
    if (peer.cancel_rx) {
        send_one(FOURTH);
    }
    uint8 ff[8] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
    /* Align a one-tick N_Br with the same BUSY expiry. */
    const boolean late_ff = nbr_us == 4000u;
    if (!late_ff) {
        receive(0u, ff, sizeof(ff));
    }
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(late_ff ? 0u : 1u, peer.polls);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(late_ff ? 0u : 2u, peer.polls);
    if (late_ff) {
        receive(0u, ff, sizeof(ff));
    }
    TEST_ASSERT_EQUAL_UINT32(0u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    /* Only the fresh poll can see space for CTS on tick three. */
    peer.hold_block = wait;
    CanTp_MainFunction();
    const uint32 polls = late_ff ? 1u : 3u;
    TEST_ASSERT_EQUAL_UINT32(peer.cancel_rx ? 2u : polls, peer.polls);
    result(1u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.copies[1]);
    /* The earlier Rx channel reports WAIT before the Tx timeout. */
    const uint32 first = (rx_first && wait) ? 1u : 0u;
    report(first, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    report(first + 1u, 0x06u, CANTP_E_TX_COM);
}

/* A successful indication requires a confirmed CTS on the Rx handle. */
static void finish_promotion_rx(void)
{
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(0u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
}

/* One tick of N_Cs must still allow THIRD's first copy after FC
 * confirmation. On FD a 62-byte SF occupies the full 64-byte frame.
 * @see SWS_CanTp_00224, SWS_CanTp_00341, SWS_CanTp_00167 */
static void check_flow_priority(boolean fd, boolean wait, boolean rx_first)
{
    const PduIdType frame = fd ? 1u : 0u;
    start_promotion(fd, wait, frame, 6000u, rx_first, 1000u);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[2]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(wait ? 0x31u : 0x30u, peer.data[0]);
    CanTp_TxConfirmation(frame, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT32(fd ? 64u : 2u, peer.size);
    TEST_ASSERT_EQUAL_UINT8(fd ? 0u : 1u, peer.data[0]);
    if (fd) {
        TEST_ASSERT_EQUAL_UINT8(62u, peer.data[1]);
    }
    TEST_ASSERT_EQUAL_UINT8(2u, peer.data[peer.size - 1u]);
    CanTp_TxConfirmation(frame, E_OK);
    result(2u, E_OK);
    if (wait) {
        report(rx_first ? 0u : 2u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        peer.hold_block = FALSE;
        CanTp_MainFunction();
        TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
        TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
        CanTp_TxConfirmation(frame, E_OK);
    }
    finish_promotion_rx();
    TEST_ASSERT_EQUAL_UINT32(wait ? 3u : 2u, host_det_count());
}

static void test_classic_promotion(void)
{
    check_flow_priority(FALSE, FALSE, FALSE);
}

static void test_classic_wait_promotion(void)
{
    check_flow_priority(FALSE, TRUE, FALSE);
}

static void test_fd_promotion(void)
{
    check_flow_priority(TRUE, FALSE, FALSE);
}

static void test_fd_wait_promotion(void)
{
    check_flow_priority(TRUE, TRUE, FALSE);
}

/* PTX-16. WAIT restarts a one-tick N_Br. The next poll needs CTS
 * before THIRD can copy. A second deferral cannot reload N_Cs.
 * @see SWS_CanTp_00341, SWS_CanTp_00224, SWS_CanTp_00280 */
static void check_wait_restart(boolean fd, boolean expire)
{
    const PduIdType frame = fd ? 1u : 0u;
    start_promotion(fd, TRUE, frame, 4000u, FALSE, expire ? 1000u : 3000u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x31u, peer.data[0]);
    report(2u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    CanTp_TxConfirmation(frame, E_OK);
    peer.hold_block = FALSE;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.polls);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT32(expire ? 1u : 0u, peer.results[2]);
    CanTp_TxConfirmation(frame, E_OK);
    CanTp_MainFunction();
    if (expire) {
        report(3u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
        report(4u, 0x06u, CANTP_E_TX_COM);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
        TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
        result(2u, E_NOT_OK);
    } else {
        TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[2]);
        TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
        TEST_ASSERT_EQUAL_UINT32(fd ? 64u : 2u, peer.size);
        CanTp_TxConfirmation(frame, E_OK);
        result(2u, E_OK);
    }
    finish_promotion_rx();
    TEST_ASSERT_EQUAL_UINT32(expire ? 5u : 3u, host_det_count());
}

static void test_classic_rx_first_cts(void)
{
    check_flow_priority(FALSE, FALSE, TRUE);
}

static void test_classic_rx_first_wait(void)
{
    check_flow_priority(FALSE, TRUE, TRUE);
}

static void test_classic_wait_restart(void)
{
    check_wait_restart(FALSE, FALSE);
}

static void test_classic_wait_restart_expiry(void)
{
    check_wait_restart(FALSE, TRUE);
}

static void test_fd_rx_first_cts(void)
{
    check_flow_priority(TRUE, FALSE, TRUE);
}

static void test_fd_rx_first_wait(void)
{
    check_flow_priority(TRUE, TRUE, TRUE);
}

static void test_fd_wait_restart(void)
{
    check_wait_restart(TRUE, FALSE);
}

static void test_fd_wait_restart_expiry(void)
{
    check_wait_restart(TRUE, TRUE);
}

/* A different handle can submit immediately, before the later CTS. */
static void test_distinct_promotion(void)
{
    start_promotion(FALSE, FALSE, 1u, 6000u, FALSE, 1000u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    CanTp_TxConfirmation(1u, E_OK);
    result(2u, E_OK);
    CanTp_TxConfirmation(0u, E_OK);
    finish_promotion_rx();
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
}

/* One more N_Br tick lets THIRD submit now and CTS follow next tick. */
static void test_early_promotion(void)
{
    start_promotion(FALSE, FALSE, 0u, 7000u, FALSE, 1000u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[0]);
    CanTp_TxConfirmation(0u, E_OK);
    result(2u, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    CanTp_TxConfirmation(0u, E_OK);
    finish_promotion_rx();
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
}

/* Holding CTS through THIRD's only tick exhausts N_Cs without a copy. */
static void test_blocked_promotion(void)
{
    start_promotion(FALSE, FALSE, 0u, 6000u, FALSE, 1000u);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    CanTp_MainFunction();
    result(2u, E_NOT_OK);
    report(2u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    report(3u, 0x06u, CANTP_E_TX_COM);
    CanTp_TxConfirmation(0u, E_OK);
    finish_promotion_rx();
    result(2u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
}

/* PTX-16. Cancelling THIRD promotes FOURTH before the outer callback
 * cancels Rx. Only after both returns is the handle free for FOURTH. */
static void test_cancelled_poll(void)
{
    peer.cancel_rx = TRUE;
    start_promotion(FALSE, FALSE, 0u, 6000u, FALSE, 1000u);
    result(2u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT8(3u, peer.data[1]);
    CanTp_TxConfirmation(0u, E_OK);
    result(3u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
}

/* SEV-18. Normal addressing selects the sender by the reverse frame.
 * Slot one belongs to SECOND. Its short FC must leave FIRST waiting
 * for the identical bytes on slot zero, even with Tx padding enabled.
 * @see SWS_CanTp_00349, SWS_CanTp_00369, SWS_CanTp_00377, SWS_CanTp_00378 */
static void check_fc_routing(boolean fd, uint8 pci, uint32 length_bytes)
{
    uint8 fc[12] = { 0 };
    fc[0] = pci;
    host_det_clear();
    const uint32 before = peer.results[0];
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, fd ? 63u : 8u, NULL_PTR));
    CanTp_TxConfirmation(fd ? 1u : 0u, E_OK);
    if (fd) {
        /* Twelve bytes is a legal FD length but too long for an FC. */
        receive(0u, fc, sizeof(fc));
    }
    receive(1u, fc, length_bytes);
    TEST_ASSERT_EQUAL_UINT32(before, peer.results[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
    receive(0u, fc, length_bytes);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.results[0]);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.last[0]);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.copies[0]);
    const boolean overflow = (length_bytes >= 3u) && (pci == 0x32u);
    report(0u, 0x42u, CANTP_E_PADDING);
    if (overflow) {
        report(1u, 0x42u, CANTP_E_FC_OVERFLOW_RECEIVED);
    }
    report(overflow ? 2u : 1u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(overflow ? 3u : 2u, host_det_count());
#if defined(TEST_SEV_ALL)
    if ((length_bytes >= 3u) && (pci >= 0x32u)) {
        TEST_ASSERT_EQUAL_UINT32(1u, peer.events);
        TEST_ASSERT_EQUAL_UINT16(overflow ? IdsMConf_IdsMEvent_Overflow
                                          : IdsMConf_IdsMEvent_Status,
                                 peer.event_id);
        peer.events = 0u;
    }
#endif /* TEST_SEV_ALL */
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
}

static void check_normal_flows(boolean fd)
{
    if (fd) {
        use_normal_fd();
    } else {
        tx[0].Link.Padding = TRUE;
    }
    CanTp_Init(&CanTp_Config);
    for (uint32 length_bytes = 1u; length_bytes < 8u; ++length_bytes) {
        for (uint8 pci = 0x30u; pci <= 0x3Fu; ++pci) {
            check_fc_routing(fd, pci, length_bytes);
        }
    }
}

static void test_short_classic_flow(void)
{
    check_normal_flows(FALSE);
}

static void test_short_fd_flow(void)
{
    check_normal_flows(TRUE);
}

/* SEV-18 / PTX-19. A blocked upper copy and an unconfirmed FF expire locally.
 * A refused change one tick before expiry must leave N_Cs and N_As
 * intact. Neither failure reaches the state that expects a peer FC.
 * @see SWS_CanTp_00057, SWS_CanTp_00361, SWS_CanTp_00365 */
static void check_disabled_deadlines(boolean fd)
{
    const uint32 length = fd ? 63u : 8u;
    init_disabled_cancel(fd);
    peer.copy_result = BUFREQ_E_BUSY;
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, length, NULL_PTR));
    CanTp_MainFunction();
    CanTp_MainFunction();
    reject_changes(1u);
    CanTp_MainFunction();
    result(1u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
    report(0u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, length, NULL_PTR));
    CanTp_MainFunction();
    reject_changes(0u);
    /* FIRST has one N_As tick left. An early WAIT must not load N_Bs. */
    uint8 wait[8] = { 0x31u };
    receive(0u, wait, sizeof(wait));
    CanTp_MainFunction();
    result(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    report(2u, 0x06u, CANTP_E_CANTPNAS_TIMEOUT_OCCURRED);
    report(3u, 0x06u, CANTP_E_TX_COM);
    CanTp_TxConfirmation(fd ? 1u : 0u, E_OK);
    result(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
}

static void test_classic_deadlines(void)
{
    check_disabled_deadlines(FALSE);
}

static void test_fd_deadlines(void)
{
    check_disabled_deadlines(TRUE);
}

/* SEV-20 / PTX-17. A needs an FC after the smallest segmented SDU.
 * B and C share its lower handle and each fits in one frame. */
static void check_queue_timeout(boolean fd, boolean synchronous, boolean cancel)
{
    const PduIdType slot = fd ? 1u : 0u;
    if (fd) {
        use_normal_fd();
    }
    tx[0].Tc = FALSE;
    CanTp_Init(&CanTp_Config);
    peer.synchronous = synchronous;
    peer.check_promotion = TRUE;
    peer.cancel = cancel;
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, fd ? 63u : 8u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(fd ? 64u : 8u, peer.size);
    TEST_ASSERT_EQUAL_UINT8(0x10u, peer.data[0]);
    send_one(SECOND);
    send_one(THIRD);
    if (!synchronous) {
        CanTp_TxConfirmation(slot, E_OK);
    }
    for (uint8 i = 0u; i < 5u; ++i) {
        CanTp_MainFunction();
    }
    reject_changes(0u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    CanTp_MainFunction();
    result(0u, E_NOT_OK);
    if (!synchronous) {
        if (!cancel) {
            TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
            TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
            CanTp_TxConfirmation(slot, E_OK);
            result(1u, E_OK);
            TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
            CanTp_MainFunction();
        }
        TEST_ASSERT_EQUAL_UINT32(0u, peer.results[2]);
        CanTp_TxConfirmation(slot, E_OK);
    }
    result(2u, E_OK);
    CanTp_MainFunction();
    result(0u, E_NOT_OK);
    result(1u, cancel ? E_NOT_OK : E_OK);
    result(2u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[0]);
    TEST_ASSERT_EQUAL_UINT32(cancel ? 0u : 1u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[2]);
    TEST_ASSERT_EQUAL_UINT32(cancel ? 2u : 3u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_TX_COM);
    check_bs_event();
}

static void check_both_buses(boolean synchronous, boolean cancel)
{
    check_queue_timeout(FALSE, synchronous, cancel);
    TEST_ASSERT_FALSE(host_det_overflowed());
    CanTp_Shutdown();
    reset_peer();
    check_queue_timeout(TRUE, synchronous, cancel);
}

static void test_queue_timeout(void)
{
    check_both_buses(FALSE, FALSE);
}

static void test_inline_queue_timeout(void)
{
    check_both_buses(TRUE, FALSE);
}

#if defined(TEST_SEV_ALL)
static void test_cancel_on_event(void)
{
    check_both_buses(FALSE, TRUE);
}

static void test_inline_cancel_on_event(void)
{
    check_both_buses(TRUE, TRUE);
}
#endif /* TEST_SEV_ALL */

/* PTX-14. Count the terminal result that releases a draining Com image
 * separately from the real stack's payload and ID reuse checks. */
static void test_copy_failure(void)
{
    CanTp_Init(&CanTp_Config);
    send_one(FIRST);
    send_one(SECOND);
    send_one(THIRD);
    peer.copy_result = BUFREQ_E_NOT_OK;
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    result(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(2u, peer.data[1]);
    CanTp_TxConfirmation(0u, E_OK);
    result(1u, E_NOT_OK);
    result(2u, E_OK);
}

/* PTX-17. The callback may append C and optionally revoke B. Inline
 * confirmation of B must return to LSduR before C can be submitted. */
static void check_inline(boolean cancel)
{
    peer.inject = TRUE;
    peer.cancel = cancel;
    /* A one-tick budget must still allow the first copy. */
    tx[1].NcsUs = 1000u;
    tx[2].NcsUs = 1000u;
    CanTp_Init(&CanTp_Config);
    send_one(FIRST);
    send_one(SECOND);
    peer.synchronous = TRUE;
    CanTp_TxConfirmation(0u, E_OK);
    /* Submitting here would confirm the same handle recursively. */
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    CanTp_MainFunction();
    result(0u, E_OK);
    result(1u, cancel ? E_NOT_OK : E_OK);
    result(2u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(cancel ? 0u : 1u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT8(2u, peer.data[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_inline(void)
{
    check_inline(FALSE);
}

static void test_revoke(void)
{
    check_inline(TRUE);
}

/* PTX-16/17. Channel one waits for FC on an FD transfer. A data or
 * FC confirmation on channel zero cancels that transfer and promotes
 * its successor. Only a different handle may confirm inside the hook.
 * @see SWS_CanTp_00215 */
static void check_shared_confirmation(PduIdType frame, boolean flow)
{
    tx[2].Link.Channel = 1u;
    tx[2].Link.DataFrame = frame;
    if (frame == 1u) {
        incoming[2].CanId |= AOSAR_CAN_FD_FLAG;
    }
    tx[2].NcsUs = 1000u;
    init_fd_other();
    TEST_ASSERT_EQUAL(E_OK, request(OTHER, 63u, NULL_PTR));
    CanTp_TxConfirmation(1u, E_OK);
    send_one(THIRD);
    if (flow) {
        uint8 ff[8] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
        receive(5u, ff, sizeof(ff));
    } else {
        send_one(FIRST);
    }
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    peer.cancel_other = TRUE;
    peer.synchronous = TRUE;
    CanTp_TxConfirmation(0u, flow ? E_NOT_OK : E_OK);
    if (flow) {
        TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    } else {
        result(0u, E_OK);
    }
    result(4u, E_NOT_OK);
    if (frame == 0u) {
        TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[2]);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.results[2]);
        CanTp_MainFunction();
    }
    result(2u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(2u, peer.data[1]);
}

static void test_shared_data_confirmation(void)
{
    check_shared_confirmation(0u, FALSE);
}

/* A late negative result releases the old OVFLW without reporting
 * another failure or consuming the replacement's CTS confirmation.
 * @see SWS_CanTp_00311, SWS_CanTp_00370, SWS_Com_00818 */
static void test_late_overflow_failure(void)
{
    CanTp_Init(&CanTp_Config);
    peer.reject_rx = TRUE;
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT8(0x32u, peer.data[0]);
    CanTp_MainFunction();
    CanTp_MainFunction();
    peer.reject_rx = FALSE;
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    CanTp_MainFunction();
    report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    CanTp_TxConfirmation(0u, E_NOT_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
    CanTp_TxConfirmation(0u, E_OK);
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
}

/* Both channels share one FC handle. Serving channel one must
 * leave channel zero's two slots full. A different BS identifies the
 * owner on the wire even though both connections use the same CAN ID.
 * @see SWS_CanTp_00122, SWS_CanTp_00248, SWS_CanTp_00318 */
static void fill_shared_overflow_quota(boolean fd, uint32 older)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    cfg = CanTp_Config;
    inputs[0] = rx[0];
    inputs[1] = rx[1];
    if (fd) {
        use_normal_fd();
        for (uint32 i = 4u; i <= 5u; ++i) {
            incoming[i].CanId |= AOSAR_CAN_FD_FLAG;
            incoming[i].Length = 64u;
        }
        inputs[0].Link.FcSlot = 2u;
        inputs[1].Link.FcSlot = 2u;
        tx[4].Link.DataFrame = 1u;
    }
    inputs[1].Bs = 1u;
    cfg.Rx.Items = inputs;
    CanTp_Init(&cfg);
    peer.reject_rx = TRUE;
    send_one(FIRST);
    for (uint32 i = 0u; i < older; ++i) {
        receive_quota_ff(4u);
    }
    receive_quota_ff(5u);
    receive_quota_ff(5u);
    CanTp_TxConfirmation(fd ? 1u : 0u, E_OK);
    result(0u, E_OK);
}

static void check_shared_overflow_quota(boolean fd)
{
    fill_shared_overflow_quota(fd, 1u);
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x32u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[1]);
    report(0u, 0x42u, CANTP_E_COM);
    /* Both pending replies retain their own three ticks of N_Br.
     * Confirm just before N_Ar, then drain inline on the final tick. */
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    CanTp_TxConfirmation(fd ? 1u : 0u, E_OK);
    peer.synchronous = TRUE;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0u, peer.data[1]);
    for (uint32 i = 1u; i <= 3u; ++i) {
        report(i, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    }
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    const uint8 expected[] = { 1u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), peer.overflows);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, peer.overflow_bs, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
}

static void test_shared_overflow_quota(void)
{
    check_shared_overflow_quota(FALSE);
}

static void test_fd_shared_overflow_quota(void)
{
    check_shared_overflow_quota(TRUE);
}

/* Only submit through the first channel-zero reply. Its place holds
 * the new refusal. Leave two replies for the next scheduler tick. */
static void check_inline_overflow_quota(boolean fd, uint32 older)
{
    fill_shared_overflow_quota(fd, older);
    peer.synchronous = TRUE;
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(older + 2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(older + 1u, peer.overflows);
    TEST_ASSERT_EQUAL_UINT32(older + 1u, host_det_count());
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(older + 4u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(older + 3u, peer.overflows);
    for (uint32 i = 0u; i < peer.overflows; ++i) {
        TEST_ASSERT_EQUAL_UINT8((i < older) ? 1u : 0u, peer.overflow_bs[i]);
        report(i, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    }
    TEST_ASSERT_EQUAL_UINT32(peer.overflows, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
}

static void test_inline_overflow_quota(void)
{
    check_inline_overflow_quota(FALSE, 1u);
}

static void test_fd_inline_overflow_quota(void)
{
    check_inline_overflow_quota(TRUE, 1u);
}

static void test_both_quotas_full(void)
{
    check_inline_overflow_quota(FALSE, 2u);
}

static void test_fd_both_quotas_full(void)
{
    check_inline_overflow_quota(TRUE, 2u);
}

/* A nested refusal uses channel one's released quota. Do not let
 * the outer FF displace that reply or drain new work recursively. */
static void check_nested_overflow_quota(boolean fd)
{
    fill_shared_overflow_quota(fd, 1u);
    peer.nested_rx = TRUE;
    peer.synchronous = TRUE;
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    report(1u, 0x42u, CANTP_E_COM);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(5u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[1]);
    TEST_ASSERT_EQUAL_UINT32(5u, host_det_count());
    const uint8 expected[] = { 1u, 0u, 0u, 1u };
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), peer.overflows);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, peer.overflow_bs, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
}

static void test_nested_overflow_quota(void)
{
    check_nested_overflow_quota(FALSE);
}

static void test_fd_nested_overflow_quota(void)
{
    check_nested_overflow_quota(TRUE);
}

/* A lower rejection terminates just that FC. Keep the older queued
 * replies for their own service opportunity.
 * @see SWS_CanTp_00342 */
static void check_rejected_overflow_quota(boolean fd)
{
    fill_shared_overflow_quota(fd, 1u);
    peer.refuse = TRUE;
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    report(0u, 0x42u, CANTP_E_COM);
    report(1u, 0x42u, CANTP_E_COM);
    peer.synchronous = TRUE;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    report(2u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    report(3u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    const uint8 expected[] = { 1u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT32(sizeof(expected), peer.overflows);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, peer.overflow_bs, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
}

static void test_rejected_overflow_quota(void)
{
    check_rejected_overflow_quota(FALSE);
}

static void test_fd_rejected_overflow_quota(void)
{
    check_rejected_overflow_quota(TRUE);
}

/* TP-36. Both N_Br deadlines have one tick left after cancellation.
 * Channel zero needs the same handle as channel one's older OVFLW.
 * Inline confirmation must allow CTS and the final CF in that order.
 * @see SWS_CanTp_00318, SWS_CanTp_00248, SWS_CanTp_00224 */
static void test_shared_overflow_before_cts(void)
{
    CanTp_Init(&CanTp_Config);
    peer.copy_result = BUFREQ_E_BUSY;
    send_one(SECOND);
    uint8 ff[8] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
    receive(4u, ff, sizeof(ff));
    receive(5u, ff, sizeof(ff));
    CanTp_MainFunction();
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(SECOND));
    result(1u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.writes);
    peer.synchronous = TRUE;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
}

/* PTX-16. A promoted sender has just one N_Cs tick. Its first copy
 * needs the slot released by the other channel's inline OVFLW result.
 * @see SWS_CanTp_00386, SWS_CanTp_00248 */
static void test_shared_overflow_before_data(void)
{
    tx[1].NcsUs = 1000u;
    CanTp_Init(&CanTp_Config);
    send_one(FIRST);
    send_one(SECOND);
    uint8 ff[8] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
    receive(4u, ff, sizeof(ff));
    CanTp_TxConfirmation(0u, E_OK);
    result(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    peer.synchronous = TRUE;
    CanTp_MainFunction();
    result(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[1]);
    report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
}

static void test_shared_fc_confirmation(void)
{
    check_shared_confirmation(0u, TRUE);
}

static void test_distinct_confirmation(void)
{
    check_shared_confirmation(1u, FALSE);
}

static void test_distinct_fc_confirmation(void)
{
    check_shared_confirmation(1u, TRUE);
}

/* PTX-15/17. Negative confirmation also reserves B immediately.
 * Its one-tick N_Cs expires on the initial BUSY, without a retry. */
static void test_deferred_budget(void)
{
    tx[1].NcsUs = 1000u;
    CanTp_Init(&CanTp_Config);
    send_one(FIRST);
    send_one(SECOND);
    peer.copy_result = BUFREQ_E_BUSY;
    CanTp_TxConfirmation(0u, E_NOT_OK);
    result(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    TEST_ASSERT_EQUAL(E_NOT_OK, request(SECOND, 1u, NULL_PTR));
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[1]);
    result(1u, E_NOT_OK);
    report(1u, 0x06u, CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    report(2u, 0x06u, CANTP_E_TX_COM);
}

/* PTX-17. A final CF can itself confirm inside LSduR. B may start
 * only after that lower call returns, even without a prior promotion. */
static void test_inline_final_cf(void)
{
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 8u, NULL_PTR));
    CanTp_TxConfirmation(0u, E_OK);
    send_one(SECOND);
    peer.synchronous = TRUE;
    uint8 grant[] = { 0x30u, 0u, 0u };
    receive(0u, grant, sizeof(grant));
    result(0u, E_OK);
    result(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
}

/* PTX-09/10. The caller overwrites the tuple immediately. Check each
 * promoted FF and its reverse FC, including the Extended source byte. */
static void check_address(CanTp_FormatType format)
{
    const boolean wide =
        (format == CANTP_NORMALFIXED) || (format == CANTP_MIXED29BIT);
    const boolean prefixed = format != CANTP_NORMALFIXED;
    const uint32 slot = wide ? 1u : 0u;
    const uint32 offset = prefixed ? 1u : 0u;
    const uint32 limit = (wide ? 62u : 7u) - offset;
    const uint8 prefix = (format == CANTP_EXTENDED) ? 0x12u : 0x56u;
    uint8 tuple[] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
    if (format == CANTP_MIXED) {
        tuple[0] = prefix;
    }
    if (wide) {
        frames[1].CanId32 = TRUE;
        frames[1].CanId =
            (format == CANTP_NORMALFIXED) ? 0xD8DA0000u : 0xD8CE0000u;
        incoming[1] = frames[1];
    }
    tx[1].Link.DataFrame = (PduIdType)slot;
    tx[1].Link.Format = format;
    tx[1].Link.Generic = TRUE;
    tx[1].Link.NSa.Present = TRUE;
    tx[1].Link.NSa.Value = 0x31u;
    tx[1].Link.NTa.Present = format == CANTP_EXTENDED;
    tx[1].Link.NAe.Present =
        (format == CANTP_MIXED) || (format == CANTP_MIXED29BIT);
    CanTp_Init(&CanTp_Config);
    send_one(FIRST);
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, limit, tuple));
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(wide ? 64u : 8u, peer.size);
    TEST_ASSERT_EQUAL_UINT8(wide ? 0u : limit, peer.data[offset]);
    if (wide) {
        TEST_ASSERT_EQUAL_UINT8(limit, peer.data[offset + 1u]);
    }
    CanTp_TxConfirmation((PduIdType)slot, E_OK);
    result(1u, E_OK);
    send_one(FIRST);
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, limit + 1u, tuple));
    (void)memset(tuple, 0, sizeof(tuple));
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    if (wide) {
        const uint8 expected[4] = {
            0x12u, 0x34u, (format == CANTP_NORMALFIXED) ? 0xDAu : 0xCEu, 0xD8u
        };
        TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, peer.can_id, 4u);
    }
    if (prefixed) {
        TEST_ASSERT_EQUAL_UINT8(prefix, peer.data[0]);
    }
    TEST_ASSERT_EQUAL_UINT8(0x10u, peer.data[offset]);
    TEST_ASSERT_EQUAL_UINT8(limit + 1u, peer.data[offset + 1u]);
    CanTp_TxConfirmation((PduIdType)slot, E_OK);
    uint8 grant[] = { 0u, 0x30u, 0u, 0u };
    uint8 reverse[] = { 0u, 0u, (format == CANTP_NORMALFIXED) ? 0xDAu : 0xCEu,
                        0xD8u };
    const PduInfoType flow = { .SduDataPtr = &grant[1u - offset],
                               .MetaDataPtr = wide ? reverse : NULL_PTR,
                               .SduLength = 3u + offset };
    CanTp_RxIndication(1u, &flow);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    grant[0] = (format == CANTP_EXTENDED) ? 0x31u : prefix;
    reverse[0] = 0x34u;
    reverse[1] = 0x12u;
    CanTp_RxIndication(1u, &flow);
    TEST_ASSERT_EQUAL_UINT32(5u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x21u, peer.data[offset]);
    CanTp_TxConfirmation((PduIdType)slot, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.results[1]);
    TEST_ASSERT_EQUAL(E_OK, peer.last[1]);
}

/* ADR-18. Only the borrowed address is recycled. CopyTxData keeps
 * providing the same row bytes until the terminal confirmation.
 * @see SWS_CanTp_00334, SWS_CanTp_00336, SWS_CanTp_00385 */
static void queued_restart(boolean mixed, boolean fd, boolean cancel)
{
    const uint32 offset = mixed ? 1u : 0u;
    const uint32 length = (fd ? 63u : 8u) - offset;
    const uint8 pf = mixed ? 0xCEu : 0xDAu;
    const uint8 flags = fd ? 0xD8u : 0x98u;
    const Can_IdType base = mixed ? 0x98CE0000u : 0x98DA0000u;
    const CanTp_FrameType frame = { 1u, fd ? (base | AOSAR_CAN_FD_FLAG) : base,
                                    fd ? 64u : 8u, TRUE };
    frames[1] = frame;
    incoming[1] = frame;
    CanTp_ConnectionType *link = &tx[1].Link;
    link->DataFrame = 1u;
    link->Format = mixed ? CANTP_MIXED29BIT : CANTP_NORMALFIXED;
    link->Generic = TRUE;
    link->NSa.Present = TRUE;
    link->NAe.Present = mixed;
    CanTp_Init(&CanTp_Config);

    uint8 tuple[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };
    send_one(FIRST);
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, length, tuple));
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    (void)memset(tuple, 0, sizeof(tuple));
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    result(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    const uint8 original[4] = { 0x12u, 0x34u, pf, flags };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(original, peer.can_id, sizeof(original));
    TEST_ASSERT_EQUAL_UINT8(frame.Length, peer.size);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, peer.data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x10u, peer.data[offset]);
    TEST_ASSERT_EQUAL_UINT8(length, peer.data[offset + 1u]);
    CanTp_TxConfirmation(1u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
    if (cancel) {
        TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(SECOND));
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    } else {
        for (uint32 i = 0u; i < 6u; ++i) {
            TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
            CanTp_MainFunction();
        }
        report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
        report(1u, 0x06u, CANTP_E_TX_COM);
        check_bs_event();
    }
    result(1u, E_NOT_OK);
    const uint8 next[4] = { 0x12u, 0x78u, pf, flags };
    uint8 changed[5] = { 0x12u, 0u, 0x78u, 0u, 0x56u };
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, length, changed));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(next, peer.can_id, sizeof(next));
    TEST_ASSERT_EQUAL_HEX8(0x10u, peer.data[offset]);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, peer.data[0]);
    }
    CanTp_TxConfirmation(1u, E_OK);
    uint8 grant[4] = { 0x56u, 0x30u, 0u, 0u };
    uint8 reverse[4] = { 0x34u, 0x12u, pf, flags };
    const PduInfoType flow = { .SduDataPtr = &grant[1u - offset],
                               .MetaDataPtr = reverse,
                               .SduLength = 3u + offset };
    CanTp_RxIndication(1u, &flow);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    result(1u, E_NOT_OK);
    reverse[0] = 0x78u;
    CanTp_RxIndication(1u, &flow);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(next, peer.can_id, sizeof(next));
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, peer.data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x21u, peer.data[offset]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.remaining[1]);
    result(1u, E_NOT_OK);
    CanTp_TxConfirmation(1u, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.results[1]);
    TEST_ASSERT_EQUAL(E_OK, peer.last[1]);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(cancel ? 0u : 2u, host_det_count());
}

static void test_queued_restart(void)
{
    /* Three independent choices, with a fresh channel for each case. */
    for (uint32 i = 0u; i < 8u; ++i) {
        if (i != 0u) {
            tearDown();
            setUp();
        }
        queued_restart((i & 1u) != 0u, (i & 2u) != 0u, (i & 4u) != 0u);
    }
}

/* ADR-07..09. Queue Mixed 29 on Classic and Normal Fixed on FD. The
 * queued sender has no N-SDU metadata. Nonzero template octets must be
 * replaced even when the configured source is zero. An eight-byte FF
 * rejected by the upper peer returns OVFLW at our own priority. */
static void specific_queue(boolean mixed)
{
    /* Rebuilt before Init and borrowed through Shutdown in tearDown.
     * The serial peer never mutates these rows during a transfer. */
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType input[1];
    static CanTp_TxNSduType output[2];
    const uint32 offset = mixed ? 1u : 0u;
    const uint32 base = mixed ? 0x94CE0000u : 0xD4DA0000u;
    const uint32 length = mixed ? 7u : 63u;
    const CanTp_FrameType frame = { 1u, base | 0xABCDu, mixed ? 8u : 64u,
                                    TRUE };
    frames[1] = frame;
    incoming[1] = frame;
    incoming[1].CanId ^= 0x04000000u;
    /* Only the blocker and the queued transfer belong to this ECU. */
    output[0] = tx[0];
    output[1] = tx[1];
    CanTp_ConnectionType *link = &output[1].Link;
    link->DataFrame = 1u;
    link->Format = mixed ? CANTP_MIXED29BIT : CANTP_NORMALFIXED;
    link->NSa = (CanTp_AddressType){ 0u, TRUE };
    link->NTa = (CanTp_AddressType){ 255u, TRUE };
    if (mixed) {
        link->NAe = (CanTp_AddressType){ 0x56u, TRUE };
    }
    input[0] = rx[1];
    input[0].Link = *link;
    input[0].Link.Id = 1u;
    input[0].Link.Channel = 1u;
    input[0].Link.Length = 12u;
    cfg = CanTp_Config;
    cfg.Rx = (CanTp_RxTableType)CANTP_TABLE(input);
    cfg.Tx = (CanTp_TxTableType)CANTP_TABLE(output);
    CanTp_Init(&cfg);
    send_one(FIRST);
    TEST_ASSERT_EQUAL(E_OK, request(SECOND, length, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    /* Host CAN_ID_32 items are little endian. Check each byte without
     * using the encoder or relying on alignment of the borrowed item. */
    const uint8 pf = mixed ? 0xCEu : 0xDAu;
    const uint8 upper = mixed ? 0x94u : 0xD4u;
    const uint8 expected[4] = { 0u, 0xFFu, pf, upper };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, peer.can_id, 4u);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, peer.data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x10u, peer.data[offset]);
    TEST_ASSERT_EQUAL_UINT8(length, peer.data[offset + 1u]);
    CanTp_TxConfirmation(1u, E_OK);
    uint8 grant[4] = { 0x56u, 0x30u, 0u, 0u };
    uint8 item[4] = { 0xFFu, 0u, pf, mixed ? 0x90u : 0xD0u };
    const PduInfoType flow = { .SduDataPtr = &grant[1u - offset],
                               .MetaDataPtr = item,
                               .SduLength = 3u + offset };
    CanTp_RxIndication(1u, &flow);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, peer.can_id, 4u);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, peer.data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x21u, peer.data[offset]);
    CanTp_TxConfirmation(1u, E_OK);
    result(1u, E_OK);
    uint8 ff[9] = { 0x56u, 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
    item[0] = 0u;
    item[1] = 0xFFu;
    const PduInfoType start = { .SduDataPtr = &ff[1u - offset],
                                .MetaDataPtr = item,
                                .SduLength = 8u };
    CanTp_RxIndication(1u, &start);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    const uint8 reverse[4] = { 0xFFu, 0u, pf, upper };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(reverse, peer.can_id, 4u);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, peer.data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x32u, peer.data[offset]);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    CanTp_TxConfirmation(1u, E_OK);
    report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
}

static void test_specific_fd(void)
{
    specific_queue(FALSE);
}

static void test_specific_classic(void)
{
    specific_queue(TRUE);
}

static void test_extended(void)
{
    check_address(CANTP_EXTENDED);
}

static void test_mixed(void)
{
    check_address(CANTP_MIXED);
}

static void test_normal_fixed(void)
{
    check_address(CANTP_NORMALFIXED);
}

static void test_mixed29(void)
{
    check_address(CANTP_MIXED29BIT);
}

/* PTX-10. Alternate frame widths. Prefix-free SF and both FF encodings
 * must use the queued length, including all four escape length bytes. */
static void test_wire_boundaries(void)
{
    tx[1].Link.DataFrame = 1u;
    incoming[1].CanId |= AOSAR_CAN_FD_FLAG;
    tx[0].Link.Padding = TRUE;
    CanTp_Init(&CanTp_Config);
    send_one(SECOND);
    send_one(FIRST);
    CanTp_TxConfirmation(1u, E_OK);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(8u, peer.size);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, peer.data[7]);
    CanTp_TxConfirmation(0u, E_OK);
    const uint32 sizes[] = { 7u, 62u, 8u, 63u, 4095u, 4096u };
    for (uint32 i = 0u; i < 6u; ++i) {
        const uint16 frame = (uint16)(i % 2u);
        const PduIdType blocker = ids[1u - frame];
        send_one(blocker);
        TEST_ASSERT_EQUAL(E_OK, request(ids[frame], sizes[i], NULL_PTR));
        CanTp_TxConfirmation((PduIdType)(1u - frame), E_OK);
        CanTp_MainFunction();
        TEST_ASSERT_EQUAL_UINT32(frame == 0u ? 8u : 64u, peer.size);
        if (i == 0u) {
            TEST_ASSERT_EQUAL_UINT8(7u, peer.data[0]);
        } else if (i == 1u) {
            TEST_ASSERT_EQUAL_UINT8(0u, peer.data[0]);
            TEST_ASSERT_EQUAL_UINT8(62u, peer.data[1]);
        } else if (i == 5u) {
            const uint8 header[] = { 0x10u, 0u, 0u, 0u, 0x10u, 0u };
            TEST_ASSERT_EQUAL_HEX8_ARRAY(header, peer.data, sizeof(header));
        } else {
            TEST_ASSERT_EQUAL_UINT8(0x10u | (sizes[i] >> 8u), peer.data[0]);
            TEST_ASSERT_EQUAL_UINT8((uint8)sizes[i], peer.data[1]);
        }
        CanTp_TxConfirmation(frame, E_OK);
        if (i >= 2u) {
            TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(ids[frame]));
        }
    }
}

/* Even an eight-byte FD FF needs an FD reply on the shared slot. */
static void use_fd_eight(void)
{
    frames[0].CanId |= AOSAR_CAN_FD_FLAG;
    for (uint32 i = 0u; i < 6u; ++i) {
        incoming[i].CanId |= AOSAR_CAN_FD_FLAG;
    }
}

/* ADR-27. Handle five carries Standard data and FC at byte zero,
 * Mixed 11 data and Extended FC at byte one. Both addressed roles
 * use 0x40. Only the PCI after it distinguishes a grant from data.
 * @see SWS_CanTp_00328, SWS_CanTp_00094, SWS_CanTp_00095, SWS_CanTp_00248 */
static void check_pci_offsets(boolean fd, uint32 addressed_index)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    if (fd) {
        use_fd_eight();
    }
    cfg = CanTp_Config;
    cfg.Rx.Items = inputs;
    inputs[addressed_index] = rx[0];
    inputs[addressed_index].Link.Format = CANTP_MIXED;
    inputs[addressed_index].Link.NAe = (CanTp_AddressType){ 0x40u, TRUE };
    inputs[1u - addressed_index] = rx[1];
    inputs[1u - addressed_index].Link.DataFrame = 5u;
    tx[0].Link.Format = CANTP_EXTENDED;
    tx[0].Link.NSa = (CanTp_AddressType){ 0x40u, TRUE };
    tx[0].Link.NTa = (CanTp_AddressType){ 0x41u, TRUE };
    tx[0].Link.FcSlot = 6u;
    tx[4].Link.FcSlot = 6u;
    CanTp_Init(&cfg);
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT16(1u, peer.offer_id);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.size);
    TEST_ASSERT_EQUAL_UINT8(0x32u, peer.data[0]);
    CanTp_TxConfirmation(0u, E_OK);
    report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);

    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 11u, NULL_PTR));
    CanTp_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL(E_OK, request(OTHER, 12u, NULL_PTR));
    CanTp_TxConfirmation(0u, E_OK);
    uint8 sf[8] = { 0x40u, 6u, 1u, 2u, 3u, 4u, 5u, 6u };
    peer.offer_bytes = 6u;
    receive(5u, sf, 1u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.offers);
    TEST_ASSERT_EQUAL_UINT16(1u, peer.offer_id);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.rx_copies);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.polls);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
    receive(5u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(2u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.rx_copies);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&sf[2], peer.rx_data, 6u);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    uint8 ff[8] = { 0x40u, 0x10u, 11u, 1u, 2u, 3u, 4u, 5u };
    peer.offer_bytes = 11u;
    peer.copy_bytes = 5u;
    receive(5u, ff, sizeof(ff));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.rx_copies);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&ff[3], peer.rx_data, 5u);
    TEST_ASSERT_EQUAL_UINT16(0u, peer.offer_id);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    const uint8 cts[4] = { 0x40u, 0x30u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT32(sizeof(cts), peer.size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cts, peer.data, sizeof(cts));
    CanTp_TxConfirmation(0u, E_OK);
    uint8 cf[8] = { 0x40u, 0x21u, 6u, 7u, 8u, 9u, 10u, 11u };
    peer.copy_bytes = 6u;
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.rx_copies);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&cf[2], peer.rx_data, 6u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[0]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[4]);

    uint8 grant[4] = { 0x40u, 0x30u, 0u, 0u };
    receive(5u, grant, sizeof(grant));
    TEST_ASSERT_EQUAL_UINT32(5u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x41u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT8(0x21u, peer.data[1]);
    CanTp_TxConfirmation(0u, E_OK);
    result(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[4]);
    receive(5u, &grant[1], 3u);
    TEST_ASSERT_EQUAL_UINT32(6u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x21u, peer.data[0]);
    CanTp_TxConfirmation(0u, E_OK);
    result(4u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());

    /* With the Standard FC on another input, even 0x30 is a valid
     * Extended data target. The reply still targets source 0x40. */
    CanTp_Shutdown();
    tx[4].Link.FcSlot = 5u;
    inputs[addressed_index].Link.Format = CANTP_EXTENDED;
    inputs[addressed_index].Link.NAe = (CanTp_AddressType){ 0u, FALSE };
    inputs[addressed_index].Link.NTa = (CanTp_AddressType){ 0x30u, TRUE };
    inputs[addressed_index].Link.NSa = (CanTp_AddressType){ 0x40u, TRUE };
    CanTp_Init(&cfg);
    sf[0] = 0x30u;
    peer.offer_bytes = 6u;
    receive(5u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(3u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(6u, peer.writes);
    ff[0] = 0x30u;
    peer.offer_bytes = 11u;
    peer.copy_bytes = 5u;
    receive(5u, ff, sizeof(ff));
    TEST_ASSERT_EQUAL_UINT32(7u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(sizeof(cts), peer.size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cts, peer.data, sizeof(cts));
    CanTp_TxConfirmation(0u, E_OK);
    cf[0] = 0x30u;
    peer.copy_bytes = 6u;
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(4u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(5u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(6u, peer.rx_copies);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
}

static void test_pci_offsets(void)
{
    for (uint32 addressed_index = 0u; addressed_index < 2u; ++addressed_index) {
        if (addressed_index != 0u) {
            CanTp_Shutdown();
            reset_peer();
        }
        check_pci_offsets(FALSE, addressed_index);
        CanTp_Shutdown();
        reset_peer();
        check_pci_offsets(TRUE, addressed_index);
    }
}

/* ADR-26. Return two actual FCs through the same incoming handle. The
 * second refusal waits for confirmation of the first. Queue each format
 * in turn and check the saved prefix after releasing the input buffer.
 * @see SWS_CanTp_00094, SWS_CanTp_00248, SWS_CanTp_00328 */
static void check_shared_replies(boolean fd, uint32 first)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    if (fd) {
        use_fd_eight();
    }
    share_senders();
    /* Confirmation slot zero uses lower handle one. */
    frames[0].LSduRId = 1u;
    frames[1].LSduRId = 0u;
    cfg = CanTp_Config;
    cfg.Rx.Items = inputs;
    inputs[0] = rx[0];
    inputs[0].Link.Format = CANTP_EXTENDED;
    inputs[0].Link.NSa = tx[0].Link.NSa;
    inputs[0].Link.NTa = tx[0].Link.NTa;
    inputs[1] = rx[1];
    inputs[1].Link.DataFrame = 5u;
    inputs[1].Link.Format = CANTP_MIXED;
    inputs[1].Link.NAe = tx[4].Link.NAe;
    inputs[1].Bs = 1u;
    CanTp_Init(&cfg);
    peer.reject_rx = TRUE;
    const uint32 senders[2] = { 0u, 4u };
    uint8 offers[2][8];
    for (uint32 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL(E_OK, request(ids[senders[i]], 12u, NULL_PTR));
        TEST_ASSERT_EQUAL_UINT16(1u, peer.write_id);
        TEST_ASSERT_EQUAL_UINT32(8u, peer.size);
        (void)memcpy(offers[i], peer.data, sizeof(offers[i]));
        CanTp_TxConfirmation(0u, E_OK);
    }
    const uint32 order[2] = { first, 1u - first };
    for (uint32 i = 0u; i < 2u; ++i) {
        const uint32 row = order[i];
        receive(5u, offers[row], sizeof(offers[row]));
        TEST_ASSERT_EQUAL_UINT16(row, peer.offer_id);
        offers[row][0] = 0x55u;
    }
    const uint8 replies[2][4] = { { 0u, 0x32u, 0u, 0u },
                                  { 255u, 0x32u, 1u, 0u } };
    for (uint32 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT32(3u + i, peer.writes);
        TEST_ASSERT_EQUAL_UINT16(1u, peer.write_id);
        TEST_ASSERT_EQUAL_UINT32(4u, peer.size);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(replies[order[i]], peer.data, peer.size);
        TEST_ASSERT_EQUAL_UINT32(3u * i, host_det_count());
        CanTp_TxConfirmation(0u, E_OK);
        TEST_ASSERT_EQUAL_UINT32(3u * i + 1u, host_det_count());
        receive(0u, peer.data, peer.size);
        result(senders[order[i]], E_NOT_OK);
        if (i == 0u) {
            const uint32 queued = senders[order[1]];
            TEST_ASSERT_EQUAL_UINT32(0u, peer.results[queued]);
        }
        report(3u * i, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
        report(3u * i + 1u, 0x42u, CANTP_E_FC_OVERFLOW_RECEIVED);
        report(3u * i + 2u, 0x42u, CANTP_E_COM);
        CanTp_MainFunction();
    }
    result(0u, E_NOT_OK);
    result(4u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[0]);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[4]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(6u, host_det_count());
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(2u, peer.events);
    TEST_ASSERT_EQUAL_UINT16(IdsMConf_IdsMEvent_Overflow, peer.event_id);
#endif /* TEST_SEV_ALL */
}

static void test_shared_replies(void)
{
    for (uint32 first = 0u; first < 2u; ++first) {
        if (first != 0u) {
            CanTp_Shutdown();
            reset_peer();
        }
        check_shared_replies(FALSE, first);
        CanTp_Shutdown();
        reset_peer();
        check_shared_replies(TRUE, first);
    }
}

/* TP-39. The CTS for frame five is still in LSduR when frame four
 * arrives. Its refusal must not steal the CTS or abort the outer Rx.
 * @see SWS_CanTp_00214, SWS_CanTp_00248, SWS_CanTp_00318 */
static void check_nested_offer(boolean fd)
{
    if (fd) {
        use_fd_eight();
    }
    CanTp_Init(&CanTp_Config);
    peer.synchronous = TRUE;
    peer.nested_rx = TRUE;
    receive_quota_ff(5u);
    TEST_ASSERT_FALSE(peer.nested_rx);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x32u, peer.data[0]);
    report(0u, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
}

static void test_nested_offer(void)
{
    check_nested_offer(FALSE);
    CanTp_Shutdown();
    reset_peer();
    check_nested_offer(TRUE);
}

/* TP-39. Keep the frame bindings and pre-compile settings fixed.
 * Switch only BS and STmin while off.
 * @see SWS_CanTp_00169, ECUC_CanTp_00276, ECUC_CanTp_00252 */
static void check_postbuild(boolean fd)
{
    static CanTp_ConfigType alternate;
    static CanTp_RxNSduType inputs[2];
    if (fd) {
        use_fd_eight();
    }
    inputs[0] = rx[0];
    inputs[1] = rx[1];
    inputs[0].Bs = 3u;
    inputs[0].STmin = 0xF3u;
    alternate = CanTp_Config;
    alternate.Rx.Items = inputs;
    const CanTp_ConfigType *const tables[] = { &CanTp_Config, &alternate,
                                               &CanTp_Config };
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    for (uint32 i = 0u; i < 3u; ++i) {
        if (i != 0u) {
            CanTp_Shutdown();
            CanTp_MainFunction();
        }
        CanTp_Init(tables[i]);
        receive_quota_ff(5u);
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.writes);
        TEST_ASSERT_EQUAL_UINT32(3u, peer.size);
        TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
        TEST_ASSERT_EQUAL_UINT8(i == 1u ? 3u : 0u, peer.data[1]);
        TEST_ASSERT_EQUAL_UINT8(i == 1u ? 0xF3u : 0u, peer.data[2]);
        CanTp_TxConfirmation(0u, E_OK);
        receive(5u, cf, sizeof(cf));
        TEST_ASSERT_EQUAL_UINT32(i + 1u, peer.received);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_BS, 7u));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* A shorter period still meets the peer budgets but would slow down
 * every deadline on the fixed 1 ms task. @see ECUC_CanTp_00240 */
static void init_bad_period(const CanTp_ConfigType *cfg)
{
    static CanTp_ConfigType bad;
    bad = *cfg;
    bad.PeriodUs = 500u;
    CanTp_Init(&bad);
}

/* TP-44. Reach exactly 90% on just one side. The Rx budget includes
 * N_Ar. Two delays of 650 us bring Tx to 6300 us while Rx still fits.
 * @see ECUC_CanTp_00245, ECUC_CanTp_00263, ECUC_CanTp_00265 */
static void init_bad_budget(boolean receive_side)
{
    static CanTp_ConfigType bad;
    static CanTp_RxNSduType inputs[2];
    bad = CanTp_Config;
    if (receive_side) {
        (void)memcpy(inputs, rx, sizeof(inputs));
        inputs[0].NbrUs = 9000u;
        bad.Rx = (CanTp_RxTableType)CANTP_TABLE(inputs);
    } else {
        bad.JitterUs = 650u;
    }
    CanTp_Init(&bad);
}

/* ADR-23/29. Change one sparse ID or callback on the other channel.
 * Keep the active request and the queued successor intact. */
static void init_bad_sender(PduIdType id, PduIdType callback)
{
    static CanTp_ConfigType bad;
    static CanTp_TxNSduType invalid[5];
    (void)memcpy(invalid, tx, sizeof(invalid));
    invalid[4].Link.Id = id;
    invalid[4].Link.CallbackId = callback;
    bad = CanTp_Config;
    bad.Tx = (CanTp_TxTableType)CANTP_TABLE(invalid);
    CanTp_Init(&bad);
}

/* The spare Tx frame must not take the shared data and FC endpoint. */
static void init_bad_endpoint(void)
{
    static CanTp_ConfigType bad;
    static CanTp_FrameType invalid[2];
    (void)memcpy(invalid, frames, sizeof(invalid));
    invalid[1].LSduRId = invalid[0].LSduRId;
    bad = CanTp_Config;
    bad.TxFrames = (CanTp_FrameTableType)CANTP_TABLE(invalid);
    CanTp_Init(&bad);
}

#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
/* TP-44. Reject a budget one tick before the original N_Ar or N_Cr
 * deadline. Neither rejection nor a late CTS confirmation may renew it.
 * @see SWS_CanTp_00311, SWS_CanTp_00313, SWS_CanTp_00362, SWS_CanTp_00366 */
static void check_rx_deadline(boolean awaiting_cts)
{
    const uint32 before = peer.received;
    const uint32 writes = peer.writes;
    const uint32 ticks = awaiting_cts ? 3u : 7u;
    host_det_clear();
    peer.events = 0u;
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(writes + 1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
    if (!awaiting_cts) {
        CanTp_TxConfirmation(0u, E_OK);
    }
    for (uint32 i = 1u; i < ticks; ++i) {
        CanTp_MainFunction();
    }
    init_bad_budget(awaiting_cts);
    TEST_ASSERT_EQUAL_UINT32(before, peer.received);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
    peer.rx_timeout = TRUE;
    CanTp_MainFunction();
    peer.rx_timeout = FALSE;
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.received);
    report(0u, 0x06u,
           awaiting_cts ? CANTP_E_CANTPNAR_TIMEOUT_OCCURRED
                        : CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_RX_COM);
    if (awaiting_cts) {
        CanTp_TxConfirmation(0u, E_OK);
    }
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(before + 1u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(writes + 1u, peer.writes);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
#if defined(TEST_SEV_ALL)
    TEST_ASSERT_EQUAL_UINT32(1u, peer.events);
    TEST_ASSERT_EQUAL_UINT16(awaiting_cts ? IdsMConf_IdsMEvent_Ar
                                          : IdsMConf_IdsMEvent_Cr,
                             peer.event_id);
#else
    TEST_ASSERT_EQUAL_UINT32(0u, peer.events);
#endif /* TEST_SEV_ALL */
}

/* TP-42/44, ADR-29. Reject tables while awaiting CTS confirmation and
 * again while waiting for the CF. Keep the original N_Bs and its queue.
 * @see SWS_CanTp_00008, SWS_CanTp_00164, ECUC_CanTp_00240 */
static void check_rejected_tables(boolean fd)
{
    if (fd) {
        use_fd_eight();
    }
    CanTp_Init(&CanTp_Config);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_BS, 7u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_STMIN, 0xF2u));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 12u, NULL_PTR));
    CanTp_TxConfirmation(0u, E_OK);
    send_one(SECOND);
    receive_quota_ff(5u);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.writes);
    TEST_ASSERT_EQUAL_UINT8(0x30u, peer.data[0]);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    TEST_ASSERT_EQUAL_UINT8(7u, peer.data[1]);
    TEST_ASSERT_EQUAL_UINT8(0xF2u, peer.data[2]);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    CanTp_MainFunction();
    init_bad_budget(TRUE);
    init_bad_period(&CanTp_Config);
    init_bad_endpoint();
    CanTp_TxConfirmation(0u, E_OK);
    CanTp_MainFunction();
    init_bad_budget(FALSE);
    init_bad_period(&CanTp_Config);
    init_bad_sender(SECOND, tx[4].Link.CallbackId);
    init_bad_sender(OTHER, tx[1].Link.CallbackId);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.received);
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(5u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
#if ((CANTP_CHANGE_PARAMETER_API) == STD_ON) && \
    ((CANTP_READ_PARAMETER_API) == STD_ON)
    uint16 value = 0u;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(7u, value);
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(0xF2u, value);
#endif /* ChangeParameter and ReadParameter enabled */
    for (uint32 i = 0u; i < 3u; ++i) {
        CanTp_MainFunction();
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    CanTp_MainFunction();
    result(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(3u, peer.writes);
    CanTp_TxConfirmation(0u, E_OK);
    result(1u, E_OK);
    check_bs_event();
    check_rx_deadline(TRUE);
    check_rx_deadline(FALSE);
}

static void test_rejected_tables(void)
{
    check_rejected_tables(FALSE);
    CanTp_Shutdown();
    reset_peer();
    check_rejected_tables(TRUE);
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */

/* TP-41/42. The callers keep the same sparse IDs and start both senders
 * before either expires. Change only the N_Bs values while off. The
 * earlier failure must follow the shorter timeout on either channel.
 * @see SWS_CanTp_00285, SWS_CanTp_00286, SWS_CanTp_00340, ECUC_CanTp_00264,
 *      SWS_CanTp_00164, ECUC_CanTp_00240 */
static void check_channel_timing(boolean fd)
{
    static CanTp_ConfigType alternate;
    static CanTp_TxNSduType outputs[5];
    if (fd) {
        use_fd_eight();
    }
    tx[0].NbsUs = 2500u;
    alternate = CanTp_Config;
    (void)memcpy(outputs, tx, sizeof(outputs));
    alternate.Tx.Items = outputs;
    outputs[0].NbsUs = 6000u;
    outputs[4].NbsUs = 2500u;
    for (uint32 i = 0u; i < 2u; ++i) {
        if (i != 0u) {
            CanTp_Shutdown();
            host_det_clear();
            peer.events = 0u;
        }
        const CanTp_ConfigType *const cfg =
            (i == 0u) ? &CanTp_Config : &alternate;
        CanTp_Init(cfg);
        TEST_ASSERT_EQUAL(E_OK, request(FIRST, 12u, NULL_PTR));
        CanTp_TxConfirmation(0u, E_OK);
        TEST_ASSERT_EQUAL(E_OK, request(OTHER, 12u, NULL_PTR));
        CanTp_TxConfirmation(0u, E_OK);
        const uint32 early = (i == 0u) ? 0u : 4u;
        const uint32 late = (i == 0u) ? 4u : 0u;
        /* A simulated free-running timer advances in 250 us steps. */
        for (uint32 us = 250u; us <= 6000u; us += 250u) {
            if ((us % (CANTP_MAIN_FUNCTION_PERIOD_US)) == 0u) {
                CanTp_MainFunction();
            }
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
            /* Reject a replacement without restarting either N_Bs. */
            if (us == 2000u) {
                init_bad_period(cfg);
            }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
            const uint32 failures =
                (us < 3000u) ? 0u : ((us < 6000u) ? 1u : 2u);
            TEST_ASSERT_EQUAL_UINT32(2u * failures, host_det_count());
            TEST_ASSERT_EQUAL_UINT32(i + ((us >= 3000u) ? 1u : 0u),
                                     peer.results[early]);
            TEST_ASSERT_EQUAL_UINT32(i + ((us == 6000u) ? 1u : 0u),
                                     peer.results[late]);
            if ((us == 3000u) || (us == 6000u)) {
                const uint32 index = (us == 3000u) ? 0u : 2u;
                report(index, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
                report(index + 1u, 0x06u, CANTP_E_TX_COM);
                TEST_ASSERT_EQUAL(E_NOT_OK,
                                  peer.last[(us == 3000u) ? early : late]);
                check_bs_event();
                peer.events = 0u;
            }
        }
        TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    }
}

static void test_channel_timing(void)
{
    check_channel_timing(FALSE);
    CanTp_Shutdown();
    reset_peer();
    check_channel_timing(TRUE);
}

static void test_postbuild(void)
{
    check_postbuild(FALSE);
    CanTp_Shutdown();
    reset_peer();
    check_postbuild(TRUE);
}

/* PTX-01/18. Hold the channel on FC so reset has no lower confirmation
 * to drain. An oversized table must not erase the valid queue. */
static void hold_queue(void)
{
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_EQUAL(E_OK, request(FIRST, 8u, NULL_PTR));
    CanTp_TxConfirmation(0u, E_OK);
    send_one(SECOND);
}

static const CanTp_ConfigType oversized = { .PeriodUs = 1000u,
                                            .ChannelCount = 2u,
                                            .FlexibleDataRate = TRUE,
                                            .RxFrames = CANTP_TABLE(incoming),
                                            .TxFrames = CANTP_TABLE(frames),
                                            .Tx = CANTP_TABLE(extra) };

static void test_reset(void)
{
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&oversized));
    hold_queue();
    CanTp_Shutdown();
    hold_queue();
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    CanTp_Init(&oversized);
    init_bad_sender(OTHER, 5u);
    init_bad_period(&CanTp_Config);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(FIRST));
    TEST_ASSERT_EQUAL_UINT8(1u, peer.data[1]);
    CanTp_TxConfirmation(0u, E_OK);
    result(1u, E_OK);
    CanTp_Shutdown();
    (void)memset(&peer, 0, sizeof(peer));
    hold_queue();
    CanTp_Init(&CanTp_Config);
#else
    CanTp_Shutdown();
    CanTp_Init(&CanTp_Config);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    send_one(FIRST);
    CanTp_TxConfirmation(0u, E_OK);
    result(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.copies[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.results[1]);
}

#if (CANTP_DEV_ERROR_DETECT) == STD_ON
/* The parent checks the service, error and nonreturning host stop. */
static void development_stop(const char *mode, boolean fd)
{
    static const Det_HookType hooks[1] = { &host_det_print };
    static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    Det_Init(&config);
    Det_Start();
    configure();
    if (fd) {
        use_fd_eight();
    }
    tx[3].Link.Format = CANTP_EXTENDED;
    tx[3].Link.NSa.Present = TRUE;
    tx[3].Link.NTa.Present = TRUE;
    tx[3].Link.Generic = TRUE;
    hold_queue();
    const boolean rx_budget = strcmp(mode, "rx_budget") == 0;
    const boolean tx_budget = strcmp(mode, "tx_budget") == 0;
    if (fd || rx_budget || tx_budget) {
        /* ADR-29/TP-44. Keep CTS outstanding for an endpoint alias or
         * invalid Rx budget. Check Tx while waiting for the first CF. */
        receive_quota_ff(5u);
        if ((peer.writes != 2u) || (peer.data[0] != 0x30u)) {
            return;
        }
        if ((strcmp(mode, "duplicate_endpoint") != 0) && !rx_budget) {
            CanTp_TxConfirmation(0u, E_OK);
        }
    }
    if (strcmp(mode, "metadata") == 0) {
        (void)request(FOURTH, 1u, NULL_PTR);
    } else if (strcmp(mode, "repeat") == 0) {
        CanTp_Init(&CanTp_Config);
    } else if (strcmp(mode, "capacity") == 0) {
        CanTp_Init(&oversized);
    } else if (strcmp(mode, "callback") == 0) {
        init_bad_sender(OTHER, 5u);
    } else if (strcmp(mode, "duplicate_id") == 0) {
        init_bad_sender(SECOND, tx[4].Link.CallbackId);
    } else if (strcmp(mode, "duplicate_callback") == 0) {
        init_bad_sender(OTHER, tx[1].Link.CallbackId);
    } else if (strcmp(mode, "duplicate_endpoint") == 0) {
        init_bad_endpoint();
    } else if (strcmp(mode, "period") == 0) {
        init_bad_period(&CanTp_Config);
    } else if (rx_budget || tx_budget) {
        init_bad_budget(rx_budget);
    } else {
        /* Unknown modes must fail without the expected diagnostic. */
    }
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

int main(int argc, char **argv)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (argc == 2) {
        development_stop(argv[1], FALSE);
        return 1;
    }
    if ((argc == 3) && (strcmp(argv[1], "fd") == 0)) {
        development_stop(argv[2], TRUE);
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_fifo);
    RUN_TEST(test_shared_grants);
    RUN_TEST(test_shared_replies);
    RUN_TEST(test_pci_offsets);
    RUN_TEST(test_nested_requests);
    RUN_TEST(test_rejections);
    RUN_TEST(test_disabled_cancel);
    RUN_TEST(test_fd_disabled_cancel);
    RUN_TEST(test_shared_budget);
    RUN_TEST(test_classic_promotion);
    RUN_TEST(test_classic_wait_promotion);
    RUN_TEST(test_fd_promotion);
    RUN_TEST(test_fd_wait_promotion);
    RUN_TEST(test_classic_rx_first_cts);
    RUN_TEST(test_classic_rx_first_wait);
    RUN_TEST(test_classic_wait_restart);
    RUN_TEST(test_classic_wait_restart_expiry);
    RUN_TEST(test_fd_rx_first_cts);
    RUN_TEST(test_fd_rx_first_wait);
    RUN_TEST(test_fd_wait_restart);
    RUN_TEST(test_fd_wait_restart_expiry);
    RUN_TEST(test_distinct_promotion);
    RUN_TEST(test_early_promotion);
    RUN_TEST(test_blocked_promotion);
    RUN_TEST(test_cancelled_poll);
    RUN_TEST(test_late_frame);
    RUN_TEST(test_flow_expiry);
    RUN_TEST(test_short_classic_flow);
    RUN_TEST(test_short_fd_flow);
    RUN_TEST(test_classic_deadlines);
    RUN_TEST(test_fd_deadlines);
    RUN_TEST(test_queue_timeout);
    RUN_TEST(test_inline_queue_timeout);
#if defined(TEST_SEV_ALL)
    RUN_TEST(test_cancel_on_event);
    RUN_TEST(test_inline_cancel_on_event);
#endif /* TEST_SEV_ALL */
    RUN_TEST(test_copy_failure);
    RUN_TEST(test_inline);
    RUN_TEST(test_revoke);
    RUN_TEST(test_shared_data_confirmation);
    RUN_TEST(test_shared_fc_confirmation);
    RUN_TEST(test_late_overflow_failure);
    RUN_TEST(test_shared_overflow_quota);
    RUN_TEST(test_fd_shared_overflow_quota);
    RUN_TEST(test_inline_overflow_quota);
    RUN_TEST(test_fd_inline_overflow_quota);
    RUN_TEST(test_both_quotas_full);
    RUN_TEST(test_fd_both_quotas_full);
    RUN_TEST(test_nested_overflow_quota);
    RUN_TEST(test_fd_nested_overflow_quota);
    RUN_TEST(test_rejected_overflow_quota);
    RUN_TEST(test_fd_rejected_overflow_quota);
    RUN_TEST(test_shared_overflow_before_cts);
    RUN_TEST(test_shared_overflow_before_data);
    RUN_TEST(test_distinct_confirmation);
    RUN_TEST(test_distinct_fc_confirmation);
    RUN_TEST(test_deferred_budget);
    RUN_TEST(test_inline_final_cf);
    RUN_TEST(test_extended);
    RUN_TEST(test_mixed);
    RUN_TEST(test_normal_fixed);
    RUN_TEST(test_mixed29);
    RUN_TEST(test_queued_restart);
    RUN_TEST(test_specific_classic);
    RUN_TEST(test_specific_fd);
    RUN_TEST(test_wire_boundaries);
    RUN_TEST(test_postbuild);
    RUN_TEST(test_channel_timing);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_rejected_tables);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    RUN_TEST(test_nested_offer);
    RUN_TEST(test_reset);
    return UNITY_END();
}
