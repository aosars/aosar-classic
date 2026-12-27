/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_routes.c
 * @brief Check TP loopback and each optional NORMAL direction.
 */
#include "host_can.h"
#include "host_comm.h"
#include "route_ack.h"
#include "Aosar_HostCan.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "CanTp.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Dem.h"
#include "LSduR_RxConfig.h"
#include "PduR.h"
#include "PduR_Cfg.h"
#include "PduR_LSduR.h"
#include "PduR_RxConfig.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "unity.h"

#ifdef TEST_DEV_ERROR_DETECT
#include "Det.h"
#include "host_det.h"
#include <string.h>
#endif /* defined(TEST_DEV_ERROR_DETECT) */

static host_can_device device = { CANIF_CONTROLLER_ID, CANIF_HRH_COUNT };

void setUp(void)
{
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, NULL_PTR));
    CanTp_Init(&CanTp_Config);
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

void tearDown(void)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    CanTp_Shutdown();
    TEST_ASSERT_TRUE(host_comm_teardown());
}

static void inject(Can_IdType id, uint8 *data, uint8 length)
{
    const Can_HwType mailbox = { .CanId = id };
    const PduInfoType pdu = { .SduDataPtr = data, .SduLength = length };
    CanIf_RxIndication(&mailbox, &pdu);
}

/* Each confirmation frees the single mailbox before the reply arrives. */
static void echo(Can_IdType id, uint8 size, uint8 pci, uint32 expectedAcks)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(expectedAcks, route_ack_count);
    TEST_ASSERT_EQUAL_HEX32(id, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(size, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(pci, frame.Data[0]);
    if (pci == 0x30u) {
        TEST_ASSERT_EQUAL_UINT8(3u, frame.Length);
        TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[1]);
        TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[2]);
    }
    inject(id, frame.Data, size);
    TEST_ASSERT_EQUAL_UINT32(expectedAcks, route_ack_count);
}

/* Keep expected signal, I-PDU and application handles independent of
 * the ECU table. Both signal lists deliberately start in reverse order. */
typedef struct
{
    PduIdType ipdu;
    Com_SignalIdType txSignal;
    Com_SignalIdType rxSignal;
    CbkHandleIdType ack;
    Can_IdType dataId;
    Can_IdType flowId;
    uint8 length;
    uint8 firstBytes;
    uint8 lastBytes;
} transfer_case;

static void transfer(const transfer_case *route, uint8 marker)
{
    const uint8 length = route->length;
    const uint32 before = route_ack_count;
    uint8 data[69];
    uint8 received[69] = { 0u };
    TEST_ASSERT_TRUE(length <= sizeof(data));
    for (uint32 i = 0u; i < length; ++i) {
        data[i] = (uint8)(marker + i);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(route->txSignal, data));
#if (COM_META_DATA_SUPPORT) == STD_ON
    /* A fixed ID ignores the temporary selection even with no slots. */
    const uint8 unused[] = { 0x44u, 0x03u, 0u, 0u };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_TriggerIPDUSendWithMetaData(route->ipdu, unused));
#else
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(route->ipdu));
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT32(before, route_ack_count);
    echo(route->dataId, route->firstBytes, 0x10u, before);
    echo(route->flowId, 3u, 0x30u, before);
    echo(route->dataId, route->lastBytes, 0x21u, before + 1u);
    TEST_ASSERT_EQUAL_UINT16(route->ack, route_ack_handle);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(route->rxSignal, received));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, received, length);
}

/* With the rotated slot maps, the third request receives its FC at
 * slot zero. The fourth returns its confirmation through slot zero. */
static void check_first_slots(void)
{
    static const transfer_case octets = { .ipdu = 2u,
                                          .txSignal = 7u + TEST_NORMAL_RX,
                                          .rxSignal = 2u,
                                          .ack = 0x476u,
                                          .dataId = 0x303u,
                                          .flowId = 0x313u,
                                          .length = 8u,
                                          .firstBytes = 8u,
                                          .lastBytes = 3u };
    transfer(&octets, 0xC1u);
    const uint32 before = route_ack_count;
    const uint8 data = 0xA9u;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(8u + TEST_NORMAL_RX, &data));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(3u));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT32(before, route_ack_count);
    /* No user timeout table. Hold the SF until the one-tick deadline
     * expires. Late success still acknowledges the frame, without a pass. */
    TEST_ASSERT_EQUAL_UINT32(1u, route_event_count);
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT32(2u, route_event_count);
    TEST_ASSERT_EQUAL_UINT16(0x604u, route_event_id);
    TEST_ASSERT_EQUAL_UINT8(DEM_EVENT_STATUS_PREFAILED, route_event_status);
    TEST_ASSERT_EQUAL_UINT32(before, route_ack_count);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(2u, route_event_count);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, route_ack_count);
    TEST_ASSERT_EQUAL_UINT16(0x587u, route_ack_handle);
    TEST_ASSERT_EQUAL_HEX32(0x304u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(2u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(1u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(data, frame.Data[1]);
}

#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((COM_DEV_ERROR_DETECT) == STD_OFF)
/* META-28. The service exists but a fixed-ID signal owns no address slot. */
static void check_empty_slots(void)
{
    const uint8 saved[4] = { 0x34u, 0x12u, 0xCDu, 0xABu };
    uint8 meta[4] = { 0x34u, 0x12u, 0xCDu, 0xABu };
    uint8 value = 0x68u;
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            Com_ReceiveSignalWithMetaData(4u, &value, meta));
    TEST_ASSERT_EQUAL_HEX8(0x68u, value);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(saved, meta, sizeof(meta));
    TEST_ASSERT_EQUAL_UINT8(
        COM_SERVICE_NOT_AVAILABLE,
        Com_SendSignalWithMetaData(8u + TEST_NORMAL_RX, &value, meta));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK,
                            Com_TriggerIPDUSendWithMetaData(3u, NULL_PTR));
    Com_MainFunctionTx_Host();
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(0u, route_ack_count);
}
#endif /* metadata API enabled without DET */

static void test_profiles(void)
{
    static const transfer_case classic = { .ipdu = 0u,
                                           .txSignal = 6u + TEST_NORMAL_RX,
                                           .rxSignal = 1u,
                                           .ack = 0x143u,
                                           .dataId = 0x301u,
                                           .flowId = 0x311u,
                                           .length = 10u,
                                           .firstBytes = 8u,
                                           .lastBytes = 5u };
    static const transfer_case fd = { .ipdu = 1u,
                                      .txSignal = 5u + TEST_NORMAL_RX,
                                      .rxSignal = 0u,
                                      .ack = 0x254u,
                                      .dataId = 0x40000302u,
                                      .flowId = 0x40000312u,
                                      .length = 69u,
                                      .firstBytes = 64u,
                                      .lastBytes = 8u };
    TEST_ASSERT_EQUAL_UINT32(0u, route_ack_count);
    TEST_ASSERT_EQUAL_UINT32(TEST_NORMAL_RX, LSduR_RxDestinationCount);
    TEST_ASSERT_EQUAL_UINT32(TEST_NORMAL_RX, PduR_RxDestinationCount);
    TEST_ASSERT_EQUAL_UINT32(8u + TEST_NORMAL_RX, CANIF_RX_PDU_COUNT);
    TEST_ASSERT_EQUAL_UINT32(8u + TEST_NORMAL_TX, CANIF_TX_PDU_COUNT);
    TEST_ASSERT_EQUAL_UINT32(5u + TEST_NORMAL_RX, COM_RX_IPDU_COUNT);
    TEST_ASSERT_EQUAL_UINT32(4u + TEST_NORMAL_TX, COM_TX_IPDU_COUNT);

#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((COM_DEV_ERROR_DETECT) == STD_OFF)
    check_empty_slots();
#endif /* metadata API enabled without DET */
    transfer(&classic, 0x41u);
    TEST_ASSERT_EQUAL_UINT32(0u, route_event_count);
    transfer(&fd, 0x81u);
    TEST_ASSERT_EQUAL_UINT32(1u, route_event_count);
    TEST_ASSERT_EQUAL_UINT16(0x431u, route_event_id);
    TEST_ASSERT_EQUAL_UINT8(DEM_EVENT_STATUS_PREPASSED, route_event_status);
    check_first_slots();
    /* The last Rx N-SDU uses data slot 4. An accepted sample makes a
     * missing frame distinguishable from the next filtered update. */
    uint8 single[2] = { 0x01u, 0xD5u };
    uint8 value = 0u;
    inject(0x305u, single, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(4u, &value));
    TEST_ASSERT_EQUAL_HEX8(single[1], value);
    single[1] = 0x55u;
    inject(0x305u, single, 2u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(4u, &value));
#if TEST_NORMAL_RX > 0u
    TEST_ASSERT_EQUAL_HEX8(single[1], value);
    uint8 sample = 0xA6u;
    inject(2u, &sample, 1u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(6u, &value));
    TEST_ASSERT_EQUAL_HEX8(sample, value);
#else
    TEST_ASSERT_EQUAL_HEX8(0xD5u, value);
#if (PDUR_DEV_ERROR_DETECT) == STD_OFF
    /* A direct NORMAL call must never alias a TP signal. */
    single[1] = 0xA7u; /* Would pass the TP filter. */
    const PduInfoType info = { .SduDataPtr = &single[1], .SduLength = 1u };
    PduR_LSduRRxIndication(0u, &info);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(4u, &value));
    TEST_ASSERT_EQUAL_HEX8(0xD5u, value);
#endif /* (PDUR_DEV_ERROR_DETECT) == STD_OFF */
#endif /* TEST_NORMAL_RX > 0u */
#if TEST_NORMAL_TX > 0u
    const uint32 before = route_ack_count;
    const uint8 command = 0xB7u;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendSignal((COM_RX_SIGNAL_COUNT) + 4u, &command));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(4u));
    Com_MainFunctionTx_Host();
    TEST_ASSERT_EQUAL_UINT32(before, route_ack_count);
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(&frame));
    TEST_ASSERT_EQUAL_UINT32(before + 1u, route_ack_count);
    TEST_ASSERT_EQUAL_UINT16(0x365u, route_ack_handle);
    TEST_ASSERT_EQUAL_HEX32(1u, frame.CanId);
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Length);
    TEST_ASSERT_EQUAL_HEX8(command, frame.Data[0]);
#endif /* TEST_NORMAL_TX > 0u */
    transfer(&classic, 0x61u);
    TEST_ASSERT_EQUAL_UINT32(2u, route_event_count);
}

int main(int argc, char *argv[])
{
#ifdef TEST_DEV_ERROR_DETECT
    if (argc == 2) {
        static const Det_HookType hooks[] = { &host_det_print };
        const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        Det_Init(&config);
        Det_Start();
        if (strcmp(argv[1], "online") == 0) {
            PduR_Init(NULL_PTR);
        }
        /* State and handle errors take precedence over a null descriptor. */
        PduR_LSduRRxIndication(0u, NULL_PTR);
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif /* defined(TEST_DEV_ERROR_DETECT) */
    UNITY_BEGIN();
    RUN_TEST(test_profiles);
    return UNITY_END();
}
