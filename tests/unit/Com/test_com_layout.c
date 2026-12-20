/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_com_layout.c
 * @brief Check Com layouts, timing parameters and transmit requests.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_Internal.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "PduR_Com.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include "host_schm.h"
#include "unity.h"

#include <stddef.h>
#include <stdint.h>

/* Reverse the references so neither I-PDU index is its signal handle. */
const Com_RxIPduConfigType Com_RxIPdus[] = {
    { .Layout = { 2u, 0u, 1u }, .SignalProcessing = COM_IMMEDIATE },
    { .Layout = { 2u, 1u, 1u }, .SignalProcessing = COM_DEFERRED }
};
const uint32 Com_RxIPduCount = 2u;
const Com_SignalIdType Com_RxSignalRefs[] = { 1u, 0u };
const Com_SignalConfigType Com_RxSignalConfigs[] = {
    { 7u, 16u, COM_BIG_ENDIAN, COM_UINT16, 0xABCDu, NULL_PTR },
    { 0u, 16u, COM_LITTLE_ENDIAN, COM_SINT16, (Com_SignalValueType)-32768,
      NULL_PTR }
};
const uint32 Com_RxSignalCount = 2u;

static unsigned attempts;
static Std_ReturnType submit_result;
static uint8 submitted[2];
/* Most cases exercise the second route. The NONE-only case selects zero. */
static PduIdType expected_route;

static void unexpected_timeout(CbkHandleIdType handle)
{
    (void)handle;
    TEST_FAIL_MESSAGE("Unexpected transmit timeout");
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = {
    unexpected_timeout, unexpected_timeout
};

Std_ReturnType PduR_ComTransmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(expected_route, TxPduId);
    TEST_ASSERT_EQUAL_UINT32(2u, PduInfoPtr->SduLength);
    ++attempts;
    submitted[0] = PduInfoPtr->SduDataPtr[0];
    submitted[1] = PduInfoPtr->SduDataPtr[1];
    return submit_result;
}

void setUp(void)
{
    attempts = 0u;
    expected_route = Com_TxIPdus[1].PduRId;
    submit_result = E_NOT_OK;
    Det_Init(NULL_PTR);
    Det_Start();
    Com_Init(NULL_PTR);
}

void tearDown(void)
{
    Com_DeInit();
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    host_schm_reset();
}

static void test_network_order_and_incomplete_read(void)
{
    uint8 data[] = { 0x12u, 0x34u };
    PduInfoType pdu = { data, NULL_PTR, 1u };
    uint16 value = 0u;
    sint16 signed_value = 0;

    Com_RxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(0u, host_schm_entry_count());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(0xABCDu, value);

    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(1u, &signed_value));
    TEST_ASSERT_EQUAL_INT16(-32768, signed_value);
    pdu.SduLength = sizeof(data);
    Com_RxIndication(0u, &pdu);
    Com_RxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(1u, &signed_value));
    TEST_ASSERT_EQUAL_INT16(0x3412, signed_value);
    data[0] = 0xFDu;
    data[1] = 0xFFu;
    Com_RxIndication(0u, &pdu);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(1u, &signed_value));
    TEST_ASSERT_EQUAL_INT16(-3, signed_value);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(0xABCDu, value);
    data[0] = 0u;
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(0x1234u, value);
}

static void test_boolean_field(void)
{
    Com_SignalConfigType field = { 7u,          1u, COM_BIG_ENDIAN,
                                   COM_BOOLEAN, 1u, NULL_PTR };
    uint8 occupied = 0u;
    uint8 data = 0x55u;

    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, 1u, &occupied));
    TEST_ASSERT_EQUAL_HEX8(0x80u, occupied);
    TEST_ASSERT_FALSE(Com_ReserveBit(7u, 1u, &occupied));
    Com_PackSignal(&field, 1u, &data);
    TEST_ASSERT_EQUAL_HEX8(0xD5u, data);
    Com_PackSignal(&field, 0u, &data);
    TEST_ASSERT_EQUAL_HEX8(0x55u, data);

    occupied = 0u;
    field.BitSize = 2u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 1u, &occupied));
    field.BitSize = 1u;
    field.InitialValue = 2u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 1u, &occupied));
}

static void test_float_layout(void)
{
    Com_SignalConfigType field = { 0u,          31u, COM_LITTLE_ENDIAN,
                                   COM_FLOAT32, 0u,  NULL_PTR };
    uint8 occupied[8] = { 0u };
    uint8 data[8] = { 0u };
    const uint8 negative_zero[] = { 0x80u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };

    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(data), occupied));
    field.BitSize = 32u;
    field.InitialValue = UINT64_C(1) << 32u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(data), occupied));
    field.InitialValue = 0u;
    field.Endianness = COM_OPAQUE;
    field.BitPosition = 1u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(data), occupied));

    field.Type = COM_FLOAT64;
    field.Endianness = COM_BIG_ENDIAN;
    field.BitPosition = 7u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(data), occupied));
    field.BitSize = 64u;
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, sizeof(data), occupied));
    Com_PackSignal(&field, UINT64_C(0x8000000000000000), data);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(negative_zero, data, sizeof(data));
    TEST_ASSERT_EQUAL_HEX64(UINT64_C(0x8000000000000000),
                            Com_UnpackSignal(&field, data));
}

static void test_opaque_float_bytes(void)
{
    /* A uint64-aligned frame makes byte 55 unaligned for binary64. */
    const Com_SignalConfigType field = { 55u * 8u,    64u, COM_OPAQUE,
                                         COM_FLOAT64, 0u,  NULL_PTR };
    const uint32 offset = field.BitPosition / 8u;
    const uint64 payload = UINT64_C(0xFFF0123456789ABC);
    uint64 storage[64u / sizeof(uint64)] = { 0u };
    uint8 *data = (uint8 *)&storage;

    data[offset - 1u] = 0x5Au;
    data[offset + sizeof(payload)] = 0xA5u;
    Com_PackSignal(&field, payload, data);
    TEST_ASSERT_EQUAL_HEX8(0x5Au, data[offset - 1u]);
    TEST_ASSERT_EQUAL_MEMORY(&payload, &data[offset], sizeof(payload));
    TEST_ASSERT_EQUAL_HEX8(0xA5u, data[offset + sizeof(payload)]);
    TEST_ASSERT_EQUAL_HEX64(payload, Com_UnpackSignal(&field, data));
}

static void test_fixed_array_layout(void)
{
    const uint8 bytes[] = { 1u, 2u };
    Com_ArrayConfigType array = { .Length = 64u };
    Com_SignalConfigType field = {
        0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &array
    };
    uint8 occupied[64] = { 0u };

    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, 64u, occupied));
    TEST_ASSERT_FALSE(Com_ReserveBit(511u, 64u, occupied));
    array.Length = 0u;
    field.BitPosition = 512u;
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, 64u, occupied));
    field.BitPosition = 0u;
    array.Length = 1u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 64u, occupied));

    uint8 freeBytes[8] = { 0u };
    array.Length = UINT32_MAX;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    array.Length = 2u;
    field.BitPosition = 56u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    field.BitPosition = 7u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    field.BitPosition = 48u;
    field.Endianness = COM_BIG_ENDIAN;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    field.Endianness = COM_OPAQUE;
    field.BitSize = 16u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    field.BitSize = 0u;
    array.Initial.Data = bytes;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    array.Initial.Length = sizeof(bytes);
    array.Invalid.Length = sizeof(bytes);
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    array.Invalid.Data = bytes;
    array.Substitute.Data = bytes;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    array.Substitute.Length = sizeof(bytes);
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, 8u, freeBytes));
}

static void test_dynamic_array_layout(void)
{
    const uint8 initial[] = { 1u, 2u };
    Com_ArrayConfigType array = { .Length = 5u,
                                  .Initial = COM_ARRAY_VALUE(initial) };
    Com_SignalConfigType field = {
        8u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &array
    };
    uint8 occupied[8] = { 0u };
    boolean dynamic = FALSE;
    TEST_ASSERT_TRUE(Com_ReserveIPduSignal(&field, 1u, 8u, &dynamic, occupied));
    TEST_ASSERT_TRUE(Com_ReserveBit(7u, 8u, occupied));
    TEST_ASSERT_FALSE(Com_ReserveBit(63u, 8u, occupied));
    array.Length = 0u;
    array.Initial = (Com_ArrayValueType){ 0 };
    field.BitPosition = 64u;
    TEST_ASSERT_FALSE(
        Com_ReserveIPduSignal(&field, 8u, 8u, &dynamic, occupied));

    dynamic = FALSE;
    field.BitPosition = 16u;
    TEST_ASSERT_FALSE(
        Com_ReserveIPduSignal(&field, 1u, 8u, &dynamic, occupied));
    array.Length = 7u;
    uint8 freeBytes[8] = { 0u };
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    array.Length = 1u;
    array.Invalid.Data = initial;
    array.Invalid.Length = sizeof(initial);
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, 8u, freeBytes));
    array.Invalid.Length = 0u;
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, 8u, freeBytes));

    /* A prefix-only frame has no tail storage, even when the configured
     * empty invalid value has an address. */
    const Com_ArrayValueType empty = { NULL_PTR, 0u };
    TEST_ASSERT_TRUE(Com_ArraysEqual(array.Invalid, empty));
    array.Invalid.Length = 1u;
    TEST_ASSERT_FALSE(Com_ArraysEqual(array.Invalid, empty));
}

static void test_signal_group_ranges(void)
{
    const Com_IPduConfigType ipdu = { 8u, 1u, 4u };
    Com_SignalGroupConfigType groups[] = { { 1u, 2u, 0u, 0u },
                                           { 3u, 2u, 0u, 0u } };
    TEST_ASSERT_TRUE(Com_ValidateSignalGroups(groups, 2u, 6u, &ipdu));
    groups[1].FirstRef = 2u;
    TEST_ASSERT_FALSE(Com_ValidateSignalGroups(groups, 2u, 6u, &ipdu));
    groups[1].FirstRef = 4u;
    TEST_ASSERT_FALSE(Com_ValidateSignalGroups(groups, 2u, 6u, &ipdu));
    groups[1].SignalCount = 0u;
    TEST_ASSERT_FALSE(Com_ValidateSignalGroups(groups, 2u, 6u, &ipdu));
    groups[1].SignalCount = UINT32_MAX;
    TEST_ASSERT_FALSE(Com_ValidateSignalGroups(groups, 2u, 6u, &ipdu));
}

static void test_signal_group_array_layout(void)
{
    Com_SignalGroupConfigType group = { 0u, 2u, 1u, 3u };
    uint8 members[] = { 0u, 0xFFu, 0u, 0xFFu };
    uint8 occupied[] = { 0xFFu, 0xFFu, 0u, 0xFFu };
    TEST_ASSERT_TRUE(
        Com_ValidateArrayLayout(&group, FALSE, members, occupied, 4u));
    TEST_ASSERT_FALSE(
        Com_ValidateArrayLayout(&group, TRUE, members, occupied, 4u));
    TEST_ASSERT_FALSE(
        Com_ValidateArrayLayout(&group, FALSE, members, occupied, 3u));
    /* Even one unrelated bit in the gap would be overwritten. */
    occupied[2] = 1u;
    TEST_ASSERT_FALSE(
        Com_ValidateArrayLayout(&group, FALSE, members, occupied, 4u));
    occupied[2] = 0u;
    group.ArrayLength = 1u;
    TEST_ASSERT_FALSE(
        Com_ValidateArrayLayout(&group, FALSE, members, occupied, 4u));
    group.ArrayLength = 3u;
    members[1] = occupied[1] = 0xFEu;
    TEST_ASSERT_FALSE(
        Com_ValidateArrayLayout(&group, FALSE, members, occupied, 4u));
}

static void test_integer_widths(void)
{
    Com_SignalConfigType field = {
        0u, 1u, COM_LITTLE_ENDIAN, COM_SINT8, (Com_SignalValueType)-1, NULL_PTR
    };
    uint8 occupied[2] = { 0u };
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, sizeof(occupied), occupied));
    TEST_ASSERT_EQUAL_INT32(-1, Com_SignedValue(Com_FieldValue(&field, 1u)));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, 1));
    occupied[0] = 0u;
    field.BitSize = 9u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(occupied), occupied));
    field.Type = COM_SINT16;
    field.BitSize = 16u;
    TEST_ASSERT_TRUE(Com_ValueFits(&field, (Com_SignalValueType)-32768));
    TEST_ASSERT_TRUE(Com_ValueFits(&field, 32767));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, (Com_SignalValueType)-32769));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, 32768));
    field.Type = COM_UINT16;
    TEST_ASSERT_TRUE(Com_ValueFits(&field, 65535));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, (Com_SignalValueType)-1));
}

static void test_32_bit_fields(void)
{
    Com_SignalConfigType field = { 0u,         32u,        COM_LITTLE_ENDIAN,
                                   COM_UINT32, UINT32_MAX, NULL_PTR };
    uint8 occupied[8] = { 0u };
    uint8 data[8] = { 0u };
    const uint8 expected[] = { 0xEFu, 0xCDu, 0xABu, 0x89u,
                               0x80u, 0x00u, 0x00u, 0x00u };

    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, sizeof(data), occupied));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, (uint64)UINT32_MAX + 1u));
    Com_PackSignal(&field, 0x89ABCDEFu, data);
    field.Type = COM_SINT32;
    field.Endianness = COM_BIG_ENDIAN;
    field.BitPosition = 39u;
    field.InitialValue = (Com_SignalValueType)INT32_MIN;
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, sizeof(data), occupied));
    TEST_ASSERT_TRUE(Com_ValueFits(&field, INT32_MAX));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, 0x80000000u));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, field.InitialValue - 1u));
    Com_PackSignal(&field, field.InitialValue, data);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, data, sizeof(data));

    field.BitSize = 31u;
    TEST_ASSERT_FALSE(Com_ValueFits(&field, field.InitialValue));
    TEST_ASSERT_EQUAL_INT32(
        -1073741824, Com_SignedValue(Com_FieldValue(&field, 0x40000000u)));
    field.BitSize = 33u;
    field.InitialValue = 0u;
    uint8 empty[8] = { 0u };
    field.BitPosition = 7u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(data), empty));
}

static void test_64_bit_fields(void)
{
    Com_SignalConfigType field = { 0u,         64u,        COM_LITTLE_ENDIAN,
                                   COM_UINT64, UINT64_MAX, NULL_PTR };
    uint8 occupied[9] = { 0u };
    uint8 data[8] = { 0u };
    const uint8 expected[] = { 0xEFu, 0xCDu, 0xABu, 0x89u,
                               0x67u, 0x45u, 0x23u, 0x01u };

    /* A 65-bit field would fit the buffer but exceeds the application type. */
    field.BitSize = 65u;
    TEST_ASSERT_FALSE(Com_ReserveSignal(&field, sizeof(occupied), occupied));
    field.BitSize = 64u;
    TEST_ASSERT_TRUE(Com_ReserveSignal(&field, sizeof(data), occupied));
    TEST_ASSERT_EQUAL_HEX64(0u, Com_FieldMask(0u));
    TEST_ASSERT_EQUAL_HEX64(0u, Com_FieldMask(65u));
    TEST_ASSERT_EQUAL_HEX64(UINT64_MAX, Com_FieldMask(field.BitSize));
    Com_PackSignal(&field, UINT64_C(0x0123456789ABCDEF), data);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, data, sizeof(data));

    field.BitSize = 63u;
    TEST_ASSERT_FALSE(Com_ValueFits(&field, UINT64_MAX));
    field.Type = COM_SINT64;
    const uint64 sign = UINT64_C(1) << 62u;
    TEST_ASSERT_TRUE(Com_ValueFits(&field, sign - 1u));
    TEST_ASSERT_FALSE(Com_ValueFits(&field, sign));
    TEST_ASSERT_EQUAL_INT64(-INT64_C(4611686018427387904),
                            Com_SignedValue(Com_FieldValue(&field, sign)));
    field.BitSize = 64u;
    TEST_ASSERT_EQUAL_INT64(
        INT64_MIN, Com_SignedValue(Com_FieldValue(&field, sign << 1u)));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, Com_SignedValue(INT64_MAX));

    /* Place the sign bit at bit 455 and the low byte at the CAN FD limit. */
    uint8 payload[64] = { 0u };
    payload[55] = 0xA5u;
    payload[63] = 0xFFu;
    field.BitPosition = 455u;
    field.Endianness = COM_BIG_ENDIAN;
    Com_PackSignal(&field, UINT64_C(0x8000000000000001), payload);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, payload[55]);
    TEST_ASSERT_EQUAL_HEX8(0x80u, payload[56]);
    TEST_ASSERT_EQUAL_HEX8(0x01u, payload[63]);
    TEST_ASSERT_EQUAL_INT64(INT64_MIN + 1,
                            Com_SignedValue(Com_UnpackSignal(&field, payload)));
}

static void test_invalid_signal_layouts(void)
{
    const Com_RxIPduConfigType overlap = { .Layout = { 2u, 0u, 2u },
                                           .SignalProcessing = COM_IMMEDIATE };
    const Com_RxIPduConfigType short_ipdu = { .Layout = { 1u, 0u, 1u },
                                              .SignalProcessing =
                                                  COM_DEFERRED };
    Com_RxLayoutStateType short_layout = { 0 };
    Com_RxLayoutStateType short_frame = { 0 };
    Com_RxLayoutStateType shared = { 0 };
    Com_RxIPduConfigType invalid = Com_RxIPdus[0];

    /* Corrupt only the low byte of the selector on the little-endian host. */
    ((unsigned char *)&invalid.SignalProcessing)[0] = 2u;
    TEST_ASSERT_EQUAL_UINT32(2u, invalid.SignalProcessing);
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&invalid, 2u, &shared));

    /* Both definitions use the first two bytes. They cannot share an
     * I-PDU, and neither fits a route that accepts one byte. */
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&Com_RxIPdus[0], 1u, &short_frame));
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&short_ipdu, 2u, &short_layout));
    TEST_ASSERT_FALSE(Com_ValidateRxIPdu(&overlap, 2u, &shared));
}

static boolean valid_tx_ipdu(const Com_TxIPduConfigType *ipdu)
{
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };

    return Com_ValidateTxIPdu(ipdu, assigned);
}

/* CAL-02. Only the signature is exercised until Tx dispatch is available. */
static boolean tx_callout(PduIdType id, PduInfoType *pdu)
{
    (void)id;
    (void)pdu;
    return TRUE;
}

static void test_callout_bindings(void)
{
    Com_TxIPduConfigType ipdu = Com_TxIPdus[1];
    TEST_ASSERT_TRUE(valid_tx_ipdu(&ipdu));
    /* Both fields accept the Tx prototype. No active ECU may silently
     * ignore either hook while the corresponding path is missing. */
    ipdu.Callout = &tx_callout;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
    ipdu.TriggerTransmitCallout = &tx_callout;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
    ipdu.Callout = NULL;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
}

static void test_tx_mode_configuration(void)
{
    Com_TxIPduConfigType ipdu = Com_TxIPdus[1];
    Com_TxModeConfigType alternate = { .Mode = COM_PERIODIC };
    ipdu.ModeFalse = &alternate;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
    alternate.PeriodTicks = 1u;
    TEST_ASSERT_TRUE(valid_tx_ipdu(&ipdu));
    alternate.Mode = COM_NONE;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
    alternate.PeriodTicks = 0u;
    ipdu.ModeTrue.OffsetTicks = 1u;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
    ipdu.ModeTrue.Mode = COM_MIXED;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
    ipdu.ModeTrue.PeriodTicks = 2u;
    TEST_ASSERT_TRUE(valid_tx_ipdu(&ipdu));
    /* Inject the first unassigned mode in the host selector byte. */
    ((unsigned char *)&alternate.Mode)[0] = 4u;
    TEST_ASSERT_EQUAL_UINT32(4u, alternate.Mode);
    TEST_ASSERT_FALSE(valid_tx_ipdu(&ipdu));
}

static void test_tx_request_sources(void)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[1];
    const uint8 value = 1u;
    /* With Retry off, a new event replaces only the repetition. */
    buffer->PendingRequests = COM_TX_REQUEST_CYCLIC | COM_TX_REQUEST_REPETITION;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &value));
    const uint8 merged = COM_TX_REQUEST_CYCLIC | COM_TX_REQUEST_EVENT;
    TEST_ASSERT_EQUAL_HEX8(merged, buffer->PendingRequests);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &value));
    TEST_ASSERT_EQUAL_HEX8(merged, buffer->PendingRequests);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, attempts);
    TEST_ASSERT_EQUAL_HEX8(COM_TX_REQUEST_NONE, buffer->PendingRequests);
    TEST_ASSERT_EQUAL_HEX8(COM_TX_REQUEST_NONE, buffer->ScheduledRequests);

    /* A mode switch can occur between freezing and submitting a batch. */
    buffer->ScheduledRequests = merged;
    buffer->PendingRequests = COM_TX_REQUEST_REPETITION;
    Com_SwitchIpduTxMode(1u, FALSE);
    TEST_ASSERT_EQUAL_HEX8(COM_TX_REQUEST_NONE, buffer->ScheduledRequests);
    TEST_ASSERT_EQUAL_HEX8(COM_TX_REQUEST_NONE, buffer->PendingRequests);
    Com_SwitchIpduTxMode(1u, TRUE);
    TEST_ASSERT_EQUAL_HEX8(COM_TX_REQUEST_EVENT, buffer->PendingRequests);
}

static void test_none_only_deadline(void)
{
    const Com_TxDeadlineType *deadline = &Com_TxDeadlines[0];
    TEST_ASSERT_EQUAL_UINT32(5u, deadline->RemainingTicks);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT32(4u, deadline->RemainingTicks);
    Com_TxConfirmation(0u, E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT32(4u, deadline->RemainingTicks);
    Com_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, deadline->RemainingTicks);
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
}

static void test_tx_deadline_configuration(void)
{
    const Com_TxTimeoutCallbackType
        incomplete[COM_TX_TIMEOUT_CALLBACK_COUNT] = { unexpected_timeout,
                                                      NULL };
    Com_TxIPduConfigType bound = Com_TxIPdus[0];
    Com_TxIPduConfigType unbound = Com_TxIPdus[1];

    /* The null entry is outside the first binding but inside the full table. */
    TEST_ASSERT_TRUE(Com_CallbacksBound(incomplete, 1u));
    TEST_ASSERT_FALSE(
        Com_CallbacksBound(incomplete, COM_TX_TIMEOUT_CALLBACK_COUNT));
    TEST_ASSERT_TRUE(valid_tx_ipdu(&bound));
    bound.TimeoutTicks = 0u;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&bound));

    unbound.FirstTimeoutTicks = 0u;
    unbound.TimeoutTicks = 3u;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&unbound));
    unbound.FirstTimeoutTicks = 5u;
    TEST_ASSERT_TRUE(valid_tx_ipdu(&unbound));
    unbound.TimeoutTicks = 0u;
    TEST_ASSERT_TRUE(valid_tx_ipdu(&unbound));
    unbound.ClearUpdateBit = COM_NO_UPDATE_BITS;
    TEST_ASSERT_FALSE(valid_tx_ipdu(&unbound));
    /* An unknown policy must fail independently of COM_NO_UPDATE_BITS. */
    ((unsigned char *)&unbound.ClearUpdateBit)[0] = 4u;
    TEST_ASSERT_EQUAL_UINT32(4u, unbound.ClearUpdateBit);
    TEST_ASSERT_FALSE(valid_tx_ipdu(&unbound));
}

/* TRG-06, TRG-14. In NONE only the first successful pull clears the
 * CommandState update bit. The second byte is CommandValue (-128). */
static void test_explicit_send_in_none_only(void)
{
    const uint8 state = 0x21u;
    uint8 data[2];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };
    expected_route = Com_TxIPdus[0].PduRId;
    submit_result = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &state));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(0u));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, attempts);
    TEST_ASSERT_EQUAL_UINT32(4u, Com_TxDeadlines[0].RemainingTicks);
    TEST_ASSERT_EQUAL_HEX8(0xA1u, submitted[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80u, submitted[1]);
    submit_result = E_OK;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(0u));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, attempts);
    TEST_ASSERT_EQUAL_UINT32(3u, Com_TxDeadlines[0].RemainingTicks);
    /* Delay confirmation so the reload is observable. */
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT32(2u, Com_TxDeadlines[0].RemainingTicks);
    Com_TxConfirmation(0u, E_OK);
    TEST_ASSERT_EQUAL_UINT32(3u, Com_TxDeadlines[0].RemainingTicks);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0xA1u, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[1]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(submitted, data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(state, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[1]);
}

static void test_pull_clears_only_after_copy(void)
{
    const uint8 state = 0x21u;
    uint8 data[] = { 0xA5u, 0xA5u, 0xA5u };
    PduInfoType pdu = { data, NULL_PTR, 1u };

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandState, &state));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(0u, attempts);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT32(1u, pdu.SduLength);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5u, data, sizeof(data));

    pdu.SduLength = sizeof(data);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_UINT32(2u, pdu.SduLength);
    TEST_ASSERT_EQUAL_HEX8(0xA1u, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80u, data[1]);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, data[2]);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(0u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(state, data[0]);
    TEST_ASSERT_FALSE(Com_TxDeadlines[0].Started);
}

static void test_transmit_clears_all_marked_fields(void)
{
    const uint8 pending = 0x33u;
    const uint8 trigger = 0x12u;
    uint8 data[2];
    PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_CommandByte, &pending));
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &trigger));
    Com_MainFunctionTx_Host();
    /* Rejection, a pull and a confirmation all leave Transmit bits set. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(1u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(0xB3u, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x92u, data[1]);
    Com_TxConfirmation(1u, E_OK);
    submit_result = E_OK;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &trigger));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(2u, attempts);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, submitted, sizeof(data));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerTransmit(1u, &pdu));
    TEST_ASSERT_EQUAL_HEX8(pending, data[0]);
    TEST_ASSERT_EQUAL_HEX8(trigger, data[1]);
}

static void test_rejection_with_monitoring_disabled(void)
{
    const uint8 value = 1u;

    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal(ComConf_ComSignal_LimitValue, &value));
    Com_MainFunctionTx_Host();
    /* This I-PDU has no callback. Observe the timer before another tick
     * could hide an erroneous one-tick start (SWS_Com_00333). */
    const Com_TxDeadlineType *deadline =
        &Com_TxDeadlines[ComConf_ComIPdu_Limit];
    TEST_ASSERT_FALSE(deadline->Started);
    TEST_ASSERT_EQUAL_UINT32(0u, deadline->RemainingTicks);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT(1u, attempts);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_network_order_and_incomplete_read);
    RUN_TEST(test_boolean_field);
    RUN_TEST(test_float_layout);
    RUN_TEST(test_opaque_float_bytes);
    RUN_TEST(test_fixed_array_layout);
    RUN_TEST(test_dynamic_array_layout);
    RUN_TEST(test_signal_group_ranges);
    RUN_TEST(test_signal_group_array_layout);
    RUN_TEST(test_integer_widths);
    RUN_TEST(test_32_bit_fields);
    RUN_TEST(test_64_bit_fields);
    RUN_TEST(test_invalid_signal_layouts);
    RUN_TEST(test_callout_bindings);
    RUN_TEST(test_tx_mode_configuration);
    RUN_TEST(test_tx_request_sources);
    RUN_TEST(test_none_only_deadline);
    RUN_TEST(test_tx_deadline_configuration);
    RUN_TEST(test_explicit_send_in_none_only);
    RUN_TEST(test_pull_clears_only_after_copy);
    RUN_TEST(test_transmit_clears_all_marked_fields);
    RUN_TEST(test_rejection_with_monitoring_disabled);
    return UNITY_END();
}
