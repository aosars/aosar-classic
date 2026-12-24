/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_generic.c
 * @brief Generic addressing and padding at CanTp SDU and PDU boundaries.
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
#include "check_cantp.h"
#include "host_det.h"
#include "unity.h"

#include <string.h>

/* Serial loopback. Rebind only while stopped. Handle zero carries data,
 * one carries FC. Both directions share the same configured N_AI. */
static CanTp_FrameType frames[2];
static CanTp_RxNSduType rx[1];
static CanTp_TxNSduType tx[1];
/* Classical CAN first, then every supported FD capacity including 8. */
static const uint8 widths[9] = { 8u, 8u, 12u, 16u, 20u, 24u, 32u, 48u, 64u };
const CanTp_ConfigType CanTp_Config = { .PeriodUs = 1000u,
                                        .ChannelCount = 1u,
                                        .FlexibleDataRate = TRUE,
                                        .DynId = TRUE,
                                        .GenericConnections = TRUE,
                                        .RxFrames = CANTP_TABLE(frames),
                                        .TxFrames = CANTP_TABLE(frames),
                                        .Rx = CANTP_TABLE(rx),
                                        .Tx = CANTP_TABLE(tx) };

typedef struct
{
    PduIdType handle; /**< Frame index, also the LSduR handle here. */
    uint8 data[64];   /**< Wire bytes including any prefix and PCI. */
    uint32 length;    /**< Valid bytes in data. */
    uint8 id[4];      /**< CAN_ID_32 in platform order on dynamic frames. */
} Frame;

/* Reset for each binding. Callbacks copy their observations before
 * returning. The contention test saves one WAIT across a data write. */
static struct
{
    boolean initialized;  /**< Shutdown required only after successful setup. */
    boolean restarting;   /**< Next offer must follow an Rx failure. */
    Frame frame;          /**< Last write, valid until the next submission. */
    Frame grant;          /**< Copy of the second CTS for inline delivery. */
    boolean pending;      /**< Lower confirmation outstanding. */
    boolean echoCts;      /**< Deliver the confirmed CTS on Rx timeout. */
    boolean busy;         /**< Withhold Tx data without advancing the cursor. */
    uint32 length;        /**< Requested payload bytes, excluding address. */
    uint32 sent;          /**< Payload bytes provided to this sender. */
    uint32 initial;       /**< First grant. Zero selects the full SDU. */
    uint32 capacity;      /**< Total writable bytes including prior copies. */
    uint32 polls;         /**< Zero-length CopyRxData calls since setup. */
    uint32 copies;        /**< All CopyRxData and CopyTxData calls. */
    uint32 received;      /**< Bytes copied since the latest accepted offer. */
    uint8 tuple[5];       /**< Expected platform items for the next offer. */
    uint8 width;          /**< Configured N-SDU metadata bytes. */
    uint32 offers;        /**< StartOfReception calls since setup. */
    uint32 indications;   /**< Terminal Rx results since setup. */
    uint32 confirmations; /**< Terminal Tx results since setup. */
    Std_ReturnType rxResult; /**< Last Rx result if indications is nonzero. */
    Std_ReturnType txResult; /**< Last Tx result if confirmations is nonzero. */
} peer;

void setUp(void)
{
    host_det_clear();
    (void)memset(&peer, 0, sizeof(peer));
}

void tearDown(void)
{
    if (peer.initialized) {
        CanTp_Shutdown();
        peer.initialized = FALSE;
    }
    TEST_ASSERT_FALSE(host_det_overflowed());
}

Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_TRUE(TxPduId < 2u);
    TEST_ASSERT_NOT_NULL(PduInfoPtr);
    TEST_ASSERT_NOT_NULL(PduInfoPtr->SduDataPtr);
    TEST_ASSERT_TRUE(PduInfoPtr->SduLength <= frames[TxPduId].Length);
    TEST_ASSERT_TRUE(PduInfoPtr->SduLength <= sizeof(peer.frame.data));
    if (frames[TxPduId].CanId32) {
        TEST_ASSERT_NOT_NULL(PduInfoPtr->MetaDataPtr);
        (void)memcpy(peer.frame.id, PduInfoPtr->MetaDataPtr,
                     sizeof(peer.frame.id));
    } else {
        TEST_ASSERT_NULL(PduInfoPtr->MetaDataPtr);
    }
    peer.frame.handle = TxPduId;
    peer.frame.length = PduInfoPtr->SduLength;
    (void)memcpy(peer.frame.data, PduInfoPtr->SduDataPtr,
                 PduInfoPtr->SduLength);
    peer.pending = TRUE;
    return E_OK;
}

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(availableDataPtr);
    ++peer.copies;
    if (info->SduLength != 0u) {
        TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    }
    TEST_ASSERT_NULL(retry);
    TEST_ASSERT_NULL(info->MetaDataPtr);
    TEST_ASSERT_TRUE(peer.sent <= peer.length);
    TEST_ASSERT_TRUE(info->SduLength <= (peer.length - peer.sent));
    if (peer.busy) {
        /* CF2 still needs the last byte. Leave both outputs untouched. */
        TEST_ASSERT_EQUAL_UINT32(1u, info->SduLength);
        return BUFREQ_E_BUSY;
    }
    for (uint32 i = 0u; i < info->SduLength; ++i) {
        info->SduDataPtr[i] = (uint8)(peer.sent + i);
    }
    peer.sent += info->SduLength;
    *availableDataPtr = peer.length - peer.sent;
    return BUFREQ_OK;
}

void PduR_CanTpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    ++peer.confirmations;
    peer.txResult = result;
}

BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    if (info->SduLength != 0u) {
        TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    }
    /* This peer receives only SF/FF offers with a known total length. */
    TEST_ASSERT_TRUE(TpSduLength <= rx[0].Link.Length);
    if (peer.initial != 0u) {
        TEST_ASSERT_EQUAL_UINT32(peer.length, TpSduLength);
    }
    TEST_ASSERT_TRUE(info->SduLength <= TpSduLength);
    TEST_ASSERT_NOT_NULL(info->MetaDataPtr);
    TEST_ASSERT_TRUE(peer.width <= sizeof(peer.tuple));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(peer.tuple, info->MetaDataPtr, peer.width);
    /* Each accepted offer must first release the previous upper buffer. */
    TEST_ASSERT_EQUAL_UINT32(peer.offers, peer.indications);
    if (peer.restarting) {
        /* Both prefix-only restarts must fail the old buffer before
         * offering the replacement, including the final inline SF. */
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.rxResult);
    }
    ++peer.offers;
    peer.capacity = (peer.initial == 0u) ? TpSduLength : peer.initial;
    TEST_ASSERT_TRUE(peer.capacity <= TpSduLength);
    peer.received = 0u;
    *bufferSizePtr = peer.capacity;
    return BUFREQ_OK;
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(bufferSizePtr);
    ++peer.copies;
    if (info->SduLength != 0u) {
        TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    } else {
        TEST_ASSERT_NULL(info->SduDataPtr);
        ++peer.polls;
    }
    TEST_ASSERT_NULL(info->MetaDataPtr);
    TEST_ASSERT_TRUE(peer.received <= peer.capacity);
    TEST_ASSERT_TRUE(info->SduLength <= (peer.capacity - peer.received));
    for (uint32 i = 0u; i < info->SduLength; ++i) {
        TEST_ASSERT_EQUAL_UINT8(peer.received + i, info->SduDataPtr[i]);
    }
    peer.received += info->SduLength;
    *bufferSizePtr = peer.capacity - peer.received;
    return BUFREQ_OK;
}

static void echo(Frame *frame)
{
    const PduInfoType info = { .SduDataPtr = frame->data,
                               .SduLength = frame->length,
                               .MetaDataPtr =
                                   frames[0].CanId32 ? frame->id : NULL_PTR };
    CanTp_RxIndication(frame->handle, &info);
}

void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType result)
{
    TEST_ASSERT_EQUAL_UINT16(0u, id);
    if (peer.echoCts) {
        peer.echoCts = FALSE;
        TEST_ASSERT_EQUAL(E_NOT_OK, result);
        TEST_ASSERT_EQUAL_UINT32(peer.indications, peer.confirmations);
        TEST_ASSERT_FALSE(peer.pending);
        echo(&peer.grant);
    }
    ++peer.indications;
    peer.rxResult = result;
}

/* ADR-10..12. Use physical PF, independent FC priority and defaults
 * distinct from the caller. Extended alone retains the configured
 * source as its reverse target. */
static void prepare_route(CanTp_FormatType format, boolean fd,
                          uint8 frame_bytes)
{
    const boolean wide =
        (format == CANTP_NORMALFIXED) || (format == CANTP_MIXED29BIT);
    const Can_IdType flags = fd ? AOSAR_CAN_FD_FLAG : 0u;
    const Can_IdType base =
        (format == CANTP_NORMALFIXED) ? 0x98DA0000u : 0x98CE0000u;
    const CanTp_FrameType data = { 0u, flags | (wide ? base : 0x321u),
                                   frame_bytes, wide };
    const CanTp_FrameType flow = {
        1u, flags | (wide ? (base ^ 0x04000000u) : 0x322u), 8u, wide
    };
    frames[0] = data;
    frames[1] = flow;
    const CanTp_ConnectionType link = { .Length = 128u,
                                        .FcSlot = 2u,
                                        .Format = format,
                                        .Generic = TRUE,
                                        .NSa = { 0x12u, TRUE },
                                        .NTa = { 0x34u, TRUE },
                                        .NAe = { 0x56u, TRUE } };
    const CanTp_RxNSduType input = { .Link = link,
                                     .NarUs = 2000u,
                                     .NbrUs = 4000u,
                                     .NcrUs = 7000u,
                                     .PeerNbsUs = 10000u };
    const CanTp_TxNSduType output = { .Link = link,
                                      .Tc = TRUE,
                                      .NasUs = 2000u,
                                      .NcsUs = 3000u,
                                      .NbsUs = 10000u,
                                      .PeerNcrUs = 7000u };
    rx[0] = input;
    tx[0] = output;
}

/* Keep the selected table alive through tearDown. */
static void start_route(const CanTp_ConfigType *cfg)
{
    const boolean wide = frames[0].CanId32;
    Aosar_TpBindingType in[1];
    Aosar_TpBindingType out[1];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(cfg, in, 1u, out, 1u));
    TEST_ASSERT_EQUAL_UINT8(cfg->RxFrames.Items[0].Length, in[0].FrameBytes);
    TEST_ASSERT_EQUAL_UINT8(cfg->TxFrames.Items[0].Length, out[0].FrameBytes);
    peer.width = in[0].AddressBytes;
    TEST_ASSERT_EQUAL_UINT8(peer.width, out[0].AddressBytes);
    /* The same admission checks run on targets without the host
     * route checker. A consistent but wrong frame layout must fail. */
    CanTp_ConfigType disabled = *cfg;
    disabled.GenericConnections = FALSE;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(&disabled));
    frames[0].CanId32 = !wide;
    frames[1].CanId32 = !wide;
    TEST_ASSERT_FALSE(CanTp_ValidateChannels(cfg));
    frames[0].CanId32 = wide;
    frames[1].CanId32 = wide;
    CanTp_Init(cfg);
    peer.initialized = TRUE;
}

static void bind_route(CanTp_FormatType format, boolean fd, uint8 frame_bytes)
{
    prepare_route(format, fd, frame_bytes);
    start_route(&CanTp_Config);
}

/* The host stores each uint16 item low byte first. Vary the tuple
 * between round trips and recycle caller storage after acceptance. */
static void submit(uint32 payloadBytes, uint8 target)
{
    const uint8 source = (uint8)(target - 1u);
    const uint8 tuple[5] = { source, 0u, target, 0u, (uint8)(target + 1u) };
    (void)memcpy(peer.tuple, tuple, sizeof(tuple));
    if (!frames[0].CanId32) {
        peer.tuple[0] = target;
    }
    uint8 items[5];
    (void)memcpy(items, peer.tuple, sizeof(items));
    peer.length = payloadBytes;
    peer.sent = 0u;
    const PduInfoType info = { .SduLength = payloadBytes,
                               .MetaDataPtr = items };
    TEST_ASSERT_EQUAL(E_OK, CanTp_Transmit(0u, &info));
    (void)memset(items, 0, sizeof(items));
}

/* Compare the frame item independently of the upper tuple. On FC
 * the priority comes from the reverse frame, not from the FF. */
static void take_result(Frame *frame, uint8 pci, Std_ReturnType result)
{
    const boolean flow = (pci == 0x30u) || (pci == 0x31u);
    const CanTp_FormatType format = rx[0].Link.Format;
    const uint32 offset = (format == CANTP_NORMALFIXED) ? 0u : 1u;
    TEST_ASSERT_TRUE(peer.pending);
    *frame = peer.frame;
    TEST_ASSERT_EQUAL_UINT16(flow ? 1u : 0u, frame->handle);
    TEST_ASSERT_TRUE(frame->length > offset);
    if (frames[0].CanId32) {
        const uint8 upper =
            (frames[0].CanId & AOSAR_CAN_FD_FLAG) != 0u ? 0xD8u : 0x98u;
        const uint8 item[4] = { peer.tuple[flow ? 2u : 0u],
                                peer.tuple[flow ? 0u : 2u],
                                format == CANTP_NORMALFIXED ? 0xDAu : 0xCEu,
                                flow ? (uint8)(upper ^ 4u) : upper };
        TEST_ASSERT_EQUAL_HEX8_ARRAY(item, frame->id, 4u);
    }
    if (offset != 0u) {
        const uint8 prefix = (flow && (format == CANTP_EXTENDED))
                                 ? 0x12u
                                 : peer.tuple[frames[0].CanId32 ? 4u : 0u];
        TEST_ASSERT_EQUAL_HEX8(prefix, frame->data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(pci, frame->data[offset]);
    peer.pending = FALSE;
    CanTp_TxConfirmation(frame->handle, result);
}

static void take(Frame *frame, uint8 pci)
{
    take_result(frame, pci, E_OK);
}

/* Vary exactly one applicable address field per injection. A wrong
 * peer must not copy bytes, grant a CF or terminate either direction. */
static void wrong_peer(const Frame *original)
{
    Frame frame = *original;
    const uint32 received = peer.received;
    const uint32 offers = peer.offers;
    const uint32 confirmations = peer.confirmations;
    const uint32 indications = peer.indications;
    if (frames[0].CanId32) {
        for (uint32 i = 0u; i < 2u; ++i) {
            frame.id[i] ^= 1u;
            echo(&frame);
            frame.id[i] ^= 1u;
        }
    }
    if (rx[0].Link.Format != CANTP_NORMALFIXED) {
        frame.data[0] ^= 1u;
        echo(&frame);
    }
    TEST_ASSERT_EQUAL_UINT32(received, peer.received);
    TEST_ASSERT_EQUAL_UINT32(offers, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(confirmations, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(indications, peer.indications);
    TEST_ASSERT_FALSE(peer.pending);
}
/* A two-CF transfer exposes both address reuse and SN progression. */
static void start_pair(Frame *ff, Frame *fc, uint8 target)
{
    const uint32 offset = (rx[0].Link.Format == CANTP_NORMALFIXED) ? 0u : 1u;
    submit(2u * ((uint32)frames[0].Length - offset - 1u), target);
    take(ff, 0x10u);
    echo(ff);
    take(fc, 0x30u);
}

static void wrong_flow(Frame *fc)
{
    const uint32 offset = (rx[0].Link.Format == CANTP_NORMALFIXED) ? 0u : 1u;
    for (uint8 status = 0x30u; status <= 0x32u; ++status) {
        fc->data[offset] = status;
        wrong_peer(fc);
    }
    fc->data[offset] = 0x30u;
}

/* ADR-10..14. Accept the correct CF and CTS after all mismatches. */
static void round_trip(uint8 target, Frame *sf, Frame *cf)
{
    submit(1u, target);
    take(sf, 1u);
    echo(sf);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    TEST_ASSERT_EQUAL(E_OK, peer.rxResult);
    TEST_ASSERT_EQUAL(E_OK, peer.txResult);
    Frame ff;
    Frame fc;
    start_pair(&ff, &fc, target);
    /* Changing the address cannot start a second session for this ID.
     * The original FC and both CFs must still use the accepted tuple.
     * @see SWS_CanTp_00206, SWS_CanTp_00287, SWS_CanTp_00334 */
    uint8 other[5];
    (void)memcpy(other, peer.tuple, sizeof(other));
    other[frames[0].CanId32 ? 2u : 0u] ^= 1u;
    const PduInfoType duplicate = { .SduLength = 1u, .MetaDataPtr = other };
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(0u, &duplicate));
    wrong_flow(&fc);
    echo(&fc);
    take(cf, 0x21u);
    wrong_peer(cf);
    echo(cf);
    CanTp_MainFunction();
    Frame last;
    take(&last, 0x22u);
    wrong_peer(&last);
    echo(&last);
    TEST_ASSERT_EQUAL_UINT32(peer.length, peer.sent);
    TEST_ASSERT_EQUAL_UINT32(peer.length, peer.received);
    TEST_ASSERT_EQUAL(E_OK, peer.rxResult);
    TEST_ASSERT_EQUAL(E_OK, peer.txResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void expect_error(size_t index, uint8 service, uint8 error)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANTP_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(service, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(error, event->error_id);
}

/* ADR-13..15. Replay valid frames one tick before the original
 * deadlines. A wrong WAIT can only be detected by the time of expiry. */
static void deadlines(Frame *sf, const Frame *cf)
{
    Frame ff;
    Frame fc;
    start_pair(&ff, &fc, 0x89u);
    for (uint32 i = 0u; i < 6u; ++i) {
        CanTp_MainFunction();
    }
    wrong_peer(sf);
    wrong_peer(&ff);
    wrong_peer(cf);
    if (frames[0].CanId32) {
        echo(sf);
        echo(&ff);
    }
    TEST_ASSERT_EQUAL_UINT32(5u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(5u, peer.indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.rxResult);
    expect_error(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    expect_error(1u, 0x06u, CANTP_E_RX_COM);
    CanTp_MainFunction();
    CanTp_MainFunction();
    wrong_flow(&fc);
    TEST_ASSERT_EQUAL_UINT32(4u, peer.confirmations);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(5u, peer.confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.txResult);
    expect_error(2u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    expect_error(3u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
}

/* ADR-15. Without frame metadata a matching FF can restart the
 * reception. A matching SF then replaces the second FF and completes. */
static void restart(Frame *sf)
{
    Frame ff;
    Frame fc;
    start_pair(&ff, &fc, 0x89u);
    peer.restarting = TRUE;
    echo(&ff);
    TEST_ASSERT_EQUAL_UINT32(6u, peer.indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.rxResult);
    take(&fc, 0x30u);
    echo(sf);
    TEST_ASSERT_EQUAL_UINT32(8u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(8u, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.received);
    TEST_ASSERT_EQUAL(E_OK, peer.rxResult);
    expect_error(4u, 0x42u, CANTP_E_COM);
    expect_error(5u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(6u, host_det_count());
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(0u));
    TEST_ASSERT_EQUAL_UINT32(6u, peer.confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.txResult);
}

/* ADR-04. Neither 16-bit item may spill into its neighbour. An
 * invalid request must leave the slot free for the first valid SF. */
static void reject_wide_items(void)
{
    uint8 items[5] = { 0u };
    const PduInfoType info = { .SduLength = 1u, .MetaDataPtr = items };
    for (uint32 i = 1u; i < peer.width; i += 2u) {
        items[i] = 1u;
        TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(0u, &info));
        items[i] = 0u;
    }
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(0u, peer.confirmations);
}

static void exercise(CanTp_FormatType format, uint8 tupleBytes)
{
    for (uint32 i = 0u; i < 2u; ++i) {
        bind_route(format, i != 0u, (i == 0u) ? 8u : 64u);
        TEST_ASSERT_EQUAL_UINT8(tupleBytes, peer.width);
        reject_wide_items();
        Frame sf;
        Frame cf;
        round_trip(0x45u, &sf, &cf);
        round_trip(0x89u, &sf, &cf);
        TEST_ASSERT_EQUAL_UINT32(4u, peer.offers);
        TEST_ASSERT_EQUAL_UINT32(4u, peer.indications);
        TEST_ASSERT_EQUAL_UINT32(4u, peer.confirmations);
        deadlines(&sf, &cf);
        if (!frames[0].CanId32) {
            restart(&sf);
        }
        if (i == 0u) {
            /* Release the Classical tables before rebinding them for FD.
             * Unity runs the final teardown after the FD case. */
            tearDown();
            setUp();
        }
    }
}

/* Check each result before a new transfer can overwrite it. */
static void completed(uint32 count, uint32 payload_bytes)
{
    TEST_ASSERT_EQUAL_UINT32(count, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(count, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(count, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(payload_bytes, peer.received);
    TEST_ASSERT_EQUAL(E_OK, peer.rxResult);
    TEST_ASSERT_EQUAL(E_OK, peer.txResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-35. Check every spare octet before changing it for the return trip.
 * No filler may reach CopyRxData or change FC processing.
 * @see SWS_CanTp_00059, SWS_CanTp_00116, SWS_CanTp_00351, ECUC_CanTp_00298 */
static void echo_padded(Frame *frame, uint32 used, uint32 wire, uint8 fill)
{
    TEST_ASSERT_EQUAL_UINT32(wire, frame->length);
    for (uint32 i = used; i < wire; ++i) {
        TEST_ASSERT_EQUAL_HEX8(fill, frame->data[i]);
        frame->data[i] = 0x5Au;
    }
    echo(frame);
}

/* TP-35. Run SF and FF/CTS/final CF on the same physical route.
 * For FD, ten occupied bytes always require DLC 9 (twelve bytes).
 * @see SWS_CanTp_00344, SWS_CanTp_00347, SWS_CanTp_00348,
 *      ECUC_CanTp_00249, ECUC_CanTp_00269 */
static void padding_transfer(boolean large, boolean pad, uint8 fill,
                             uint32 prior)
{
    const uint32 offset = rx[0].Link.Format == CANTP_NORMALFIXED ? 0u : 1u;
    const uint32 sf = large ? (8u - offset) : 2u;
    const uint32 used = large ? 10u : (offset + 3u);
    const uint32 wire = large ? 12u : (pad ? 8u : used);
    Frame frame;
    submit(sf, 0x34u);
    take(&frame, large ? 0u : 2u);
    if (large) {
        TEST_ASSERT_EQUAL_UINT8(sf, frame.data[offset + 1u]);
    }
    echo_padded(&frame, used, wire, fill);
    completed(prior + 1u, sf);

    const uint32 first = (uint32)frames[0].Length - offset - 2u;
    const uint32 total = first + (used - offset - 1u);
    submit(total, 0x34u);
    take(&frame, 0x10u);
    TEST_ASSERT_EQUAL_UINT32(frames[0].Length, frame.length);
    echo(&frame);
    take(&frame, 0x30u);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.data[offset + 1u]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.data[offset + 2u]);
    echo_padded(&frame, offset + 3u, pad ? 8u : (offset + 3u), fill);
    take(&frame, 0x21u);
    echo_padded(&frame, used, wire, fill);
    completed(prior + 2u, total);
}

static void check_padding(CanTp_FormatType format, boolean fd)
{
    static CanTp_ConfigType cfg;
    for (uint32 i = 0u; i < 3u; ++i) {
        const boolean pad = i != 0u;
        const uint8 fill = i == 1u ? 0u : 0xFFu;
        prepare_route(format, fd, fd ? 64u : 8u);
        rx[0].Link.Padding = pad;
        tx[0].Link.Padding = pad;
        cfg = CanTp_Config;
        cfg.PaddingByte = fill;
        start_route(&cfg);
        padding_transfer(FALSE, pad, fill, 0u);
        if (fd) {
            padding_transfer(TRUE, pad, fill, 2u);
        }
        if (i != 2u) {
            tearDown();
            setUp();
        }
    }
}

static void test_classic_padding(void)
{
    check_padding(CANTP_NORMALFIXED, FALSE);
}

static void test_fd_padding(void)
{
    check_padding(CANTP_MIXED29BIT, TRUE);
}

/* ADR-19. Use the short FD sender's frames unchanged on an FD route
 * allowing 64 bytes. A full intermediate CF exposes incorrect RX_DL.
 * @see SWS_CanTp_00350 */
static void short_fd(CanTp_FormatType format, Frame *sf, uint8 limit)
{
    const uint32 prior = peer.indications;
    Frame ff;
    Frame fc;
    Frame cf;
    Frame last;
    start_pair(&ff, &fc, 0x34u);
    echo(&fc);
    take(&cf, 0x21u);
    echo(&cf);
    CanTp_MainFunction();
    take(&last, 0x22u);
    echo(&last);
    TEST_ASSERT_EQUAL_UINT32(8u, cf.length);
    completed(prior + 1u, 2u * limit);
    tearDown();
    setUp();
    bind_route(format, TRUE, 64u);
    peer.tuple[0] = 0x33u;
    peer.tuple[2] = 0x34u;
    peer.tuple[4] = 0x35u;
    echo(sf);
    TEST_ASSERT_EQUAL_UINT32(limit, peer.received);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.indications);
    TEST_ASSERT_EQUAL(E_OK, peer.rxResult);
    echo(&ff);
    take(&fc, 0x30u);
    /* A valid FD size can still exceed the FF's negotiated RX_DL. */
    const uint32 received = peer.received;
    cf.length = 12u;
    echo(&cf);
    TEST_ASSERT_EQUAL_UINT32(received, peer.received);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.indications);
    cf.length = 8u;
    echo(&cf);
    TEST_ASSERT_EQUAL_UINT32(1u, peer.indications);
    echo(&last);
    TEST_ASSERT_EQUAL_UINT32(2u * limit, peer.received);
    TEST_ASSERT_EQUAL_UINT32(2u, peer.indications);
    TEST_ASSERT_EQUAL(E_OK, peer.rxResult);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* ADR-33..36. At the last N_Br poll, grant exactly the payload bytes
 * needed for CTS or keep the buffer one byte short to force WAIT.
 * Deliver an optional previous WAIT one tick after its confirmation.
 * @see SWS_CanTp_00166, SWS_CanTp_00224, SWS_CanTp_00325,
 *      SWS_CanTp_00341, SWS_CanTp_00364 */
static void poll_capacity(uint32 end, uint32 offset, boolean wait,
                          Frame *previous_wait)
{
    const uint32 prior = peer.indications;
    const uint32 polls = peer.polls;
    const uint32 received = peer.received;
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(end - 1u, peer.capacity);
    CanTp_MainFunction();
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(polls + 1u, peer.polls);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    if (previous_wait != NULL_PTR) {
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        echo(previous_wait);
    }
    if (!wait) {
        peer.capacity = end;
    }
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(polls + 2u, peer.polls);
    TEST_ASSERT_EQUAL_UINT32(received, peer.received);
    if (wait) {
        TEST_ASSERT_TRUE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
        expect_error(0u, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        TEST_ASSERT_FALSE(host_det_overflowed());
        host_det_clear();
        /* Rx monitors N_Ar without polling. Tx still ages N_Bs. */
        for (uint32 i = 0u; i < 2u; ++i) {
            CanTp_MainFunction();
            TEST_ASSERT_EQUAL_UINT32(polls + 2u, peer.polls);
        }
    }
    TEST_ASSERT_TRUE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(offset + 3u, peer.frame.length);
    TEST_ASSERT_EQUAL_UINT8(2u, peer.frame.data[offset + 1u]);
    TEST_ASSERT_EQUAL_UINT8(1u, peer.frame.data[offset + 2u]);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.offers);
}

/* ADR-33/34. Reverse the same tuple on every WAIT and CTS.
 * @see SWS_CanTp_00067, SWS_CanTp_00332 */
static void poll_block(uint32 end, uint32 offset, boolean wait)
{
    poll_capacity(end, offset, wait, NULL_PTR);
    Frame fc;
    take(&fc, wait ? 0x31u : 0x30u);
    echo(&fc);
}

typedef enum
{
    WAIT_AFTER_RX,   /**< Confirm when N_Ar expires, while N_Bs runs. */
    WAIT_AFTER_BOTH, /**< Confirm when N_Bs also expires. */
    WAIT_DELAYED,    /**< Wait 14 ticks, confirm and observe one idle tick. */
    WAIT_REUSE,      /**< Wait 14 ticks, confirm and reuse both handles now. */
    WAIT_CONTENDED   /**< Start another FF before confirming the old WAIT. */
} WaitTiming;

/* Both directions failed. Only a lower result may remain. */
static void expect_expired_pair(uint32 prior, uint32 copies, boolean pending)
{
    TEST_ASSERT_EQUAL(pending, peer.pending);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
}

/* ADR-39/44. Keep the WAIT or CTS outstanding after both expiries. */
static void hold_expired_fc(uint32 prior, uint32 copies)
{
    for (uint32 i = 0u; i < 14u; ++i) {
        CanTp_MainFunction();
        expect_expired_pair(prior, copies, TRUE);
    }
}

/* An FF on the data handle can proceed while the FC handle is occupied. */
static void start_short(uint32 total, uint32 offset, uint8 target)
{
    Frame frame;
    submit(total, target);
    take(&frame, 0x10u);
    TEST_ASSERT_EQUAL_UINT32(frames[0].Length, frame.length);
    TEST_ASSERT_EQUAL_UINT8(total, frame.data[offset + 1u]);
    echo(&frame);
}

/* A single CTS permits the final CF without another main tick. */
static void finish_short(uint32 count, uint32 total)
{
    Frame frame;
    take(&frame, 0x30u);
    echo(&frame);
    take(&frame, 0x21u);
    echo(&frame);
    completed(count, total);
    TEST_ASSERT_FALSE(peer.pending);
}

/* ADR-39. Save the lower WAIT without confirming it while the data
 * handle loops back a new FF. The new CTS must wait for release of
 * the same FC handle, then progress on the next main tick.
 * @see SWS_CanTp_00311, SWS_CanTp_00316 */
static void compete_wait(uint32 total, uint32 offset, Std_ReturnType result)
{
    const uint32 prior = peer.indications;
    const uint32 polls = peer.polls;
    const Frame held = peer.frame;
    peer.pending = FALSE;
    start_short(total, offset, 0x36u);
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.offers);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);

    const uint32 copies = peer.copies;
    peer.frame = held;
    peer.pending = TRUE;
    Frame wait;
    take_result(&wait, 0x31u, result);
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(polls, peer.polls);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(polls + 1u, peer.polls);
    TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.copies);
    finish_short(prior + 1u, total);
}

/* ADR-34..39/43/44. Withhold both confirmation and delivery of WAIT
 * or CTS. Here N_Ar expires before N_Bs. A late confirmation must
 * leave the sender deadline unchanged. */
static void expect_nar_timeout(uint32 prior, uint32 copies)
{
    TEST_ASSERT_TRUE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.indications);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.rxResult);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    expect_error(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
    expect_error(1u, 0x06u, CANTP_E_RX_COM);
}

static void expect_nbs_timeout(uint32 prior, uint32 copies, uint32 ticks_left,
                               boolean pending)
{
    for (uint32 elapsed = 0u; elapsed < ticks_left; ++elapsed) {
        TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.indications);
        TEST_ASSERT_EQUAL(pending, peer.pending);
        CanTp_MainFunction();
    }
    expect_expired_pair(prior, copies, pending);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.txResult);
    expect_error(2u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    expect_error(3u, 0x06u, CANTP_E_TX_COM);
}

/* ADR-34..39. Deliver one or two WAITs a tick after each confirmation.
 * Lose the next WAIT. Confirm it at Rx expiry, at Tx expiry or after
 * another 14 ticks. Neither result may revive a completed transfer.
 * @see SWS_CanTp_00311, SWS_CanTp_00315, SWS_CanTp_00316,
 *      SWS_CanTp_00362, SWS_CanTp_00363 */
static void expire_wait(uint32 total, uint32 offset, uint32 nbs_ticks,
                        uint32 delivered, Std_ReturnType late_result,
                        WaitTiming timing)
{
    const boolean after_tx = timing != WAIT_AFTER_RX;
    const uint32 prior = peer.indications;
    const uint32 polls = peer.polls;
    peer.initial = total - 1u;
    submit(total, 0x36u);
    Frame frame;
    take(&frame, 0x10u);
    echo(&frame);
    poll_capacity(total, offset, TRUE, NULL_PTR);
    for (uint32 i = 0u; i < delivered; ++i) {
        take(&frame, 0x31u);
        poll_capacity(total, offset, TRUE, &frame);
    }
    /* Include any copy made on the tick that expires N_Ar. */
    const uint32 copies = peer.copies;
    CanTp_MainFunction();
    expect_nar_timeout(prior, copies);
    if (!after_tx) {
        take_result(&frame, 0x31u, late_result);
    }
    /* Since the last WAIT, one N_Br tick and three N_Ar ticks elapsed.
     * Neither the diagnostic nor the callback may precede expiry. */
    expect_nbs_timeout(prior, copies, nbs_ticks - 4u, after_tx);
    if (after_tx && (timing != WAIT_AFTER_BOTH)) {
        hold_expired_fc(prior, copies);
    }
    if (after_tx && (timing != WAIT_CONTENDED)) {
        take_result(&frame, 0x31u, late_result);
        expect_expired_pair(prior, copies, FALSE);
        if (timing != WAIT_REUSE) {
            CanTp_MainFunction();
            expect_expired_pair(prior, copies, FALSE);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(polls + (2u * (delivered + 1u)), peer.polls);
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
    peer.initial = 0u;
    if (timing == WAIT_REUSE) {
        start_short(total, offset, 0x36u);
        finish_short(prior + 2u, total);
    } else if (timing == WAIT_CONTENDED) {
        compete_wait(total, offset, late_result);
    } else {
        /* No replacement in the other timing cases. */
    }
}

/* ADR-33..35. Two full CFs followed by a partial block. For FD widths
 * above eight, nine occupied bytes need twelve on the wire. Only
 * the final payload bytes count toward the second grant.
 * @see SWS_CanTp_00082, SWS_CanTp_00350, SWS_CanTp_00116 */
static void check_blocks(uint32 width, uint32 offset)
{
    const uint32 prior = peer.indications;
    const uint32 polls = peer.polls;
    const uint32 first = width - offset - 2u;
    const uint32 cf = width - offset - 1u;
    const uint32 boundary = first + (2u * cf);
    const uint32 used = (width > 8u) ? 9u : 5u;
    const uint32 total = boundary + (used - offset - 1u);
    TEST_ASSERT_TRUE(total <= 255u);
    peer.initial = boundary - 1u;
    submit(total, 0x35u);
    Frame frame;
    take(&frame, 0x10u);
    TEST_ASSERT_EQUAL_UINT32(width, frame.length);
    TEST_ASSERT_EQUAL_UINT8(total, frame.data[offset + 1u]);
    echo(&frame);
    TEST_ASSERT_EQUAL_UINT32(first, peer.received);
    poll_block(boundary, offset, FALSE);
    take(&frame, 0x21u);
    TEST_ASSERT_EQUAL_UINT32(width, frame.length);
    echo(&frame);
    TEST_ASSERT_EQUAL_UINT32(first + cf, peer.received);
    TEST_ASSERT_FALSE(peer.pending);
    CanTp_MainFunction();
    take(&frame, 0x22u);
    TEST_ASSERT_EQUAL_UINT32(width, frame.length);
    peer.capacity = total - 1u;
    echo(&frame);
    TEST_ASSERT_EQUAL_UINT32(boundary, peer.received);
    /* With six ticks of N_Bs, CTS would arrive at expiry unless the
     * second WAIT renewed the sender's deadline. */
    poll_block(total, offset, TRUE);
    poll_block(total, offset, TRUE);
    poll_block(total, offset, FALSE);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
    take(&frame, 0x23u);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    echo_padded(&frame, used, (width > 8u) ? 12u : 5u, 0u);
    completed(prior + 1u, total);
    TEST_ASSERT_EQUAL_UINT32(polls + 8u, peer.polls);
    TEST_ASSERT_FALSE(peer.pending);
    peer.initial = 0u;
}

/* ADR-19/33..39. FD at TX_DL 8 still uses the short SF encoding.
 * Supply the expected N_Bs tick independently of timer arithmetic.
 * @see SWS_CanTp_00354, ECUC_CanTp_00264 */
static void boundaries(boolean mixed, uint32 nbs_us, uint32 nbs_ticks)
{
    const uint32 offset = mixed ? 1u : 0u;
    const CanTp_FormatType format =
        mixed ? CANTP_MIXED29BIT : CANTP_NORMALFIXED;
    static const WaitTiming timings[5] = { WAIT_AFTER_RX, WAIT_AFTER_BOTH,
                                           WAIT_DELAYED, WAIT_REUSE,
                                           WAIT_CONTENDED };
    static CanTp_FrameType incoming[2];
    static CanTp_ConfigType cfg;
    for (uint32 i = 0u; i < 9u; ++i) {
        const uint32 frame_bytes = widths[i];
        const boolean large = frame_bytes > 8u;
        const uint8 limit = (uint8)(frame_bytes - offset - (large ? 2u : 1u));
        prepare_route(format, i != 0u, widths[i]);
        rx[0].Bs = 2u;
        rx[0].STmin = 1u;
        rx[0].WftMax = 3u;
        rx[0].NarUs = 3000u;
        rx[0].NbrUs = 5000u;
        rx[0].PeerNbsUs = nbs_us;
        tx[0].NbsUs = nbs_us;
        /* Up to 62 FF bytes, two 63-byte CFs and an eight-byte tail. */
        rx[0].Link.Length = 196u;
        tx[0].Link.Length = 196u;
        incoming[0] = frames[0];
        incoming[0].Length = (i == 0u) ? 8u : 64u;
        incoming[1] = frames[1];
        cfg = CanTp_Config;
        cfg.RxFrames = (CanTp_FrameTableType)CANTP_TABLE(incoming);
        start_route(&cfg);
        Frame sf;
        submit(limit, 0x34u);
        take(&sf, large ? 0u : limit);
        TEST_ASSERT_EQUAL_UINT32(frame_bytes, sf.length);
        if (large) {
            TEST_ASSERT_EQUAL_UINT8(limit, sf.data[offset + 1u]);
        }
        echo(&sf);
        completed(1u, limit);
        const uint32 total = (uint32)limit + 1u;
        start_short(total, offset, 0x34u);
        finish_short(2u, total);
        for (uint32 waits = 1u; waits <= 2u; ++waits) {
            for (uint32 j = 0u; j < 5u; ++j) {
                const WaitTiming timing = timings[j];
                expire_wait(total, offset, nbs_ticks, waits, E_OK, timing);
                expire_wait(total, offset, nbs_ticks, waits, E_NOT_OK, timing);
            }
        }
        check_blocks(frame_bytes, offset);
        if (i == 1u) {
            short_fd(format, &sf, limit);
        }
        if (i != 8u) {
            tearDown();
            setUp();
        }
    }
}

typedef enum
{
    CF_BUSY,        /**< All attempts before N_Cs expiry return BUSY. */
    CF_CONFIRMED,   /**< Confirm the retried CF one tick before N_As. */
    CF_LATE_OK,     /**< Return success after both peers time out. */
    CF_LATE_FAILURE /**< Return failure after both peers time out. */
} CfResult;

/* Probe the CanTp slot independently of the outstanding lower write.
 * @see SWS_CanTp_00075 */
static void expect_cf_held(void)
{
    const PduInfoType request = { .SduLength = peer.length,
                                  .MetaDataPtr = peer.tuple };
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(0u, &request));
    TEST_ASSERT_TRUE(peer.pending);
}

/* A confirmed CTS starts N_Cr even if the sender never sees the grant.
 * @see SWS_CanTp_00312, SWS_CanTp_00313, SWS_CanTp_00366 */
static void expect_ncr_timeout(uint32 prior, uint32 copies, boolean submitted,
                               uint32 rx_ticks_left)
{
    for (uint32 elapsed = 0u; elapsed < rx_ticks_left; ++elapsed) {
        if (submitted) {
            expect_cf_held();
        }
        TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
        TEST_ASSERT_EQUAL(submitted, peer.pending);
        CanTp_MainFunction();
    }
    expect_expired_pair(prior, copies, submitted);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.rxResult);
    expect_error(2u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    expect_error(3u, 0x06u, CANTP_E_RX_COM);
}

/* A withheld CF2 leaves the receiver waiting even after Tx has failed.
 * @see SWS_CanTp_00280, SWS_CanTp_00310,
 *      SWS_CanTp_00361, SWS_CanTp_00365 */
static void expect_cf_timeout(uint32 prior, uint32 copies, CfResult result,
                              uint32 rx_ticks_left)
{
    const boolean submitted = result != CF_BUSY;
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.txResult);
    expect_error(0u, 0x06u,
                 submitted ? CANTP_E_CANTPNAS_TIMEOUT_OCCURRED
                           : CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    expect_error(1u, 0x06u, CANTP_E_TX_COM);
    expect_ncr_timeout(prior, copies, submitted, rx_ticks_left);
    if (submitted) {
        Frame frame;
        expect_cf_held();
        take_result(&frame, 0x22u, result == CF_LATE_OK ? E_OK : E_NOT_OK);
        expect_expired_pair(prior, copies, FALSE);
    }
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
}

/* Check the complete unpadded CTS even on late lower failure. */
static void take_cts(Frame *frame, uint32 offset, uint8 bs, uint8 stmin,
                     Std_ReturnType result)
{
    take_result(frame, 0x30u, result);
    TEST_ASSERT_EQUAL_UINT32(offset + 3u, frame->length);
    TEST_ASSERT_EQUAL_UINT8(bs, frame->data[offset + 1u]);
    TEST_ASSERT_EQUAL_UINT8(stmin, frame->data[offset + 2u]);
}

/* ADR-40. CF1 starts both the separation interval and the local N_Cs.
 * Leave exactly one byte for CF2 on every frame width. STmin delays the
 * first attempt to tick two. BUSY permits one retry on tick three.
 * @see SWS_CanTp_00089, SWS_CanTp_00167, SWS_CanTp_00184,
 *      SWS_CanTp_00312, ECUC_CanTp_00252, ECUC_CanTp_00265 */
static void retry_cf(uint32 offset, CfResult result)
{
    const uint32 prior = peer.indications;
    const uint32 total = (2u * ((uint32)frames[0].Length - offset)) - 2u;
    Frame frame;
    start_short(total, offset, 0x38u);
    take_cts(&frame, offset, 2u, 2u, E_OK);
    echo(&frame);
    /* Separate CTS from CF1 by one tick to detect a stale N_Cr. */
    CanTp_MainFunction();
    TEST_ASSERT_TRUE(peer.pending);
    take(&frame, 0x21u);
    echo(&frame);
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(total - 1u, peer.sent);
    TEST_ASSERT_EQUAL_UINT32(total - 1u, peer.received);
    const uint32 copies = peer.copies;
    peer.busy = TRUE;
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
    TEST_ASSERT_FALSE(peer.pending);
    CanTp_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(total - 1u, peer.sent);
    TEST_ASSERT_FALSE(peer.pending);
    const boolean submitted = result != CF_BUSY;
    peer.busy = !submitted;
    CanTp_MainFunction();
    peer.busy = FALSE;
    TEST_ASSERT_EQUAL_UINT32(copies + 2u, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(submitted ? total : total - 1u, peer.sent);
    TEST_ASSERT_EQUAL(submitted, peer.pending);
    if (submitted) {
        TEST_ASSERT_EQUAL_UINT32(offset + 2u, peer.frame.length);
        TEST_ASSERT_EQUAL_UINT8(total - 1u, peer.frame.data[offset + 1u]);
    }
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());

    /* The fourth tick expires N_Cs only if the retry stayed busy.
     * A submitted CF gets a fresh two-tick N_As. */
    CanTp_MainFunction();
    if (submitted) {
        TEST_ASSERT_TRUE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        if (result == CF_CONFIRMED) {
            take(&frame, 0x22u);
            TEST_ASSERT_EQUAL_UINT32(copies + 2u, peer.copies);
            echo(&frame);
            TEST_ASSERT_FALSE(peer.pending);
            completed(prior + 1u, total);
            return;
        }
        CanTp_MainFunction();
    }
    /* N_Cr runs for seven ticks from CF1. */
    expect_cf_timeout(prior, copies + 2u, result, submitted ? 2u : 3u);
}

/* Round N_Cs and N_As to four and two ticks separately. A 6667 us
 * N_Cr is the smallest peer deadline that admits this budget.
 * @see ECUC_CanTp_00263, ECUC_CanTp_00265, ECUC_CanTp_00279 */
static void cf_deadlines(CanTp_FormatType format)
{
    const uint32 offset = (format == CANTP_NORMALFIXED) ? 0u : 1u;
    for (uint32 i = 0u; i < 9u; ++i) {
        if (i != 0u) {
            tearDown();
            setUp();
        }
        prepare_route(format, i != 0u, widths[i]);
        rx[0].Bs = 2u;
        rx[0].STmin = 2u;
        rx[0].NcrUs = 6667u;
        tx[0].NcsUs = 3001u;
        tx[0].NasUs = 1001u;
        tx[0].PeerNcrUs = 6667u;
        start_route(&CanTp_Config);
        retry_cf(offset, CF_BUSY);
        retry_cf(offset, CF_LATE_OK);
        retry_cf(offset, CF_LATE_FAILURE);
        retry_cf(offset, CF_CONFIRMED);
    }
}

static void test_normal_cf_deadlines(void)
{
    cf_deadlines(CANTP_NORMALFIXED);
}

static void test_mixed_cf_deadlines(void)
{
    cf_deadlines(CANTP_MIXED29BIT);
}

/* ADR-41..43. BS=1 puts a second CTS between CF1 and the final byte.
 * A reserved code injected into the first CTS binds the sender for
 * this SDU even though the second CTS carries the valid local value.
 * @see SWS_CanTp_00033, SWS_CanTp_00067, SWS_CanTp_00304,
 *      SWS_CanTp_00164, ECUC_CanTp_00252 */
static void queue_second_cts(uint32 offset, uint8 local_stmin,
                             uint8 first_stmin)
{
    const uint32 total = (2u * ((uint32)frames[0].Length - offset)) - 2u;
    Frame frame;
    start_short(total, offset, (first_stmin == local_stmin) ? 0x38u : 0x42u);
    take_cts(&frame, offset, 1u, local_stmin, E_OK);
    frame.data[offset + 2u] = first_stmin;
    echo(&frame);
    /* CF1 must be ready now. Delay its confirmation by one tick so
     * measuring STmin from submission would release CF2 too early. */
    TEST_ASSERT_TRUE(peer.pending);
    CanTp_MainFunction();
    const uint32 copies = peer.copies;
    take(&frame, 0x21u);
    const uint16 other = (local_stmin == 0u) ? 1u : 0u;
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(0u, TP_STMIN, other));
    uint16 value = other;
    TEST_ASSERT_EQUAL(E_OK, CanTp_ReadParameter(0u, TP_STMIN, &value));
    TEST_ASSERT_EQUAL_UINT16(local_stmin, value);
    echo(&frame);
    TEST_ASSERT_TRUE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(total - 1u, peer.sent);
    TEST_ASSERT_EQUAL_UINT32(total - 1u, peer.received);
    TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* Only the CF1 receive copy is due before the next grant. */
static void second_cts(Frame *cts, uint32 offset, uint8 local_stmin,
                       uint8 first_stmin, uint32 delay_ticks)
{
    queue_second_cts(offset, local_stmin, first_stmin);
    const uint32 copies = peer.copies;
    for (uint32 i = 0u; i < delay_ticks; ++i) {
        TEST_ASSERT_TRUE(peer.pending);
        CanTp_MainFunction();
    }
    take_cts(cts, offset, 1u, local_stmin, E_OK);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* Count only the residual gap after the second CTS reaches the sender. */
static void stmin_transfer(uint32 offset, uint8 local_stmin, uint8 first_stmin,
                           uint32 delay_ticks, uint32 remaining_ticks)
{
    const uint32 prior = peer.indications;
    Frame frame;
    second_cts(&frame, offset, local_stmin, first_stmin, delay_ticks);
    const uint32 copies = peer.copies;
    echo(&frame);
    for (uint32 elapsed = 0u; elapsed < remaining_ticks; ++elapsed) {
        TEST_ASSERT_FALSE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        CanTp_MainFunction();
    }
    TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    take(&frame, 0x22u);
    TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(offset + 2u, frame.length);
    echo(&frame);
    completed(prior + 1u, peer.length);
}

/* Bind only while stopped. The 100 us task resolves each wire gap. */
static void start_stmin(CanTp_FormatType format, uint32 index, uint32 ncs_us,
                        uint32 ncr_us)
{
    static CanTp_ConfigType timed;
    if (index != 0u) {
        tearDown();
        setUp();
    }
    timed = CanTp_Config;
    timed.PeriodUs = 100u;
    prepare_route(format, index != 0u, widths[index]);
    rx[0].Bs = 1u;
    rx[0].NcrUs = ncr_us;
    tx[0].NcsUs = ncs_us;
    tx[0].PeerNcrUs = 146667u;
    start_route(&timed);
}

/* A 100 us task distinguishes every encodable gap. The 127 ms fallback
 * reaches the final N_Cs tick. Reuse the same Rx row at another address
 * without a parameter change to check recovery after each reserved code.
 * @see SWS_CanTp_00091, SWS_CanTp_00303, SWS_CanTp_00338,
 *      ECUC_CanTp_00265, ISO 15765-2:2024 9.6.5.5 */
static void stmin_codes(CanTp_FormatType format)
{
    const uint32 offset = (format == CANTP_NORMALFIXED) ? 0u : 1u;
    for (uint32 i = 0u; i < 9u; ++i) {
        start_stmin(format, i, 127000u, 150000u);
        for (uint32 code = 0u; code <= 255u; ++code) {
            const boolean reserved =
                ((code > 0x7Fu) && (code < 0xF1u)) || (code > 0xF9u);
            const uint8 local = reserved ? 0xF3u : (uint8)code;
            TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_STMIN, local));
            if (reserved) {
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
                const uint16 invalid = (uint16)code;
                TEST_ASSERT_EQUAL(E_NOT_OK,
                                  CanTp_ChangeParameter(0u, TP_STMIN, invalid));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
                /* Compare adjacent codes with the same second CTS.
                 * 0x7F permits a shorter gap, 0x80 locks in 127 ms. */
                if (code == 0x80u) {
                    stmin_transfer(offset, local, 0x7Fu, 0u, 3u);
                }
                stmin_transfer(offset, local, (uint8)code, 0u, 1270u);
            }
            const uint32 ticks = (local <= 0x7Fu) ? ((uint32)local * 10u)
                                                  : ((uint32)local - 0xF0u);
            stmin_transfer(offset, local, local, 0u, ticks);
        }
    }
}

static void test_normal_stmin(void)
{
    stmin_codes(CANTP_NORMALFIXED);
}

static void test_mixed_stmin(void)
{
    stmin_codes(CANTP_MIXED29BIT);
}

/* ADR-43/44. Withhold the second CTS. Its late lower result must not
 * restart N_Bs or deliver the grant to the sender.
 * @see SWS_CanTp_00311, SWS_CanTp_00315, SWS_CanTp_00316,
 *      SWS_CanTp_00362, SWS_CanTp_00363,
 *      ECUC_CanTp_00277, ECUC_CanTp_00264 */
static void expire_second_cts(uint32 offset, Std_ReturnType result,
                              boolean after_both)
{
    const uint32 prior = peer.indications;
    queue_second_cts(offset, 0xF3u, 0x80u);
    const uint32 copies = peer.copies;
    for (uint32 tick = 0u; tick < 20u; ++tick) {
        TEST_ASSERT_TRUE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        CanTp_MainFunction();
    }
    expect_nar_timeout(prior, copies);
    /* N_Bs started at CF1 confirmation. 80 of its 100 ticks remain. */
    if (after_both) {
        expect_nbs_timeout(prior, copies, 80u, TRUE);
        hold_expired_fc(prior, copies);
    }
    Frame frame;
    take_cts(&frame, offset, 1u, 0xF3u, result);
    if (after_both) {
        expect_expired_pair(prior, copies, FALSE);
    } else {
        expect_nbs_timeout(prior, copies, 80u, FALSE);
    }
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
}

/* ADR-43/44. CF2 submitted on tick 1299 gets a fresh 20-tick N_As.
 * N_Cr has already been running since CTS confirmation.
 * @see SWS_CanTp_00075, SWS_CanTp_00089, SWS_CanTp_00090,
 *      SWS_CanTp_00310, SWS_CanTp_00361, ECUC_CanTp_00263 */
static void last_retry(uint32 offset, uint32 copies, CfResult result,
                       uint32 delivery_ticks)
{
    const uint32 prior = peer.indications;
    TEST_ASSERT_TRUE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(peer.length, peer.sent);
    TEST_ASSERT_EQUAL_UINT32(offset + 2u, peer.frame.length);
    TEST_ASSERT_EQUAL_UINT8(peer.length - 1u, peer.frame.data[offset + 1u]);
    for (uint32 elapsed = 0u; elapsed < 20u; ++elapsed) {
        if (elapsed != 0u) {
            CanTp_MainFunction();
        }
        TEST_ASSERT_TRUE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        TEST_ASSERT_EQUAL_UINT32(peer.length - 1u, peer.received);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    }
    if (result == CF_CONFIRMED) {
        Frame frame;
        take(&frame, 0x22u);
        TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.confirmations);
        TEST_ASSERT_EQUAL(E_OK, peer.txResult);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        echo(&frame);
        completed(prior + 1u, peer.length);
        TEST_ASSERT_EQUAL_UINT32(copies + 1u, peer.copies);
    } else {
        /* Deduct delivery time and 1299 + 20 ticks from N_Cr (1500). */
        CanTp_MainFunction();
        expect_cf_timeout(prior, copies, result, 181u - delivery_ticks);
    }
}

/* Confirm CTS one tick after CF1. Hold it up to the last tick before
 * N_Bs expires. STmin and N_Cr run while the sender awaits the grant. */
static void hold_cts(Frame *frame, uint32 offset, uint32 delivery_ticks)
{
    const uint32 prior = peer.indications;
    TEST_ASSERT_TRUE(delivery_ticks <= 98u);
    second_cts(frame, offset, 0xF3u, 0x80u, 1u);
    const uint32 copies = peer.copies;
    for (uint32 i = 0u; i < delivery_ticks; ++i) {
        CanTp_MainFunction();
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        TEST_ASSERT_FALSE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    }
}

/* ADR-44. Deliver the confirmed CTS just after the 100th main tick.
 * N_Bs has expired. N_Cr started one tick later than N_Bs.
 * @see SWS_CanTp_00057, SWS_CanTp_00312, SWS_CanTp_00315, SWS_CanTp_00316,
 *      SWS_CanTp_00363, ECUC_CanTp_00264, ECUC_CanTp_00279 */
static void expired_grant(uint32 offset)
{
    const uint32 prior = peer.indications;
    Frame frame;
    hold_cts(&frame, offset, 98u);
    const uint32 copies = peer.copies;
    CanTp_MainFunction();
    TEST_ASSERT_FALSE(peer.pending);
    TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
    TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
    TEST_ASSERT_EQUAL_UINT32(prior + 1u, peer.confirmations);
    TEST_ASSERT_EQUAL(E_NOT_OK, peer.txResult);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    expect_error(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    expect_error(1u, 0x06u, CANTP_E_TX_COM);
    echo(&frame);
    /* 99 ticks have elapsed since the second CTS confirmation. */
    expect_ncr_timeout(prior, copies, FALSE, 1401u);
    TEST_ASSERT_FALSE(host_det_overflowed());
    host_det_clear();
}

/* ADR-42..44. Delaying the grant must leave the full N_Cs budget.
 * @see SWS_CanTp_00167, SWS_CanTp_00184, SWS_CanTp_00312,
 *      ECUC_CanTp_00265, ECUC_CanTp_00279 */
static void delayed_busy(uint32 offset, uint32 delivery_ticks, CfResult result)
{
    const uint32 prior = peer.indications;
    const uint32 ready_tick = (result == CF_BUSY) ? 1300u : 1299u;
    Frame frame;
    hold_cts(&frame, offset, delivery_ticks);
    uint32 copies = peer.copies;
    peer.busy = TRUE;
    echo(&frame);
    for (uint32 tick = 0u; tick < ready_tick; ++tick) {
        if (tick >= (1269u - delivery_ticks)) {
            ++copies;
        }
        /* Both directions count copies. Exclude Rx polls and payload
         * copies so each increment proves a one-byte Tx attempt. */
        TEST_ASSERT_EQUAL_UINT32(copies, peer.copies);
        TEST_ASSERT_EQUAL_UINT32(0u, peer.polls);
        TEST_ASSERT_EQUAL_UINT32(peer.length - 1u, peer.received);
        TEST_ASSERT_EQUAL_UINT32(peer.length - 1u, peer.sent);
        TEST_ASSERT_FALSE(peer.pending);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.confirmations);
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        peer.busy = (tick + 1u) < ready_tick;
        CanTp_MainFunction();
    }
    if (result == CF_BUSY) {
        expect_cf_timeout(prior, copies, result, 200u - delivery_ticks);
    } else {
        TEST_ASSERT_EQUAL_UINT32(prior, peer.indications);
        last_retry(offset, copies + 1u, result, delivery_ticks);
    }
}

/* Repeat the same four outcomes and recovery for each delivery time. */
static void delayed_outcomes(uint32 offset, uint32 delivery_ticks)
{
    delayed_busy(offset, delivery_ticks, CF_BUSY);
    delayed_busy(offset, delivery_ticks, CF_CONFIRMED);
    delayed_busy(offset, delivery_ticks, CF_LATE_OK);
    delayed_busy(offset, delivery_ticks, CF_LATE_FAILURE);
    stmin_transfer(offset, 0xF3u, 0xF3u, 0u, 3u);
}

/* ADR-45. N_Cr starts on tick 1. Its 9801 us round up to 99 ticks.
 * Deliver the second CTS from the Rx failure callback, after the main
 * function ages N_Bs to zero but before it notifies the sender.
 * @see SWS_CanTp_00057, SWS_CanTp_00312, SWS_CanTp_00313,
 *      SWS_CanTp_00315, SWS_CanTp_00316, SWS_CanTp_00363, SWS_CanTp_00366 */
static void inline_cts(CanTp_FormatType format)
{
    const uint32 offset = (format == CANTP_NORMALFIXED) ? 0u : 1u;
    for (uint32 i = 0u; i < 9u; ++i) {
        start_stmin(format, i, 130000u, 9801u);
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_STMIN, 0xF3u));
        hold_cts(&peer.grant, offset, 98u);
        const uint32 copies = peer.copies;
        peer.echoCts = TRUE;
        CanTp_MainFunction();
        TEST_ASSERT_FALSE(peer.echoCts);
        TEST_ASSERT_EQUAL(E_NOT_OK, peer.rxResult);
        expect_error(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
        expect_error(1u, 0x06u, CANTP_E_RX_COM);
        expect_nbs_timeout(0u, copies, 0u, FALSE);
        TEST_ASSERT_FALSE(host_det_overflowed());
        host_det_clear();
        stmin_transfer(offset, 0xF3u, 0xF3u, 0u, 3u);
    }
}

static void test_normal_inline_cts(void)
{
    inline_cts(CANTP_NORMALFIXED);
}

static void test_mixed_inline_cts(void)
{
    inline_cts(CANTP_MIXED29BIT);
}

/* With N_Cs at 130 ms the 127 ms fallback ends before the deadline.
 * Replace a valid 0x7F with 0xF3 before, at and after the 300 us gap.
 * @see SWS_CanTp_00033, SWS_CanTp_00164, ECUC_CanTp_00252 */
static void delayed_cts(CanTp_FormatType format)
{
    const uint32 offset = (format == CANTP_NORMALFIXED) ? 0u : 1u;
    for (uint32 i = 0u; i < 9u; ++i) {
        start_stmin(format, i, 130000u, 150000u);
        TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(0u, TP_STMIN, 0xF3u));
        stmin_transfer(offset, 0xF3u, 0x7Fu, 1u, 2u);
        stmin_transfer(offset, 0xF3u, 0x7Fu, 2u, 1u);
        stmin_transfer(offset, 0xF3u, 0x7Fu, 3u, 0u);
        stmin_transfer(offset, 0xF3u, 0x7Fu, 4u, 0u);
        stmin_transfer(offset, 0xF3u, 0x80u, 1u, 1269u);
        stmin_transfer(offset, 0xF3u, 0x80u, 19u, 1251u);
        expire_second_cts(offset, E_OK, FALSE);
        expire_second_cts(offset, E_NOT_OK, FALSE);
        expire_second_cts(offset, E_OK, TRUE);
        expire_second_cts(offset, E_NOT_OK, TRUE);
        delayed_busy(offset, 0u, CF_BUSY);
        stmin_transfer(offset, 0xF3u, 0xF3u, 0u, 3u);
        delayed_outcomes(offset, 2u);
        expired_grant(offset);
        delayed_outcomes(offset, 98u);
    }
}

static void test_normal_delayed_cts(void)
{
    delayed_cts(CANTP_NORMALFIXED);
}

static void test_mixed_delayed_cts(void)
{
    delayed_cts(CANTP_MIXED29BIT);
}

static void test_normal_limits(void)
{
    boundaries(FALSE, 10000u, 10u);
}

static void test_mixed_limits(void)
{
    boundaries(TRUE, 10000u, 10u);
}

static void test_normal_wait_deadline(void)
{
    boundaries(FALSE, 6000u, 6u);
}

static void test_mixed_wait_deadline(void)
{
    boundaries(TRUE, 6000u, 6u);
}

static void test_normal_wait_6001_us(void)
{
    boundaries(FALSE, 6001u, 7u);
}

static void test_mixed_wait_6001_us(void)
{
    boundaries(TRUE, 6001u, 7u);
}

static void test_normal_wait_9999_us(void)
{
    boundaries(FALSE, 9999u, 10u);
}

static void test_mixed_wait_9999_us(void)
{
    boundaries(TRUE, 9999u, 10u);
}

static void test_normal_fixed(void)
{
    exercise(CANTP_NORMALFIXED, 4u);
}

static void test_mixed_29(void)
{
    exercise(CANTP_MIXED29BIT, 5u);
}

static void test_extended(void)
{
    exercise(CANTP_EXTENDED, 2u);
}

static void test_mixed_11(void)
{
    exercise(CANTP_MIXED, 1u);
}

int main(void)
{
    Det_Init(&host_det_config);
    Det_Start();
    UNITY_BEGIN();
    RUN_TEST(test_normal_fixed);
    RUN_TEST(test_mixed_29);
    RUN_TEST(test_extended);
    RUN_TEST(test_mixed_11);
    RUN_TEST(test_normal_limits);
    RUN_TEST(test_mixed_limits);
    RUN_TEST(test_normal_cf_deadlines);
    RUN_TEST(test_mixed_cf_deadlines);
    RUN_TEST(test_normal_stmin);
    RUN_TEST(test_mixed_stmin);
    RUN_TEST(test_normal_delayed_cts);
    RUN_TEST(test_mixed_delayed_cts);
    RUN_TEST(test_normal_inline_cts);
    RUN_TEST(test_mixed_inline_cts);
    RUN_TEST(test_normal_wait_deadline);
    RUN_TEST(test_mixed_wait_deadline);
    RUN_TEST(test_normal_wait_6001_us);
    RUN_TEST(test_mixed_wait_6001_us);
    RUN_TEST(test_normal_wait_9999_us);
    RUN_TEST(test_mixed_wait_9999_us);
    RUN_TEST(test_classic_padding);
    RUN_TEST(test_fd_padding);
    return UNITY_END();
}
