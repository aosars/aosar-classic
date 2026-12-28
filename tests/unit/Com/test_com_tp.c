/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_tp.c
 * @brief Drive buffered Com reception through PduR from a TP peer.
 */
/* Select the TP fixture before Com.h includes the ECU configuration. */
#include "tp/Com_Cfg.h"
#include "tp/PduR_Cfg.h"
#include "CanTp_Cfg.h"
#include "PduR.h"
#include "PduR_CanTp.h"
#include "PduR_LSduR.h"
#include "PduR_RxConfig.h"
#include "CanTp_Config.h"
#include "check_cantp.h"
#include "tp_routes.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_GroupConfig.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "host_det.h"
#include "host_schm.h"
#include "unity.h"

#include <stdint.h>
#include <string.h>

enum
{
    NORMAL,
    FIXED,
    DIRECT_RX,
    DEFERRED_RX
};
enum
{
    FRAME,
    BLOCK,
    STATE,
    LEVEL,
    STREAM,
    LEFT,
    RIGHT,
    COUNT,
    TAIL,
    TP_SIGNAL_COUNT
};

/* TP-04. Local callback IDs differ from the lower and Com handles. */
enum
{
    ROUTE_DIRECT,
    ROUTE_DEFERRED,
    ROUTE_FIXED
};
const PduIdType PduR_RxDestinations[PDUR_RX_ROUTE_COUNT] = { NORMAL };
const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;
const PduR_TpRxRouteType PduR_TpRxRoutes[PDUR_TP_RX_ROUTE_COUNT] = {
    [ROUTE_DIRECT] = { DIRECT_RX, TRUE },
    [ROUTE_DEFERRED] = { DEFERRED_RX, TRUE },
    [ROUTE_FIXED] = { FIXED, FALSE }
};
const Aosar_TpBindingType Aosar_TpRxBindings[CANTP_RX_NSDU_COUNT] = {
    [0] = { ROUTE_FIXED, 12u, 0u, 8u, AOSAR_TP_TX_FC },
    [2] = { ROUTE_DEFERRED, 516u, 5u, 64u, AOSAR_TP_TX_FC },
    [3] = { ROUTE_DIRECT, 516u, 1u, 64u, AOSAR_TP_TX_FC }
};

/* The host stores each 16-bit address in little-endian order. */
static const Com_MetaDataValueType frame_id = { { 0x23u, 1u, 0u, 0u, 0u } };
static const Com_MetaDataValueType address = { { 9u, 0u, 7u, 0u, 8u } };
static const Com_MetaDataConfigType can_id = {
    0u, &frame_id, { COM_CAN_ID_32, COM_NO_ITEM, COM_NO_ITEM }
};
static const Com_MetaDataConfigType extension = {
    1u, &address, { COM_ADDRESS_EXTENSION_8, COM_NO_ITEM, COM_NO_ITEM }
};
static const Com_MetaDataConfigType mixed = {
    2u,
    &address,
    { COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16, COM_ADDRESS_EXTENSION_8 }
};

const Com_RxIPduConfigType Com_RxIPdus[COM_RX_IPDU_COUNT] = {
    { .Layout = { 1u, 0u, 1u, COM_NORMAL }, .MetaData = &can_id },
    { .Layout = { 12u, 1u, 1u, COM_TP }, .TpSlot = 1u, .CalloutSlot = 1u },
    { .Layout = { 516u, 2u, 3u, COM_TP },
      .TpSlot = 2u,
      .CalloutSlot = 1u,
      .MetaData = &extension,
      .TpAddressLength = 1u },
    { .Layout = { 516u, 5u, 4u, COM_TP },
      .TpSlot = 3u,
      .CalloutSlot = 1u,
      .MetaData = &mixed,
      .TpAddressLength = 5u,
      .DeferredSlot = 1u,
      .SignalProcessing = COM_DEFERRED },
};
const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;
const Com_IpduGroupConfigType Com_IpduGroups[COM_IPDU_GROUP_COUNT] = {
    { COM_GROUP_RX, 0u, 3u }
};
const PduIdType Com_IpduGroupMembers[COM_IPDU_GROUP_REF_COUNT] = { FIXED,
                                                                   DEFERRED_RX,
                                                                   DIRECT_RX };
const Com_SignalGroupConfigType
    Com_RxSignalGroups[COM_RX_SIGNAL_GROUP_COUNT] = { { 5u, 2u, 0u, 0u } };
const uint16 Com_RxShadowSlots[COM_RX_METADATA_SHADOW_COUNT] = { 1u };
const Com_SignalIdType Com_RxSignalRefs[COM_RX_SIGNAL_COUNT] = {
    FRAME, BLOCK, STATE, LEVEL, STREAM, LEFT, RIGHT, COUNT, TAIL
};
static const Com_ArrayConfigType fixed_block = { .Length = 12u };
static const Com_ArrayConfigType dynamic = { .Length = 512u };
const Com_SignalConfigType Com_RxSignalConfigs[COM_RX_SIGNAL_COUNT] = {
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &fixed_block },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 1u, NULL_PTR },
    { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 2u, NULL_PTR },
    { 32u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &dynamic },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 3u, NULL_PTR },
    { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 4u, NULL_PTR },
    { 16u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 5u, NULL_PTR },
    { 32u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &dynamic }
};
const Com_RxFilterType Com_RxFilters[COM_RX_SIGNAL_COUNT] = {
    [LEFT] = { .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_X,
               .Params.Masked = { .Mask = 255, .X = 42 } }
};
const Com_RxInvalidConfigType Com_RxInvalid[COM_RX_SIGNAL_COUNT] = {
    [STATE] = { .Action = COM_INVALID_NOTIFY,
                .InvalidValue = 255u,
                .Handle = STATE },
    [LEVEL] = { .Action = COM_INVALID_REPLACE, .InvalidValue = 255u },
    [LEFT] = { .Action = COM_INVALID_NOTIFY,
               .InvalidValue = 255u,
               .CallbackIndex = 1u,
               .Handle = 0xFFFFu },
    [RIGHT] = { .Action = COM_INVALID_NOTIFY, .InvalidValue = 254u },
    [COUNT] = { .Action = COM_INVALID_REPLACE, .InvalidValue = 255u }
};
const Com_RxPolicyType Com_RxPolicies[COM_RX_SIGNAL_COUNT] = {
    [STATE] = { .HasUpdateBit = TRUE,
                .UpdateBitPosition = 24u,
                .FirstTimeoutTicks = 2u,
                .TimeoutTicks = 3u,
                .Notify = TRUE,
                .Handle = STATE },
    [LEVEL] = { .FirstTimeoutTicks = 3u,
                .TimeoutTicks = 6u,
                .Notify = TRUE,
                .Handle = LEVEL },
    [STREAM] = { .FirstTimeoutTicks = 7u, .TimeoutTicks = 4u },
    [LEFT] = { .HasUpdateBit = TRUE,
               .UpdateBitPosition = 24u,
               .FirstTimeoutTicks = 5u,
               .TimeoutTicks = 3u,
               .Notify = TRUE,
               .Handle = LEFT },
    [TAIL] = { .HasUpdateBit = TRUE, .UpdateBitPosition = 25u }
};
const Com_RxAckConfigType Com_RxAcks[COM_RX_SIGNAL_COUNT] = {
    [STATE] = { .Notify = TRUE, .Handle = STATE },
    [LEFT] = { .Notify = TRUE, .Handle = LEFT }
};

/* Reset between cases. The hook records the assembled SDU before publication.
 * Each acknowledgement samples data and its address outside RxSignal. */
static struct
{
    unsigned hooks;       /**< Completed SDUs reaching the hook. */
    boolean veto;         /**< Reject the next completed SDU. */
    PduLengthType length; /**< Bytes seen at the last hook. */
    uint8 address[5];     /**< Last borrowed address copied by the hook. */
    unsigned invalid[TP_SIGNAL_COUNT]; /**< NOTIFY calls by lead handle. */
    unsigned expired[TP_SIGNAL_COUNT]; /**< Timeouts by lead handle. */
    unsigned acks;   /**< Number of immediate or deferred notifications. */
    uint8 values[4]; /**< Values observed inside the first callbacks. */
    uint8 ids[4];    /**< Corresponding first address bytes. */
} events;

static boolean observe(PduIdType id, const PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++events.hooks;
    events.length = pdu->SduLength;
    if (id == FIXED) {
        TEST_ASSERT_NULL(pdu->MetaDataPtr);
    } else {
        TEST_ASSERT_NOT_NULL(pdu->MetaDataPtr);
        (void)memcpy(events.address, pdu->MetaDataPtr,
                     Com_RxIPdus[id].TpAddressLength);
    }
    return !events.veto;
}

static void ack(CbkHandleIdType handle)
{
    uint8 bytes[5];
    uint8 value;
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (handle == LEFT) {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(0u));
    }
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalWithMetaData(handle, &value, bytes));
    if (events.acks < sizeof(events.values)) {
        events.values[events.acks] = value;
        events.ids[events.acks] = bytes[0];
    }
    ++events.acks;
}

static void invalid(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(STATE, handle);
    ++events.invalid[STATE];
}

/* Neither the group ID nor either signal ID is the user handle. */
static void invalid_group(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(0xFFFFu, handle);
    ++events.invalid[LEFT];
}

static void timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    ++events.expired[handle];
}

const Com_RxIpduCalloutType Com_RxIpduCallouts[COM_RX_CALLOUT_COUNT] = {
    &observe
};
const Com_RxAckCallbackType Com_RxAckCallbacks[COM_RX_ACK_CALLBACK_COUNT] = {
    &ack
};
const Com_RxInvCallbackType Com_RxInvCallbacks[COM_RX_INV_CALLBACK_COUNT] = {
    &invalid, &invalid_group
};
const Com_RxTimeoutCallbackType
    Com_RxTimeoutCallbacks[COM_RX_TIMEOUT_CALLBACK_COUNT] = { &timeout };

void setUp(void)
{
    TEST_ASSERT_EQUAL_UINT(TP_SIGNAL_COUNT, COM_RX_SIGNAL_COUNT);
    (void)memset(&events, 0, sizeof(events));
    Det_Init(NULL_PTR);
    Det_Start();
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_INT(COM_INIT, Com_GetStatus());
    Com_IpduGroupStart(0u, TRUE);
}

void tearDown(void)
{
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

/* TP-02. Vary an unmonitored layout. Monitored entries must be the ECU
 * objects themselves for the group membership check. */
static boolean valid_layout(const Com_RxIPduConfigType *source,
                            uint8 length_bytes)
{
    uint8 occupied[COM_RX_TP_MAX_LENGTH];
    uint8 members[COM_RX_TP_MAX_LENGTH];
    Com_RxLayoutStateType state = { 0 };
    Com_LayoutCheckType check = { .Occupied = occupied,
                                  .Members = members,
                                  .MaskBytes = sizeof(occupied),
                                  .TpCapacity = COM_RX_TP_BYTES };
    Com_RxIPduConfigType ipdu = *source;
    ipdu.TpAddressLength = length_bytes;
    return Com_ValidateRxLayout(&ipdu, 1u, &state, &check);
}

/* TP-02. Change one binding at a time. A repeated callback cannot
 * leave another Com destination without a lower source. */
static void test_routes(void)
{
    Aosar_TpBindingType peers[CANTP_RX_NSDU_COUNT];
    (void)memcpy(peers, Aosar_TpRxBindings, sizeof(peers));
    TEST_ASSERT_TRUE(valid_tp_rx(peers));
    /* Spare N-SDU 1 must be empty even when every route is bound. */
    peers[1].CallbackId = ROUTE_FIXED;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[1] = Aosar_TpRxBindings[1];
    peers[1].AddressBytes = 1u;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[1] = Aosar_TpRxBindings[1];
    peers[0].FlowControl = AOSAR_TP_NO_FC;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[0].FlowControl = AOSAR_TP_RX_FC;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[0].FlowControl = AOSAR_TP_NO_FC;
    peers[0].FrameBytes = 16u;
    TEST_ASSERT_TRUE(valid_tp_rx(peers));
    peers[0].FrameBytes = 13u;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    /* SF capacity excludes the PCI and the optional addressing byte. */
    Aosar_TpBindingType sf = { ROUTE_FIXED, 7u, 0u, 8u, AOSAR_TP_NO_FC };
    TEST_ASSERT_TRUE(valid_tp_frame(&sf, AOSAR_TP_TX_FC));
    sf.AddressBytes = 1u;
    TEST_ASSERT_FALSE(valid_tp_frame(&sf, AOSAR_TP_TX_FC));
    sf.FrameBytes = 64u;
    sf.Length = 61u;
    TEST_ASSERT_TRUE(valid_tp_frame(&sf, AOSAR_TP_TX_FC));
    sf.Length = 62u;
    TEST_ASSERT_FALSE(valid_tp_frame(&sf, AOSAR_TP_TX_FC));
    sf.AddressBytes = 4u;
    TEST_ASSERT_TRUE(valid_tp_frame(&sf, AOSAR_TP_TX_FC));
    peers[0] = Aosar_TpRxBindings[0];
    peers[2].AddressBytes = 4u;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[2] = peers[3];
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[2].CallbackId = PDUR_TP_RX_ROUTE_COUNT;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
    peers[2].Length = 0u;
    TEST_ASSERT_FALSE(valid_tp_rx(peers));
}

/* TP-02. Project actual frame declarations into the same Com fixture.
 * The Mixed 29 tuple needs five bytes even though the CAN ID needs four. */
static void test_cantp_bindings(void)
{
    CanTp_FrameType data[3] = { { 3u, 0x321u, 8u, FALSE },
                                { 2u, 0xD8CE0201u, 64u, TRUE },
                                { 5u, 0x40000123u, 64u, FALSE } };
    CanTp_FrameType fc[3] = { { 0u, 0x123u, 8u, FALSE },
                              { 1u, 0xD8CE0102u, 8u, TRUE },
                              { 2u, 0x40000321u, 8u, FALSE } };
    CanTp_RxNSduType routes[3] = { { .Link = { .Id = 0u,
                                               .CallbackId = ROUTE_FIXED,
                                               .Length = 12u,
                                               .FcSlot = 1u } },
                                   { .Link = { .Id = 2u,
                                               .CallbackId = ROUTE_DEFERRED,
                                               .Length = 516u,
                                               .DataFrame = 1u,
                                               .FcSlot = 2u,
                                               .Format = CANTP_MIXED29BIT,
                                               .NTa = { 0u, TRUE },
                                               .NAe = { 0u, TRUE },
                                               .Generic = TRUE } },
                                   { .Link = { .Id = 3u,
                                               .CallbackId = ROUTE_DIRECT,
                                               .Length = 516u,
                                               .DataFrame = 2u,
                                               .FcSlot = 3u,
                                               .Format = CANTP_MIXED,
                                               .NAe = { 0u, TRUE },
                                               .Generic = TRUE } } };
    for (uint32 i = 0u; i < 3u; ++i) {
        routes[i].NarUs = 1000u;
        routes[i].NbrUs = 3000u;
        routes[i].NcrUs = 10000u;
        routes[i].PeerNbsUs = 10000u;
    }
    const CanTp_ConfigType cfg = { .PeriodUs = 1000u,
                                   .ChannelCount = 1u,
                                   .FlexibleDataRate = TRUE,
                                   .DynId = TRUE,
                                   .GenericConnections = TRUE,
                                   .RxFrames = CANTP_TABLE(data),
                                   .TxFrames = CANTP_TABLE(fc),
                                   .Rx = CANTP_TABLE(routes) };
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    /* Keep both PFs valid so only the four vs five byte layout fails. */
    data[1].CanId = 0xD8DA0201u;
    fc[1].CanId = 0xD8DA0102u;
    routes[1].Link.Format = CANTP_NORMALFIXED;
    routes[1].Link.NAe.Present = FALSE;
    Aosar_TpBindingType projected[CANTP_RX_NSDU_COUNT];
    TEST_ASSERT_TRUE(
        Aosar_CheckCanTp(&cfg, projected, CANTP_RX_NSDU_COUNT, NULL_PTR, 0u));
    TEST_ASSERT_FALSE(valid_cantp_routes(&cfg));
}

static void test_address_layout(void)
{
    Com_RxIPduConfigType ipdu = Com_RxIPdus[FIXED];
    ipdu.MetaData = &extension;
    TEST_ASSERT_TRUE(valid_layout(&ipdu, 1u));
    /* ADR-17. A frame ID is not a pair, even at the same width. */
    ipdu.MetaData = &can_id;
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 4u));
    Com_MetaDataConfigType item = mixed;
    ipdu.MetaData = &item;
    TEST_ASSERT_TRUE(valid_layout(&ipdu, 5u));
    item.DefaultValue = NULL_PTR;
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 5u));
    item.DefaultValue = &address;
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 4u));
    item.Items[2] = COM_NO_ITEM;
    TEST_ASSERT_TRUE(valid_layout(&ipdu, 4u));
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 5u));
    item.Items[0] = COM_TARGET_ADDRESS_16;
    item.Items[1] = COM_SOURCE_ADDRESS_16;
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 4u));
    item.Items[1] = COM_NO_ITEM;
    TEST_ASSERT_TRUE(valid_layout(&ipdu, 2u));
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 1u));
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 0u));
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 3u));
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 6u));
    TEST_ASSERT_TRUE(valid_layout(&Com_RxIPdus[FIXED], 0u));
    TEST_ASSERT_FALSE(valid_layout(&Com_RxIPdus[FIXED], 1u));
    TEST_ASSERT_TRUE(valid_layout(&Com_RxIPdus[NORMAL], 0u));
    TEST_ASSERT_FALSE(valid_layout(&Com_RxIPdus[NORMAL], 4u));
    ipdu = Com_RxIPdus[NORMAL];
    ipdu.MetaData = &extension;
    TEST_ASSERT_FALSE(valid_layout(&ipdu, 0u));

    /* Initial group data carries the default extension before any SDU. */
    uint8 initial[5];
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_ReceiveSignalGroupWithMetaData(0u, initial));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(address.Bytes, initial, sizeof(initial));

    /* A NORMAL route in this same ECU still owns exactly four ID bytes. */
    uint8 data = 34u;
    uint8 id[] = { 0x56u, 0x34u, 0x12u, 1u };
    const PduInfoType frame = { &data, id, 1u };
    uint8 out[] = { 0u, 0u, 0u, 0u, 0xAAu };
    uint8 value;
    PduR_LSduRRxIndication(0u, &frame);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_ReceiveSignalWithMetaData(FRAME, &value, out));
    TEST_ASSERT_EQUAL_UINT8(data, value);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(id, out, sizeof(id));
    TEST_ASSERT_EQUAL_HEX8(0xAAu, out[4]);
}

static void segment(PduIdType id, uint8 *data, uint32 size, uint32 left)
{
    PduInfoType part = { data, NULL_PTR, size };
    PduLengthType available = UINT32_MAX;
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK,
                          PduR_CanTpCopyRxData(id, &part, &available));
    TEST_ASSERT_EQUAL_UINT32(left, available);
}

static void receive(PduIdType id, uint8 *data, uint32 size, uint8 tag)
{
    uint8 meta[] = { tag, 0u, 22u, 0u, 23u };
    PduInfoType info = { data, meta, size };
    PduLengthType available = 0u;
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_OK, PduR_CanTpStartOfReception(id, &info, size, &available));
    TEST_ASSERT_EQUAL_UINT32(516u, available);
    segment(id, data, size, 516u - size);
    PduR_CanTpRxIndication(id, E_OK);
}

static uint8 read_value(Com_SignalIdType id)
{
    uint8 value;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, &value));
    return value;
}

/* TP-05..09. The preview is never part of the cursor. Keep two sessions
 * live to expose accidental reuse of the first reassembly slice. */
static void test_sessions(void)
{
    uint8 block[] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u };
    uint8 out[12];
    uint8 addr = 10u;
    PduInfoType info = { block, &addr, 4u };
    PduLengthType available = 77u;
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_OVFL,
        PduR_CanTpStartOfReception(ROUTE_FIXED, NULL_PTR, 13u, &available));
    TEST_ASSERT_EQUAL_UINT32(77u, available);
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_FIXED, &info, 12u, &available));
    TEST_ASSERT_EQUAL_UINT32(12u, available);
    segment(ROUTE_FIXED, block, 4u, 8u);
    uint8 other[] = { 31u, 32u, 0u, 1u };
    info.SduDataPtr = other;
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_OVFL,
        PduR_CanTpStartOfReception(ROUTE_DIRECT, &info, 517u, &available));
    TEST_ASSERT_EQUAL_UINT32(12u, available);
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_DIRECT, &info, 0u, &available));
    TEST_ASSERT_EQUAL_UINT32(516u, available);
    addr = 42u;
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpStartOfReception(ROUTE_DIRECT, &info, 12u, &available));
    TEST_ASSERT_EQUAL_UINT32(516u, available);
    segment(ROUTE_DIRECT, other, 4u, 512u);
    other[0] = 77u;
    info.SduDataPtr = block;
    segment(ROUTE_FIXED, NULL_PTR, 0u, 8u);
    info.SduLength = 9u;
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, &info, &available));
    TEST_ASSERT_EQUAL_UINT32(516u, available);
    segment(ROUTE_FIXED, NULL_PTR, 0u, 8u);
    segment(ROUTE_FIXED, &block[4], 8u, 0u);
    segment(ROUTE_FIXED, NULL_PTR, 0u, 0u);
    PduR_CanTpRxIndication(ROUTE_FIXED, E_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(BLOCK, out));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(block, out, sizeof(out));
    PduR_CanTpRxIndication(ROUTE_DIRECT, E_OK);
    TEST_ASSERT_EQUAL_UINT8(31u, read_value(STATE));
    TEST_ASSERT_EQUAL_UINT8(32u, read_value(LEVEL));
    TEST_ASSERT_EQUAL_UINT8(10u, events.address[0]);
    TEST_ASSERT_EQUAL_UINT32(4u, events.length);
    TEST_ASSERT_EQUAL_UINT(2u, events.hooks);
    PduR_CanTpRxIndication(ROUTE_DIRECT, E_OK);
    TEST_ASSERT_EQUAL_UINT(2u, events.hooks);

    TEST_ASSERT_EQUAL_INT(
        BUFREQ_OK,
        PduR_CanTpStartOfReception(ROUTE_FIXED, NULL_PTR, 2u, &available));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, &info, &available));
    TEST_ASSERT_EQUAL_UINT32(12u, available);
    segment(ROUTE_FIXED, block, 2u, 10u);
    PduR_CanTpRxIndication(ROUTE_FIXED, E_OK);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(BLOCK, out));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(block, out, sizeof(out));
}

/* TP-10, TP-11, TP-13. A complete short SDU omits the update byte.
 * A truncated transfer of the same two bytes is instead a failure. */
static void test_dynamic(void)
{
    uint8 data[516] = { [0] = 10u, [1] = 11u, [3] = 1u };
    uint8 out[512];
    uint8 meta[] = { 31u, 0xAAu };
    PduInfoType first = { data, meta, 64u };
    PduLengthType space;
    for (uint32 i = 4u; i < sizeof(data); ++i) {
        data[i] = (uint8)i;
    }
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_DIRECT, &first, 516u, &space));
    TEST_ASSERT_EQUAL_UINT32(516u, space);
    for (uint32 i = 0u; i < 512u; i += 64u) {
        segment(ROUTE_DIRECT, &data[i], 64u, 516u - i - 64u);
    }
    segment(ROUTE_DIRECT, &data[512], 4u, 0u);
    TEST_ASSERT_EQUAL_UINT8(1u, read_value(STATE));
    TEST_ASSERT_EQUAL_UINT(0u, events.hooks);
    meta[0] = 99u;
    PduR_CanTpRxIndication(ROUTE_DIRECT, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, events.acks);
    TEST_ASSERT_EQUAL_UINT8(10u, events.values[0]);
    TEST_ASSERT_EQUAL_UINT8(31u, events.ids[0]);
    uint32 length = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(STREAM, out, &length, meta));
    TEST_ASSERT_EQUAL_UINT32(512u, length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&data[4], out, length);
    TEST_ASSERT_EQUAL_UINT8(31u, meta[0]);
    TEST_ASSERT_EQUAL_UINT8(0xAAu, meta[1]);
    data[0] = 12u;
    receive(ROUTE_DIRECT, data, 2u, 32u);
    TEST_ASSERT_EQUAL_UINT8(12u, read_value(STATE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(STREAM, out, &length));
    TEST_ASSERT_EQUAL_UINT32(512u, length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&data[4], out, length);
    receive(ROUTE_DIRECT, data, 4u, 33u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(STREAM, out, &length));
    TEST_ASSERT_EQUAL_UINT32(0u, length);
    first.SduLength = 2u;
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_DIRECT, &first, 4u, &space));
    segment(ROUTE_DIRECT, data, 2u, 514u);
    PduR_CanTpRxIndication(ROUTE_DIRECT, E_OK);
    TEST_ASSERT_EQUAL_UINT(3u, events.hooks);
    TEST_ASSERT_EQUAL_UINT(1u, events.invalid[STATE]);
    TEST_ASSERT_EQUAL_UINT8(2u, read_value(LEVEL));
}

/* TP-12. Neither a failed session nor a veto can publish its address.
 * NOTIFY retains the previous value and REPLACE restores the default. */
static void test_failure(void)
{
    uint8 bytes[] = { 16u, 17u, 0u, 1u };
    uint8 meta = 99u;
    uint8 state;
    PduInfoType info = { bytes, &meta, sizeof(bytes) };
    PduLengthType space;
    receive(ROUTE_DIRECT, bytes, 4u, 20u);
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_OK, PduR_CanTpStartOfReception(ROUTE_DIRECT, &info, 4u, &space));
    PduR_CanTpRxIndication(ROUTE_DIRECT, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT(1u, events.hooks);
    TEST_ASSERT_EQUAL_UINT(1u, events.invalid[STATE]);
    TEST_ASSERT_EQUAL_UINT8(2u, read_value(LEVEL));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalWithMetaData(STATE, &state, &meta));
    TEST_ASSERT_EQUAL_UINT8(16u, state);
    TEST_ASSERT_EQUAL_UINT8(20u, meta);
    receive(ROUTE_DIRECT, bytes, 4u, 21u);
    events.veto = TRUE;
    bytes[0] = 22u;
    bytes[3] = 0u;
    receive(ROUTE_DIRECT, bytes, 4u, 23u);
    TEST_ASSERT_EQUAL_UINT(3u, events.hooks);
    TEST_ASSERT_EQUAL_UINT(2u, events.invalid[STATE]);
    TEST_ASSERT_EQUAL_UINT8(2u, read_value(LEVEL));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalWithMetaData(STATE, &state, &meta));
    TEST_ASSERT_EQUAL_UINT8(16u, state);
    TEST_ASSERT_EQUAL_UINT8(21u, meta);
}

/* TP-14. B skips the group, misses its filter, selects NOTIFY on either
 * member or replaces A. Only the first reference owns the callback. */
static void test_deferred(void)
{
    static const struct
    {
        uint8 left;     /**< First member in B. */
        uint8 right;    /**< Second member in B. */
        uint8 update;   /**< Group update bit in B. */
        boolean notify; /**< Report invalid B through LEFT. */
        boolean accept; /**< Publish B over A. */
    } second[] = { { 40u, 61u, 0u, FALSE, FALSE },
                   { 42u, 61u, 1u, FALSE, FALSE },
                   { 255u, 61u, 1u, TRUE, FALSE },
                   { 50u, 254u, 1u, TRUE, FALSE },
                   { 50u, 61u, 1u, FALSE, TRUE } };
    for (uint32 i = 0u; i < (sizeof(second) / sizeof(second[0])); ++i) {
        uint8 a[] = { 10u, 11u, 12u, 3u, 13u, 14u };
        uint8 b[] = { second[i].left, second[i].right, 62u, second[i].update,
                      63u };
        const boolean accepted = second[i].accept;
        const unsigned before_invalid = events.invalid[LEFT];
        uint8 meta[6] = { 0u, 0u, 0u, 0u, 0u, 77u };
        uint8 out[2];
        uint32 length = sizeof(out);
        events.acks = 0u;
        const uint8 before = read_value(LEFT);
        receive(ROUTE_DEFERRED, a, sizeof(a), 70u);
        receive(ROUTE_DEFERRED, b, sizeof(b), 71u);
        TEST_ASSERT_EQUAL_UINT8(before, read_value(LEFT));
        TEST_ASSERT_EQUAL_UINT(0u, events.acks);
        TEST_ASSERT_EQUAL_UINT(before_invalid, events.invalid[LEFT]);
        Com_MainFunctionRx_Host();
        TEST_ASSERT_EQUAL_UINT(before_invalid + (second[i].notify ? 1u : 0u),
                               events.invalid[LEFT]);
        TEST_ASSERT_EQUAL_UINT(accepted ? 2u : 1u, events.acks);
        for (unsigned j = 0u; j < events.acks; ++j) {
            TEST_ASSERT_EQUAL_UINT8(accepted ? 50u : 10u, events.values[j]);
            TEST_ASSERT_EQUAL_UINT8(71u, events.ids[j]);
        }
        TEST_ASSERT_EQUAL_UINT8(accepted ? 61u : 11u, read_value(RIGHT));
        TEST_ASSERT_EQUAL_UINT8(62u, read_value(COUNT));
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_ReceiveDynSignalWithMetaData(TAIL, out, &length, meta));
        TEST_ASSERT_EQUAL_UINT32(2u, length);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(&a[4], out, length);
        const uint8 expected[] = { 71u, 0u, 22u, 0u, 23u };
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, meta, sizeof(expected));
        TEST_ASSERT_EQUAL_UINT8(77u, meta[5]);
    }
    TEST_ASSERT_EQUAL_UINT(10u, events.hooks);
    TEST_ASSERT_EQUAL_UINT(2u, events.invalid[LEFT]);

    /* NOTIFY and REPLACE run without bytes. Neither repeats an old ack. */
    events.acks = 0u;
    events.veto = TRUE;
    uint8 short_sdu[] = { 5u };
    receive(ROUTE_DEFERRED, short_sdu, 1u, 80u);
    TEST_ASSERT_EQUAL_UINT8(62u, read_value(COUNT));
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, events.acks);
    TEST_ASSERT_EQUAL_UINT(3u, events.invalid[LEFT]);
    TEST_ASSERT_EQUAL_UINT8(5u, read_value(COUNT));
    uint8 address_out[5];
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroupWithMetaData(0u, address_out));
    TEST_ASSERT_EQUAL_UINT8(71u, address_out[0]);
    TEST_ASSERT_EQUAL_UINT8(23u, address_out[4]);
    TEST_ASSERT_EQUAL_UINT8(50u, read_value(LEFT));
}

/* TP-14. The tick between B's copy and completion must still consume
 * A's queued values, dynamic length and address, never the busy slice. */
static void test_pending_during_copy(void)
{
    uint8 a[] = { 7u, 8u, 9u, 3u, 10u };
    uint8 b[] = { 12u, 13u, 14u, 3u, 15u, 16u };
    uint8 meta[] = { 30u, 0u, 31u, 0u, 32u };
    const uint8 saved[] = { 30u, 0u, 31u, 0u, 32u };
    PduInfoType first = { b, meta, 5u };
    PduLengthType space;
    uint8 out[2];
    uint32 length = sizeof(out);
    receive(ROUTE_DEFERRED, a, sizeof(a), 20u);
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_OK,
        PduR_CanTpStartOfReception(ROUTE_DEFERRED, &first, sizeof(b), &space));
    segment(ROUTE_DEFERRED, b, 5u, 511u);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, events.acks);
    TEST_ASSERT_EQUAL_UINT8(7u, events.values[0]);
    TEST_ASSERT_EQUAL_UINT8(20u, events.ids[0]);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(TAIL, out, &length, meta));
    TEST_ASSERT_EQUAL_UINT32(1u, length);
    TEST_ASSERT_EQUAL_UINT8(10u, out[0]);
    TEST_ASSERT_EQUAL_UINT8(20u, meta[0]);
    TEST_ASSERT_EQUAL_UINT8(23u, meta[4]);
    segment(ROUTE_DEFERRED, &b[5], 1u, 510u);
    PduR_CanTpRxIndication(ROUTE_DEFERRED, E_OK);
    TEST_ASSERT_EQUAL_UINT(1u, events.acks);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, events.acks);
    TEST_ASSERT_EQUAL_UINT8(12u, events.values[1]);
    TEST_ASSERT_EQUAL_UINT8(30u, events.ids[1]);
    length = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(TAIL, out, &length, meta));
    TEST_ASSERT_EQUAL_UINT32(2u, length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&b[4], out, length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, events.address, sizeof(saved));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(saved, meta, sizeof(saved));

    /* TP-10. A complete one-byte SDU cuts through the two-member group. */
    receive(ROUTE_DEFERRED, a, 1u, 40u);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, events.acks);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupWithMetaData(0u, meta));
    TEST_ASSERT_EQUAL_UINT8(40u, meta[0]);
    TEST_ASSERT_EQUAL_UINT8(12u, read_value(LEFT));
    TEST_ASSERT_EQUAL_UINT8(13u, read_value(RIGHT));
}

/* TP-15. Neither a cleared update bit nor a filter miss may move the
 * individual deadline, overwrite the group or refresh its snapshot. */
static void test_group_timer(void)
{
    uint8 data[] = { 12u, 13u, 14u, 1u };
    receive(ROUTE_DEFERRED, data, 4u, 20u);
    Com_MainFunctionRx_Host();
    data[0] = 20u;
    data[3] = 0u;
    receive(ROUTE_DEFERRED, data, 4u, 21u);
    Com_MainFunctionRx_Host();
    data[0] = 42u;
    data[3] = 1u;
    receive(ROUTE_DEFERRED, data, 4u, 22u);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, events.expired[LEFT]);
    TEST_ASSERT_EQUAL_UINT(1u, events.acks);
    uint8 meta[5];
    uint8 left;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_ReceiveSignalWithMetaData(LEFT, &left, meta));
    TEST_ASSERT_EQUAL_UINT8(12u, left);
    TEST_ASSERT_EQUAL_UINT8(20u, meta[0]);
    TEST_ASSERT_EQUAL_UINT8(23u, meta[4]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupWithMetaData(0u, meta));
    TEST_ASSERT_EQUAL_UINT8(22u, meta[0]);
    TEST_ASSERT_EQUAL_UINT8(12u, read_value(LEFT));
}

/* ECUC_Com_00183, ECUC_Com_00263. LEVEL supplies the shared first
 * interval and the unnotified STREAM supplies its period. Neither
 * minimum may include STATE's shorter intervals (SWS_Com_00291).
 * STATE and LEFT/RIGHT have their own update bits (SWS_Com_00292). */
static void test_independent_deadlines(void)
{
    static const unsigned independent[] = { 0u, 1u, 1u, 1u, 2u, 2u, 2u, 3u };
    static const unsigned shared[] = { 0u, 0u, 1u, 1u, 1u, 1u, 2u, 2u };
    static const unsigned group[] = { 0u, 0u, 0u, 0u, 1u, 1u, 1u, 2u };
    for (unsigned pass = 0u; pass < 2u; ++pass) {
        if (pass != 0u) {
            /* Repeat the same schedule after re-enabling monitoring.
             * Count any unexpected callbacks during the pause too. */
            (void)memset(events.expired, 0, sizeof(events.expired));
            Com_DisableReceptionDM(0u);
            for (unsigned tick = 0u; tick < 4u; ++tick) {
                Com_MainFunctionRx_Host();
            }
            Com_EnableReceptionDM(0u);
        }
        for (unsigned tick = 1u; tick <= 8u; ++tick) {
            Com_MainFunctionRx_Host();
            if (tick == 2u) {
                Com_EnableReceptionDM(0u);
            }
            TEST_ASSERT_EQUAL_UINT(independent[tick - 1u],
                                   events.expired[STATE]);
            TEST_ASSERT_EQUAL_UINT(shared[tick - 1u], events.expired[LEVEL]);
            TEST_ASSERT_EQUAL_UINT(group[tick - 1u], events.expired[LEFT]);
            TEST_ASSERT_EQUAL_UINT(0u, events.expired[RIGHT]);
        }
    }
}

/* TP-16. Copying and failure do not restart either clock. Successful
 * completion refreshes the shared clock even if the hook vetoes delivery. */
static void test_shared_timer(void)
{
    uint8 frame[] = { 15u, 16u, 17u, 1u };
    uint8 meta = 3u;
    PduInfoType info = { frame, &meta, 4u };
    PduLengthType remaining;
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_DIRECT, &info, 4u, &remaining));
    segment(ROUTE_DIRECT, frame, 4u, 512u);
    Com_MainFunctionRx_Host();
    PduR_CanTpRxIndication(ROUTE_DIRECT, E_NOT_OK);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, events.expired[LEVEL]);
    TEST_ASSERT_EQUAL_UINT(1u, events.expired[STATE]);
    Com_MainFunctionRx_Host();
    Com_MainFunctionRx_Host();
    events.veto = TRUE;
    receive(ROUTE_DIRECT, frame, 4u, 9u);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, events.expired[LEVEL]);
    TEST_ASSERT_EQUAL_UINT(2u, events.expired[STATE]);
    Com_MainFunctionRx_Host();
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, events.expired[LEVEL]);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, events.expired[LEVEL]);
}

static void test_stop(void)
{
    uint8 data = 1u;
    PduInfoType part = { &data, NULL_PTR, 1u };
    PduLengthType space;
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_FIXED, NULL_PTR, 0u, &space));
    Com_IpduGroupStop(0u);
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, &part, &space));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpStartOfReception(ROUTE_FIXED, NULL_PTR, 0u, &space));
    TEST_ASSERT_EQUAL_UINT32(12u, space);
    PduR_CanTpRxIndication(ROUTE_FIXED, E_OK);
    TEST_ASSERT_EQUAL_UINT(0u, events.hooks);
    Com_IpduGroupStart(0u, FALSE);
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, &part, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_FIXED, NULL_PTR, 0u, &space));
    PduR_CanTpRxIndication(ROUTE_FIXED, E_NOT_OK);
}

#if (COM_DEV_ERROR_DETECT) == STD_OFF
static void test_rejections(void)
{
    PduLengthType space = 55u;
    PduInfoType part = { NULL_PTR, NULL_PTR, 1u };
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_StartOfReception(NORMAL, NULL_PTR, 0u, &space));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK, Com_StartOfReception(DIRECT_RX, NULL_PTR, 0u, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_StartOfReception(FIXED, &part, 1u, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_CopyRxData(FIXED, NULL_PTR, &space));
    /* Passing a NORMAL frame to a TP handle must not bypass reassembly. */
    uint8 data = 34u;
    part.SduDataPtr = &data;
    Com_RxIndication(FIXED, &part);
    TEST_ASSERT_EQUAL_UINT(0u, events.hooks);
    uint8 id[] = { 1u, 0u, 0u, 0u };
    part.MetaDataPtr = id;
    Com_RxIndication(NORMAL, &part);
    part.MetaDataPtr = NULL_PTR;
    TEST_ASSERT_EQUAL_UINT8(data, read_value(FRAME));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_StartOfReception(DIRECT_RX, &part, 1u, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_StartOfReception(FIXED, &part, 1u, NULL_PTR));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_CopyRxData(FIXED, &part, NULL_PTR));
    Com_TpRxIndication(COM_RX_IPDU_COUNT, E_OK);
    TEST_ASSERT_EQUAL_UINT32(55u, space);
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          Com_StartOfReception(FIXED, NULL_PTR, 0u, &space));
    TEST_ASSERT_EQUAL_UINT32(55u, space);
    Com_Init(NULL_PTR);
}
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */

#if (PDUR_DEV_ERROR_DETECT) == STD_OFF
/* A rejected callback cannot advance or release the active SDU. */
static void test_router_rejections(void)
{
    PduLengthType space = 77u;
    const PduInfoType empty = { NULL_PTR, NULL_PTR, 0u };
    const PduInfoType missing = { NULL_PTR, NULL_PTR, 1u };
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpStartOfReception(ROUTE_DIRECT, NULL_PTR, 0u, &space));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpStartOfReception(ROUTE_DIRECT, &empty, 0u, &space));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpStartOfReception(ROUTE_FIXED, &missing, 0u, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpStartOfReception(PDUR_TP_RX_ROUTE_COUNT,
                                                     NULL_PTR, 0u, &space));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpStartOfReception(ROUTE_FIXED, NULL_PTR, 0u, NULL_PTR));
    TEST_ASSERT_EQUAL_UINT32(77u, space);
    TEST_ASSERT_EQUAL_INT(BUFREQ_OK, PduR_CanTpStartOfReception(
                                         ROUTE_FIXED, NULL_PTR, 0u, &space));
    space = 77u;
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, NULL_PTR, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, &missing, &space));
    TEST_ASSERT_EQUAL_INT(BUFREQ_E_NOT_OK,
                          PduR_CanTpCopyRxData(ROUTE_FIXED, &empty, NULL_PTR));
    TEST_ASSERT_EQUAL_INT(
        BUFREQ_E_NOT_OK,
        PduR_CanTpCopyRxData(PDUR_TP_RX_ROUTE_COUNT, &empty, &space));
    PduR_CanTpRxIndication(PDUR_TP_RX_ROUTE_COUNT, E_OK);
    TEST_ASSERT_EQUAL_UINT32(77u, space);
    segment(ROUTE_FIXED, NULL_PTR, 0u, 12u);
    PduR_CanTpRxIndication(ROUTE_FIXED, E_NOT_OK);
}
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_OFF */

int main(int argc, char **argv)
{
    if (!valid_tp_rx(Aosar_TpRxBindings)) {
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
            (void)Com_StartOfReception(FIXED, NULL_PTR, 0u, &space);
        }
        if (strcmp(argv[1], "rx_offline") == 0) {
            (void)PduR_CanTpStartOfReception(ROUTE_FIXED, NULL_PTR, 0u, &space);
        }
        PduR_Init(NULL_PTR);
        Com_Init(NULL_PTR);
        if (strcmp(argv[1], "rx_address") == 0) {
            (void)PduR_CanTpStartOfReception(ROUTE_DIRECT, NULL_PTR, 0u,
                                             &space);
        } else if (strcmp(argv[1], "rx_copy") == 0) {
            (void)PduR_CanTpCopyRxData(ROUTE_FIXED, NULL_PTR, &space);
        } else if (strcmp(argv[1], "rx_id") == 0) {
            PduR_CanTpRxIndication(PDUR_TP_RX_ROUTE_COUNT, E_OK);
        } else if (strcmp(argv[1], "address") == 0) {
            (void)Com_StartOfReception(DIRECT_RX, NULL_PTR, 0u, &space);
        } else if (strcmp(argv[1], "copy") == 0) {
            (void)Com_CopyRxData(FIXED, NULL_PTR, &space);
        } else {
            Com_TpRxIndication(NORMAL, E_OK);
        }
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    Det_Init(&host_det_config);
    Det_Start();
#if (PDUR_DEV_ERROR_DETECT) == STD_OFF
    PduLengthType space = 77u;
    const PduInfoType query = { NULL_PTR, NULL_PTR, 0u };
    if (PduR_CanTpStartOfReception(ROUTE_FIXED, NULL_PTR, 0u, &space) !=
        BUFREQ_E_NOT_OK) {
        return 1;
    }
    PduR_CanTpRxIndication(ROUTE_FIXED, E_NOT_OK);
    if ((PduR_CanTpCopyRxData(ROUTE_FIXED, &query, &space) !=
         BUFREQ_E_NOT_OK) ||
        (space != 77u)) {
        return 1;
    }
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_OFF */
    PduR_Init(NULL_PTR);
    UNITY_BEGIN();
    RUN_TEST(test_routes);
    RUN_TEST(test_cantp_bindings);
#if (PDUR_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_router_rejections);
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_OFF */
    RUN_TEST(test_address_layout);
    RUN_TEST(test_sessions);
    RUN_TEST(test_dynamic);
    RUN_TEST(test_failure);
    RUN_TEST(test_deferred);
    RUN_TEST(test_pending_during_copy);
    RUN_TEST(test_group_timer);
    RUN_TEST(test_independent_deadlines);
    RUN_TEST(test_shared_timer);
    RUN_TEST(test_stop);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    RUN_TEST(test_rejections);
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    return UNITY_END();
}
