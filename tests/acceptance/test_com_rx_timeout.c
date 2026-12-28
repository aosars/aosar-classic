/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_rx_timeout.c
 * @brief Exercise receive processing and DM-01 through DM-17 on the host.
 */

#include "CanIf_Cfg.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#if (COM_META_DATA_SUPPORT) == STD_ON
#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "Can_GeneralTypes.h"
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#include "Dem.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_schm.h"
#include "unity.h"

#include <stdint.h>
#include <string.h>

/** @brief Serial test state, zeroed before each case with veto disabled. */
typedef struct
{
    boolean veto;         /**< Reject subsequent frames while TRUE. */
    boolean locked;       /**< Any call inside an exclusive area. */
    unsigned calls;       /**< Indications reaching the hook. */
    PduIdType id;         /**< Last local Com receive handle. */
    PduLengthType length; /**< Last received length in bytes. */
    uint8 data[64];       /**< Received bytes up to the CAN FD limit. */
    uint8 can_id[4];      /**< Last supplied CAN_ID_32 in platform order. */
} host_rx_observation;

static host_rx_observation host_rx_probe;

static boolean host_rx_callout(PduIdType PduId, const PduInfoType *PduInfoPtr)
{
    if (host_schm_status() != HOST_SCHM_IDLE) {
        host_rx_probe.locked = TRUE;
    }
    ++host_rx_probe.calls;
    host_rx_probe.id = PduId;
    host_rx_probe.length = PduInfoPtr->SduLength;
    if ((PduInfoPtr->SduLength > 0u) &&
        (PduInfoPtr->SduLength <= sizeof(host_rx_probe.data))) {
        (void)memcpy(host_rx_probe.data, PduInfoPtr->SduDataPtr,
                     PduInfoPtr->SduLength);
    }
    if (PduInfoPtr->MetaDataPtr != NULL_PTR) {
        (void)memcpy(host_rx_probe.can_id, PduInfoPtr->MetaDataPtr,
                     sizeof(host_rx_probe.can_id));
    }
    return !host_rx_probe.veto;
}

const Com_RxIpduCalloutType Com_RxIpduCallouts[] = { &host_rx_callout };

/* CAL-24. The loopback starts with one logical frame. Reset the observed
 * byte count per case and compare it with the padded receive length. */
static PduLengthType tx_bytes;

static boolean observe_tx(PduIdType id, PduInfoType *pdu)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdStreamTx, id);
    TEST_ASSERT_EQUAL_UINT32(0u, tx_bytes);
    tx_bytes = pdu->SduLength;
    return TRUE;
}

const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &observe_tx };

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };
static const Com_IpduGroupIdType vehicle = ComConf_ComIPduGroup_VehicleRx;
static const Com_IpduGroupIdType battery = ComConf_ComIPduGroup_BatteryRx;
/* The serial fixture rejects one event until reset. Zero accepts all. */
static Dem_EventIdType rejected_event;

static struct
{
    unsigned state;            /**< Battery state timeouts. */
    unsigned voltage;          /**< Battery voltage timeouts. */
    unsigned byte;             /**< Battery byte timeouts. */
    unsigned tail;             /**< FD tail timeouts. */
    unsigned sample;           /**< FD sample timeouts. */
    unsigned failed;           /**< Voltage failure report attempts. */
    unsigned passed;           /**< Voltage recovery report attempts. */
    unsigned record_failed;    /**< FD group failure report attempts. */
    unsigned record_passed;    /**< FD group recovery report attempts. */
    boolean capture_record;    /**< Refresh shadow at next FD failure report. */
    unsigned status_invalid;   /**< Invalid status notifications. */
    unsigned sample_invalid;   /**< Invalid FD sample notifications. */
    uint8 retained_sample;     /**< FD sample seen on invalidation. */
    unsigned status_acks;      /**< Status reception callbacks. */
    unsigned record_acks;      /**< FD record group callbacks. */
    unsigned state_acks;       /**< Battery state reception callbacks. */
    unsigned byte_acks;        /**< Battery byte reception callbacks. */
    unsigned sample_acks;      /**< FD sample reception callbacks. */
    uint8 acknowledged_state;  /**< State read in the Rx callback. */
    uint8 acknowledged_byte;   /**< Byte read in the Rx callback. */
    uint8 acknowledged_sample; /**< Sample read in the Rx callback. */
    uint8 last_state;          /**< State read on timeout. */
    uint8 last_byte;           /**< Byte read on timeout. */
#if (COM_META_DATA_SUPPORT) == STD_ON
    uint8 status_tag;   /**< Last field read by the first field callback. */
    uint8 status_id[4]; /**< ID read during the immediate callback. */
    uint8 byte_id[4];   /**< ID read during the deferred callback. */
#endif                  /* (COM_META_DATA_SUPPORT) == STD_ON */
} observed;

static uint8 read_byte(Com_SignalIdType id)
{
    uint8 value = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, &value));
    return value;
}

static void receive_ack(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    switch (handle) {
    case 0u:
        ++observed.status_acks;
#if (COM_META_DATA_SUPPORT) == STD_ON
        /* The notification belongs to StatusByte, but the later tag
         * must already be visible with the same frame's ID. */
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_ReceiveSignalWithMetaData(ComConf_ComSignal_StatusTag,
                                                &observed.status_tag,
                                                observed.status_id));
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        TEST_ASSERT_EQUAL_HEX8(0x5Au, read_byte(ComConf_ComSignal_StatusByte));
        break;
    case 0x713u:
        ++observed.record_acks;
        break;
    case 0x711u:
        ++observed.state_acks;
        observed.acknowledged_state = read_byte(ComConf_ComSignal_BatteryState);
        break;
    case 0x712u:
        ++observed.byte_acks;
#if (COM_META_DATA_SUPPORT) == STD_ON
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_ReceiveSignalWithMetaData(ComConf_ComSignal_BatteryByte,
                                                &observed.acknowledged_byte,
                                                observed.byte_id));
#else
        observed.acknowledged_byte = read_byte(ComConf_ComSignal_BatteryByte);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        break;
    case 0xFFFFu:
        ++observed.sample_acks;
        observed.acknowledged_sample = read_byte(ComConf_ComSignal_FdSample);
        break;
    default:
        TEST_FAIL_MESSAGE("Unexpected reception handle");
    }
}

const Com_RxAckCallbackType Com_RxAckCallbacks[] = { receive_ack };

static void receive_invalid(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    if (handle == 0u) {
        ++observed.status_invalid;
    } else {
        TEST_ASSERT_EQUAL_HEX16(0xFFFFu, handle);
        ++observed.sample_invalid;
        observed.retained_sample = read_byte(ComConf_ComSignal_FdSample);
    }
}

const Com_RxInvCallbackType Com_RxInvCallbacks[] = { receive_invalid };

static void receive_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    switch (handle) {
    case 0u:
        ++observed.state;
        observed.last_state = read_byte(ComConf_ComSignal_BatteryState);
        break;
    case 0x701u: {
        uint16 value = 0xFFFFu;
        ++observed.voltage;
        TEST_ASSERT_EQUAL_UINT8(
            E_OK, Com_ReceiveSignal(ComConf_ComSignal_BatteryVoltage, &value));
        TEST_ASSERT_EQUAL_UINT16(0u, value);
        break;
    }
    case 0x702u:
        ++observed.byte;
        observed.last_byte = read_byte(ComConf_ComSignal_BatteryByte);
        break;
    case 0x703u:
        ++observed.tail;
        break;
    case 0xFFFFu:
        ++observed.sample;
        break;
    default:
        TEST_FAIL_MESSAGE("Unexpected receive timeout handle");
    }
}

const Com_RxTimeoutCallbackType Com_RxTimeoutCallbacks[] = { receive_timeout };

Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    const boolean voltage = EventId == 1u;
    TEST_ASSERT_TRUE(voltage || (EventId == 65535u));
    if (EventStatus == DEM_EVENT_STATUS_PREPASSED) {
        if (voltage) {
            ++observed.passed;
        } else {
            ++observed.record_passed;
        }
    } else {
        TEST_ASSERT_EQUAL_UINT8(DEM_EVENT_STATUS_PREFAILED, EventStatus);
        if (voltage) {
            ++observed.failed;
            /* DM-10: Voltage notification must precede its Dem report. */
            TEST_ASSERT_EQUAL_UINT(observed.voltage, observed.failed);
        } else {
            ++observed.record_failed;
            if (observed.capture_record) {
                observed.capture_record = FALSE;
                TEST_ASSERT_EQUAL_UINT8(
                    E_OK,
                    Com_ReceiveSignalGroup(ComConf_ComSignalGroup_FdRecord));
            }
        }
    }
    return (EventId == rejected_event) ? E_NOT_OK : E_OK;
}

void setUp(void)
{
    memset(&observed, 0, sizeof(observed));
    rejected_event = 0u;
    host_rx_probe = (host_rx_observation){ 0 };
    tx_bytes = 0u;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    TEST_ASSERT_TRUE(host_comm_start());
    Com_IpduGroupStart(vehicle, FALSE);
}

void tearDown(void)
{
    TEST_ASSERT_FALSE(host_rx_probe.locked);
    TEST_ASSERT_TRUE(host_comm_teardown());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void tick(unsigned count)
{
    for (unsigned i = 0u; i < count; ++i) {
        TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionRx_Host));
    }
}

static void inject_battery(void)
{
    uint8 data[] = { 0xA5u, 0x3Cu, 0x7Eu };
    const host_can_frame frame = { { 0x777u, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_STANDARD_DATA,
                                   3u,
                                   data,
                                   sizeof(data) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
}

static void inject_fd(uint8 sample, uint8 update)
{
    uint8 data[64] = {
        [59] = 0x48u, [60] = sample, [61] = update, [62] = 0x34u, [63] = 0x12u
    };
    const host_can_frame frame = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_FD,
                                   15u,
                                   data,
                                   sizeof(data) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
}

static void check_battery(unsigned count)
{
    TEST_ASSERT_EQUAL_UINT(count, observed.state);
    TEST_ASSERT_EQUAL_UINT(count, observed.voltage);
    TEST_ASSERT_EQUAL_UINT(count, observed.byte);
    TEST_ASSERT_EQUAL_UINT(count, observed.failed);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* The host stores CAN_ID_32 in little-endian order. Check all four bytes
 * without relying on alignment or on the production decoder. */
static void check_id(uint32 expected, const uint8 *item)
{
    for (uint32 i = 0u; i < 4u; ++i) {
        TEST_ASSERT_EQUAL_HEX8((uint8)(expected >> (8u * i)), item[i]);
    }
}

static void check_byte_id(Com_SignalIdType signal, uint8 status, uint8 expected,
                          uint32 canId)
{
    uint8 item[4];
    uint8 value;
    TEST_ASSERT_EQUAL_UINT8(
        status, Com_ReceiveSignalWithMetaData(signal, &value, item));
    TEST_ASSERT_EQUAL_HEX8(expected, value);
    check_id(canId, item);
}

/* CAL-04/05/07. Status uses only four bytes. A vetoed invalid value
 * must reach the hook with the actual ID and all eight wire bytes. */
static void test_callout_immediate(void)
{
    uint8 data[8] = { 0x5Au, 0x34u, 0u, 0u, 0u, 0u, 0u, 0xB7u };
    host_can_frame frame = { { 0x122u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             8u,
                             data,
                             sizeof(data) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    host_rx_probe.veto = TRUE;
    frame.mailbox.CanId = 0x123u;
    data[1] = 0x45u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_byte_id(ComConf_ComSignal_StatusTag, E_OK, 0x34u, 0x122u);
    data[0] = 0xFFu;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT(3u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_StatusIPdu, host_rx_probe.id);
    TEST_ASSERT_EQUAL_UINT32(8u, host_rx_probe.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, host_rx_probe.data, sizeof(data));
    check_id(0x123u, host_rx_probe.can_id);
    TEST_ASSERT_EQUAL_UINT(1u, observed.status_acks);
    TEST_ASSERT_EQUAL_UINT(0u, observed.status_invalid);
    check_byte_id(ComConf_ComSignal_StatusByte, E_OK, 0x5Au, 0x122u);
}

/* CAL-06/09. Veto B before publishing A. A third accepted frame misses
 * every signal filter but still supplies its own I-PDU metadata. */
static void test_callout_deferred(void)
{
    const Com_SignalIdType signal = ComConf_ComSignal_BatteryByte;
    uint8 data[] = { 0xA5u, 0x3Cu, 0x7Eu };
    host_can_frame frame = { { 0x778u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             3u,
                             data,
                             sizeof(data) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    frame.mailbox.CanId = 0x779u;
    data[2] = 0x11u;
    host_rx_probe.veto = TRUE;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    check_byte_id(signal, E_OK, 0x42u, 0x777u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT(1u, observed.byte_acks);
    check_id(0x778u, observed.byte_id);
    check_byte_id(signal, E_OK, 0x7Eu, 0x778u);

    host_rx_probe.veto = FALSE;
    data[0] = 0xFBu;
    data[1] = 0x7Fu;
    data[2] = 0xFEu;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT(1u, observed.byte_acks);
    TEST_ASSERT_EQUAL_UINT(1u, observed.state_acks);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    check_byte_id(signal, E_OK, 0x7Eu, 0x779u);
}

/* META-17/18/22/23. Remapped routes must carry the actual mailbox ID
 * through both routers, including format bits on short FD frames. */
static void test_immediate_ids(void)
{
    uint8 data[4] = { 0x5Au, 0x34u, 0u, 0u };
    host_can_frame frame = { { 0x122u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             4u,
                             data,
                             sizeof(data) };
    check_byte_id(ComConf_ComSignal_ExtGroupByte, E_OK, 0u, 0x9FFFFF03u);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    check_id(0x122u, observed.status_id);
    TEST_ASSERT_EQUAL_HEX8(0x34u, observed.status_tag);
    frame.format = HOST_CAN_EXTENDED_DATA;
    frame.mailbox.CanId = 0x1FFFFF05u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    frame.format = HOST_CAN_EXTENDED_FD;
    frame.mailbox.CanId = 0x1FFFFFFAu;
    frame.dlc = 2u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    memset(data, 0, sizeof(data));
    check_byte_id(ComConf_ComSignal_StatusByte, E_OK, 0x5Au, 0x122u);
    check_byte_id(ComConf_ComSignal_ExtGroupByte, E_OK, 0x5Au, 0x9FFFFF05u);
    check_byte_id(ComConf_ComSignal_ExtWindowByte, E_OK, 0x34u, 0xDFFFFFFAu);
}

/* META-19/20/21. Even an indication with no complete field replaces the
 * pending ID. A missing required item must not reset the running deadline. */
static void test_deferred_ids(void)
{
    const Com_SignalIdType signal = ComConf_ComSignal_BatteryByte;
    uint8 data[] = { 0xA5u, 0x3Cu, 0x7Eu };
    host_can_frame frame = { { 0x778u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             3u,
                             data,
                             sizeof(data) };
    uint8 item[] = { 0x79u, 7u, 0u, 0u };
    PduInfoType shortPdu = { data, item, 0u };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &shortPdu);
    item[0] = 0u;
    check_byte_id(signal, E_OK, 0x42u, 0x777u);
    tick(1u);
    check_id(0x779u, observed.byte_id);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, observed.acknowledged_byte);
    tick(3u);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    const PduInfoType missing = { data, NULL_PTR, sizeof(data) };
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &missing);
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.byte_acks);
    check_byte_id(signal, E_OK, 0xA5u, 0x779u);

    Com_IpduGroupStart(battery, TRUE);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    Com_IpduGroupStop(vehicle);
    tick(1u);
    check_byte_id(signal, E_OK, 0x7Eu, 0x778u);
    inject_battery();
    Com_IpduGroupStop(battery);
    inject_battery();
    check_byte_id(signal, COM_SERVICE_NOT_AVAILABLE, 0x7Eu, 0x778u);
    Com_IpduGroupStart(vehicle, FALSE);
    tick(1u);
    check_byte_id(signal, E_OK, 0x7Eu, 0x778u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    check_byte_id(signal, E_OK, 0x42u, 0x777u);
}

/* META-15/17/20/23. A deferred publication changes the live ID, but a
 * member must keep its shadow ID until either group service refreshes it. */
static void test_shadow_ids(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecord;
    const Com_SignalIdType tag = ComConf_ComSignal_FdTag;
    const Com_SignalIdType sample = ComConf_ComSignal_FdSample;
    uint8 data[64] = {
        [0] = 1u, [2] = 0xABu, [49] = 4u, [60] = 0x81u, [61] = 0x80u
    };
    host_can_frame frame = { { 0x457u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_FD,
                             15u,
                             data,
                             sizeof(data) };
    uint8 item[4];
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_ReceiveSignalGroupWithMetaData(group, item));
    check_id(0x40000456u, item);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    check_byte_id(tag, E_OK, 0u, 0x40000456u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_byte_id(tag, E_OK, 0xABu, 0x40000457u);

    /* CAL-10. Neither the existing shadow nor a fresh read of the live
     * group may contain the rejected tag or ID. */
    data[2] = 0xCDu;
    frame.mailbox.CanId = 0x458u;
    host_rx_probe.veto = TRUE;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    check_byte_id(tag, E_OK, 0xABu, 0x40000457u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_byte_id(tag, E_OK, 0xABu, 0x40000457u);
    host_rx_probe.veto = FALSE;
    data[60] = 0x92u;
    data[61] = 0u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    check_byte_id(sample, E_OK, 0x81u, 0x40000458u);
    check_byte_id(tag, E_OK, 0xABu, 0x40000457u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_ReceiveSignalGroupWithMetaData(group, item));
    check_id(0x40000458u, item);
    check_byte_id(tag, E_OK, 0xCDu, 0x40000458u);

    /* A masked miss, then invalid NOTIFY. Neither updates the sample. */
    data[61] = 0x80u;
    data[60] = 0x82u;
    frame.mailbox.CanId = 0x457u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    check_byte_id(sample, E_OK, 0x81u, 0x40000457u);
    data[60] = 0xFFu;
    frame.mailbox.CanId = 0x456u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample_invalid);
    check_byte_id(sample, E_OK, 0x81u, 0x40000456u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    check_byte_id(tag, E_OK, 0xCDu, 0x40000458u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    check_byte_id(tag, E_OK, 0u, 0x40000456u);
}

/* META-16/17. A serialized group includes gaps but has no shadow. */
static void test_array_ids(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdPage;
    uint8 item[4];
    uint8 out[COM_FD_PAGE_LENGTH];
    uint8 data[64] = { [1] = 0x80u, [2] = 7u, [14] = 3u, [63] = 1u };
    const host_can_frame frame = { { 0x425u, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_FD,
                                   15u,
                                   data,
                                   sizeof(data) };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroupArrayWithMetaData(group, out, item));
    check_id(0x40000424u, item);
    TEST_ASSERT_EQUAL_HEX8(0x12u, out[0]);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroupArrayWithMetaData(group, out, item));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[2], out, sizeof(out));
    check_id(0x40000425u, item);

    /* CAL-10. A rejected alternate ID must not replace the array or gaps. */
    uint8 changed[64] = { [1] = 0x80u, [2] = 8u, [63] = 2u };
    const PduInfoType rejected = { changed, (uint8[4]){ 0x24u, 4u, 0u, 0x40u },
                                   sizeof(changed) };
    host_rx_probe.veto = TRUE;
    Com_RxIndication(ComConf_ComIPdu_FdPageIPdu, &rejected);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroupArrayWithMetaData(group, out, item));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[2], out, sizeof(out));
    check_id(0x40000425u, item);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    memset(item, 0x55, sizeof(item));
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroupWithMetaData(group, item));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_ReceiveSignalWithMetaData(ComConf_ComSignal_FdPageTag, out, item));
    TEST_ASSERT_EACH_EQUAL_HEX8(0x55u, item, sizeof(item));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[2], out, sizeof(out));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
}

/* META-17/24. DLC 9 represents the prefix, eight data bytes and three
 * padding bytes on the wire. Neither guard belongs to the output span. */
static void test_dynamic_ids(void)
{
    const Com_SignalIdType signal = ComConf_ComSignal_FdStream;
    const uint8 data[] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    const uint8 address[] = { 0x22u, 4u, 0u, 0x40u };
    Aosar_HostCanFrameType sent;
    uint8 out[13];
    uint8 item[6];
    uint32 length = 11u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignalWithMetaData(
                                      signal, &out[1], &length, &item[1]));
    TEST_ASSERT_EQUAL_UINT32(1u, length);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, out[1]);
    check_id(0x40000423u, &item[1]);

    Com_IpduGroupStart(ComConf_ComIPduGroup_VehicleTx, TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(ComConf_ComSignal_FdStreamTx, data,
                                            sizeof(data), address));
    TEST_ASSERT_TRUE(host_comm_tick(Com_MainFunctionTx_Host));
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&sent));
    TEST_ASSERT_EQUAL_HEX32(0x40000422u, sent.CanId);
    TEST_ASSERT_EQUAL_UINT32(9u, tx_bytes);
    TEST_ASSERT_EQUAL_UINT8(12u, sent.Length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, &sent.Data[1], sizeof(data));
    TEST_ASSERT_EACH_EQUAL_HEX8(0u, &sent.Data[9], 3u);
    const host_can_frame frame = { { sent.CanId & AOSAR_CAN_STANDARD_ID_MAX, 0u,
                                     CANIF_CONTROLLER_ID },
                                   HOST_CAN_FD,
                                   9u,
                                   sent.Data,
                                   sent.Length };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT32(12u, host_rx_probe.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(sent.Data, host_rx_probe.data, sent.Length);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdStreamIPdu, host_rx_probe.id);
    check_id(sent.CanId, host_rx_probe.can_id);
    tick(1u);
    length = 11u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignalWithMetaData(
                                      signal, &out[1], &length, &item[1]));
    TEST_ASSERT_EQUAL_UINT32(11u, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&sent.Data[1], &out[1], length);
    check_id(0x40000422u, &item[1]);
    memset(out, 0xA5, sizeof(out));
    memset(item, 0x55, sizeof(item));
    for (uint32 i = 0u; i < 2u; ++i) {
        if (i != 0u) {
            Com_IpduGroupStop(vehicle);
        }
        length = 10u;
        TEST_ASSERT_EQUAL_UINT8(
            E_NOT_OK, Com_ReceiveDynSignalWithMetaData(signal, &out[1], &length,
                                                       &item[1]));
        TEST_ASSERT_EQUAL_UINT32(11u, length);
        TEST_ASSERT_EACH_EQUAL_HEX8(0xA5u, out, sizeof(out));
        TEST_ASSERT_EACH_EQUAL_HEX8(0x55u, item, sizeof(item));
    }
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_ReceiveDynSignalWithMetaData(signal, &out[1], &length, &item[1]));
    TEST_ASSERT_EQUAL_UINT32(11u, length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&sent.Data[1], &out[1], length);
    check_id(0x40000422u, &item[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, out[12]);
    TEST_ASSERT_EQUAL_HEX8(0x55u, item[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55u, item[5]);
}

/* Only the four deferred routes own pending slots. A shadow owner
 * cannot silently become a fixed-ID route by moving its slot. */
static void test_rx_metadata_layout(void)
{
    Com_RxIPduConfigType ipdus[COM_RX_IPDU_COUNT];
    memcpy(ipdus, Com_RxIPdus, sizeof(ipdus));
    TEST_ASSERT_TRUE(Com_ValidateRxMetaData(ipdus));
    ipdus[ComConf_ComIPdu_FdTailIPdu].DeferredSlot = 1u;
    TEST_ASSERT_FALSE(Com_ValidateRxMetaData(ipdus));
    ipdus[ComConf_ComIPdu_FdTailIPdu].DeferredSlot = 2u;
    ipdus[ComConf_ComIPdu_StatusIPdu].DeferredSlot = 2u;
    TEST_ASSERT_FALSE(Com_ValidateRxMetaData(ipdus));
    ipdus[ComConf_ComIPdu_StatusIPdu].DeferredSlot = 0u;
    ipdus[ComConf_ComIPdu_WheelIPdu].Layout =
        ipdus[ComConf_ComIPdu_FdTailIPdu].Layout;
    TEST_ASSERT_FALSE(Com_ValidateRxMetaData(ipdus));
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

static void test_mixed_reception(void)
{
    uint8 data[] = { 0x5Au, 0u, 0u, 0u };
    const host_can_frame frame = { { 0x123u, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_STANDARD_DATA,
                                   4u,
                                   data,
                                   sizeof(data) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, observed.status_acks);

    /* A later short frame supersedes only its complete field. */
    inject_battery();
    data[0] = 6u;
    const PduInfoType partial = { data, (uint8[4]){ 0u }, 1u };
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &partial);
    data[0] = 0u;
    TEST_ASSERT_EQUAL_HEX8(0x42u, read_byte(ComConf_ComSignal_BatteryByte));
    TEST_ASSERT_EQUAL_UINT(0u, observed.state_acks);
    TEST_ASSERT_EQUAL_UINT(0u, observed.byte_acks);

    /* With no update, a later FD frame must keep the earlier sample. */
    inject_fd(0x81u, 0x80u);
    inject_fd(0x82u, 0u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample_acks);
    tick(1u);
    TEST_ASSERT_EQUAL_HEX8(6u, observed.acknowledged_state);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, observed.acknowledged_byte);
    TEST_ASSERT_EQUAL_HEX8(0x81u, observed.acknowledged_sample);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.status_acks);
    TEST_ASSERT_EQUAL_UINT(2u, observed.state_acks);
    TEST_ASSERT_EQUAL_UINT(1u, observed.byte_acks);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample_acks);
}

static void test_invalid_notification(void)
{
    uint8 data[] = { 0xFFu, 0u, 0u, 0u };
    const host_can_frame frame = { { 0x123u, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_STANDARD_DATA,
                                   4u,
                                   data,
                                   sizeof(data) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, observed.status_invalid);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_StatusByte));
    data[0] = 0x5Au;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    data[0] = 0xFFu;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT(2u, observed.status_invalid);
    TEST_ASSERT_EQUAL_UINT(1u, observed.status_acks);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, read_byte(ComConf_ComSignal_StatusByte));

    /* One tick publishes the latest valid sample and reports both errors. */
    inject_fd(0xFFu, 0x80u);
    inject_fd(0x36u, 0x80u);
    inject_fd(0xFFu, 0x80u);
    inject_fd(0xFFu, 0u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample_invalid);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_FdSample));
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.sample_invalid);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x36u, observed.retained_sample);

    /* Invalid data still reloads the independent reception deadline. */
    inject_fd(0xFFu, 0x80u);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample);
    TEST_ASSERT_EQUAL_UINT(3u, observed.sample_invalid);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x36u, read_byte(ComConf_ComSignal_FdSample));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample);

    inject_fd(0xFFu, 0x80u);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.sample_invalid);
}

static void test_invalid_replacement(void)
{
    uint8 battery_data[] = { 0xA5u, 0x3Cu, 0xFFu };
    uint8 fd_data[64] = { [62] = 0xFFu, [63] = 0xFFu };
    const host_can_frame battery_frame = { { 0x777u, 0u, CANIF_CONTROLLER_ID },
                                           HOST_CAN_STANDARD_DATA,
                                           3u,
                                           battery_data,
                                           sizeof(battery_data) };
    const host_can_frame fd_frame = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                      HOST_CAN_FD,
                                      15u,
                                      fd_data,
                                      sizeof(fd_data) };
    uint16 tail = 0u;
    inject_battery();
    inject_fd(0x41u, 0x80u);
    tick(1u);
    TEST_ASSERT_TRUE(host_rx_inject(&battery_frame));
    TEST_ASSERT_TRUE(host_rx_inject(&fd_frame));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTailValue, &tail));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, tail);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, read_byte(ComConf_ComSignal_BatteryByte));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTailValue, &tail));
    TEST_ASSERT_EQUAL_HEX16(0u, tail);
    TEST_ASSERT_EQUAL_UINT(2u, observed.byte_acks);
    TEST_ASSERT_EQUAL_HEX8(0x42u, observed.acknowledged_byte);
    TEST_ASSERT_EQUAL_UINT(0u, observed.tail);
    TEST_ASSERT_EQUAL_UINT(0u, observed.byte);
}

static void test_immediate_filters(void)
{
    uint8 data[4] = { 0u, 0u, 0x66u, 0x7Bu };
    const PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };

    /* Only the low eight bits of Mask and X participate. */
    Com_RxIndication(ComConf_ComIPdu_FdStatusIPdu, &pdu);
    data[3] = 0x6Bu;
    Com_RxIndication(ComConf_ComIPdu_FdStatusIPdu, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0x7Bu, read_byte(ComConf_ComSignal_FdStatusByte));
    Com_RxIndication(ComConf_ComIPdu_ExtNodeIPdu, &pdu);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_ExtNodeByte));
}

static void test_boolean_filter_configuration(void)
{
    Com_SignalConfigType field = { 0u,          1u,    COM_LITTLE_ENDIAN,
                                   COM_BOOLEAN, FALSE, NULL_PTR };
    Com_RxFilterType filter = { .Algorithm = COM_FILTER_NEW_IS_WITHIN,
                                .Params.Range = { .Min = 0, .Max = 1 } };

    /* SWS_Com_CONSTR_00439 restricts the type, independent of bit width. */
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
    filter.Algorithm = COM_FILTER_NEW_IS_OUTSIDE;
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
    field.Type = COM_UINT8;
    TEST_ASSERT_TRUE(Com_ValidateRxFilter(&field, &filter));
}

static void test_inactive_filter_parameters(void)
{
    const Com_SignalConfigType field = { 0u,        4u, COM_LITTLE_ENDIAN,
                                         COM_UINT8, 0u, NULL_PTR };
    Com_RxFilterType filter = { .Algorithm = COM_FILTER_NEW_IS_WITHIN,
                                .Params.Masked = { .Mask = 0xFu, .X = 0xDu } };

    /* Changing the algorithm must not silently select the zero interval. */
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
    filter.Params.Masked.Mask = 0;
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
    filter.Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD;
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
    filter.Params.Masked.X = 0;
    TEST_ASSERT_TRUE(Com_ValidateRxFilter(&field, &filter));
    filter.Algorithm = COM_FILTER_NEW_IS_WITHIN;
    TEST_ASSERT_TRUE(Com_ValidateRxFilter(&field, &filter));

    filter.Params.Range.Max = 1;
    filter.Algorithm = COM_FILTER_MASKED_NEW_EQUALS_X;
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
    filter.Params.Range.Max = 0;
    TEST_ASSERT_TRUE(Com_ValidateRxFilter(&field, &filter));
    filter.Params.EveryN.Offset = 1u;
    filter.Algorithm = COM_FILTER_ALWAYS;
    TEST_ASSERT_FALSE(Com_ValidateRxFilter(&field, &filter));
}

static void test_boolean_filters(void)
{
    uint8 data[64] = { 0x5Au, [2] = 0x80u, [58] = 0x02u };
    PduInfoType pdu = { data, (uint8[4]){ 0u }, 4u };
    boolean ready = FALSE;

    /* Mask and X both reduce to one bit. A miss preserves TRUE. */
    Com_RxIndication(ComConf_ComIPdu_StatusIPdu, &pdu);
    data[2] = 0x7Fu;
    Com_RxIndication(ComConf_ComIPdu_StatusIPdu, &pdu);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_StatusReady, &ready));
    TEST_ASSERT_TRUE(ready);

    /* A timeout restores FALSE. The same TRUE sample must pass again. */
    pdu.SduLength = sizeof(data);
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdReady, &ready));
    TEST_ASSERT_TRUE(ready);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdReady, &ready));
    TEST_ASSERT_FALSE(ready);
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdReady, &ready));
    TEST_ASSERT_TRUE(ready);
}

static void test_value_independent_filter_configuration(void)
{
    static const Com_ArrayConfigType array = { .Length = 7u };
    const Com_SignalConfigType fields[] = {
        { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &array },
        { 0u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &array },
        { 0u, 32u, COM_LITTLE_ENDIAN, COM_FLOAT32, 0u, NULL_PTR },
        { 0u, 64u, COM_LITTLE_ENDIAN, COM_FLOAT64, 0u, NULL_PTR }
    };
    const Com_FilterAlgorithmType rejected[] = {
        COM_FILTER_MASKED_NEW_EQUALS_X, COM_FILTER_MASKED_NEW_DIFFERS_X,
        COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD, COM_FILTER_NEW_IS_WITHIN,
        COM_FILTER_NEW_IS_OUTSIDE
    };
    for (unsigned i = 0u; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        Com_RxFilterType filter = { .Algorithm = COM_FILTER_ALWAYS };
        TEST_ASSERT_TRUE(Com_ValidateRxFilter(&fields[i], &filter));
        filter.Algorithm = COM_FILTER_NEVER;
        TEST_ASSERT_TRUE(Com_ValidateRxFilter(&fields[i], &filter));
        for (unsigned j = 0u; j < sizeof(rejected) / sizeof(rejected[0]); ++j) {
            filter.Algorithm = rejected[j];
            TEST_ASSERT_FALSE(Com_ValidateRxFilter(&fields[i], &filter));
        }
        /* A mask must not supply a missing sampling period. */
        filter.Params.Masked.Mask = 2;
        filter.Algorithm = COM_FILTER_ONE_EVERY_N;
        TEST_ASSERT_FALSE(Com_ValidateRxFilter(&fields[i], &filter));
        filter.Params.EveryN.Period = 2u;
        TEST_ASSERT_FALSE(Com_ValidateRxFilter(&fields[i], &filter));
        filter.Params.Masked.Mask = 0;
        TEST_ASSERT_TRUE(Com_ValidateRxFilter(&fields[i], &filter));
        filter.Params.EveryN.Offset = 2u;
        TEST_ASSERT_FALSE(Com_ValidateRxFilter(&fields[i], &filter));
    }
}

static void check_record(uint16 count, uint8 tag, uint8 mode)
{
    uint16 value;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdCount, &value));
    TEST_ASSERT_EQUAL_HEX16(count, value);
    TEST_ASSERT_EQUAL_HEX8(tag, read_byte(ComConf_ComSignal_FdTag));
    TEST_ASSERT_EQUAL_HEX8(mode, read_byte(ComConf_ComSignal_FdMode));
}

static void test_signal_group_snapshot(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecord;
    const PduIdType id = ComConf_ComIPdu_FdTailIPdu;
    uint8 data[64] = { 0x31u, 0x12u, 0xABu, [49] = 4u };
    PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };

    Com_RxIndication(id, &pdu);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0u, 0u, 0u);
    /* Neither a partial group nor a filter miss can replace the pending one. */
    data[1] = 0x45u;
    data[2] = 0xCDu;
    pdu.SduLength = 49u;
    Com_RxIndication(id, &pdu);
    pdu.SduLength = sizeof(data);
    data[49] = 0xDu;
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_acks);
    check_record(0u, 0u, 0u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x123u, 0xABu, 4u);

    data[49] = 5u;
    Com_RxIndication(id, &pdu);
    tick(1u);
    check_record(0x123u, 0xABu, 4u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x453u, 0xCDu, 5u);

    /* A single invalid member replaces the entire group on publication. */
    data[49] = 0xEu;
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_acks);
    check_record(0x453u, 0xCDu, 5u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0u, 0u, 0u);
}

/* Bit zero controls the group update. The upper nibble carries count data. */
static void indicate_record(uint8 firstByte)
{
    uint8 data[64] = { firstByte, 0x12u, 0xABu, [49] = 4u };
    const PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
}

/* DM-13. The first reference owns one ID for the whole FD group. */
static void test_signal_group_deadline(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecord;
    indicate_record(0x31u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
    indicate_record(0u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x123u, 0xABu, 4u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    rejected_event = 65535u;
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(0u, observed.failed);
    check_record(0x123u, 0xABu, 4u);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroup(group));
    Com_IpduGroupStart(vehicle, FALSE);
    check_record(0u, 0u, 0u);
    rejected_event = 0u;
    Com_DisableReceptionDM(vehicle);
    indicate_record(0x31u);
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    Com_EnableReceptionDM(vehicle);
    TEST_ASSERT_EQUAL_UINT(0u, observed.passed);

    /* Battery has five ticks, the restarted FD group has three. Reject
     * only the first failure report when both expire on the same tick. */
    inject_battery();
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    indicate_record(0x31u);
    tick(2u);
    check_battery(0u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    rejected_event = 1u;
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
}

/* DM-14. Rejected reports must not change either period (SWS_Com_00889).
 * The shared battery and independent FD timers coincide every 15 ticks. */
static void test_repeated_deadlines(void)
{
    rejected_event = 65535u;
    indicate_record(0x31u);
    /* Dem sees the indication before deferred publication. */
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(0u, observed.passed);
    inject_battery();
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    for (unsigned elapsed = 1u; elapsed <= 15u; ++elapsed) {
        tick(1u);
        check_battery(elapsed / 5u);
        TEST_ASSERT_EQUAL_UINT(elapsed / 3u, observed.record_failed);
        TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
        TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
        TEST_ASSERT_EQUAL_UINT(1u, observed.record_acks);
        if (elapsed == 1u) {
            TEST_ASSERT_EQUAL_UINT8(
                E_OK, Com_ReceiveSignalGroup(ComConf_ComSignalGroup_FdRecord));
            check_record(0x123u, 0xABu, 4u);
            observed.capture_record = TRUE;
        } else if (elapsed == 3u) {
            /* SWS_Com_00744. Read the snapshot taken inside Dem, before
             * its rejection returns to Com. REPLACE covers every member. */
            TEST_ASSERT_FALSE(observed.capture_record);
            check_record(0u, 0u, 0u);
        }
    }

    /* A new frame recovers just its own event. DeInit with one tick
     * left on the FD timer must discard both pending deadlines. */
    rejected_event = 0u;
    indicate_record(0x41u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroup(ComConf_ComSignalGroup_FdRecord));
    check_record(0x124u, 0xABu, 4u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    inject_battery();
    TEST_ASSERT_EQUAL_UINT(2u, observed.passed);
    Com_DeInit();
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL(COM_INIT, Com_GetStatus());
    tick(10u);
    check_battery(3u);
    TEST_ASSERT_EQUAL_UINT(5u, observed.record_failed);
    Com_IpduGroupStart(vehicle, TRUE);
    tick(9u);
    check_battery(3u);
    tick(1u);
    check_battery(4u);
    TEST_ASSERT_EQUAL_UINT(5u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.passed);
    indicate_record(0x51u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_passed);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(5u, observed.record_failed);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(6u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.passed);
    check_battery(4u);
}

/* DM-15. Refresh one deadline at a time. Both periods end on tick 7,
 * then only the FD group expires on tick 12 (SWS_Com_00889). */
static void test_shifted_deadlines(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecord;
    rejected_event = 65535u;
    inject_battery();
    indicate_record(0x31u);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    inject_battery();
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    tick(1u);
    indicate_record(0x41u);
    tick(2u);
    check_battery(0u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.passed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x124u, 0xABu, 4u);
    observed.capture_record = TRUE;
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_failed);
    TEST_ASSERT_FALSE(observed.capture_record);
    check_record(0u, 0u, 0u);

    /* Switch the rejected report to battery. Refresh each timer with
     * one tick left and check the fresh data in the FD snapshot. */
    rejected_event = 1u;
    tick(2u);
    indicate_record(0x51u);
    tick(2u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x125u, 0xABu, 4u);
    inject_battery();
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_failed);
    tick(2u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_failed);
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(4u, observed.record_failed);
    tick(1u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_UINT(4u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(3u, observed.passed);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_acks);
}

/* DM-16. Only the last monitoring owner can suspend a deadline.
 * Restore the first intervals (SWS_Com_00224, SWS_Com_00486). */
static void test_deadline_owners(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdRecord;
    inject_battery();
    tick(2u);
    indicate_record(0x31u);
    tick(2u);
    check_battery(0u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);

    /* Both have one tick left. Battery retains an owner. FD still
     * publishes the next update but must not report it to Dem. */
    Com_IpduGroupStart(battery, TRUE);
    Com_DisableReceptionDM(vehicle);
    indicate_record(0x41u);
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_acks);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x124u, 0xABu, 4u);

    /* The FD first timeout is zero. The shared battery timer keeps
     * its five-tick period across both changes of ownership. */
    Com_EnableReceptionDM(vehicle);
    tick(4u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x124u, 0xABu, 4u);
    Com_IpduGroupStop(battery);
    tick(1u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);

    /* With neither timer active, a frame can update battery data but
     * must not start its regular interval. */
    Com_DisableReceptionDM(vehicle);
    inject_battery();
    tick(5u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, read_byte(ComConf_ComSignal_BatteryByte));
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    Com_EnableReceptionDM(vehicle);
    tick(7u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    indicate_record(0x51u);
    tick(2u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_EQUAL_UINT(3u, observed.record_acks);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroup(group));
    check_record(0x125u, 0xABu, 4u);

    /* A duplicate enable must leave both deadlines due on tick ten. */
    Com_EnableReceptionDM(vehicle);
    rejected_event = 1u;
    observed.capture_record = TRUE;
    tick(1u);
    check_battery(3u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    TEST_ASSERT_EQUAL_UINT(2u, observed.record_passed);
    TEST_ASSERT_FALSE(observed.capture_record);
    check_record(0u, 0u, 0u);
}

/* DM-17. Start BatteryRx before or after VehicleRx relinquishes monitoring.
 * Losing the last owner for even part of a tick restarts the first interval.
 * Overlapping owners preserve all remaining ticks (SWS_Com_00772). */
static void check_handoff(unsigned elapsed, boolean overlap,
                          Dem_EventIdType rejected)
{
    Com_IpduGroupStop(vehicle);
    (void)memset(&observed, 0, sizeof(observed));
    rejected_event = rejected;
    Com_IpduGroupStart(vehicle, TRUE);
    inject_battery();
    tick(elapsed);
    if (overlap) {
        Com_IpduGroupStart(battery, TRUE);
    }
    Com_DisableReceptionDM(vehicle);
    Com_DisableReceptionDM(vehicle);
    indicate_record(0x31u);
    if (!overlap) {
        Com_IpduGroupStart(battery, TRUE);
    }
    Com_EnableReceptionDM(vehicle);
    Com_IpduGroupStop(battery);
    Com_IpduGroupStop(battery);

    /* Align the three-tick FD period with the next reachable battery
     * deadline. If fewer than three ticks remain, use its next period. */
    unsigned due = overlap ? (5u - elapsed) : 10u;
    unsigned prior = 0u;
    if (due < 3u) {
        tick(due);
        check_battery(1u);
        due = 5u;
        prior = 1u;
    }
    tick(due - 3u);
    check_battery(prior);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_passed);
    indicate_record(0x41u);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    check_battery(prior);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignalGroup(ComConf_ComSignalGroup_FdRecord));
    check_record(0x124u, 0xABu, 4u);
    observed.capture_record = TRUE;
    Com_EnableReceptionDM(vehicle);
    /* Check both simultaneous expiries and every intervening tick.
     * Dem rejection must not change either period (SWS_Com_00889). */
    for (unsigned offset = 0u; offset <= 15u; ++offset) {
        tick(1u);
        check_battery(prior + 1u + (offset / 5u));
        TEST_ASSERT_EQUAL_UINT(1u + (offset / 3u), observed.record_failed);
        TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
        TEST_ASSERT_EQUAL_UINT(1u, observed.record_passed);
        if (offset == 0u) {
            TEST_ASSERT_FALSE(observed.capture_record);
            check_record(0u, 0u, 0u);
        }
    }
}

static void test_deadline_handoff(void)
{
    for (unsigned elapsed = 0u; elapsed < 5u; ++elapsed) {
        check_handoff(elapsed, TRUE, 1u);
        check_handoff(elapsed, FALSE, 1u);
        check_handoff(elapsed, TRUE, 65535u);
        check_handoff(elapsed, FALSE, 65535u);
    }
}

static void test_signal_group_array_publication(void)
{
    const Com_SignalGroupIdType group = ComConf_ComSignalGroup_FdPage;
    const PduIdType id = ComConf_ComIPdu_FdPageIPdu;
    const uint8 initial[COM_FD_PAGE_LENGTH] = { 0x12u, 0x34u };
    uint8 out[COM_FD_PAGE_LENGTH];
    uint8 data[64] = { [1] = 0x80u, [2] = 7u, [14] = 3u, [63] = 1u };
    const PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };
    Com_RxIndication(id, &pdu);
    data[14] = 8u;
    data[40] = 0xACu;
    Com_RxIndication(id, &pdu);
    uint8 expected[COM_FD_PAGE_LENGTH];
    memcpy(expected, &data[2], sizeof(expected));

    /* The final group member is at byte 63. Supply exactly 63 bytes so
     * the missing member cannot be read from spare input capacity. */
    uint8 shortPage[63] = { [1] = 0x80u, [2] = 7u };
    const PduInfoType shortPdu = { shortPage, (uint8[4]){ 0u },
                                   sizeof(shortPage) };
    Com_RxIndication(id, &shortPdu);
    /* Neither a filter miss nor a clear update bit may replace the last
     * complete pending image, including the gap at byte 14. */
    data[14] = 0u;
    data[63] = 0xDDu;
    Com_RxIndication(id, &pdu);
    data[1] = 0u;
    data[63] = 7u;
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupArray(group, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, sizeof(out));
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupArray(group, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(initial, out, sizeof(out));

    data[1] = 0x80u;
    Com_RxIndication(id, &pdu);
    tick(1u);
    memcpy(expected, &data[2], sizeof(expected));
    data[14] = 0x19u;
    Com_RxIndication(id, &pdu);
    Com_IpduGroupStop(vehicle);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalGroupArray(group, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, sizeof(out));
    Com_IpduGroupStart(vehicle, FALSE);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupArray(group, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, sizeof(out));

    data[63] = 0xFEu;
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignalGroupArray(group, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(initial, out, sizeof(out));
}

static void test_dynamic_reception(void)
{
    const Com_SignalIdType id = ComConf_ComSignal_FdStream;
    const PduIdType ipdu = ComConf_ComIPdu_FdStreamIPdu;
    uint8 data[65] = { 0x80u, 0xDEu, 0xADu, 0u };
    const uint8 fallback[] = { 0xFFu, 0u, 0xFFu };
    PduInfoType pdu = { data, (uint8[4]){ 0u }, 4u };
    uint8 out[4];
    uint32 size = sizeof(out);

    /* A longer value with the invalid prefix is still valid. */
    Com_RxIndication(ipdu, &pdu);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, out[0]);
    pdu.SduLength = 0u;
    Com_RxIndication(ipdu, &pdu);
    pdu.SduLength = sizeof(data);
    Com_RxIndication(ipdu, &pdu);
    tick(1u);
    memset(out, 0x55, sizeof(out));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(3u, size);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x55u, out, sizeof(out));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(3u, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[1], out, 3u);

    /* Exact invalid match replaces both the length and bytes. */
    pdu.SduLength = 3u;
    Com_RxIndication(ipdu, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_HEX8(0xAAu, out[0]);
    data[0] = 0u;
    pdu.SduLength = 1u;
    Com_RxIndication(ipdu, &pdu);
    tick(2u);
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(3u, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(fallback, out, size);

    data[0] = 0x80u;
    Com_RxIndication(ipdu, &pdu);
    Com_IpduGroupStop(vehicle);
    tick(1u);
    /* A short read takes precedence over the stopped status. Clear the
     * previous result so the retry must actually copy the retained value. */
    memset(out, 0x55, sizeof(out));
    size = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(sizeof(fallback), size);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x55u, out, sizeof(out));
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveDynSignal(id, out, &size));
    TEST_ASSERT_EQUAL_UINT32(3u, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(fallback, out, size);
    TEST_ASSERT_EQUAL_HEX8(0x55u, out[size]);
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    /* Invalid arguments must preserve every supplied output. */
    memset(out, 0x55, sizeof(out));
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignal(id, out));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_ReceiveDynSignal(ComConf_ComSignal_FdBlock, out, &size));
    TEST_ASSERT_EQUAL_UINT32(sizeof(out), size);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveDynSignal(id, NULL_PTR, &size));
    TEST_ASSERT_EQUAL_UINT32(sizeof(out), size);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveDynSignal(id, out, NULL_PTR));
    TEST_ASSERT_EACH_EQUAL_HEX8(0x55u, out, sizeof(out));
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
}

static void test_fixed_array_reception(void)
{
    uint8 data[64] = { 0x5Au, 0xABu, [50] = 1u, [56] = 2u };
    const uint8 initial[7] = { 0u };
    const uint8 first[] = { 1u, 0u, 0u, 0u, 0u, 0u, 2u };
    const uint8 fallback[] = { 0xEEu, 0u, 0u, 0u, 0u, 0u, 0x42u };
    const Com_SignalIdType id = ComConf_ComSignal_FdBlock;
    uint8 out[7];
    PduInfoType pdu = { data, (uint8[4]){ 0u }, 2u };

    Com_RxIndication(ComConf_ComIPdu_StatusIPdu, &pdu);
    data[1] = 0u;
    TEST_ASSERT_EQUAL_HEX8(0xABu, read_byte(ComConf_ComSignal_StatusTag));

    /* Bytes 50 through 56 form one block. A missing last byte must not
     * consume the first filter occurrence or access a seventh byte. */
    uint8 shortBlock[56] = { [0] = 0x5Au, [50] = 1u };
    const PduInfoType shortPdu = { shortBlock, (uint8[4]){ 0u },
                                   sizeof(shortBlock) };
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &shortPdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(initial, out, sizeof(out));
    pdu.SduLength = 57u;
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    data[50] = 3u;
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    /* Staging and publishing the FD block must leave the immediate tag intact. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(initial, out, sizeof(out));
    TEST_ASSERT_EQUAL_HEX8(0xABu, read_byte(ComConf_ComSignal_StatusTag));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(first, out, sizeof(out));
    TEST_ASSERT_EQUAL_HEX8(0xABu, read_byte(ComConf_ComSignal_StatusTag));
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(id, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(fallback, out, sizeof(out));
}

static void test_float_filters(void)
{
    uint8 data[64] = { [3] = 0x07u, [4] = 0xFFu, [12] = 1u, [39] = 0x04u };
    const PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };
    const PduIdType id = ComConf_ComIPdu_FdTailIPdu;
    uint64 bits = 0u;

    /* ALWAYS preserves negative zero. NEVER rejects the opaque sample. */
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            host_rx_read(ComConf_ComSignal_FdSpeed, &bits));
    TEST_ASSERT_EQUAL_HEX32(0x80000000u, bits);
    TEST_ASSERT_EQUAL_UINT8(E_OK, host_rx_read(ComConf_ComSignal_FdRaw, &bits));
    TEST_ASSERT_EQUAL_HEX32(0u, bits);

    /* ONE_EVERY_N keeps positive infinity through the second sample. */
    data[3] = 0x0Fu;
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            host_rx_read(ComConf_ComSignal_FdDistance, &bits));
    TEST_ASSERT_EQUAL_HEX64(UINT64_C(0x7FF0000000000000), bits);
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            host_rx_read(ComConf_ComSignal_FdDistance, &bits));
    TEST_ASSERT_EQUAL_HEX64(UINT64_C(0xFFF0000000000000), bits);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            host_rx_read(ComConf_ComSignal_FdSpeed, &bits));
    TEST_ASSERT_EQUAL_HEX32(0xBF800000u, bits);
}

static void test_signed_filters(void)
{
    uint8 data[64] = { 0x5Au, 0u, 0xFDu };
    const host_can_frame status = { { 0x123u, 0u, CANIF_CONTROLLER_ID },
                                    HOST_CAN_STANDARD_DATA,
                                    4u,
                                    data,
                                    sizeof(data) };
    const host_can_frame fd = { { 0x456u, 0u, CANIF_CONTROLLER_ID },
                                HOST_CAN_FD,
                                15u,
                                data,
                                sizeof(data) };
    sint8 offset = 0;
    sint16 delta = 0;
    /* The 7-bit mask must reject -2 despite sign extension. */
    TEST_ASSERT_TRUE(host_rx_inject(&status));
    data[2] = 0x7Eu;
    TEST_ASSERT_TRUE(host_rx_inject(&status));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_StatusOffset, &offset));
    TEST_ASSERT_EQUAL_INT8(-3, offset);

    /* The range spans zero. Out-of-range samples cannot replace a pending
     * endpoint. Unused bits on each side are deliberately set. */
    data[57] = 0xFEu;
    data[58] = 0x73u; /* -100 */
    TEST_ASSERT_TRUE(host_rx_inject(&fd));
    data[58] = 0x6Cu; /* -101 */
    TEST_ASSERT_TRUE(host_rx_inject(&fd));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdDelta, &delta));
    TEST_ASSERT_EQUAL_INT16(-100, delta);
    data[57] = 0x01u;
    data[58] = 0x90u; /* 100 */
    TEST_ASSERT_TRUE(host_rx_inject(&fd));
    data[58] = 0x94u; /* 101 */
    TEST_ASSERT_TRUE(host_rx_inject(&fd));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdDelta, &delta));
    TEST_ASSERT_EQUAL_INT16(100, delta);

    data[57] = 0x08u;
    data[58] = 0u; /* -512 is replaced before range filtering. */
    TEST_ASSERT_TRUE(host_rx_inject(&fd));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdDelta, &delta));
    TEST_ASSERT_EQUAL_INT16(0, delta);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdDelta, &delta));
    TEST_ASSERT_EQUAL_INT16(-7, delta);
}

static void test_32_bit_filters(void)
{
    uint8 data[64] = { [40] = 0xF8u, [41] = 0xFFu, [42] = 0xFFu,
                       [43] = 0xFFu, [44] = 0x07u, [45] = 0x08u };
    PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };
    const PduIdType id = ComConf_ComIPdu_FdTailIPdu;
    uint32 ticks = 0u;
    sint32 position = 0;

    Com_RxIndication(id, &pdu);
    /* Bit 31 of the counter is unchanged. INT32_MAX is outside the range. */
    data[40] = 0u;
    data[45] = 0x07u;
    memset(&data[46], 0xFF, 4u);
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTicks, &ticks));
    TEST_ASSERT_EQUAL_HEX32(UINT32_MAX, ticks);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdPosition, &position));
    TEST_ASSERT_EQUAL_INT32(INT32_MIN, position);

    /* Replacement changes bit 31 before filtering. The missing final
     * nibble leaves the signed field untouched. */
    data[40] = 0xF0u;
    data[45] = 0x0Fu;
    pdu.SduLength = 49u;
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTicks, &ticks));
    TEST_ASSERT_EQUAL_UINT32(0u, ticks);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdPosition, &position));
    TEST_ASSERT_EQUAL_INT32(INT32_MIN, position);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTicks, &ticks));
    TEST_ASSERT_EQUAL_HEX32(0x80000001u, ticks);
}

static void test_64_bit_filters(void)
{
    uint8 data[64] = { [16] = 0xF8u, [24] = 0x07u, [26] = 0x08u };
    const PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };
    const PduIdType id = ComConf_ComIPdu_FdTailIPdu;
    uint64 timestamp = 0u;
    sint64 balance = 0;

    /* A mask of -1 covers all 64 bits. X = UINT32_MAX only sets 32. */
    memset(&data[17], 0xFF, 7u);
    Com_RxIndication(id, &pdu);
    data[20] = 0x07u;
    memset(&data[21], 0, 4u);
    /* The range includes both INT32_MIN and UINT32_MAX. Neither
     * endpoint may displace the pending INT64_MIN sample. */
    memset(&data[26], 0xFF, 4u);
    data[30] = 0xF8u;
    Com_RxIndication(id, &pdu);
    memset(&data[26], 0, 4u);
    data[30] = 0x0Fu;
    memset(&data[31], 0xFF, 4u);
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTime, &timestamp));
    TEST_ASSERT_EQUAL_HEX64(UINT64_MAX, timestamp);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdBalance, &balance));
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, balance);

    /* UINT64_MAX - 1 is invalid. UINT32_MAX + 1 passes NEW_IS_OUTSIDE. */
    data[16] = 0xF0u;
    memset(&data[17], 0xFF, 7u);
    data[24] = 0x07u;
    data[30] = 0x10u;
    memset(&data[31], 0, 4u);
    Com_RxIndication(id, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTime, &timestamp));
    TEST_ASSERT_EQUAL_HEX64(0u, timestamp);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdBalance, &balance));
    TEST_ASSERT_EQUAL_INT64(INT64_C(4294967296), balance);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_FdTime, &timestamp));
    TEST_ASSERT_EQUAL_HEX64(UINT64_C(0x8000000000000001), timestamp);
}

static void test_filtered_battery_fields(void)
{
    uint8 data[] = { 0xF5u, 0x3Fu, 0x7Eu };
    const PduInfoType pdu = { data, (uint8[4]){ 0u }, sizeof(data) };
    uint16 voltage = 0u;

    /* The 4-bit state includes both limits. The 12-bit voltage excludes
     * both, and a masked byte miss cannot overwrite the accepted byte. */
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &pdu);
    data[0] = 0x0Au;
    data[1] = 0x40u;
    data[2] = 0xFEu;
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &pdu);
    data[0] = 0xFBu;
    data[1] = 0x7Fu;
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &pdu);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.state_acks);
    TEST_ASSERT_EQUAL_HEX8(10u, observed.acknowledged_state);
    TEST_ASSERT_EQUAL_UINT(1u, observed.byte_acks);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, observed.acknowledged_byte);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_BatteryVoltage, &voltage));
    TEST_ASSERT_EQUAL_HEX16(0x3FFu, voltage);

    /* Even when every field misses, the shared I-PDU timer reloads. */
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &pdu);
    tick(1u);
    check_battery(0u);
    data[0] = 0x04u;
    data[1] = 0x80u;
    data[2] = 0xFFu;
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_BatteryVoltage, &voltage));
    TEST_ASSERT_EQUAL_HEX16(0x800u, voltage);
    TEST_ASSERT_EQUAL_UINT(2u, observed.state_acks);
    /* REPLACE maps 0xFF to the initial value before filtering. */
    TEST_ASSERT_EQUAL_UINT(2u, observed.byte_acks);
    TEST_ASSERT_EQUAL_HEX8(0x42u, observed.acknowledged_byte);
}

static void test_fd_filter_history(void)
{
    /* The high nibble is compared to the last passing sample, even if
     * that sample is still waiting for publication. */
    inject_fd(0x0Fu, 0x80u);
    inject_fd(0x21u, 0x80u);
    inject_fd(0x2Fu, 0x80u);
    inject_fd(0x36u, 0x80u);
    inject_fd(0x22u, 0x80u);
    inject_fd(0x23u, 0x80u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample_acks);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x22u, observed.acknowledged_sample);

    /* A miss must not postpone the independent deadline. Neither NOTIFY
     * nor a clear update bit consumes the first pass after timeout. */
    inject_fd(0x2Fu, 0x80u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample);
    inject_fd(0xFFu, 0x80u);
    inject_fd(0x25u, 0u);
    inject_fd(0x24u, 0x80u);
    inject_fd(0x29u, 0x80u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample_invalid);
    TEST_ASSERT_EQUAL_UINT(4u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x24u, observed.acknowledged_sample);

    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    inject_fd(0x2Eu, 0x80u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(4u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x24u, read_byte(ComConf_ComSignal_FdSample));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, TRUE);
    inject_fd(0x2Eu, 0x80u);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(5u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x2Eu, observed.acknowledged_sample);
}

static void test_fd_filter_period(void)
{
    uint8 data[64] = { 0u };
    PduInfoType pdu = { data, (uint8[4]){ 0u }, 59u };
    /* Byte 59 is missing. The first complete occurrence still passes. */
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    pdu.SduLength = sizeof(data);
    /* CAL-07. A veto must not consume the first ONE_EVERY_N slot. */
    host_rx_probe.veto = TRUE;
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    host_rx_probe.veto = FALSE;
    for (uint8 i = 1u; i <= 5u; ++i) {
        data[59] = i;
        Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
        Com_IpduGroupStart(vehicle, TRUE);
    }
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(4u, read_byte(ComConf_ComSignal_FdCounter));
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    data[59] = 6u;
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &pdu);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT8(6u, read_byte(ComConf_ComSignal_FdCounter));
}

static void test_pending_group_ownership(void)
{
    inject_battery();
    inject_fd(0x61u, 0x80u);
    Com_IpduGroupStart(battery, TRUE);
    Com_IpduGroupStop(vehicle);
    Com_IpduGroupStart(vehicle, FALSE);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.byte_acks);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_FdSample));

    /* No stopped or pre-shutdown work may leak into another activation. */
    Com_IpduGroupStop(vehicle);
    inject_fd(0x62u, 0x80u);
    Com_IpduGroupStart(vehicle, TRUE);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample_acks);
    inject_fd(0x63u, 0x80u);
    Com_DeInit();
    Com_Init(NULL_PTR);
    Com_IpduGroupStart(vehicle, FALSE);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_FdSample));
}

static void test_missing_frames(void)
{
    /* DM-02: the shared first timeout is 10, subsequent intervals are 5. */
    tick(9u);
    check_battery(0u);
    for (unsigned i = 1u; i <= 3u; ++i) {
        tick(1u);
        check_battery(i);
        tick(4u);
        check_battery(i);
    }
    /* DM-03: neither zero-first FD timer expires before reception. */
    TEST_ASSERT_EQUAL_UINT(0u, observed.tail);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample);
    inject_fd(0x55u, 0x80u);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample);
    /* DM-01: zero timeout excludes the counter despite its first interval. */
    TEST_ASSERT_EQUAL_HEX8(0x48u, read_byte(ComConf_ComSignal_FdCounter));
}

static void test_identical_frame_and_actions(void)
{
    /* DM-04, DM-09, DM-10: the second identical frame moves expiry to 9. */
    inject_battery();
    tick(4u);
    inject_battery();
    TEST_ASSERT_EQUAL_UINT(2u, observed.passed);
    tick(4u);
    check_battery(0u);
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_HEX8(5u, observed.last_state);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, observed.last_byte);
}

static void test_deadlines_when_dem_rejects_reports(void)
{
    rejected_event = 1u;
    inject_battery();
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    /* Voltage reports first. Both later signals must still be published. */
    tick(1u);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, observed.acknowledged_byte);
    TEST_ASSERT_EQUAL_HEX8(5u, observed.acknowledged_state);
    tick(3u);
    check_battery(0u);
    tick(1u);
    check_battery(1u);
    tick(4u);
    check_battery(1u);
    tick(1u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);

    /* A new frame reloads the deadline without replaying rejected reports. */
    rejected_event = 0u;
    tick(2u);
    inject_battery();
    tick(4u);
    check_battery(2u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.passed);
    tick(1u);
    check_battery(3u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_failed);
    TEST_ASSERT_EQUAL_UINT(0u, observed.record_passed);
}

static void test_rejected_frames(void)
{
    /* DM-05: neither a filter miss nor a short frame reaches Com. */
    uint8 data[] = { 1u, 2u, 3u };
    host_can_frame frame = { { 0x776u, 0u, CANIF_CONTROLLER_ID },
                             HOST_CAN_STANDARD_DATA,
                             3u,
                             data,
                             sizeof(data) };
    inject_battery();
    tick(4u);
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    frame.mailbox.CanId = 0x777u;
    frame.dlc = 2u;
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
}

static void test_partial_indication(void)
{
    /* DM-06: a short direct delivery reloads the I-PDU but not Voltage data. */
    uint8 data = 6u;
    const PduInfoType pdu = { &data, (uint8[4]){ 0u }, 1u };
    uint16 value = 0u;
    inject_battery();
    tick(4u);
    Com_RxIndication(ComConf_ComIPdu_BatteryIPdu, &pdu);
    TEST_ASSERT_EQUAL_UINT(1u, observed.passed);
    tick(4u);
    check_battery(0u);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveSignal(ComConf_ComSignal_BatteryVoltage, &value));
    TEST_ASSERT_EQUAL_HEX16(0x3CAu, value);
    tick(1u);
    check_battery(1u);
    TEST_ASSERT_EQUAL_HEX8(6u, observed.last_state);
}

static void test_enable_and_disable(void)
{
    /* DM-07: disabled reception still updates data but does not report. */
    Com_DisableReceptionDM(vehicle);
    Com_DisableReceptionDM(vehicle);
    inject_battery();
    tick(12u);
    check_battery(0u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.passed);
    TEST_ASSERT_EQUAL_HEX8(0x7Eu, read_byte(ComConf_ComSignal_BatteryByte));
    Com_EnableReceptionDM(vehicle);
    tick(9u);
    Com_EnableReceptionDM(vehicle);
    Com_DisableReceptionDM(ComConf_ComIPduGroup_VehicleTx);
    Com_EnableReceptionDM(ComConf_ComIPduGroup_VehicleTx);
    check_battery(0u);
    tick(1u);
    check_battery(1u);
}

static void test_shared_groups(void)
{
    /* DM-08: adding and removing owners must not reload a running timer. */
    inject_battery();
    tick(2u);
    Com_IpduGroupStart(battery, TRUE);
    Com_DisableReceptionDM(vehicle);
    tick(3u);
    check_battery(1u);
    Com_IpduGroupStop(battery);
    tick(10u);
    check_battery(1u);
    Com_IpduGroupStop(vehicle);
    Com_EnableReceptionDM(vehicle);
    tick(10u);
    check_battery(1u);
    Com_IpduGroupStart(vehicle, FALSE);
    tick(9u);
    check_battery(1u);
    tick(1u);
    check_battery(2u);
    Com_DeInit();
    Com_MainFunctionRx_Host();
    Com_Init(NULL_PTR);
    tick(12u);
    check_battery(2u);
}

static void test_bus_off(void)
{
    /* DM-11: closing controller ingress does not pause either deadline. */
    inject_battery();
    inject_fd(0u, 0u);
    TEST_ASSERT_TRUE(host_comm_bus_off());
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.tail);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.tail);
    tick(1u);
    check_battery(0u);
    tick(1u);
    check_battery(1u);
}

/* CAL-02. The checker and Com_Init share this range check. Zero skips
 * filtering even when the application has a binding for another I-PDU. */
static void test_callout_slot(void)
{
    Com_RxIPduConfigType ipdu = Com_RxIPdus[ComConf_ComIPdu_StatusIPdu];
    Com_RxLayoutStateType valid = { 0 };
    Com_RxLayoutStateType invalid = { 0 };
    ipdu.CalloutSlot = 0u;
    TEST_ASSERT_TRUE(Com_ValidateRxIPdu(&ipdu, 4u, &valid));
    ipdu.CalloutSlot = (COM_RX_CALLOUT_COUNT) + 1u;
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&ipdu, 4u, &invalid));
}

/* CAL-03. Invalid services fail before the hook. Stopping the last
 * owner also blocks a valid indication even when the bus stays online. */
static void test_callout_admission(void)
{
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    const PduIdType id = ComConf_ComIPdu_BatteryIPdu;
    uint8 data[3] = { 0u };
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    Com_RxIndication(COM_RX_IPDU_COUNT, &pdu);
    Com_RxIndication(id, NULL_PTR);
#if (COM_META_DATA_SUPPORT) == STD_ON
    Com_RxIndication(id, &pdu);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    pdu.SduDataPtr = NULL_PTR;
    Com_RxIndication(id, &pdu);
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
    Com_IpduGroupStop(vehicle);
    inject_battery();
    TEST_ASSERT_EQUAL_UINT(0u, host_rx_probe.calls);
    Com_IpduGroupStart(battery, FALSE);
    inject_battery();
    TEST_ASSERT_EQUAL_UINT(1u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT32(3u, host_rx_probe.length);
}

/* CAL-24. A short FD frame already has a legal wire length. */
static void test_short_fd_callout(void)
{
    uint8 bytes[] = { 0x80u, 1u, 2u, 3u, 4u };
    const host_can_frame frame = { { 0x423u, 0u, CANIF_CONTROLLER_ID },
                                   HOST_CAN_FD,
                                   5u,
                                   bytes,
                                   sizeof(bytes) };
    TEST_ASSERT_TRUE(host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_UINT(1u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT16(ComConf_ComIPdu_FdStreamIPdu, host_rx_probe.id);
    TEST_ASSERT_EQUAL_UINT32(sizeof(bytes), host_rx_probe.length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, host_rx_probe.data, sizeof(bytes));
}

/* CAL-08. The veto at tick two moves the shared deadline from three
 * to five. The sample's own update bit must not move its fifth tick. */
static void test_callout_deadlines(void)
{
    inject_fd(0x11u, 0x80u);
    tick(2u);
    host_rx_probe.veto = TRUE;
    inject_fd(0x22u, 0x80u);
    TEST_ASSERT_EQUAL_UINT(2u, host_rx_probe.calls);
    TEST_ASSERT_EQUAL_UINT32(64u, host_rx_probe.length);
    TEST_ASSERT_EQUAL_HEX8(0x22u, host_rx_probe.data[60]);
    TEST_ASSERT_EQUAL_HEX8(0x12u, host_rx_probe.data[63]);
    tick(2u);
    TEST_ASSERT_EQUAL_UINT(0u, observed.tail);
    TEST_ASSERT_EQUAL_UINT(0u, observed.sample);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample_acks);
    TEST_ASSERT_EQUAL_HEX8(0x11u, read_byte(ComConf_ComSignal_FdSample));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.tail);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample);
}

static void test_update_bit(void)
{
    /* DM-12: a cleared update bit refreshes only the shared FD deadline. */
    inject_fd(0x11u, 0x80u);
    tick(4u);
    inject_fd(0x22u, 0u);
    TEST_ASSERT_EQUAL_HEX8(0x11u, read_byte(ComConf_ComSignal_FdSample));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_FdSample));
    inject_fd(0x33u, 0x80u);
    tick(4u);
    inject_fd(0x44u, 0x80u);
    tick(4u);
    TEST_ASSERT_EQUAL_UINT(1u, observed.sample);
    TEST_ASSERT_EQUAL_HEX8(0x44u, read_byte(ComConf_ComSignal_FdSample));
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.sample);

    /* A complete sample without byte 61 counts as updated (SWS_Com_00794). */
    uint8 data[61] = { [60] = 0x55u };
    const PduInfoType partial = { data, (uint8[4]){ 0u }, sizeof(data) };
    tick(2u);
    Com_RxIndication(ComConf_ComIPdu_FdTailIPdu, &partial);
    TEST_ASSERT_EQUAL_HEX8(0u, read_byte(ComConf_ComSignal_FdSample));
    tick(1u);
    TEST_ASSERT_EQUAL_HEX8(0x55u, read_byte(ComConf_ComSignal_FdSample));
    tick(3u);
    TEST_ASSERT_EQUAL_UINT(2u, observed.sample);
    tick(1u);
    TEST_ASSERT_EQUAL_UINT(3u, observed.sample);
}

int main(void)
{
    UNITY_BEGIN();
#if (COM_META_DATA_SUPPORT) == STD_ON
    RUN_TEST(test_rx_metadata_layout);
    RUN_TEST(test_callout_immediate);
    RUN_TEST(test_callout_deferred);
    RUN_TEST(test_immediate_ids);
    RUN_TEST(test_deferred_ids);
    RUN_TEST(test_shadow_ids);
    RUN_TEST(test_array_ids);
    RUN_TEST(test_dynamic_ids);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    RUN_TEST(test_mixed_reception);
    RUN_TEST(test_invalid_notification);
    RUN_TEST(test_invalid_replacement);
    RUN_TEST(test_immediate_filters);
    RUN_TEST(test_boolean_filter_configuration);
    RUN_TEST(test_inactive_filter_parameters);
    RUN_TEST(test_boolean_filters);
    RUN_TEST(test_value_independent_filter_configuration);
    RUN_TEST(test_signal_group_snapshot);
    RUN_TEST(test_signal_group_deadline);
    RUN_TEST(test_repeated_deadlines);
    RUN_TEST(test_shifted_deadlines);
    RUN_TEST(test_deadline_owners);
    RUN_TEST(test_deadline_handoff);
    RUN_TEST(test_signal_group_array_publication);
    RUN_TEST(test_dynamic_reception);
    RUN_TEST(test_fixed_array_reception);
    RUN_TEST(test_float_filters);
    RUN_TEST(test_signed_filters);
    RUN_TEST(test_32_bit_filters);
    RUN_TEST(test_64_bit_filters);
    RUN_TEST(test_filtered_battery_fields);
    RUN_TEST(test_fd_filter_history);
    RUN_TEST(test_fd_filter_period);
    RUN_TEST(test_pending_group_ownership);
    RUN_TEST(test_missing_frames);
    RUN_TEST(test_identical_frame_and_actions);
    RUN_TEST(test_deadlines_when_dem_rejects_reports);
    RUN_TEST(test_rejected_frames);
    RUN_TEST(test_partial_indication);
    RUN_TEST(test_enable_and_disable);
    RUN_TEST(test_shared_groups);
    RUN_TEST(test_bus_off);
    RUN_TEST(test_callout_slot);
    RUN_TEST(test_callout_admission);
    RUN_TEST(test_short_fd_callout);
    RUN_TEST(test_callout_deadlines);
    RUN_TEST(test_update_bit);
    return UNITY_END();
}
