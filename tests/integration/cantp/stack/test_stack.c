/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_stack.c
 * @brief Com loopback, independent frame routes and FC failure recovery.
 */
#include "stack.h"
#include "Aosar_HostCan.h"
#include "Can.h"
#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanSM_CanIf.h"
#include "CanTp.h"
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Com_Cfg.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "Dem.h"
#include "Det.h"
#include "LSduR.h"
#include "LSduR_RxConfig.h"
#include "PduR.h"
#include "Platform_Types.h"
#include "SchM_CanTp.h"
#include "SchM_Com.h"
#include "Std_Types.h"
#include "check_cantp.h"
#include "host_det.h"
#include "host_schm.h"
#include "tp_frames.h"
#include "tp_routes.h"
#include "unity.h"

#include <stddef.h>
#include <string.h>

/* setUp clears these observations. The host task invokes each callback
 * synchronously, so the fixture needs no lock. */
static struct
{
    uint32 polls;         /**< Zero-length Rx capacity queries since setup. */
    PduIdType poll_id;    /**< Last queried Com handle when polls is nonzero. */
    uint32 indications;   /**< PduR terminal calls, including failed Rx. */
    uint32 confirmations; /**< PduR terminal calls, including failed Tx. */
    PduIdType rx_id; /**< Last Com destination when indications is nonzero. */
    PduIdType tx_id; /**< Last Com source when confirmations is nonzero. */
    Std_ReturnType rx_result; /**< Last indicated Rx status. */
    Std_ReturnType tx_result; /**< Last confirmed Tx status. */
    uint32 deliveries;        /**< Rx hooks before deferred publication. */
    uint32 previews;          /**< Mixed 29 entry and submission calls. */
    uint32 rx_timeouts;       /**< Deferred tail deadline notifications. */
    uint32 tx_timeouts;       /**< Mixed 29 cancellation notifications. */
    uint32 rx_failed; /**< Tail PREFAILED reports after user notification. */
    uint32 tx_failed; /**< Flag PREFAILED reports after user notification. */
    uint32 rx_passed; /**< Monitored tail receptions. */
    uint32 tx_passed; /**< Monitored flag confirmations. */
    boolean veto;     /**< Reject Mixed 29 while set. */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    Std_ReturnType gap_result;   /**< STmin write during FD restart. */
    Std_ReturnType other_result; /**< BS write on the idle Classic row. */
#endif                           /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    Can_IdType restart_id;       /**< Fixed route for the timeout hook's SF. */
} app;

/* A real copy must not count as a poll even if both return BUFREQ_OK.
 * @see SWS_CanTp_00222 */
BufReq_ReturnType stack_copy_rx_data(PduIdType id, const PduInfoType *info,
                                     PduLengthType *bufferSizePtr)
{
    TEST_ASSERT_NOT_NULL(info);
    if (info->SduLength == 0u) {
        TEST_ASSERT_NULL(info->SduDataPtr);
        ++app.polls;
        app.poll_id = id;
    }
    return Com_CopyRxData(id, info, bufferSizePtr);
}

/* Count at the actual PduR/Com boundary. Com silently ignores a
 * duplicate confirmation for an already released transfer. */
void stack_record_rx_indication(PduIdType id, Std_ReturnType result)
{
    ++app.indications;
    app.rx_id = id;
    app.rx_result = result;
    Com_TpRxIndication(id, result);
}

void stack_record_tx_confirmation(PduIdType id, Std_ReturnType result)
{
    ++app.confirmations;
    app.tx_id = id;
    app.tx_result = result;
    Com_TpTxConfirmation(id, result);
}

/* The fixture controls controller mode directly. */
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

static boolean observe(PduIdType id, const PduInfoType *info)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((id >= CLASSIC) && (id <= MIXED));
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(info->SduDataPtr);
    /* Only generic N-SDUs carry addresses above CanTp. */
    if ((id == CLASSIC) || (id == FD)) {
        TEST_ASSERT_NULL(info->MetaDataPtr);
    }
    ++app.deliveries;
    return TRUE;
}

static boolean preview(PduIdType id, PduInfoType *info)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(MIXED, id);
    TEST_ASSERT_NOT_NULL(info);
    TEST_ASSERT_NOT_NULL(info->MetaDataPtr);
    ++app.previews;
    return !app.veto;
}

/* The same Mixed 29 transfer exercises independent Com deadlines. */
Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_TRUE((EventId == 0x31u) || (EventId == 0x62u));
    const boolean rx = EventId == 0x31u;
    if (EventStatus == DEM_EVENT_STATUS_PREFAILED) {
        uint32 *failed = rx ? &app.rx_failed : &app.tx_failed;
        ++(*failed);
        TEST_ASSERT_EQUAL_UINT32(rx ? app.rx_timeouts : app.tx_timeouts,
                                 *failed);
    } else {
        TEST_ASSERT_EQUAL_UINT8(DEM_EVENT_STATUS_PREPASSED, EventStatus);
        uint32 *passed = rx ? &app.rx_passed : &app.tx_passed;
        ++(*passed);
    }
    return E_OK;
}

static void rx_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(RX_TAIL, handle);
    ++app.rx_timeouts;
}

static void tx_timeout(CbkHandleIdType handle)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_EQUAL_UINT16(TX_FLAG, handle);
    ++app.tx_timeouts;
}
const Com_RxIpduCalloutType Com_RxIpduCallouts[1] = { &observe };
const Com_TxIpduCalloutType Com_TxIpduCallouts[1] = { &preview };
const Com_RxTimeoutCallbackType Com_RxTimeoutCallbacks[1] = { &rx_timeout };
const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[1] = { &tx_timeout };

static void online(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetControllerMode(0u, CAN_CS_STARTED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
}

static void start_stack(const CanTp_ConfigType *cfg)
{
    (void)memset(&app, 0, sizeof(app));
    tp_stop_count = 0u;
    host_schm_reset();
    host_det_clear();
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_UINT16(2u, cfg->ChannelCount);
    CanTp_Init(cfg);
    Com_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_INT(COM_INIT, Com_GetStatus());
    Com_IpduGroupStart(0u, TRUE);
    Com_IpduGroupStart(1u, TRUE);
    online();
}

void setUp(void)
{
    start_stack(&CanTp_Config);
}

#if defined(TEST_STACK_SWEEPS)
static void print_overflow_case(void);
#endif /* TEST_STACK_SWEEPS */

void tearDown(void)
{
#if defined(TEST_STACK_SWEEPS)
    if (Unity.CurrentTestFailed != 0u) {
        print_overflow_case();
    }
#endif /* TEST_STACK_SWEEPS */
    /* Unity aborts the next assertion after a failure. Deinitialize
     * first so the next setup cannot trigger a repeated Init stop. */
    const Std_ReturnType stopped = CanIf_SetControllerMode(0u, CAN_CS_STOPPED);
    CanTp_Shutdown();
    Com_DeInit();
    CanIf_DeInit();
    Can_DeInit();
    TEST_ASSERT_EQUAL_UINT8(E_OK, stopped);
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_FALSE(host_det_overflowed());
}

static void receive(Can_IdType id, uint8 *bytes, uint32 size)
{
    const Can_HwType mailbox = { .CanId = id };
    const PduInfoType pdu = { .SduDataPtr = bytes, .SduLength = size };
    CanIf_RxIndication(&mailbox, &pdu);
}

/* Complete the write before echoing it so the single host mailbox can
 * immediately carry the reverse FC or the next data frame. */
static void take(Aosar_HostCanFrameType *frame, Can_IdType id,
                 uint8 length_bytes)
{
    TEST_ASSERT_TRUE(Aosar_HostCanComplete(frame));
    TEST_ASSERT_EQUAL_HEX32(id, frame->CanId);
    TEST_ASSERT_EQUAL_UINT8(length_bytes, frame->Length);
}

static void echo(Aosar_HostCanFrameType *frame)
{
    receive(frame->CanId, frame->Data, frame->Length);
}

static void idle(void)
{
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_FALSE(Aosar_HostCanComplete(&frame));
}

/* FALSE means the single mailbox still holds an unconfirmed write.
 * Bus-off must fail that write before the caller brings CAN back online. */
static void fail_pending_write(void)
{
    TEST_ASSERT_FALSE(Aosar_HostCanDrainTx(TRUE));
    TEST_ASSERT_TRUE(Aosar_HostCanBusOff(0u));
}

static void trigger(PduIdType id)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(id));
    Com_MainFunctionTx_Host();
}

static void cts(Can_IdType id, boolean padded)
{
    Aosar_HostCanFrameType frame;
    take(&frame, id, padded ? 8u : 3u);
    const uint8 grant[8] = { 0x30u, 2u, 1u, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(grant, frame.Data, frame.Length);
    echo(&frame);
}

/* Each vector supplies its own frame count and final wire size. Compare
 * every data byte before reassembly, including CF sequence wrap. */
static void transfer(PduIdType id, uint32 length_bytes, uint32 frames,
                     uint8 last_bytes)
{
    TEST_ASSERT_TRUE((id == FD) || (id == CLASSIC));
    const boolean fd = id == FD;
    const Can_IdType bus = fd ? 0x40000322u : 0x321u;
    const uint8 dl = fd ? 64u : 8u;
    const uint32 before = app.deliveries;
    const uint32 sent = app.confirmations;
    const uint32 received = app.indications;
    uint8 data[520];
    uint8 result[520];
    TEST_ASSERT_TRUE(length_bytes <= sizeof(data));
    for (uint32 i = 0u; i < length_bytes; ++i) {
        data[i] = (uint8)(i + length_bytes);
    }
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(fd ? TX_FD : TX_CLASSIC, data, length_bytes));
    trigger(id);
    uint32 offset = 0u;
    for (uint32 i = 0u; i < frames; ++i) {
        Aosar_HostCanFrameType frame;
        const boolean last = (i + 1u) == frames;
        uint32 header = 1u;
        if (i != 0u) {
            if ((i % 2u) == 1u) {
                cts(bus, !fd);
            }
            if (i > 1u) {
                /* A new grant must still respect the last CF gap. */
                idle();
                CanTp_MainFunction();
            }
        }
        /* ADR-31. Confirming a CTS or intermediate data frame must
         * leave both upper transfers open. Only the last write ends Tx. */
        TEST_ASSERT_EQUAL_UINT32(sent, app.confirmations);
        take(&frame, bus, last ? last_bytes : dl);
        TEST_ASSERT_EQUAL_UINT32(last ? (sent + 1u) : sent, app.confirmations);
        TEST_ASSERT_EQUAL_UINT32(received, app.indications);
        if (i != 0u) {
            TEST_ASSERT_EQUAL_HEX8(0x20u | (i & 0x0Fu), frame.Data[0]);
        } else if (frames > 1u) {
            TEST_ASSERT_EQUAL_HEX8(0x10u | (length_bytes >> 8u), frame.Data[0]);
            TEST_ASSERT_EQUAL_UINT8((uint8)length_bytes, frame.Data[1]);
            header = 2u;
        } else if (length_bytes > 7u) {
            TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[0]);
            TEST_ASSERT_EQUAL_UINT8(length_bytes, frame.Data[1]);
            header = 2u;
        } else {
            TEST_ASSERT_EQUAL_UINT8(length_bytes, frame.Data[0]);
        }
        TEST_ASSERT_TRUE(offset < length_bytes);
        const uint32 count = last ? (length_bytes - offset) : (dl - header);
        TEST_ASSERT_TRUE(count <= (length_bytes - offset));
        TEST_ASSERT_TRUE(header + count <= frame.Length);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[offset], &frame.Data[header], count);
        for (uint32 j = header + count; j < frame.Length; ++j) {
            TEST_ASSERT_EQUAL_HEX8(0xA5u, frame.Data[j]);
        }
        offset += count;
        TEST_ASSERT_EQUAL_UINT32(before, app.deliveries);
        echo(&frame);
    }
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(sent + 1u, app.confirmations);
    TEST_ASSERT_EQUAL_UINT16(id, app.tx_id);
    TEST_ASSERT_EQUAL_UINT8(E_OK, app.tx_result);
    TEST_ASSERT_EQUAL_UINT32(received + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(id, app.rx_id);
    TEST_ASSERT_EQUAL_UINT8(E_OK, app.rx_result);
    uint32 size = sizeof(result);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignal(fd ? RX_FD : RX_CLASSIC, result, &size));
    TEST_ASSERT_EQUAL_UINT32(length_bytes, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, result, size);
    idle();
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-33. Optional padding covers short data and FC on the classic route. */
static void test_classic(void)
{
    transfer(CLASSIC, 7u, 1u, 8u);
    transfer(CLASSIC, 8u, 2u, 8u);
    transfer(CLASSIC, 13u, 2u, 8u);
    transfer(CLASSIC, 14u, 3u, 8u);
    transfer(CLASSIC, 128u, 19u, 8u);
}

/* TP-34/35. The host represents DLC 9 as twelve wire bytes. The last
 * CF of the 72-byte SDU includes exactly one nonzero padding byte. */
static void test_fd(void)
{
    transfer(FD, 7u, 1u, 8u);
    transfer(FD, 8u, 1u, 12u);
    transfer(FD, 62u, 1u, 64u);
    transfer(FD, 63u, 2u, 2u);
    transfer(FD, 64u, 2u, 3u);
    transfer(FD, 72u, 2u, 12u);
    transfer(FD, 125u, 2u, 64u);
    transfer(FD, 126u, 3u, 2u);
    transfer(FD, 520u, 9u, 20u);
}

/* Normal Fixed uses four bytes. Mixed 29 appends N_AE to the same pair
 * of host-order uint16 addresses. */
static const uint8 rx_initial[5] = { 0x11u, 0u, 0x22u, 0u, 0x43u };
static const uint8 persistent[5] = { 1u, 0u, 2u, 0u, 3u };
static const uint8 address[5] = { 0x12u, 0u, 0x34u, 0u, 0x56u };

static void tick_tx(uint8 ticks)
{
    for (uint8 i = 0u; i < ticks; ++i) {
        Com_MainFunctionTx_Host();
    }
}

/* TP-29/36. Acceptance clears the live bit before CF1. The frozen
 * copy must still carry the bit. Only the matching address advances
 * each direction of the Normal Fixed connection.
 * @see SWS_CanTp_00333, SWS_CanTp_00336, SWS_Com_00062 */
static void test_normal_fixed(void)
{
    const uint8 data[7] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u };
    const uint8 tag = 9u;
    uint8 out[7];
    uint8 meta[4];
    uint32 size = sizeof(out);
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_TAG, &tag));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignalWithMetaData(
                                      TX_SHORT, data, sizeof(data), address));
    trigger(NORMAL_FIXED);
    take(&frame, 0x98DA3412u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x10u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(14u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8(tag, frame.Data[2]);
    echo(&frame);
    take(&frame, 0x98DA1234u, 3u);
    const uint8 grant[3] = { 0x30u, 2u, 1u };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(grant, frame.Data, sizeof(grant));
    receive(0x98DA1334u, frame.Data, frame.Length);
    receive(0x98DA1235u, frame.Data, frame.Length);
    idle();
    echo(&frame);
    take(&frame, 0x98DA3412u, 8u);
    /* Bit 55 belongs to CF1, beyond the first six payload bytes. */
    TEST_ASSERT_EQUAL_HEX8(0x80u, frame.Data[1]);
    echo(&frame);
    CanTp_MainFunction();
    take(&frame, 0x98DA3412u, 2u);
    receive(0x98DA3512u, frame.Data, frame.Length);
    receive(0x98DA3413u, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    echo(&frame);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_SHORT, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(sizeof(data), size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, out, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address, meta, sizeof(meta));
    /* A failed transfer still clears on acceptance. The next SF
     * exposes the live bit without a further tag write. */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_TAG, &tag));
    trigger(NORMAL_FIXED);
    take(&frame, 0x98DA3412u, 8u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(3u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(TX_SHORT, data, 0u));
    trigger(NORMAL_FIXED);
    take(&frame, 0x98DA3412u, 8u);
    TEST_ASSERT_EQUAL_UINT8(7u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(tag, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[7]);
    echo(&frame);
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_SHORT, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(0u, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address, meta, sizeof(meta));
    TEST_ASSERT_EQUAL_UINT32(2u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-23-25/29/36. The temporary address and tail survive caller reuse
 * and live writes. An unmatched FC or CF must leave both sessions intact. */
static void test_mixed(void)
{
    const uint8 flag = 42u;
    uint8 data[64];
    uint8 temporary[5];
    uint8 out[512];
    uint8 meta[5];
    uint32 size = sizeof(out);
    Aosar_HostCanFrameType frame;
    for (uint32 i = 0u; i < sizeof(data); ++i) {
        data[i] = (uint8)i;
    }
    (void)memcpy(temporary, address, sizeof(temporary));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_FLAG, &flag));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendDynSignal(TX_TAIL, data, sizeof(data)));
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_TriggerIPDUSendWithMetaData(MIXED, temporary));
    (void)memset(temporary, 0, sizeof(temporary));
    tick_tx(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, app.previews);
    take(&frame, 0xD8CE3412u, 64u);
    const uint8 head[] = { 0x56u, 0x10u, 72u, 42u };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(head, frame.Data, sizeof(head));
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Data[10]);
    echo(&frame);
    /* Replace bytes still due in CF1 before shortening the next image. */
    const uint8 next[64] = { [0] = 0xA9u };
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendDynSignal(TX_TAIL, next, sizeof(next)));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(TX_TAIL, next, 1u));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_TriggerIPDUSend(MIXED));
    tick_tx(1u);
    take(&frame, 0xD8CE1234u, 4u);
    const uint8 grant[] = { 0x56u, 0x30u, 2u, 1u };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(grant, frame.Data, sizeof(grant));
    receive(0xD8CE1334u, frame.Data, frame.Length);
    receive(0xD8CE1235u, frame.Data, frame.Length);
    idle();
    echo(&frame);
    take(&frame, 0xD8CE3412u, 16u);
    TEST_ASSERT_EQUAL_HEX8(0x56u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x21u, frame.Data[1]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[53], &frame.Data[2], 11u);
    receive(0xD8CE3512u, frame.Data, frame.Length);
    receive(0xD8CE3413u, frame.Data, frame.Length);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    echo(&frame);
    TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_TAIL, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(0u, size);
    Com_MainFunctionRx_Host();
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_TAIL, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(sizeof(data), size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, out, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address, meta, sizeof(meta));
    /* Confirmation while MDT runs delays the next SF by three Com ticks. */
    tick_tx(2u);
    idle();
    tick_tx(1u);
    take(&frame, 0xD8CE0201u, 12u);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Data[0]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT8(9u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[10]);
    echo(&frame);
    Com_MainFunctionRx_Host();
    uint8 value = 0u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(RX_FLAG, &value));
    TEST_ASSERT_EQUAL_UINT8(flag, value);
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_TAIL, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_UINT8(next[0], out[0]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(persistent, meta, sizeof(meta));
    TEST_ASSERT_EQUAL_UINT32(0u, app.tx_timeouts);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void tick_tp(uint8 ticks)
{
    for (uint8 i = 0u; i < ticks; ++i) {
        CanTp_MainFunction();
    }
}

static void report(uint32 index, uint8 service, uint8 error)
{
    const host_det_event *event = host_det_get(index);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(CANTP_MODULE_ID, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(service, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(error, event->error_id);
}

/* ADR-58. Both offsets count from the refused FF on tick zero. */
typedef struct
{
    uint8 firstTick;   /**< New FF tick, 0 to 255, 0 for immediate. */
    uint8 confirmTick; /**< OVFLW tick, firstTick to 255, 0 for immediate. */
} OverflowTiming;

/* The ECU stores N_Br + N_Ar. Round the two intervals independently.
 * Expected deadlines are fixed test values at a 1 ms task period. */
typedef struct
{
    uint32 narUs;  /**< FC confirmation timeout in microseconds. */
    uint32 nbrUs;  /**< Combined budget in microseconds, above narUs. */
    uint8 arTicks; /**< N_Ar ticks from the refused FF, 1 to 4. */
    uint8 brTicks; /**< N_Br ticks from the replacement FF, 1 to 4. */
} OverflowBudget;

static void check_polls(uint32 count, PduIdType id)
{
    TEST_ASSERT_EQUAL_UINT32(count, app.polls);
    if (count != 0u) {
        TEST_ASSERT_EQUAL_UINT16(id, app.poll_id);
    }
}

/* TP-43/ADR-57 to ADR-67. The old OVFLW still owns the mailbox when
 * another FF claims the Com buffer.
 * @see SWS_CanTp_00318, SWS_CanTp_00311, SWS_CanTp_00370, SWS_CanTp_00362,
 * SWS_CanTp_00166, SWS_CanTp_00364, ECUC_CanTp_00245 */
static void check_long_overflow(boolean fd, OverflowTiming timing,
                                Std_ReturnType result,
                                const OverflowBudget *budget)
{
    const PduIdType destination = fd ? FD : CLASSIC;
    TEST_ASSERT_TRUE(timing.firstTick <= timing.confirmTick);
    TEST_ASSERT_TRUE((result == E_OK) || (result == E_NOT_OK));
    const Can_IdType id = fd ? 0x40000322u : 0x321u;
    const uint8 width = fd ? 12u : 8u;
    uint8 invalid[12] = { 0x10u, 0u, 0u, 0u, 0x0Fu, 0xFFu };
    uint8 oversized[12] = { 0x10u, 0u, 1u, 0u, 0u, 8u };
    uint8 first[12] = { 0x10u, width, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u };
    receive(id, invalid, width);
    idle();
    receive(id, oversized, width);
    /* Only the new FF has an upper session to abort. On a tie,
     * report the old confirmation timeout before the new N_Br. */
    uint32 errors = 0u;
    uint32 indications = 0u;
    uint32 polls = 0u;
    for (uint32 tick = 0u; tick <= timing.confirmTick; ++tick) {
        if (tick != 0u) {
            tick_tp(1u);
        }
        /* Poll on every N_Br tick, including the deadline, and stop
         * after expiry even if the old write is still pending. */
        if ((tick > timing.firstTick) && (indications == 0u)) {
            ++polls;
        }
        if (tick == budget->arTicks) {
            report(errors, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
            report(errors + 1u, 0x06u, CANTP_E_RX_COM);
            errors += 2u;
        }
        if (tick == ((uint32)timing.firstTick + budget->brTicks)) {
            report(errors, 0x06u, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
            report(errors + 1u, 0x06u, CANTP_E_RX_COM);
            errors += 2u;
            indications = 1u;
            TEST_ASSERT_EQUAL_UINT16(destination, app.rx_id);
            TEST_ASSERT_EQUAL(E_NOT_OK, app.rx_result);
        }
        TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(indications, app.indications);
        if (tick == timing.firstTick) {
            receive(id, first, width);
            TEST_ASSERT_EQUAL_UINT32(0u, app.indications);
            TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
        }
        check_polls(polls, destination);
        TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    }
    if (result == E_OK) {
        Aosar_HostCanFrameType frame;
        take(&frame, id, fd ? 3u : 8u);
        const uint8 reply[8] = { 0x32u, 2u,    1u,    0xA5u,
                                 0xA5u, 0xA5u, 0xA5u, 0xA5u };
        TEST_ASSERT_EQUAL_HEX8_ARRAY(reply, frame.Data, frame.Length);
        report(errors, 0x40u, CANTP_E_FC_OVERFLOW_TRANSMITTED);
        ++errors;
    } else {
        fail_pending_write();
        if (timing.confirmTick < budget->arTicks) {
            report(errors, 0x40u, CANTP_E_COM);
            ++errors;
        }
        TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
        TEST_ASSERT_EQUAL_UINT32(indications, app.indications);
        online();
    }
    TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(indications, app.indications);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    check_polls(polls, destination);
    idle();
    if (indications == 0u) {
        /* The replacement FF still has at least one N_Br poll left. */
        tick_tp(1u);
        ++polls;
    } else {
        /* N_Br expired. Distinguish the retry from stale bytes. */
        first[2] = 0xB7u;
        receive(id, first, width);
    }
    /* For an FF on the old N_Ar deadline, wait one tick on each
     * side of CTS confirmation if N_Ar allows it. Neither interval
     * may poll. Otherwise keep confirmation and delivery immediate. */
    const uint8 quietTicks =
        ((timing.firstTick == budget->arTicks) && (budget->arTicks > 1u)) ? 1u
                                                                          : 0u;
    check_polls(polls, destination);
    tick_tp(quietTicks);
    check_polls(polls, destination);
    cts(id, !fd);
    tick_tp(quietTicks);
    check_polls(polls, destination);
    TEST_ASSERT_EQUAL_UINT32(indications, app.indications);
    TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
    uint8 last[8] = {
        0x21u, (uint8)(width - 1u), width, 0xA5u, 0xA5u, 0xA5u, 0xA5u, 0xA5u
    };
    receive(id, last, fd ? 3u : 8u);
    TEST_ASSERT_EQUAL_UINT32(indications + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(destination, app.rx_id);
    TEST_ASSERT_EQUAL(E_OK, app.rx_result);
    TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(0u, app.confirmations);
    uint8 out[12];
    uint32 size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignal(fd ? RX_FD : RX_CLASSIC, out, &size));
    TEST_ASSERT_EQUAL_UINT32(width, size);
    TEST_ASSERT_EQUAL_UINT8((indications == 0u) ? 1u : 0xB7u, out[0]);
    for (uint32 i = 1u; i < size; ++i) {
        TEST_ASSERT_EQUAL_UINT8(i + 1u, out[i]);
    }
    tick_tp(7u);
    check_polls(polls, destination);
    TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(indications + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
    idle();
}

/* Release the old write on the FF tick, at either N_Br poll, one
 * tick later or at tick 255. Near 255 keep each pair only once.
 * Unity supplies the first setup and the last teardown. */
static void check_overflow_timings(boolean fd, Std_ReturnType result)
{
    static const OverflowBudget standard = { 2000u, 4000u, 2u, 2u };
    static const OverflowTiming timings[] = {
        { 0u, 0u },     { 0u, 1u },     { 0u, 2u },     { 0u, 3u },
        { 0u, 255u },   { 1u, 1u },     { 1u, 2u },     { 1u, 3u },
        { 1u, 4u },     { 1u, 255u },   { 2u, 2u },     { 2u, 3u },
        { 2u, 4u },     { 2u, 5u },     { 2u, 255u },   { 3u, 3u },
        { 3u, 4u },     { 3u, 5u },     { 3u, 6u },     { 3u, 255u },
        { 12u, 12u },   { 12u, 13u },   { 12u, 14u },   { 12u, 15u },
        { 12u, 255u },  { 253u, 253u }, { 253u, 254u }, { 253u, 255u },
        { 254u, 254u }, { 254u, 255u }, { 255u, 255u }
    };
    for (size_t i = 0u; i < (sizeof(timings) / sizeof(timings[0])); ++i) {
        if (i != 0u) {
            tearDown();
            setUp();
        }
        check_long_overflow(fd, timings[i], result, &standard);
    }
}

#if defined(TEST_STACK_SWEEPS)
/* Keep the current pair across Unity's jump to tearDown on failure.
 * The budget rows have static storage. Successful cases stay silent. */
static struct
{
    const OverflowBudget *budget; /**< Active row or null outside a sweep. */
    boolean checking;      /**< TRUE until the budget passes both checks. */
    OverflowTiming timing; /**< Replacement FF and OVFLW confirmation ticks. */
    boolean fd;            /**< TRUE for CAN FD, FALSE for Classic CAN. */
    Std_ReturnType result; /**< Injected E_OK or E_NOT_OK confirmation. */
} overflow_case;

static void print_overflow_case(void)
{
    const OverflowBudget *budget = overflow_case.budget;
    /* Failure skips the normal reset at the end of sweep_overflow. */
    overflow_case.budget = NULL_PTR;
    if (budget != NULL_PTR) {
        UnityPrint(overflow_case.fd ? " OVFLW bus=FD" : " OVFLW bus=Classic");
        UnityPrint((overflow_case.result == E_OK) ? " result=E_OK"
                                                  : " result=E_NOT_OK");
        UnityPrint(" N_Ar_us=");
        UnityPrintNumberUnsigned(budget->narUs);
        if (overflow_case.checking) {
            /* A rejected total may be below N_Ar. No pair exists yet. */
            UnityPrint(" CanTpNbr_us=");
            UnityPrintNumberUnsigned(budget->nbrUs);
        } else {
            UnityPrint(" N_Br_us=");
            UnityPrintNumberUnsigned(budget->nbrUs - budget->narUs);
            UnityPrint(" firstTick=");
            UnityPrintNumberUnsigned(overflow_case.timing.firstTick);
            UnityPrint(" confirmTick=");
            UnityPrintNumberUnsigned(overflow_case.timing.confirmTick);
        }
    }
}

/* ADR-59 to ADR-67. Use wide counters to include tick 255 without wrap.
 * For the extra midpoint pairs, sample FF arrival and still exercise
 * every later confirmation. All earlier grids keep every FF tick.
 * Pass a non-null static budget so it survives a failed assertion.
 * Validate the candidate while Unity still owns a live default stack.
 * Only install it after shutdown. Restore the fixture after the sweep.
 * @see SWS_CanTp_00166, SWS_CanTp_00222, ECUC_CanTp_00245, ECUC_CanTp_00277 */
static void sweep_overflow(boolean fd, Std_ReturnType result,
                           const OverflowBudget *budget, boolean allFirstTicks)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[5];
    const uint32 row = fd ? 1u : 0u;
    cfg = CanTp_Config;
    TEST_ASSERT_EQUAL_UINT32(1000u, cfg.PeriodUs);
    TEST_ASSERT_EQUAL_UINT32(5u, cfg.Rx.Count);
    TEST_ASSERT_NOT_NULL(cfg.Rx.Items);
    (void)memcpy(inputs, cfg.Rx.Items, sizeof(inputs));
    cfg.Rx.Items = inputs;
    overflow_case.fd = fd;
    overflow_case.result = result;
    overflow_case.budget = budget;
    overflow_case.checking = TRUE;
    inputs[row].NarUs = budget->narUs;
    inputs[row].NbrUs = budget->nbrUs;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    tearDown();
    overflow_case.checking = FALSE;
    for (uint32 first = 0u; first < 256u; ++first) {
        /* N_Ar expires by tick four. Keep one tick beyond it and both
         * ends of the last possible one-tick interval. */
        if (!allFirstTicks && (first > 5u) && (first < 254u)) {
            continue;
        }
        for (uint32 done = first; done < 256u; ++done) {
            const OverflowTiming timing = { (uint8)first, (uint8)done };
            overflow_case.timing = timing;
            start_stack(&cfg);
            check_long_overflow(fd, timing, result, budget);
            tearDown();
        }
    }
    overflow_case.budget = NULL_PTR;
    setUp();
}

/* Pass a non-null static row for failure reporting in tearDown. */
static void sweep_budget(const OverflowBudget *budget, boolean allFirstTicks)
{
    sweep_overflow(FALSE, E_OK, budget, allFirstTicks);
    sweep_overflow(TRUE, E_OK, budget, allFirstTicks);
    sweep_overflow(FALSE, E_NOT_OK, budget, allFirstTicks);
    sweep_overflow(TRUE, E_NOT_OK, budget, allFirstTicks);
}

static void test_overflow_sweep(void)
{
    /* ADR-61. Group by N_Ar, then N_Br. Each rounded tick count
     * from one to four meets every count of the other timer. */
    static const OverflowBudget budgets[] = {
        { 1000u, 2000u, 1u, 1u }, { 999u, 2000u, 1u, 2u },
        { 900u, 3000u, 1u, 3u },  { 999u, 4000u, 1u, 4u },
        { 1001u, 2000u, 2u, 1u }, { 2000u, 4000u, 2u, 2u },
        { 1001u, 3002u, 2u, 3u }, { 1001u, 4002u, 2u, 4u },
        { 2500u, 3200u, 3u, 1u }, { 2001u, 3002u, 3u, 2u },
        { 2001u, 4002u, 3u, 3u }, { 2001u, 5002u, 3u, 4u },
        { 3001u, 4000u, 4u, 1u }, { 3001u, 4002u, 4u, 2u },
        { 3100u, 5350u, 4u, 3u }, { 4000u, 8000u, 4u, 4u }
    };
    for (size_t i = 0u; i < (sizeof(budgets) / sizeof(budgets[0])); ++i) {
        sweep_budget(&budgets[i], TRUE);
    }
}

static void test_overflow_edges(void)
{
    /* ADR-62. Complete both 4 by 4 grids without repeating ADR-61 rows.
     * Store N_Ar and the combined budget. Expect ticks independently. */
    static const OverflowBudget edges[] = {
        /* Lower endpoints of the two local intervals, 1 + 1000 * k us. */
        { 1u, 2u, 1u, 1u },
        { 1u, 1002u, 1u, 2u },
        { 1u, 2002u, 1u, 3u },
        { 1u, 3002u, 1u, 4u },
        { 1001u, 1002u, 2u, 1u },
        { 1001u, 2002u, 2u, 2u },
        { 2001u, 2002u, 3u, 1u },
        { 3001u, 3002u, 4u, 1u },
        { 3001u, 5002u, 4u, 3u },
        { 3001u, 6002u, 4u, 4u },
        /* Upper endpoints, 1000 + 1000 * k us. */
        { 1000u, 3000u, 1u, 2u },
        { 1000u, 4000u, 1u, 3u },
        { 1000u, 5000u, 1u, 4u },
        { 2000u, 3000u, 2u, 1u },
        { 2000u, 5000u, 2u, 3u },
        { 2000u, 6000u, 2u, 4u },
        { 3000u, 4000u, 3u, 1u },
        { 3000u, 5000u, 3u, 2u },
        { 3000u, 6000u, 3u, 3u },
        { 3000u, 7000u, 3u, 4u },
        { 4000u, 5000u, 4u, 1u },
        { 4000u, 6000u, 4u, 2u },
        { 4000u, 7000u, 4u, 3u }
    };
    for (size_t i = 0u; i < (sizeof(edges) / sizeof(edges[0])); ++i) {
        sweep_budget(&edges[i], TRUE);
    }
}

/**
 * @brief Check OVFLW polling and recovery at each pair of tick counts.
 * @param[in] arOffsetUs N_Ar offset within its last tick, 1 to 1000 us.
 * @param[in] brOffsetUs Local N_Br offset in its last tick, 1 to 1000 us.
 * @param[in] allFirstTicks TRUE for all FF arrivals, FALSE for the eight
 *     boundary ticks. Both modes use all confirmation ticks from the FF.
 * @note ADR-63 to ADR-67. Keep the row alive for tearDown on failure.
 */
static void sweep_endpoints(uint32 arOffsetUs, uint32 brOffsetUs,
                            boolean allFirstTicks)
{
    static OverflowBudget budget;
    TEST_ASSERT_TRUE((arOffsetUs >= 1u) && (arOffsetUs <= 1000u));
    TEST_ASSERT_TRUE((brOffsetUs >= 1u) && (brOffsetUs <= 1000u));
    for (uint32 arTicks = 1u; arTicks <= 4u; ++arTicks) {
        for (uint32 brTicks = 1u; brTicks <= 4u; ++brTicks) {
            budget.arTicks = (uint8)arTicks;
            budget.brTicks = (uint8)brTicks;
            budget.narUs = ((arTicks - 1u) * 1000u) + arOffsetUs;
            budget.nbrUs = budget.narUs + ((brTicks - 1u) * 1000u) + brOffsetUs;
            sweep_budget(&budget, allFirstTicks);
        }
    }
}

static void test_overflow_mixed(void)
{
    sweep_endpoints(1u, 1000u, TRUE);
    sweep_endpoints(1000u, 1u, TRUE);
}

static void test_overflow_inner(void)
{
    sweep_endpoints(2u, 999u, TRUE);
    sweep_endpoints(999u, 2u, TRUE);
}

static void test_overflow_inner_same(void)
{
    sweep_endpoints(2u, 2u, TRUE);
    sweep_endpoints(999u, 999u, TRUE);
}

/* ADR-67. Pair equal offsets on the same 4 by 4 deadline grid. */
static void matching_midpoints(boolean allFirstTicks)
{
    sweep_endpoints(500u, 500u, allFirstTicks);
    sweep_endpoints(501u, 501u, allFirstTicks);
}

/* ADR-66. Swap the offsets at and just past half a main cycle. */
static void test_overflow_midpoint(void)
{
    sweep_endpoints(500u, 501u, TRUE);
    sweep_endpoints(501u, 500u, TRUE);
    matching_midpoints(FALSE);
}

/* A separate invocation covers every FF tick without adding another
 * four million loopbacks to each regular CI run. */
static void test_overflow_midpoint_same(void)
{
    matching_midpoints(TRUE);
}

/* Only the CTest child requests these failures. An early expected
 * N_Ar deadline fails at tick 1. The unrelated failure must have no
 * sweep details. An invalid budget fails before the first pair. */
static void probe_pair(void)
{
    static const OverflowBudget early = { 1001u, 4002u, 1u, 4u };
    sweep_overflow(TRUE, E_NOT_OK, &early, TRUE);
}

static void probe_unrelated(void)
{
    TEST_FAIL_MESSAGE("independent");
}

static void probe_budget(void)
{
    static const OverflowBudget invalid = { 0u, 4000u, 2u, 2u };
    sweep_overflow(FALSE, E_OK, &invalid, TRUE);
}
#endif /* TEST_STACK_SWEEPS */

static void test_classic_overflow(void)
{
    check_overflow_timings(FALSE, E_OK);
}

static void test_fd_overflow(void)
{
    check_overflow_timings(TRUE, E_OK);
}

static void test_classic_overflow_failure(void)
{
    check_overflow_timings(FALSE, E_NOT_OK);
}

static void test_fd_overflow_failure(void)
{
    check_overflow_timings(TRUE, E_NOT_OK);
}

/* ADR-32. The FF has been confirmed. Fail the CTS before N_Ar or
 * deliver its negative confirmation after Rx has already timed out.
 * Neither result can finish Tx or restart its ten-tick N_Bs.
 * @see SWS_CanTp_00215, SWS_CanTp_00311, SWS_CanTp_00315, SWS_CanTp_00316 */
static void lose_cts(boolean fd, boolean expired)
{
    const PduIdType id = fd ? FD : CLASSIC;
    const uint32 size = fd ? 63u : 8u;
    const uint8 data[63] = { 1u };
    Aosar_HostCanFrameType ff;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(fd ? TX_FD : TX_CLASSIC, data, size));
    trigger(id);
    take(&ff, fd ? 0x40000322u : 0x321u, fd ? 64u : 8u);
    TEST_ASSERT_EQUAL_HEX8(0x10u, ff.Data[0]);
    echo(&ff);
    /* The incoming FF index names an idle Tx frame. Neither it nor
     * an out-of-range callback may confirm the pending CTS. */
    CanTp_TxConfirmation(fd ? 0u : 2u, E_OK);
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    CanTp_TxConfirmation(5u, E_NOT_OK);
    CanTp_TxConfirmation(65535u, E_NOT_OK);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
    tick_tp(1u);
    TEST_ASSERT_EQUAL_UINT32(0u, app.indications);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    if (expired) {
        tick_tp(1u);
        TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
        report(0u, 0x06u, CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
        report(1u, 0x06u, CANTP_E_RX_COM);
    }
    fail_pending_write();
    if (!expired) {
        report(0u, 0x40u, CANTP_E_COM);
    }
    const uint32 errors = expired ? 2u : 1u;
    TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(id, app.rx_id);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, app.rx_result);
    online();
    tick_tp(expired ? 7u : 8u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(errors, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, app.confirmations);
    tick_tp(1u);
    report(errors, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    report(errors + 1u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(errors + 2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(1u, app.confirmations);
    TEST_ASSERT_EQUAL_UINT16(id, app.tx_id);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, app.tx_result);
    TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    host_det_clear();
    transfer(id, size, 2u, fd ? 2u : 8u);
}

static void test_classic_cts_failure(void)
{
    lose_cts(FALSE, FALSE);
}

static void test_fd_cts_failure(void)
{
    lose_cts(TRUE, FALSE);
}

static void test_classic_late_cts_failure(void)
{
    lose_cts(FALSE, TRUE);
}

static void test_fd_late_cts_failure(void)
{
    lose_cts(TRUE, TRUE);
}

/* TP-43. With FC the low word still matches Com on each bus.
 * Without FC even the local check must distinguish 65537 from 1.
 * @see SWS_CanTp_00147, ECUC_CanTp_00241, ECUC_CanTp_00261 */
static void test_sdu_length_projection(void)
{
    CanTp_RxNSduType inputs[5];
    CanTp_TxNSduType outputs[5];
    CanTp_ConfigType cfg = CanTp_Config;
    TEST_ASSERT_EQUAL_UINT32(5u, cfg.Rx.Count);
    TEST_ASSERT_EQUAL_UINT32(5u, cfg.Tx.Count);
    TEST_ASSERT_NOT_NULL(cfg.Rx.Items);
    TEST_ASSERT_NOT_NULL(cfg.Tx.Items);
    (void)memcpy(inputs, cfg.Rx.Items, sizeof(inputs));
    (void)memcpy(outputs, cfg.Tx.Items, sizeof(outputs));
    cfg.Rx.Items = inputs;
    cfg.Tx.Items = outputs;
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    for (uint32 i = 0u; i < 2u; ++i) {
        inputs[i].Link.Length += 65536u;
        TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
        TEST_ASSERT_FALSE(valid_cantp_routes(&cfg));
        inputs[i] = CanTp_Config.Rx.Items[i];
        outputs[i].Link.Length += 65536u;
        TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
        TEST_ASSERT_FALSE(valid_cantp_routes(&cfg));
        outputs[i] = CanTp_Config.Tx.Items[i];
        TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
        inputs[i].Link.FcSlot = 0u;
        outputs[i].Link.FcSlot = 0u;
        inputs[i].Link.Length = 1u;
        outputs[i].Link.Length = 1u;
        TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
        inputs[i].Link.Length = 65537u;
        TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
        inputs[i] = CanTp_Config.Rx.Items[i];
        outputs[i].Link.Length = 65537u;
        TEST_ASSERT_FALSE(CanTp_ValidateChannels(&cfg));
        outputs[i] = CanTp_Config.Tx.Items[i];
    }
}

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/* The old reception has left Com, but the replacing FD first frame
 * already fixes the gap. The Classic row shares only the channel. */
static Std_ReturnType change_on_restart(uint16 module, uint8 instance,
                                        uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x42u) &&
        (error == CANTP_E_COM)) {
        app.gap_result = CanTp_ChangeParameter(1u, TP_STMIN, 0xF9u);
        app.other_result = CanTp_ChangeParameter(0u, TP_BS, 3u);
    }
    return E_OK;
}

static void test_fd_parameter_restart(void)
{
    static const Det_HookType hooks[1] = { &change_on_restart };
    static const Det_ConfigType cfg = { NULL_PTR, 0u, hooks, 1u };
    const Can_IdType id = 0x40000322u;
    uint8 ff[64] = { 0u };
    ff[0] = 0x10u;
    ff[1] = 201u;
    Aosar_HostCanFrameType frame;
    receive(id, ff, sizeof(ff));
    take(&frame, id, 3u);
    app.other_result = E_NOT_OK;
    Det_Init(&cfg);
    Det_Start();
    receive(id, ff, sizeof(ff));
    Det_Init(&host_det_config);
    Det_Start();
    take(&frame, id, 3u);
    TEST_ASSERT_EQUAL(E_NOT_OK, app.gap_result);
    TEST_ASSERT_EQUAL(E_OK, app.other_result);
    const uint8 expected[3] = { 0x30u, 2u, 1u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, frame.Data, 3u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(1u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(1u, TP_STMIN, 0xF9u));
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

/* TP-33. Only an identical fixed N_AI may replace a busy reception.
 * Com must release the old buffer before accepting the new FF or SF. */
static void test_restart(void)
{
    uint8 ff[8] = { 0x10u, 14u, 1u, 2u, 3u, 4u, 5u, 6u };
    uint8 other[8] = { 1u, 9u, 0u, 0u, 0u, 0u, 0u, 0u };
    uint8 cf[8] = { 0x21u, 7u, 8u, 0u, 0u, 0u, 0u, 0u };
    uint8 out[128];
    uint32 size = sizeof(out);
    Aosar_HostCanFrameType frame;
    receive(0x321u, ff, sizeof(ff));
    take(&frame, 0x321u, 8u);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    /* Both N-SDUs use channel zero. Only the active row is locked. */
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(0u, TP_BS, 3u));
    TEST_ASSERT_EQUAL(E_OK, CanTp_ChangeParameter(1u, TP_BS, 3u));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    receive(0x40000322u, other, 2u);
    receive(0x40000322u, ff, sizeof(ff));
    idle();
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    ff[1] = 8u;
    ff[2] = 19u;
    receive(0x321u, ff, sizeof(ff));
    report(0u, 0x42u, CANTP_E_COM);
    take(&frame, 0x321u, 8u);
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(0u));
    receive(0x321u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(RX_CLASSIC, out, &size));
    TEST_ASSERT_EQUAL_UINT32(8u, size);
    TEST_ASSERT_EQUAL_UINT8(19u, out[0]);
    TEST_ASSERT_EQUAL_UINT8(8u, out[7]);
    receive(0x321u, ff, sizeof(ff));
    take(&frame, 0x321u, 8u);
    receive(0x321u, other, sizeof(other));
    report(1u, 0x42u, CANTP_E_COM);
    size = sizeof(out);
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(RX_CLASSIC, out, &size));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_UINT8(9u, out[0]);
    TEST_ASSERT_EQUAL_UINT32(2u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
}

/* Inject only on the specific timeout, never on the following RX_COM. */
static Std_ReturnType restart_on_timeout(uint16 module, uint8 instance,
                                         uint8 service, uint8 error)
{
    (void)instance;
    if ((module == CANTP_MODULE_ID) && (service == 0x06u) &&
        ((error == CANTP_E_CANTPNAR_TIMEOUT_OCCURRED) ||
         (error == CANTP_E_CANTPNCR_TIMEOUT_OCCURRED))) {
        /* Distinct payloads expose a stale Com value on the second run. */
        uint8 sf[8] = { 1u, error, 0u, 0u, 0u, 0u, 0u, 0u };
        receive(app.restart_id, sf, (app.restart_id == 0x321u) ? 8u : 2u);
    }
    return E_OK;
}

/* TP-36. Com must release the old buffer before the same channel's
 * timeout hook offers an SF. Only Classical CAN uses padding here.
 * @see SWS_CanTp_00124, SWS_CanTp_00311, SWS_CanTp_00313 */
static void check_timeout_restart(boolean fd, boolean awaiting_cts)
{
    /* Det borrows the array. Keep it alive through a Unity early exit
     * and bind the recorder only while the serial task is outside Det. */
    static Det_HookType hooks[2] = { NULL, &restart_on_timeout };
    const Det_ConfigType cfg = { NULL_PTR, 0u, hooks, 2u };
    uint8 ff[8] = { 0x10u, 14u, 1u, 2u, 3u, 4u, 5u, 6u };
    Aosar_HostCanFrameType frame;
    const uint32 deliveries = app.deliveries;
    const uint8 timeout = awaiting_cts ? CANTP_E_CANTPNAR_TIMEOUT_OCCURRED
                                       : CANTP_E_CANTPNCR_TIMEOUT_OCCURRED;
    app.restart_id = fd ? 0x40000322u : 0x321u;
    host_det_clear();
    receive(app.restart_id, ff, sizeof(ff));
    if (!awaiting_cts) {
        take(&frame, app.restart_id, fd ? 3u : 8u);
    }
    /* The stack ECU expires N_Ar at 2 ms and N_Cr at 7 ms. */
    hooks[0] = host_det_config.RuntimeErrorCallouts[0];
    Det_Init(&cfg);
    Det_Start();
    tick_tp(awaiting_cts ? 2u : 7u);
    Det_Init(&host_det_config);
    Det_Start();
    if (awaiting_cts) {
        take(&frame, app.restart_id, fd ? 3u : 8u);
    }
    TEST_ASSERT_EQUAL_HEX8(0x30u, frame.Data[0]);
    report(0u, 0x06u, timeout);
    report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(deliveries + 1u, app.deliveries);
    uint8 out[520];
    uint32 size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignal(fd ? RX_FD : RX_CLASSIC, out, &size));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_UINT8(timeout, out[0]);
}

static void test_timeout_restart(void)
{
    check_timeout_restart(FALSE, TRUE);
    check_timeout_restart(FALSE, FALSE);
    check_timeout_restart(TRUE, TRUE);
    check_timeout_restart(TRUE, FALSE);
}

static void mixed_ff(void)
{
    const uint8 payload[64] = { [0] = 3u };
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignalWithMetaData(TX_TAIL, payload, sizeof(payload),
                                            address));
    trigger(MIXED);
}

#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
/* PTX-03/08/14. FD waits for FC, freeing the mailbox but keeping channel
 * zero. Mixed 29 has a six-tick deadline and a distinct frame handle. */
static void queue_mixed(void)
{
    const uint8 data[80] = { [0] = 9u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(TX_FD, data, sizeof(data)));
    trigger(FD);
    take(&frame, 0x40000322u, 64u);
    TEST_ASSERT_EQUAL(E_OK, Com_SendSignal(TX_FLAG, data));
    mixed_ff();
    TEST_ASSERT_EQUAL_UINT32(2u, app.previews);
    idle();
}

static void test_frozen_pending(void)
{
    const uint8 next[80] = { [0] = 9u, [63] = 17u };
    Aosar_HostCanFrameType frame;
    queue_mixed();
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(TX_TAIL, next, sizeof(next)));
    tick_tx(1u);
    idle();
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(1u));
    take(&frame, 0xD8CE3412u, 64u);
    TEST_ASSERT_EQUAL_UINT8(72u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Data[10]);
    TEST_ASSERT_EQUAL_UINT8(3u, frame.Data[11]);
    uint8 grant[] = { 0x56u, 0x30u, 0u, 0u };
    receive(0xD8CE1234u, grant, sizeof(grant));
    take(&frame, 0xD8CE3412u, 16u);
    TEST_ASSERT_EQUAL_UINT8(0x21u, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[12]);
    TEST_ASSERT_EQUAL_UINT32(2u, app.previews);

    /* Final success clears the live bit and reloads a running MDT.
     * A subsequent explicit send gets the new tail only after the gap. */
    trigger(MIXED);
    idle();
    tick_tx(1u);
    idle();
    tick_tx(1u);
    take(&frame, 0xD8CE3412u, 64u);
    TEST_ASSERT_EQUAL_UINT8(88u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[10]);
    TEST_ASSERT_EQUAL_UINT8(9u, frame.Data[11]);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(STACK_MIXED_TX_NSDU));
}

/* PTX-08. Channel one shares Normal Fixed with the three-copy route.
 * Cancel after promotion to distinguish TRANSMIT from CONFIRMATION. */
static void test_pending_credit(void)
{
    const uint8 bytes[12] = { [0] = 23u };
    Aosar_HostCanFrameType frame;
    trigger(FIXED);
    take(&frame, 0x323u, 8u);
    TEST_ASSERT_EQUAL(E_OK, Com_SendSignal(TX_TAG, bytes));
    TEST_ASSERT_EQUAL(
        E_OK, Com_SendDynSignalWithMetaData(TX_SHORT, bytes, 1u, address));
    trigger(NORMAL_FIXED);
    idle();
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(2u));
    take(&frame, 0x98DA3412u, 8u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(3u));
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(TX_SHORT, bytes, 0u));
    trigger(NORMAL_FIXED);
    take(&frame, 0x98DA3412u, 8u);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[7]);
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(TX_SHORT, bytes, 1u));
    trigger(NORMAL_FIXED);
    take(&frame, 0x98DA3412u, 8u);
    Com_SwitchIpduTxMode(FIXED, TRUE);
    TEST_ASSERT_EQUAL(E_OK, Com_SendSignal(TX_FIXED, bytes));
    tick_tx(1u);
    idle();
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(3u));
    uint8 grant[] = { 0x30u, 0u, 0u };
    for (uint8 i = 0u; i < 3u; ++i) {
        if (i != 0u) {
            tick_tx(2u);
        }
        take(&frame, 0x323u, 8u);
        TEST_ASSERT_EQUAL_UINT8(12u, frame.Data[1]);
        receive(0x323u, grant, sizeof(grant));
        take(&frame, 0x323u, 7u);
    }
    tick_tx(3u);
    idle();
}

static void test_pending_deadline(void)
{
    queue_mixed();
    tick_tx(5u);
    TEST_ASSERT_EQUAL_UINT32(0u, app.tx_timeouts);
    tick_tx(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_timeouts);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(1u));
    idle();
    app.previews = 0u;
    queue_mixed();
    tick_tx(4u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(1u));
    Aosar_HostCanFrameType frame;
    take(&frame, 0xD8CE3412u, 64u);
    tick_tx(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_timeouts);
    tick_tx(1u);
    TEST_ASSERT_EQUAL_UINT32(2u, app.tx_timeouts);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* PTX-14. The old Mixed copy must fail after restart. A Classic SF
 * proves queue progress. Only its predecessor's negative confirmation
 * can unlock the Mixed route for the fresh payload. */
static void test_pending_restart(void)
{
    const uint8 fresh = 29u;
    Aosar_HostCanFrameType frame;
    queue_mixed();
    Com_IpduGroupStop(1u);
    Com_IpduGroupStart(1u, TRUE);
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(TX_CLASSIC, &fresh, 1u));
    trigger(CLASSIC);
    idle();
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(1u));
    take(&frame, 0x321u, 8u);
    TEST_ASSERT_EQUAL_UINT8(fresh, frame.Data[1]);
    report(0u, 0x4Au, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    TEST_ASSERT_EQUAL(
        E_OK, Com_SendDynSignalWithMetaData(TX_TAIL, &fresh, 1u, address));
    trigger(MIXED);
    take(&frame, 0xD8CE3412u, 12u);
    TEST_ASSERT_EQUAL_UINT8(fresh, frame.Data[11]);
    idle();
}
#else
/* PTX-02, TP-27/31. A pending FC on the same channel forces a real rejection.
 * The next attempt takes fresh data but retains the original deadline. */
static void test_retry(void)
{
    uint8 payload[80] = { [0] = 9u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK,
                            Com_SendDynSignal(TX_FD, payload, sizeof(payload)));
    trigger(FD);
    take(&frame, 0x40000322u, 64u);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_FLAG, &payload[0]));
    mixed_ff();
    idle();
    uint8 overflow[] = { 0x32u, 0u, 0u };
    receive(0x40000322u, overflow, sizeof(overflow));
    report(0u, 0x42u, CANTP_E_FC_OVERFLOW_RECEIVED);
    report(1u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(TX_TAIL, payload, sizeof(payload)));
    tick_tx(1u);
    take(&frame, 0xD8CE3412u, 64u);
    /* Retry still carries the bit pending a successful confirmation. */
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Data[10]);
    TEST_ASSERT_EQUAL_UINT8(88u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT8(9u, frame.Data[11]);
    tick_tx(4u);
    TEST_ASSERT_EQUAL_UINT32(0u, app.tx_timeouts);
    tick_tx(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_timeouts);
    /* A late grant cannot resurrect the cancelled copy. */
    uint8 grant[] = { 0x56u, 0x30u, 2u, 1u };
    receive(0xD8CE1234u, grant, sizeof(grant));
    tick_tp(10u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    trigger(MIXED);
    take(&frame, 0xD8CE3412u, 64u);
    /* No successful confirmation arrived to clear this bit. */
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Data[10]);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(STACK_MIXED_TX_NSDU));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(STACK_MIXED_TX_NSDU));
    report(2u, 0x4Au, CANTP_E_OPER_NOT_SUPPORTED);
    tick_tx(3u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(3u, host_det_count());
}

#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */

/* TP-36. Drop the CTS, inject WAIT and lose the CF. Shared Rx DM
 * expires during assembly. N_Cr abort and the cancelled Tx publish nothing. */
static void test_deadlines(void)
{
    Aosar_HostCanFrameType frame;
    uint8 out[512];
    uint8 meta[5];
    uint32 size = sizeof(out);
    /* Start the FF after one tick. An incorrect restart shifts t3. */
    Com_MainFunctionRx_Host();
    mixed_ff();
    take(&frame, 0xD8CE3412u, 64u);
    echo(&frame);
    take(&frame, 0xD8CE1234u, 4u);
    frame.Data[1] = 0x31u;
    echo(&frame);
    for (uint8 i = 1u; i <= 7u; ++i) {
        tick_tp(1u);
        Com_MainFunctionRx_Host();
        tick_tx(1u);
        TEST_ASSERT_EQUAL_UINT32((i + 1u) / 3u, app.rx_timeouts);
        TEST_ASSERT_EQUAL_UINT32(i / 6u, app.tx_timeouts);
        TEST_ASSERT_EQUAL_UINT32(app.rx_timeouts, app.rx_failed);
        TEST_ASSERT_EQUAL_UINT32(app.tx_timeouts, app.tx_failed);
        TEST_ASSERT_EQUAL_UINT32(0u, app.rx_passed);
        TEST_ASSERT_EQUAL_UINT32(0u, app.tx_passed);
        TEST_ASSERT_EQUAL_UINT32(i < 7u ? 0u : 2u, host_det_count());
    }
    report(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    idle();
    /* The t8 abort must not postpone the t9 deadline. */
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT32(3u, app.rx_timeouts);
    /* Neither the partial payload nor its address may be published. */
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_TAIL, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(0u, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(rx_initial, meta, sizeof(meta));
    Com_MainFunctionRx_Host();
    const uint8 value = 23u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(TX_TAIL, &value, 1u));
    trigger(MIXED);
    take(&frame, 0xD8CE3412u, 12u);
    echo(&frame);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
    size = sizeof(out);
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_ReceiveDynSignalWithMetaData(RX_TAIL, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_UINT8(value, out[0]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address, meta, sizeof(meta));
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_passed);
    TEST_ASSERT_EQUAL_UINT32(1u, app.rx_passed);
    /* Success at t10 replaces the old t12 deadline. */
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT32(3u, app.rx_timeouts);
    Com_MainFunctionRx_Host();
    TEST_ASSERT_EQUAL_UINT32(4u, app.rx_timeouts);
    TEST_ASSERT_EQUAL_UINT32(4u, app.rx_failed);
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_failed);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_timeouts);
}

/* TP-28. Bus-off on a CF must not put the SDU back on the retry queue. */
static void test_bus_off(void)
{
    uint8 payload[8] = { [0] = 17u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendDynSignal(TX_CLASSIC, payload, 8u));
    trigger(CLASSIC);
    take(&frame, 0x321u, 8u);
    uint8 grant[8] = { [0] = 0x30u };
    receive(frame.CanId, grant, sizeof(grant));
    fail_pending_write();
    report(0u, 0x40u, CANTP_E_COM);
    online();
    tick_tx(2u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    host_det_clear();
    transfer(CLASSIC, 8u, 2u, 8u);
}

/* TP-26/32. An old FF drains across group restart. Neither that result
 * nor an intermediate CF can complete the new three-copy sequence. */
static void test_repetitions(void)
{
    uint8 data[12] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u };
    uint8 out[12];
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_FIXED, data));
    tick_tx(1u);
    Com_IpduGroupStop(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, tp_stop_count);
    Com_IpduGroupStart(1u, TRUE);
    data[0] = 23u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_FIXED, data));
    take(&frame, 0x323u, 8u);
    TEST_ASSERT_EQUAL_UINT8(1u, frame.Data[2]);
    uint8 grant[] = { 0x30u, 2u, 1u };
    receive(frame.CanId, grant, sizeof(grant));
    /* The stopped image refuses further copies. No stale CF is issued. */
    idle();
    report(0u, 0x42u, CANTP_E_COM);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    host_det_clear();
    /* A whole success from an obsolete mode must not credit the
     * replacement event, even though both use the same CAN handle. */
    tick_tx(1u);
    take(&frame, 0x323u, 8u);
    Com_SwitchIpduTxMode(FIXED, FALSE);
    Com_SwitchIpduTxMode(FIXED, TRUE);
    data[0] = 24u;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_FIXED, data));
    receive(frame.CanId, grant, sizeof(grant));
    take(&frame, 0x323u, 7u);
    for (uint8 i = 0u; i < 3u; ++i) {
        if (i > 0u) {
            tick_tx(1u);
            idle();
        }
        tick_tx(1u);
        take(&frame, 0x323u, 8u);
        TEST_ASSERT_EQUAL_UINT8(12u, frame.Data[1]);
        TEST_ASSERT_EQUAL_UINT8(24u, frame.Data[2]);
        echo(&frame);
        cts(0x323u, FALSE);
        take(&frame, 0x323u, 7u);
        echo(&frame);
        TEST_ASSERT_EQUAL_UINT32(i + 1u, app.deliveries);
        TEST_ASSERT_EQUAL_UINT8(E_OK, Com_ReceiveSignal(RX_FIXED, out));
        TEST_ASSERT_EQUAL_HEX8_ARRAY(data, out, sizeof(data));
    }
    tick_tx(3u);
    idle();
    Com_IpduGroupStop(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, tp_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-28. With no FC, Com receives the terminal result before
 * PduR_ComTransmit returns. It must clear the update bit and release
 * the session without leaving a pending retry.
 * @see SWS_CANIF_00072, SWS_Com_00577 */
static void test_inline_sf(void)
{
    const uint8 flag = 42u;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Com_SendSignal(TX_FLAG, &flag));
    trigger(MIXED);
    TEST_ASSERT_EQUAL_UINT32(2u, app.previews);
    /* No user ACK table. Count the inline result once and wait for
     * the next hardware confirmation before reporting again. */
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_passed);
    idle();
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    tick_tx(3u);
    idle();
    trigger(MIXED);
    TEST_ASSERT_EQUAL_UINT32(1u, app.tx_passed);
    take(&frame, 0xD8CE0201u, 12u);
    TEST_ASSERT_EQUAL_UINT32(2u, app.tx_passed);
    TEST_ASSERT_EQUAL_UINT32(0u, app.tx_failed);
    TEST_ASSERT_EQUAL_UINT8(8u, frame.Data[2]);
    TEST_ASSERT_EQUAL_UINT8(flag, frame.Data[3]);
    TEST_ASSERT_EQUAL_UINT8(0u, frame.Data[10]);
    TEST_ASSERT_EQUAL_UINT32(4u, app.previews);
    TEST_ASSERT_EQUAL_UINT32(0u, app.tx_timeouts);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-28. Offline-active confirms the FF and final CF inline. Exactly
 * two online copies must remain in the three-copy DIRECT sequence. */
static void test_inline(void)
{
    const uint8 block[12] = { [0] = 17u };
    uint8 grant[] = { 0x30u, 2u, 1u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_TX_OFFLINE_ACTIVE));
    TEST_ASSERT_EQUAL(E_OK, Com_SendSignal(TX_FIXED, block));
    tick_tx(1u);
    receive(0x323u, grant, sizeof(grant));
    idle();
    TEST_ASSERT_EQUAL(E_OK, CanIf_SetPduMode(0u, CANIF_ONLINE));
    for (uint8 i = 0u; i < 2u; ++i) {
        tick_tx(1u);
        idle();
        tick_tx(1u);
        take(&frame, 0x323u, 8u);
        TEST_ASSERT_EQUAL_UINT8(17u, frame.Data[2]);
        receive(0x323u, grant, sizeof(grant));
        take(&frame, 0x323u, 7u);
    }
    tick_tx(3u);
    idle();
    Com_IpduGroupStop(1u);
    TEST_ASSERT_EQUAL_UINT32(0u, tp_stop_count);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-24. Check both veto points with the real CanTp mailbox. */
static void test_veto(void)
{
    app.veto = TRUE;
    TEST_ASSERT_EQUAL(E_NOT_OK, Com_TriggerIPDUSend(MIXED));
    app.veto = FALSE;
    TEST_ASSERT_EQUAL(E_OK, Com_TriggerIPDUSend(MIXED));
    app.veto = TRUE;
    tick_tx(1u);
    app.veto = FALSE;
    tick_tx(2u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(3u, app.previews);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* TP-36. WAIT renews N_Bs once. The terminal failure releases Com
 * without a Retry, even if a matching CTS arrives just after expiry. */
static void test_wait(void)
{
    const uint8 bytes[14] = { [0] = 1u };
    uint8 flow[8] = { [0] = 0x31u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL_UINT8(
        E_OK, Com_SendDynSignal(TX_CLASSIC, bytes, sizeof(bytes)));
    trigger(CLASSIC);
    take(&frame, 0x321u, 8u);
    tick_tp(9u);
    receive(frame.CanId, flow, sizeof(flow));
    tick_tp(9u);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    tick_tp(1u);
    report(0u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_TX_COM);
    flow[0] = 0x30u;
    receive(frame.CanId, flow, sizeof(flow));
    tick_tx(2u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    host_det_clear();
    transfer(CLASSIC, 14u, 3u, 8u);
}

/* TP-36. Keep both extended connections live while the single CAN
 * handle alternates owners. Distinct targets select the Rx image and
 * distinct sources select the FC destination. */
static void test_shared(void)
{
    /* Rebind only while off. Tables remain valid through tearDown. */
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[5];
    static CanTp_TxNSduType outputs[5];
    CanTp_Shutdown();
    cfg = CanTp_Config;
    TEST_ASSERT_EQUAL_UINT32(5u, cfg.Rx.Count);
    TEST_ASSERT_EQUAL_UINT32(5u, cfg.Tx.Count);
    (void)memcpy(inputs, cfg.Rx.Items, sizeof(inputs));
    (void)memcpy(outputs, cfg.Tx.Items, sizeof(outputs));
    cfg.Rx.Items = inputs;
    cfg.Tx.Items = outputs;
    /* Both N-SDUs use the Classic route, Rx frame 2 and Tx frame 0. */
    for (uint16 i = 0u; i <= 2u; i += 2u) {
        inputs[i].Link.Format = CANTP_EXTENDED;
        inputs[i].Link.NSa.Present = TRUE;
        inputs[i].Link.NSa.Value = 0x12u + i;
        inputs[i].Link.NTa.Present = TRUE;
        inputs[i].Link.NTa.Value = 0x34u + i;
        inputs[i].Link.DataFrame = 2u;
        inputs[i].Link.FcSlot = 1u;
        inputs[i].Link.Padding = TRUE;
        outputs[i].Link = inputs[i].Link;
        outputs[i].Link.DataFrame = 0u;
        outputs[i].Link.FcSlot = 3u;
    }
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    CanTp_Init(&cfg);
    const uint8 classic_payload[8] = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    const uint8 fixed_payload[12] = { 11u, 12u, 13u, 14u, 15u, 16u,
                                      17u, 18u, 19u, 20u, 21u, 22u };
    uint8 out[128];
    uint32 size = sizeof(out);
    Aosar_HostCanFrameType first;
    Aosar_HostCanFrameType second;
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(TX_CLASSIC, classic_payload,
                                              sizeof(classic_payload)));
    trigger(CLASSIC);
    Com_SwitchIpduTxMode(FIXED, FALSE);
    TEST_ASSERT_EQUAL(E_OK, Com_SendSignal(TX_FIXED, fixed_payload));
    trigger(FIXED);
    take(&first, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x34u, first.Data[0]);
    /* Retry can now send B while A is still waiting for FC. */
    tick_tx(1u);
    take(&second, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x36u, second.Data[0]);
    echo(&first);
    take(&frame, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x12u, frame.Data[0]);
    echo(&second);
    take(&second, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x14u, second.Data[0]);
    echo(&second);
    take(&second, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x36u, second.Data[0]);
    echo(&second);
    echo(&frame);
    take(&first, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x34u, first.Data[0]);
    echo(&first);
    TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
    CanTp_MainFunction();
    take(&second, 0x321u, 8u);
    TEST_ASSERT_EQUAL_HEX8(0x36u, second.Data[0]);
    echo(&second);
    TEST_ASSERT_EQUAL_UINT32(2u, app.deliveries);
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(RX_CLASSIC, out, &size));
    TEST_ASSERT_EQUAL_UINT32(sizeof(classic_payload), size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(classic_payload, out, sizeof(classic_payload));
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveSignal(RX_FIXED, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(fixed_payload, out, sizeof(fixed_payload));
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* ADR-07..09/16. Rebind the two metadata-free Com streams while off.
 * Frame handles 3 and 4 still carry CAN_ID_32 through LSduR and CanIf.
 * A second Normal Fixed receiver shares the first handle and target. */
static void specific_routes(void)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[3];
    static CanTp_TxNSduType outputs[2];
    Aosar_TpBindingType rx[3];
    Aosar_TpBindingType tx[2];
    CanTp_Shutdown();
    cfg = CanTp_Config;
    cfg.GenericConnections = FALSE;
    cfg.Rx = (CanTp_RxTableType)CANTP_TABLE(inputs);
    cfg.Tx = (CanTp_TxTableType)CANTP_TABLE(outputs);
    for (uint16 i = 0u; i < 3u; ++i) {
        inputs[i] = CanTp_Config.Rx.Items[i];
        CanTp_ConnectionType *link = &inputs[i].Link;
        link->DataFrame = (i == 1u) ? 4u : 3u;
        link->FcSlot = (uint32)link->DataFrame + 1u;
        link->Format = (i == 1u) ? CANTP_MIXED29BIT : CANTP_NORMALFIXED;
        link->NSa = (CanTp_AddressType){ (i == 2u) ? 0x56u : 0x12u, TRUE };
        link->NTa = (CanTp_AddressType){ 0x34u, TRUE };
        if (i == 1u) {
            link->NAe = (CanTp_AddressType){ 0x56u, TRUE };
        }
        if (i < 2u) {
            outputs[i] = CanTp_Config.Tx.Items[i];
            outputs[i].Link = *link;
        }
    }
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&cfg, rx, 3u, tx, 2u));
    for (uint32 i = 0u; i < 2u; ++i) {
        TEST_ASSERT_EQUAL_UINT8(0u, rx[i].AddressBytes);
        TEST_ASSERT_EQUAL_UINT8(0u, tx[i].AddressBytes);
    }
    CanTp_Init(&cfg);
}

/* Vary SA, TA and (for Mixed 29) AE independently. CanIf deliberately
 * accepts both octets. Wrong peers must not reach Com or grant a CF. */
static void wrong_peer(Aosar_HostCanFrameType *frame, boolean mixed)
{
    receive(frame->CanId ^ 1u, frame->Data, frame->Length);
    receive(frame->CanId ^ 0x100u, frame->Data, frame->Length);
    if (mixed) {
        frame->Data[0] ^= 1u;
        echo(frame);
        frame->Data[0] ^= 1u;
    }
    idle();
}

/* ADR-07..09/13..15/19. Exercise the SF limit and two consecutive
 * frames. Wrong starts, FC and CF must leave the live transfer intact. */
static void specific_transfer(boolean fd, boolean mixed, Can_IdType data_id,
                              Can_IdType fc_id)
{
    const uint8 dl = fd ? 64u : 8u;
    const uint32 offset = mixed ? 1u : 0u;
    const uint32 limit = (fd ? 62u : 7u) - offset;
    /* FF and one full CF leave one byte in the final CF. Only the
     * Classical CAN route pads short frames to eight bytes. */
    const uint32 total = 2u * ((uint32)dl - 1u - offset);
    const PduIdType id = fd ? FD : CLASSIC;
    const Com_SignalIdType signal = fd ? TX_FD : TX_CLASSIC;
    uint8 data[126];
    for (uint32 i = 0u; i < total; ++i) {
        data[i] = (uint8)(i + 1u);
    }
    Aosar_HostCanFrameType sf;
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(signal, data, limit));
    trigger(id);
    take(&sf, data_id, dl);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, sf.Data[0]);
    }
    if (fd) {
        TEST_ASSERT_EQUAL_UINT8(0u, sf.Data[offset]);
    }
    TEST_ASSERT_EQUAL_UINT8(limit, sf.Data[dl - limit - 1u]);
    wrong_peer(&sf, mixed);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
    echo(&sf);
    TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
    uint8 out[126];
    uint32 size = sizeof(out);
    const Com_SignalIdType received = fd ? RX_FD : RX_CLASSIC;
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(received, out, &size));
    TEST_ASSERT_EQUAL_UINT32(limit, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, out, limit);
    Aosar_HostCanFrameType ff;
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(signal, data, total));
    trigger(id);
    take(&ff, data_id, dl);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, ff.Data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x10u, ff.Data[offset]);
    TEST_ASSERT_EQUAL_UINT8(total, ff.Data[offset + 1u]);
    wrong_peer(&ff, mixed);
    echo(&ff);
    Aosar_HostCanFrameType fc;
    take(&fc, fc_id, fd ? (uint8)(3u + offset) : 8u);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(0x56u, fc.Data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x30u, fc.Data[offset]);
    /* Even this specific connection has frame metadata. Neither
     * same-address start may replace the FF while N_Cr is running. */
    echo(&sf);
    echo(&ff);
    idle();
    for (uint8 status = 0x30u; status <= 0x32u; ++status) {
        fc.Data[offset] = status;
        wrong_peer(&fc, mixed);
    }
    fc.Data[offset] = 0x30u;
    echo(&fc);
    const uint8 last = (uint8)(2u + offset);
    for (uint8 sn = 1u; sn <= 2u; ++sn) {
        Aosar_HostCanFrameType cf;
        take(&cf, data_id, (fd && (sn == 2u)) ? last : dl);
        if (mixed) {
            TEST_ASSERT_EQUAL_HEX8(0x56u, cf.Data[0]);
        }
        TEST_ASSERT_EQUAL_HEX8(0x20u | sn, cf.Data[offset]);
        wrong_peer(&cf, mixed);
        TEST_ASSERT_EQUAL_UINT32(1u, app.deliveries);
        echo(&cf);
        if (sn == 1u) {
            CanTp_MainFunction();
        }
    }
    TEST_ASSERT_EQUAL_UINT32(2u, app.deliveries);
    size = sizeof(out);
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(received, out, &size));
    TEST_ASSERT_EQUAL_UINT32(total, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, out, size);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    idle();
}

/* The alternate ECU binds these two connections at link time,
 * alongside the complementary generic rows. No runtime rebinding. */
static void test_specific_classic_mixed(void)
{
    specific_transfer(FALSE, TRUE, 0x94CE3412u, 0x94CE1234u);
}

static void test_specific_fd_normal(void)
{
    specific_transfer(TRUE, FALSE, 0xD4DA3412u, 0xD4DA1234u);
}

static void test_specific_mixed(void)
{
    specific_routes();
    specific_transfer(TRUE, TRUE, 0xD8CE3412u, 0xD8CE1234u);
}

static void test_specific_normal(void)
{
    specific_routes();
    specific_transfer(FALSE, FALSE, 0x98DA3412u, 0x98DA1234u);
    /* ADR-16. A third peer cannot claim the handle. The second one
     * receives its own reverse FC and updates only the fixed array. */
    uint8 ff[8] = { 0x10u, 12u, 1u, 2u, 3u, 4u, 5u, 6u };
    uint8 cf[7] = { 0x21u, 7u, 8u, 9u, 10u, 11u, 12u };
    receive(0x98DA3478u, ff, sizeof(ff));
    idle();
    receive(0x98DA3456u, ff, sizeof(ff));
    Aosar_HostCanFrameType fc;
    take(&fc, 0x98DA5634u, 3u);
    TEST_ASSERT_EQUAL_HEX8(0x30u, fc.Data[0]);
    receive(0x98DA3412u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(2u, app.deliveries);
    receive(0x98DA3456u, cf, sizeof(cf));
    TEST_ASSERT_EQUAL_UINT32(3u, app.deliveries);
    uint8 out[12];
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveSignal(RX_FIXED, out));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&ff[2], out, 6u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&cf[1], &out[6], 6u);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* ADR-13..15. Both timers start with the first handshake. A misplaced
 * final CF, a repeated FF and a wrong WAIT one tick before expiry must
 * not grant either endpoint another period. */
static void specific_deadlines(boolean mixed)
{
    specific_routes();
    uint8 data[62] = { 0 };
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(mixed ? TX_FD : TX_CLASSIC, data,
                                              mixed ? 62u : 8u));
    trigger(mixed ? FD : CLASSIC);
    Aosar_HostCanFrameType ff;
    Aosar_HostCanFrameType fc;
    take(&ff, mixed ? 0xD8CE3412u : 0x98DA3412u, mixed ? 64u : 8u);
    echo(&ff);
    take(&fc, mixed ? 0xD8CE1234u : 0x98DA1234u, mixed ? 4u : 8u);
    tick_tp(6u);
    echo(&ff);
    Aosar_HostCanFrameType cf = ff;
    cf.Length = mixed ? 3u : 8u;
    cf.Data[mixed ? 1u : 0u] = 0x21u;
    wrong_peer(&cf, mixed);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    tick_tp(1u);
    report(0u, 0x06u, CANTP_E_CANTPNCR_TIMEOUT_OCCURRED);
    report(1u, 0x06u, CANTP_E_RX_COM);
    tick_tp(2u);
    fc.Data[mixed ? 1u : 0u] = 0x31u;
    wrong_peer(&fc, mixed);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
    tick_tp(1u);
    report(2u, 0x06u, CANTP_E_CANTPNBS_TIMEOUT_OCCURRED);
    report(3u, 0x06u, CANTP_E_TX_COM);
    TEST_ASSERT_EQUAL_UINT32(4u, host_det_count());
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
}

static void test_specific_fd_expiry(void)
{
    specific_deadlines(TRUE);
}

static void test_specific_classic_expiry(void)
{
    specific_deadlines(FALSE);
}

/* ADR-16. Both sources use the same frame and target. Check the
 * narrowed filter against both routes, then pass the frames through
 * the installed broader filter so CanTp must reject the third peer.
 * @see SWS_CanTp_00328, SWS_CANIF_00847 */
static void shared_sources(boolean fd)
{
    /* Rebind only the transport while stopped. Static tables are
     * borrowed through teardown. No outgoing SDU needs this FC slot. */
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[2];
    CanTp_Shutdown();
    cfg = CanTp_Config;
    cfg.ChannelCount = 1u;
    cfg.Tx = (CanTp_TxTableType){ 0 };
    cfg.Rx = (CanTp_RxTableType)CANTP_TABLE(inputs);
    for (uint16 i = 0u; i < 2u; ++i) {
        inputs[i] = CanTp_Config.Rx.Items[i];
        CanTp_ConnectionType *link = &inputs[i].Link;
        link->DataFrame = 3u;
        link->FcSlot = 4u;
        link->Padding = FALSE;
        link->Format = CANTP_NORMALFIXED;
        link->NSa = (CanTp_AddressType){ (i == 0u) ? 0x12u : 0x56u, TRUE };
        link->NTa = (CanTp_AddressType){ 0x34u, TRUE };
        link->NAe = (CanTp_AddressType){ 0 };
    }
    Aosar_TpBindingType peers[2];
    TEST_ASSERT_TRUE(Aosar_CheckCanTp(&cfg, peers, 2u, NULL_PTR, 0u));
    CanIf_RxPduConfigType filters[CANIF_RX_PDU_COUNT];
    (void)memcpy(filters, CanIf_RxPdus, sizeof(filters));
    const Can_IdType base = fd ? 0xD8DA3400u : 0x98DA3400u;
    /* ADR-31. The CanIf indication includes the two IF inputs. */
    const uint32 slot = cfg.RxFrames.Items[3].LSduRId;
    const uint32 input = LSduR_RxDestinationCount + slot;
    uint32 filter = 0u;
    while ((filter < (CANIF_RX_PDU_COUNT)) &&
           (filters[filter].LSduRId != input)) {
        ++filter;
    }
    TEST_ASSERT_TRUE(filter < (CANIF_RX_PDU_COUNT));
    filters[filter].CanId = base;
    filters[filter].MaskOrUpper = 0xDFFFFF00u;
    TEST_ASSERT_TRUE(valid_tp_input(&cfg, slot, filters, filter));
    filters[filter].MaskOrUpper = 0xDFFFFFFFu;
    filters[filter].CanId = base | 0x12u;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, slot, filters, filter));
    filters[filter].CanId = base | 0x56u;
    TEST_ASSERT_FALSE(valid_tp_input(&cfg, slot, filters, filter));
    CanTp_Init(&cfg);
    uint8 sf[2] = { 1u, 0xA1u };
    receive(base | 0x12u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(CLASSIC, app.rx_id);
    sf[1] = 0xB2u;
    receive(base | 0x56u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(2u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(FD, app.rx_id);
    sf[1] = 0xC3u;
    receive(base | 0x78u, sf, sizeof(sf));
    TEST_ASSERT_EQUAL_UINT32(2u, app.indications);
    TEST_ASSERT_EQUAL_UINT32(2u, app.deliveries);
    uint8 out = 0u;
    uint32 size = sizeof(out);
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(RX_CLASSIC, &out, &size));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_HEX8(0xA1u, out);
    size = sizeof(out);
    TEST_ASSERT_EQUAL(E_OK, Com_ReceiveDynSignal(RX_FD, &out, &size));
    TEST_ASSERT_EQUAL_UINT32(1u, size);
    TEST_ASSERT_EQUAL_HEX8(0xB2u, out);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    idle();
}

/* ADR-20. Send one FF and one CF through every layer. The Normal
 * Fixed image has a seven-byte prefix, Mixed 29 has eight. Check
 * the final result on each side of the last frame echo separately.
 * The caller supplies five readable bytes in expected. Only Mixed 29
 * puts the fifth byte on the bus as the address extension.
 * @see SWS_CanTp_00331, SWS_CanTp_00332, SWS_CanTp_00335 */
static void generic_roundtrip(boolean mixed, boolean fd, const uint8 *expected,
                              boolean temporary)
{
    const PduIdType id = mixed ? MIXED : NORMAL_FIXED;
    const Com_SignalIdType tx = mixed ? TX_TAIL : TX_SHORT;
    const Com_SignalIdType rx = mixed ? RX_TAIL : RX_SHORT;
    const Can_IdType base =
        (mixed ? 0x98CE0000u : 0x98DA0000u) | (fd ? AOSAR_CAN_FD_FLAG : 0u);
    const Can_IdType forward = base | ((uint32)expected[2] << 8u) | expected[0];
    const Can_IdType reverse = base | ((uint32)expected[0] << 8u) | expected[2];
    const uint32 offset = mixed ? 1u : 0u;
    const uint32 before = app.confirmations;
    TEST_ASSERT_EQUAL_UINT32(before, app.indications);
    TEST_ASSERT_EQUAL_UINT32(before, app.deliveries);
    /* On FD choose the first segmented size (62 or 63 total).
     * On Classic the shortest nonempty tail already needs a CF. */
    const uint32 tail_bytes = fd ? (mixed ? 54u : 56u) : 1u;
    const uint8 tag = expected[2];
    TEST_ASSERT_EQUAL(E_OK, Com_SendSignal(mixed ? TX_FLAG : TX_TAG, &tag));
    uint8 data[56];
    for (uint32 i = 0u; i < tail_bytes; ++i) {
        data[i] = (uint8)(expected[0] + i);
    }
    if (temporary) {
        uint8 once[5];
        (void)memcpy(once, expected, sizeof(once));
        TEST_ASSERT_EQUAL(
            E_OK, Com_SendDynSignalWithMetaData(tx, data, tail_bytes, address));
        TEST_ASSERT_EQUAL(E_OK, Com_TriggerIPDUSendWithMetaData(id, once));
        (void)memset(once, 0, sizeof(once));
        Com_MainFunctionTx_Host();
    } else {
        TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignal(tx, data, tail_bytes));
        trigger(id);
    }
    Aosar_HostCanFrameType frame;
    take(&frame, forward, fd ? 64u : 8u);
    TEST_ASSERT_EQUAL_HEX8(0x10u, frame.Data[offset]);
    TEST_ASSERT_EQUAL_UINT8(tail_bytes + 7u + offset, frame.Data[offset + 1u]);
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(expected[4], frame.Data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(tag, frame.Data[offset + 2u]);
    echo(&frame);
    take(&frame, reverse, mixed ? 4u : 3u);
    const uint8 grant[4] = { expected[4], 0x30u, 2u, 1u };
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&grant[1u - offset], frame.Data, frame.Length);
    echo(&frame);
    TEST_ASSERT_EQUAL_UINT32(before, app.confirmations);
    take(&frame, forward, fd ? (mixed ? 3u : 2u) : (mixed ? 6u : 3u));
    if (mixed) {
        TEST_ASSERT_EQUAL_HEX8(expected[4], frame.Data[0]);
    }
    TEST_ASSERT_EQUAL_HEX8(0x21u, frame.Data[offset]);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.confirmations);
    TEST_ASSERT_EQUAL_UINT16(id, app.tx_id);
    TEST_ASSERT_EQUAL(E_OK, app.tx_result);
    TEST_ASSERT_EQUAL_UINT32(before, app.indications);
    echo(&frame);
    CanTp_MainFunction();
    Com_MainFunctionRx_Host();
    /* Let the three-tick Mixed 29 MDT elapse before the next trigger. */
    tick_tx(mixed ? 3u : 1u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.deliveries);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.confirmations);
    TEST_ASSERT_EQUAL_UINT16(id, app.rx_id);
    TEST_ASSERT_EQUAL(E_OK, app.rx_result);
    uint8 received_tag = 0u;
    TEST_ASSERT_EQUAL(
        E_OK, Com_ReceiveSignal(mixed ? RX_FLAG : RX_TAG, &received_tag));
    TEST_ASSERT_EQUAL_HEX8(tag, received_tag);
    uint8 out[56];
    uint8 meta[5] = { [4] = 0xA5u };
    uint32 size = sizeof(out);
    TEST_ASSERT_EQUAL(E_OK,
                      Com_ReceiveDynSignalWithMetaData(rx, out, &size, meta));
    TEST_ASSERT_EQUAL_UINT32(tail_bytes, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, out, size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, meta, 4u + offset);
    if (!mixed) {
        TEST_ASSERT_EQUAL_HEX8(0xA5u, meta[4]);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* META-26. Read the stored address without refreshing it from the bus.
 * Normal Fixed returns four bytes, Mixed 29 also returns the extension. */
static void check_rx_address(boolean mixed, const uint8 *expected, uint8 status)
{
    const uint32 width = mixed ? 5u : 4u;
    uint8 meta[6] = { [4] = 0xA5u, [5] = 0xA5u };
    uint8 tag = 0u;
    TEST_ASSERT_EQUAL_UINT8(status, Com_ReceiveSignalWithMetaData(
                                        mixed ? RX_FLAG : RX_TAG, &tag, meta));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, meta, width);
    TEST_ASSERT_EQUAL_HEX8(0xA5u, meta[width]);
}

/* META-26. Neither the one-shot address nor a queued request survives
 * stop. Only an initializing restart restores both configured defaults.
 * @see SWS_Com_00887, SWS_Com_00888, SWS_Com_00893 */
static void generic_transfer(boolean mixed, boolean fd)
{
    const uint8 once[5] = { 0x76u, 0u, 0x98u, 0u, 0xBAu };
    /* META-29. The local Rx pair is wider than its on-wire counterpart.
     * Select defaults by slot, even when both routes share a prefix. */
    const uint8 local[4] = { 0x11u, 1u, 0x22u, 2u };
    const uint8 pair[5] = { 255u, 0u, 0u, 0u, 0u };
    check_rx_address(FALSE, local, E_OK);
    check_rx_address(TRUE, rx_initial, E_OK);
    generic_roundtrip(mixed, fd, once, TRUE);
    /* A plain trigger must immediately use the persistent Tx address.
     * Disabling Rx monitoring leaves Tx reporting and delivery intact. */
    Com_DisableReceptionDM(0u);
    generic_roundtrip(mixed, fd, address, FALSE);
    TEST_ASSERT_EQUAL_UINT32(mixed ? 1u : 0u, app.rx_passed);
    TEST_ASSERT_EQUAL_UINT32(mixed ? 2u : 0u, app.tx_passed);
    Com_EnableReceptionDM(0u);
    generic_roundtrip(mixed, fd, once, TRUE);
    TEST_ASSERT_EQUAL_UINT32(mixed ? 2u : 0u, app.rx_passed);
    TEST_ASSERT_EQUAL_UINT32(mixed ? 3u : 0u, app.tx_passed);

    TEST_ASSERT_EQUAL(E_OK, Com_TriggerIPDUSendWithMetaData(
                                mixed ? MIXED : NORMAL_FIXED, once));
    Com_IpduGroupStop(1u);
    Com_IpduGroupStop(0u);
    check_rx_address(mixed, once, COM_SERVICE_NOT_AVAILABLE);
    check_rx_address(!mixed, mixed ? local : rx_initial,
                     COM_SERVICE_NOT_AVAILABLE);
    Com_IpduGroupStart(0u, FALSE);
    Com_IpduGroupStart(1u, FALSE);
    check_rx_address(mixed, once, E_OK);
    Com_MainFunctionTx_Host();
    idle();
    generic_roundtrip(mixed, fd, address, FALSE);

    /* Restart each direction alone. Resetting Rx must leave the Tx
     * selection intact and resetting Tx must preserve the last reception. */
    Com_IpduGroupStop(0u);
    Com_IpduGroupStart(0u, TRUE);
    check_rx_address(FALSE, local, E_OK);
    check_rx_address(TRUE, rx_initial, E_OK);
    generic_roundtrip(mixed, fd, address, FALSE);
    Com_IpduGroupStop(1u);
    Com_IpduGroupStart(1u, TRUE);
    check_rx_address(mixed, address, E_OK);
    generic_roundtrip(mixed, fd, mixed ? persistent : pair, FALSE);
    check_rx_address(!mixed, mixed ? local : rx_initial, E_OK);

    /* Write this Tx slot and override it once. Before any restart the
     * other route must still send its own default on the opposite bus.
     * Then check the persistent selection and both published Rx values.
     * @see SWS_Com_00887, SWS_CanTp_00332 */
    const uint8 *other = mixed ? pair : persistent;
    generic_roundtrip(mixed, fd, once, TRUE);
    generic_roundtrip(!mixed, !fd, other, FALSE);
    check_rx_address(mixed, once, E_OK);
    generic_roundtrip(mixed, fd, address, FALSE);
    check_rx_address(!mixed, other, E_OK);
}

#if defined(TEST_SPECIFIC)
static const Can_IdType mixed_base = 0x98CE0000u;
static const uint8 mixed_dl = 8u;
#else
static const Can_IdType mixed_base = 0xD8CE0000u;
static const uint8 mixed_dl = 64u;
#endif /* TEST_SPECIFIC */

/* ADR-28. Handle 65535 selects the fifth row on either bus. A hole or
 * a frame index cannot select that reception. Only the configured ID
 * can change its grant or cancel it before the final CF.
 * @see ECUC_CanTp_00301, ECUC_CanTp_00268, SWS_CanTp_00260 */
static void test_last_nsdu(void)
{
    uint8 ff[64] = { 0x56u, 0x10u, 201u };
    Aosar_HostCanFrameType frame;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const uint8 bs = 3u;
    TEST_ASSERT_EQUAL(E_OK,
                      CanTp_ChangeParameter(STACK_MIXED_RX_NSDU, TP_BS, bs));
#else
    const uint8 bs = 2u;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    receive(mixed_base | 0x3412u, ff, mixed_dl);
    take(&frame, mixed_base | 0x1234u, 4u);
    const uint8 grant[4] = { 0x56u, 0x30u, bs, 1u };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(grant, frame.Data, sizeof(grant));
#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(4u));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(65534u));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
#if (CANTP_READ_PARAMETER_API) == STD_ON
    uint16 value = 0u;
    TEST_ASSERT_EQUAL(E_OK,
                      CanTp_ReadParameter(STACK_MIXED_RX_NSDU, TP_BS, &value));
    TEST_ASSERT_EQUAL_UINT16(bs, value);
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
    TEST_ASSERT_EQUAL_UINT32(0u, app.indications);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(STACK_MIXED_RX_NSDU));
    TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(MIXED, app.rx_id);
    TEST_ASSERT_EQUAL(E_NOT_OK, app.rx_result);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    idle();
}

static void check_mixed_bs(uint16 expected)
{
#if (CANTP_READ_PARAMETER_API) == STD_ON
    uint16 bs = 0u;
    TEST_ASSERT_EQUAL(E_OK,
                      CanTp_ReadParameter(STACK_CANCEL_RX_NSDU, TP_BS, &bs));
    TEST_ASSERT_EQUAL_UINT16(expected, bs);
#else
    (void)expected;
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
}

/* A rejected change must leave the active Mixed 29 grant unchanged.
 * @see SWS_CanTp_00303, SWS_CanTp_00304 */
static void check_locked_bs(uint16 expected, uint16 requested)
{
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(STACK_CANCEL_RX_NSDU,
                                                      TP_BS, requested));
#else
    (void)requested;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    check_mixed_bs(expected);
}

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/* @see SWS_CanTp_00302, SWS_CanTp_00323 */
static void change_mixed_bs(uint8 value)
{
    TEST_ASSERT_EQUAL(
        E_OK, CanTp_ChangeParameter(STACK_CANCEL_RX_NSDU, TP_BS, value));
    check_mixed_bs(value);
}
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

/* Even a cancelled reception may have a CTS awaiting confirmation.
 * @see SWS_CanTp_00067, SWS_CanTp_00332 */
static void take_mixed_cts(Can_IdType id, uint8 extension, uint8 bs)
{
    const uint8 grant[4] = { extension, 0x30u, bs, 1u };
    Aosar_HostCanFrameType frame;
    take(&frame, id, 4u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(grant, frame.Data, sizeof(grant));
}

/* ADR-47/48. The Rx lock spans the confirmation and the next block.
 * @see SWS_CanTp_00304 */
static void check_mixed_cts(Can_IdType id, uint8 extension, uint8 bs)
{
    check_locked_bs(bs, 5u);
    take_mixed_cts(id, extension, bs);
    check_locked_bs(bs, 5u);
}

/* ADR-53. Outcome of the old CTS after cancellation or N_Ar expiry. */
typedef enum
{
    CTS_ALREADY_CONFIRMED, /**< No pending write, including during N_Cr. */
    CTS_SUCCESS,           /**< Complete the old grant with E_OK. */
    CTS_FAILURE            /**< Bus-off returns E_NOT_OK for the old grant. */
} CtsCompletion;

/* Delay from cancellation or N_Ar expiry to confirmation, then
 * observe from the callback or the end of reception until reuse. */
typedef struct
{
    CtsCompletion result;         /**< Outcome for the old CTS. */
    uint8 confirmationDelayTicks; /**< Ticks to callback, 0 for same tick. */
    uint8 observationTicks;       /**< Ticks to reuse, 0 for immediate reuse. */
} CtsTiming;

/* Observe cancellation or expiry during N_Cr without a pending CTS. */
static const CtsTiming confirmed_cts = { CTS_ALREADY_CONFIRMED, 0u, 10u };

/* A retired reception must leave BS and both terminal counts intact. */
static void check_retired_state(uint8 bs, uint32 indications, size_t errors)
{
    check_mixed_bs(bs);
    TEST_ASSERT_EQUAL_UINT32(indications, app.indications);
    TEST_ASSERT_EQUAL_size_t(errors, host_det_count());
}

/* ADR-54. Check both ends of the interval, including a zero-tick wait. */
static void advance_and_check_retired_state(uint8 bs, uint32 indications,
                                            size_t errors, uint8 ticks)
{
    check_retired_state(bs, indications, errors);
    for (uint32 elapsed = 0u; elapsed < ticks; ++elapsed) {
        tick_tp(1u);
        check_retired_state(bs, indications, errors);
    }
}

/* ADR-51 to ADR-55. Change BS before returning the old CTS. Check
 * the setting and terminal counts on both sides of the callback.
 * @see SWS_CanTp_00303, SWS_CanTp_00323, SWS_CanTp_00338 */
static void check_retired_rx(Can_IdType id, uint8 extension, uint8 bs,
                             CtsTiming cts)
{
    const uint32 indications = app.indications;
    const size_t errors = host_det_count();
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const uint8 next = 2u;
    change_mixed_bs(next);
#else
    const uint8 next = bs;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    advance_and_check_retired_state(next, indications, errors,
                                    cts.confirmationDelayTicks);
    if (cts.result == CTS_FAILURE) {
        fail_pending_write();
        check_retired_state(next, indications, errors);
        online();
    } else if (cts.result == CTS_SUCCESS) {
        take_mixed_cts(id, extension, bs);
    } else {
        /* Cancellation or N_Cr expiry followed a confirmed CTS. */
    }
    idle();
    advance_and_check_retired_state(next, indications, errors,
                                    cts.observationTicks);
}

/* ADR-49/55/56. Cancel with the last CTS pending or with at least
 * two CFs left in a live N_Cr interval.
 * @see SWS_CanTp_00261, SWS_CanTp_00262, SWS_CanTp_00263 */
static void cancel_mixed_rx(uint8 bs)
{
    const uint32 before = app.indications;
    check_locked_bs(bs, 5u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(STACK_CANCEL_RX_NSDU));
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(MIXED, app.rx_id);
    TEST_ASSERT_EQUAL(E_NOT_OK, app.rx_result);
}

/* Advance within the live N_Ar or N_Cr interval without a timeout. */
static void wait_before_expiry(uint8 ticks)
{
    const uint32 before = app.indications;
    tick_tp(ticks);
    TEST_ASSERT_EQUAL_UINT32(before, app.indications);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

/* Termination point for the Mixed 29 block sequence. */
typedef enum
{
    CANCEL_AFTER_CTS,               /**< Original address after a grant. */
    CANCEL_SECOND_AFTER_CTS,        /**< Second address after a grant. */
    CANCEL_BEFORE_CTS_CONFIRMATION, /**< Cancel with the last CTS pending. */
    CANCEL_NONFINAL_CF,             /**< Cancel with CF6 and CF7 due. */
    EXPIRE_CTS,                     /**< Withhold the CTS confirmation. */
    EXPIRE_FINAL_CF,                /**< Withhold the only remaining CF. */
    EXPIRE_NONFINAL_CF,             /**< Withhold CF6 with CF7 still needed. */
    FINISH_SECOND_FULL_CF,          /**< Full CF on the second address. */
    FINISH_SECOND_ONE_BYTE_CF,      /**< One byte on the second address. */
    FINISH_ORIGINAL_ONE_BYTE_CF     /**< One byte on the original address. */
} MixedEnd;

/* ADR-50/53/54. N_Ar expires at tick two. The seven-tick N_Cr starts
 * at a non-boundary CF or the CTS confirmation at a block boundary.
 * @see SWS_CanTp_00311, SWS_CanTp_00312, SWS_CanTp_00313,
 * SWS_CanTp_00362, SWS_CanTp_00366, ECUC_CanTp_00277, ECUC_CanTp_00279 */
static void expire_mixed_block(uint8 bs, MixedEnd end)
{
    const boolean awaitingCts = end == EXPIRE_CTS;
    const uint32 before = app.indications;
    const uint8 error = awaitingCts ? CANTP_E_CANTPNAR_TIMEOUT_OCCURRED
                                    : CANTP_E_CANTPNCR_TIMEOUT_OCCURRED;
    wait_before_expiry(awaitingCts ? 1u : 6u);
    if (!awaitingCts) {
        idle();
        /* With two CFs left, cancellation would prevent N_Cr expiry. */
        if (end == EXPIRE_FINAL_CF) {
            TEST_ASSERT_EQUAL(E_NOT_OK,
                              CanTp_CancelReceive(STACK_CANCEL_RX_NSDU));
        }
    }
    check_locked_bs(bs, 5u);
    TEST_ASSERT_EQUAL_UINT32(before, app.indications);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    tick_tp(1u);
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(MIXED, app.rx_id);
    TEST_ASSERT_EQUAL(E_NOT_OK, app.rx_result);
    report(0u, 0x06u, error);
    report(1u, 0x06u, CANTP_E_RX_COM);
    TEST_ASSERT_EQUAL_UINT32(2u, host_det_count());
}

/* Wait intervals before the reception ends, independent of CtsTiming. */
typedef struct
{
    uint8 cf5GapTicks;      /**< CF5 wait, 0 to 6 ticks, 0 for none. */
    uint8 cf6GapTicks;      /**< Non-final CF6, 0 to 6 ticks, 0 for none. */
    uint8 cancelDelayTicks; /**< CTS pending only, 0 now or 1 tick later. */
} MixedSpacing;

static const MixedSpacing no_spacing = { 0u, 0u, 0u };

/* ADR-48 to ADR-58. Reuse either address for delivery or cancellation.
 * @see SWS_CanTp_00262, SWS_CanTp_00263, SWS_CanTp_00269,
 * SWS_CanTp_00278, SWS_CanTp_00338, ECUC_CanTp_00276 */
static void run_mixed_blocks(uint32 length, uint32 frames, uint8 bs,
                             MixedEnd end, MixedSpacing spacing, CtsTiming cts)
{
    const uint32 before = app.indications;
    const uint32 delivered = app.deliveries;
    TEST_ASSERT_TRUE(spacing.cf5GapTicks <= 6u);
    TEST_ASSERT_TRUE(spacing.cf6GapTicks <= 6u);
    TEST_ASSERT_TRUE(spacing.cancelDelayTicks <= 1u);
    const boolean finishSecond =
        (end == FINISH_SECOND_FULL_CF) || (end == FINISH_SECOND_ONE_BYTE_CF);
    const boolean second = finishSecond || (end == CANCEL_SECOND_AFTER_CTS);
    const boolean complete =
        finishSecond || (end == FINISH_ORIGINAL_ONE_BYTE_CF);
    /* An aborted transfer and its first reuse can share an address
     * and both gaps. Keep their CF markers in separate ranges.
     * The largest marker is 0xC0 + 8 * 6 + 6 + 7, below 256. */
    const uint32 markerBase = complete ? (second ? 0x80u : 0x40u) : 0xC0u;
    const uint32 marker = markerBase + (8u * (uint32)spacing.cf5GapTicks) +
                          (uint32)spacing.cf6GapTicks;
    const boolean awaitingCf = (end == EXPIRE_FINAL_CF) ||
                               (end == EXPIRE_NONFINAL_CF) ||
                               (end == CANCEL_NONFINAL_CF);
    const Can_IdType input = mixed_base | (second ? 0x0201u : 0x3412u);
    const Can_IdType reply = mixed_base | (second ? 0x0102u : 0x1234u);
    const uint8 *const metadata = second ? persistent : address;
    const uint8 extension = metadata[4];
    TEST_ASSERT_TRUE((length > 8u) && (length <= 520u));
    TEST_ASSERT_TRUE(bs > 0u);
    TEST_ASSERT_TRUE((frames > 0u) && (frames <= 7u));
    uint8 data[64] = { extension, (uint8)(0x10u | (length >> 8u)),
                       (uint8)(length & 0xFFu) };
    receive(input, data, mixed_dl);
    for (uint32 i = 0u; i < frames; ++i) {
        const boolean last = (i + 1u) == frames;
        if ((i % bs) == 0u) {
            if ((spacing.cf5GapTicks != 0u) && complete && last) {
                wait_before_expiry(1u);
            }
            check_mixed_cts(reply, extension, bs);
        }
        idle();
        /* A spaced final CF always arrives on the last live tick. */
        if ((spacing.cf5GapTicks != 0u) && (i >= 4u)) {
            const uint8 gapTicks =
                (i == 4u) ? spacing.cf5GapTicks : spacing.cf6GapTicks;
            wait_before_expiry((complete && last) ? 6u : gapTicks);
            idle();
        }
        if (complete && last) {
            TEST_ASSERT_EQUAL(E_NOT_OK,
                              CanTp_CancelReceive(STACK_CANCEL_RX_NSDU));
        }
        check_locked_bs(bs, 5u);
        TEST_ASSERT_EQUAL_UINT32(before, app.indications);
        data[1] = (uint8)(0x21u + i);
        /* The shortest CF carries N_AE, PCI and one data byte. */
        uint8 dl = mixed_dl;
        if (last && complete && (end != FINISH_SECOND_FULL_CF)) {
            dl = 3u;
        }
        /* A one-byte copy from the PCI must fail the payload check. */
        data[dl - 1u] = (uint8)(marker + i + 1u);
        receive(input, data, dl);
    }
    if (end == CANCEL_BEFORE_CTS_CONFIRMATION) {
        wait_before_expiry(spacing.cancelDelayTicks);
        cancel_mixed_rx(bs);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        check_retired_rx(reply, extension, bs, cts);
    } else if ((end == EXPIRE_CTS) || awaitingCf) {
        /* CF5 ends a block only with fixed BS 1. CF6 ends one with
         * either BS 1 or BS 3. Only then is there a CTS to confirm. */
        if (awaitingCf && ((frames % bs) == 0u)) {
            wait_before_expiry(1u);
            check_mixed_cts(reply, extension, bs);
        }
        if (end == CANCEL_NONFINAL_CF) {
            wait_before_expiry(6u);
            idle();
            cancel_mixed_rx(bs);
            TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
        } else {
            expire_mixed_block(bs, end);
        }
        check_retired_rx(reply, extension, bs, cts);
        host_det_clear();
    } else if ((end == CANCEL_AFTER_CTS) || (end == CANCEL_SECOND_AFTER_CTS)) {
        check_mixed_cts(reply, extension, bs);
        TEST_ASSERT_EQUAL_UINT32(before, app.indications);
        cancel_mixed_rx(bs);
        TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
    } else {
        /* The final CF completes reception without a further grant. */
    }
    idle();
    TEST_ASSERT_EQUAL_UINT32(before + 1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(MIXED, app.rx_id);
    TEST_ASSERT_EQUAL(complete ? E_OK : E_NOT_OK, app.rx_result);
    TEST_ASSERT_EQUAL_UINT32(1u, app.confirmations);
    Com_MainFunctionRx_Host();
    if (complete) {
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
        change_mixed_bs(5u);
        change_mixed_bs(bs);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
        TEST_ASSERT_EQUAL_UINT32(delivered + 1u, app.deliveries);
        /* The longest complete vector has an eight-byte Com prefix. */
        uint8 tail[495u - 8u] = { 0u };
        uint8 meta[5] = { 0u };
        uint32 size = sizeof(tail);
        TEST_ASSERT_EQUAL(
            E_OK, Com_ReceiveDynSignalWithMetaData(RX_TAIL, tail, &size, meta));
        TEST_ASSERT_EQUAL_UINT32(length - 8u, size);
        TEST_ASSERT_TRUE((size > 0u) && (size <= sizeof(tail)));
        /* Check each full CF before the tail, including CF5 and CF6.
         * Count bytes from the FF, then skip the eight-byte Com prefix. */
        uint32 copied = (uint32)mixed_dl - 3u;
        for (uint32 cf = 1u; cf < frames; ++cf) {
            copied += (uint32)mixed_dl - 2u;
            TEST_ASSERT_TRUE((copied > 8u) && (copied < length));
            TEST_ASSERT_EQUAL_HEX8(marker + cf, tail[copied - 9u]);
        }
        TEST_ASSERT_EQUAL_HEX8(marker + frames, tail[size - 1u]);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(metadata, meta, sizeof(meta));
    } else {
        TEST_ASSERT_EQUAL_UINT32(delivered, app.deliveries);
    }
    idle();
}

/* With BS 2, CF3 needs a grant after CF2. CF4 can finish the second
 * block exactly. With changes disabled the configured BS stays 1.
 * @see SWS_CanTp_00338, SWS_CanTp_00278 */
static void check_mixed_reuse(uint8 bs, uint32 frames, MixedEnd end)
{
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const uint8 next = 2u;
#else
    const uint8 next = bs;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    /* Cancel after CF2 with at least two CFs left, even on FD
     * (256 - 61 - 2 * 62). Otherwise a one-byte tail compensates
     * for the FF carrying one byte less than a full CF. */
    const boolean cancel =
        (end == CANCEL_AFTER_CTS) || (end == CANCEL_SECOND_AFTER_CTS);
    TEST_ASSERT_TRUE(cancel ? (frames == 2u)
                            : ((frames == 3u) || (frames == 4u)));
    const uint32 cfBytes = (uint32)mixed_dl - 2u;
    const uint32 length = cancel ? 256u : (frames * cfBytes);
    run_mixed_blocks(length, frames, next, end, no_spacing, confirmed_cts);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    change_mixed_bs(bs);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
}

/* ADR-55/58. Retire a fresh reception for each address and outcome.
 * After the CF2 grant cancel with two or more CFs left. Otherwise
 * complete on CF3 or CF4 and check every marker and the metadata.
 * @see SWS_CanTp_00261, SWS_CanTp_00262, SWS_CanTp_00263, SWS_CanTp_00338 */
static void check_both_addresses(uint32 length, uint8 bs, MixedEnd end,
                                 MixedSpacing spacing, CtsTiming cts)
{
    for (uint32 frames = 2u; frames <= 4u; ++frames) {
        const MixedEnd original =
            (frames == 2u) ? CANCEL_AFTER_CTS : FINISH_ORIGINAL_ONE_BYTE_CF;
        const MixedEnd second = (frames == 2u) ? CANCEL_SECOND_AFTER_CTS
                                               : FINISH_SECOND_ONE_BYTE_CF;
        run_mixed_blocks(length, 6u, bs, end, spacing, cts);
        check_mixed_reuse(bs, frames, original);
        run_mixed_blocks(length, 6u, bs, end, spacing, cts);
        check_mixed_reuse(bs, frames, second);
    }
}

/* Withhold CF7. Keep the ten-tick observation separate from reuse
 * on the expiry tick.
 * @see SWS_CanTp_00312, SWS_CanTp_00313, SWS_CanTp_00338 */
static void check_cf7_expiry(uint32 length, uint8 bs, MixedSpacing spacing,
                             MixedEnd end)
{
    const CtsTiming now = { CTS_ALREADY_CONFIRMED, 0u, 0u };
    check_both_addresses(length, bs, EXPIRE_FINAL_CF, spacing, now);
    run_mixed_blocks(length, 6u, bs, EXPIRE_FINAL_CF, spacing, confirmed_cts);
    check_mixed_reuse(bs, 4u,
                      (end == FINISH_SECOND_FULL_CF)
                          ? FINISH_ORIGINAL_ONE_BYTE_CF
                          : FINISH_SECOND_ONE_BYTE_CF);
}

/* Preserve immediate transfers and repeat the final CF6/CF7 at
 * the last live tick. Only a new block needs CTS confirmation.
 * @see SWS_CanTp_00262, SWS_CanTp_00312 */
static void check_mixed_blocks(uint32 length, uint32 frames, uint8 bs,
                               MixedEnd end)
{
    run_mixed_blocks(length, frames, bs, end, no_spacing, confirmed_cts);
    if ((frames >= 6u) && ((end == FINISH_SECOND_FULL_CF) ||
                           (end == FINISH_SECOND_ONE_BYTE_CF))) {
        /* ADR-55. Only a seven-CF transfer has a non-final CF6. */
        const uint8 cf6Cases = (frames == 7u) ? 6u : 1u;
        for (uint8 gapTicks = 1u; gapTicks <= 6u; ++gapTicks) {
            for (uint8 cf6Ticks = 1u; cf6Ticks <= cf6Cases; ++cf6Ticks) {
                const MixedSpacing spacing = { gapTicks, cf6Ticks, 0u };
                run_mixed_blocks(length, frames, bs, end, spacing,
                                 confirmed_cts);
                if (frames == 7u) {
                    check_cf7_expiry(length, bs, spacing, end);
                }
            }
        }
    }
}

/* ADR-54/55. With CF6 and CF7 due, cancel on tick six in a separate
 * run so that tick seven still exercises the full timeout path.
 * @see SWS_CanTp_00262, SWS_CanTp_00312, SWS_CanTp_00313, SWS_CanTp_00338 */
static void check_cf6_recovery(uint32 length, uint8 bs, MixedEnd end)
{
    for (uint8 gapTicks = 1u; gapTicks <= 6u; ++gapTicks) {
        const MixedSpacing spacing = { gapTicks, 0u, 0u };
        run_mixed_blocks(length, 5u, bs, end, spacing, confirmed_cts);
        check_mixed_reuse(bs, 3u, FINISH_SECOND_ONE_BYTE_CF);
        if (end == EXPIRE_NONFINAL_CF) {
            run_mixed_blocks(length, 5u, bs, CANCEL_NONFINAL_CF, spacing,
                             confirmed_cts);
            check_mixed_reuse(bs, 3u, FINISH_ORIGINAL_ONE_BYTE_CF);
        }
    }
}

/* Cancel before the old CTS returns, either immediately or on
 * the last live tick. Separately let N_Ar expire. */
static void check_cts_outcome(uint32 length, uint8 bs, CtsTiming cts)
{
    const MixedSpacing oneTick = { 0u, 0u, 1u };
    check_both_addresses(length, bs, CANCEL_BEFORE_CTS_CONFIRMATION, no_spacing,
                         cts);
    check_both_addresses(length, bs, CANCEL_BEFORE_CTS_CONFIRMATION, oneTick,
                         cts);
    check_both_addresses(length, bs, EXPIRE_CTS, no_spacing, cts);
}

/* ADR-51 to ADR-58. Use a wider counter to include tick 255 without
 * wrapping. Retain the separate wait after a callback on tick ten.
 * @see SWS_CanTp_00215, SWS_CanTp_00311, SWS_CanTp_00312 */
static void check_cf7_recovery(uint32 length, uint8 bs)
{
    for (uint32 delay = 0u; delay < 256u; ++delay) {
        const CtsTiming success = { CTS_SUCCESS, (uint8)delay, 0u };
        const CtsTiming failure = { CTS_FAILURE, (uint8)delay, 0u };
        check_cts_outcome(length, bs, success);
        check_cts_outcome(length, bs, failure);
    }
    const CtsTiming observeSuccess = { CTS_SUCCESS, 10u, 10u };
    const CtsTiming observeFailure = { CTS_FAILURE, 10u, 10u };
    check_cts_outcome(length, bs, observeSuccess);
    check_cts_outcome(length, bs, observeFailure);
    check_mixed_blocks(length, 6u, bs, EXPIRE_FINAL_CF);
    check_mixed_reuse(bs, 3u, FINISH_SECOND_ONE_BYTE_CF);
}

/* ADR-46/47. Keep callback 4 and channel 0 in both directions.
 * A one-CF block lets the surviving direction progress across
 * another CTS before its own cancellation.
 * @see ECUC_CanTp_00301, ECUC_CanTp_00268, SWS_CanTp_00303,
 * SWS_CanTp_00304, SWS_CanTp_00255, SWS_CanTp_00256, SWS_CanTp_00263 */
static void cancel_by_direction(boolean rx_first)
{
    static CanTp_ConfigType cfg;
    static CanTp_RxNSduType inputs[5];
    const PduIdType rx_id = STACK_CANCEL_RX_NSDU;
    const PduIdType tx_id = STACK_MIXED_TX_NSDU;
    TEST_ASSERT_NOT_EQUAL_UINT16(rx_id, tx_id);
    CanTp_Shutdown();
    cfg = CanTp_Config;
    TEST_ASSERT_EQUAL_UINT32(5u, cfg.Rx.Count);
    TEST_ASSERT_NOT_NULL(cfg.Rx.Items);
    (void)memcpy(inputs, cfg.Rx.Items, sizeof(inputs));
    cfg.Rx.Items = inputs;
    inputs[4].Link.Id = rx_id;
    inputs[4].Bs = 1u;
    TEST_ASSERT_TRUE(CanTp_ValidateChannels(&cfg));
    TEST_ASSERT_TRUE(valid_cantp_routes(&cfg));
    CanTp_Init(&cfg);

    const uint8 payload[193] = { 0u };
    const uint8 ff[3] = { 0x56u, 0x10u, 201u };
    const uint8 grant[4] = { 0x56u, 0x30u, 1u, 1u };
    Aosar_HostCanFrameType frame;
    TEST_ASSERT_EQUAL(E_OK, Com_SendDynSignalWithMetaData(
                                TX_TAIL, payload, sizeof(payload), address));
    trigger(MIXED);
    take(&frame, mixed_base | 0x3412u, mixed_dl);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(ff, frame.Data, sizeof(ff));
#if ((CANTP_CHANGE_PARAMETER_API) == STD_ON) && \
    ((CANTP_DEV_ERROR_DETECT) == STD_OFF)
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ChangeParameter(tx_id, TP_BS, 3u));
#endif /* Change enabled and DET off */
    echo(&frame);
    take(&frame, mixed_base | 0x1234u, 4u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(grant, frame.Data, sizeof(grant));

#if (CANTP_DEV_ERROR_DETECT) == STD_OFF
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(tx_id));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(rx_id));
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_OFF */
#if ((CANTP_READ_PARAMETER_API) == STD_ON) && \
    ((CANTP_DEV_ERROR_DETECT) == STD_OFF)
    uint16 untouched = 99u;
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_ReadParameter(tx_id, TP_BS, &untouched));
    TEST_ASSERT_EQUAL_UINT16(99u, untouched);
#endif /* Read enabled and DET off */
    check_locked_bs(1u, 3u);
    echo(&frame);
    take(&frame, mixed_base | 0x3412u, mixed_dl);
    TEST_ASSERT_EQUAL_HEX8(0x56u, frame.Data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x21u, frame.Data[1]);
    TEST_ASSERT_EQUAL_UINT32(0u, app.confirmations);
    TEST_ASSERT_EQUAL_UINT32(0u, app.indications);
    if (!rx_first) {
        TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(tx_id));
        TEST_ASSERT_EQUAL_UINT32(1u, app.confirmations);
        TEST_ASSERT_EQUAL_UINT32(0u, app.indications);
    }
    /* Cancelling Tx must leave the Rx lock intact across the block. */
    check_locked_bs(1u, 5u);
    echo(&frame);
    take(&frame, mixed_base | 0x1234u, 4u);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(grant, frame.Data, sizeof(grant));
    check_locked_bs(1u, 5u);
    TEST_ASSERT_EQUAL(E_OK, CanTp_CancelReceive(rx_id));
    TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    change_mixed_bs(3u);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    if (rx_first) {
        TEST_ASSERT_EQUAL_UINT32(0u, app.confirmations);
        echo(&frame);
        idle();
        tick_tp(1u);
        take(&frame, mixed_base | 0x3412u, mixed_dl);
        TEST_ASSERT_EQUAL_HEX8(0x56u, frame.Data[0]);
        TEST_ASSERT_EQUAL_HEX8(0x22u, frame.Data[1]);
        TEST_ASSERT_EQUAL(E_OK, CanTp_CancelTransmit(tx_id));
    }
    TEST_ASSERT_EQUAL_UINT32(1u, app.confirmations);
    idle();
    tick_tp(10u);
    idle();
    TEST_ASSERT_EQUAL_UINT32(1u, app.confirmations);
    TEST_ASSERT_EQUAL_UINT16(MIXED, app.tx_id);
    TEST_ASSERT_EQUAL(E_NOT_OK, app.tx_result);
    TEST_ASSERT_EQUAL_UINT32(1u, app.indications);
    TEST_ASSERT_EQUAL_UINT16(MIXED, app.rx_id);
    TEST_ASSERT_EQUAL(E_NOT_OK, app.rx_result);
    TEST_ASSERT_EQUAL_UINT32(0u, app.deliveries);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const uint8 bs = 3u;
#else
    const uint8 bs = 1u;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    /* Even on FD, 520 - 61 - 6 * 62 leaves two CFs. */
    check_mixed_blocks(321u, 3u, bs, CANCEL_AFTER_CTS);
    check_mixed_blocks(520u, 6u, bs, CANCEL_AFTER_CTS);
    /* Mixed 29 carries 5/61 bytes in the FF and 6/62 per full CF.
     * Compare cancellation on either side of the same CTS confirmation. */
    const boolean classic = mixed_dl == 8u;
    const uint32 four = classic ? 29u : 309u;
    const CtsTiming late = { CTS_SUCCESS, 10u, 10u };
    run_mixed_blocks(four, 3u, bs, CANCEL_BEFORE_CTS_CONFIRMATION, no_spacing,
                     late);
    check_mixed_reuse(bs, 3u, FINISH_SECOND_ONE_BYTE_CF);
    check_mixed_blocks(four, 4u, bs, FINISH_SECOND_FULL_CF);
    check_mixed_blocks(classic ? 23u : 247u, 3u, bs, FINISH_SECOND_FULL_CF);
    const uint32 full6 = classic ? 41u : 433u;
    const uint32 one6 = classic ? 36u : 372u;
    check_cf6_recovery(full6, bs, EXPIRE_FINAL_CF);
    check_cf6_recovery(one6, bs, EXPIRE_FINAL_CF);
    check_mixed_blocks(full6, 6u, bs, FINISH_SECOND_FULL_CF);
    /* ADR-50. Cross the second block boundary with a full or one-byte
     * CF7. A short CF6 that completes the message needs no third CTS. */
    const uint32 full = classic ? 47u : 495u;
    const uint32 one = classic ? 42u : 434u;
    check_mixed_blocks(one6, 6u, bs, FINISH_SECOND_ONE_BYTE_CF);
    check_cf6_recovery(full, bs, EXPIRE_NONFINAL_CF);
    check_cf7_recovery(full, bs);
    check_mixed_blocks(full, 7u, bs, FINISH_SECOND_FULL_CF);
    check_cf6_recovery(one, bs, EXPIRE_NONFINAL_CF);
    check_cf7_recovery(one, bs);
    check_mixed_blocks(one, 7u, bs, FINISH_SECOND_ONE_BYTE_CF);
    check_mixed_blocks(classic ? 18u : 186u, 3u, bs, FINISH_SECOND_ONE_BYTE_CF);
    check_mixed_blocks(classic ? 24u : 248u, 4u, bs, FINISH_SECOND_ONE_BYTE_CF);
    TEST_ASSERT_EQUAL_UINT32(0u, host_det_count());
}

static void test_cancel_rx_first(void)
{
    cancel_by_direction(TRUE);
}

static void test_cancel_tx_first(void)
{
    cancel_by_direction(FALSE);
}

static void test_generic_fd_normal(void)
{
    generic_transfer(FALSE, TRUE);
}

static void test_generic_classic_normal(void)
{
    generic_transfer(FALSE, FALSE);
}

static void test_generic_fd_mixed(void)
{
    generic_transfer(TRUE, TRUE);
}

static void test_generic_classic_mixed(void)
{
    generic_transfer(TRUE, FALSE);
}

static void test_shared_classic(void)
{
    shared_sources(FALSE);
}

static void test_shared_fd(void)
{
    shared_sources(TRUE);
}

/* Select the cases independently of the ECU values under test. */
static void run_stack(boolean specific)
{
    RUN_TEST(test_last_nsdu);
    RUN_TEST(test_cancel_rx_first);
    RUN_TEST(test_cancel_tx_first);
    if (specific) {
        RUN_TEST(test_specific_classic_mixed);
        RUN_TEST(test_specific_fd_normal);
        RUN_TEST(test_generic_fd_normal);
        RUN_TEST(test_generic_classic_mixed);
        RUN_TEST(test_shared_fd);
        return;
    }
    RUN_TEST(test_classic);
    RUN_TEST(test_fd);
    RUN_TEST(test_classic_overflow);
    RUN_TEST(test_fd_overflow);
    RUN_TEST(test_classic_overflow_failure);
    RUN_TEST(test_fd_overflow_failure);
#if defined(TEST_STACK_SWEEPS)
    RUN_TEST(test_overflow_sweep);
#endif /* TEST_STACK_SWEEPS */
    RUN_TEST(test_classic_cts_failure);
    RUN_TEST(test_fd_cts_failure);
    RUN_TEST(test_classic_late_cts_failure);
    RUN_TEST(test_fd_late_cts_failure);
    RUN_TEST(test_sdu_length_projection);
    RUN_TEST(test_normal_fixed);
    RUN_TEST(test_generic_classic_normal);
    RUN_TEST(test_generic_fd_mixed);
    RUN_TEST(test_shared_classic);
    RUN_TEST(test_specific_normal);
    RUN_TEST(test_specific_mixed);
    RUN_TEST(test_specific_fd_expiry);
    RUN_TEST(test_specific_classic_expiry);
    RUN_TEST(test_restart);
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    RUN_TEST(test_fd_parameter_restart);
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    RUN_TEST(test_mixed);
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    RUN_TEST(test_frozen_pending);
    RUN_TEST(test_pending_credit);
    RUN_TEST(test_pending_deadline);
    RUN_TEST(test_pending_restart);
#else
    RUN_TEST(test_retry);
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    RUN_TEST(test_deadlines);
    RUN_TEST(test_bus_off);
    RUN_TEST(test_repetitions);
    RUN_TEST(test_inline_sf);
    RUN_TEST(test_inline);
    RUN_TEST(test_veto);
    RUN_TEST(test_wait);
    RUN_TEST(test_shared);
    RUN_TEST(test_timeout_restart);
}

#if defined(TEST_STACK_SWEEPS)
/* The two NORMAL and five TP rows must cover disjoint sets. Check the
 * same validator as Com_Init without changing the read-only ECU table. */
static boolean valid_sources(const Com_TxIPduConfigType *rows)
{
    boolean assigned[7] = { FALSE };
    return Com_ValidateTxSources(rows, 2u, assigned);
}

static void check_source_maps(uint32 left, uint32 right)
{
    Com_TxIPduConfigType rows[7];
    uint32 nextTp = 2u;
    for (uint32 row = 0u; row < 7u; ++row) {
        if ((row == left) || (row == right)) {
            rows[row] = Com_TxIPdus[(row == left) ? 0u : 1u];
        } else {
            rows[row] = Com_TxIPdus[nextTp];
            ++nextTp;
        }
    }
    uint32 accepted = 0u;
    /* Each base-seven digit selects one source. The two masks check
     * set coverage independently of the production assignment flags. */
    for (uint32 map = 0u; map < 823543u; ++map) {
        uint32 digits = map;
        uint32 normal = 0u;
        uint32 tp = 0u;
        for (uint32 row = 0u; row < 7u; ++row) {
            const uint32 source = digits % 7u;
            digits /= 7u;
            rows[row].PduRId = (PduIdType)source;
            if ((row == left) || (row == right)) {
                normal |= 1u << source;
            } else {
                tp |= 1u << source;
            }
        }
        const boolean expected = (normal == 0x03u) && (tp == 0x7Cu);
        const boolean valid = valid_sources(rows);
        if (valid != expected) {
            UnityPrint(" NORMAL rows=");
            UnityPrintNumberUnsigned(left);
            UnityPrint(",");
            UnityPrintNumberUnsigned(right);
            UnityPrint(" Base-seven source map index=");
            UnityPrintNumberUnsigned(map);
            TEST_FAIL_MESSAGE("Unexpected NORMAL/TP source map");
        }
        if (valid) {
            ++accepted;
        }
    }
    TEST_ASSERT_EQUAL_UINT32(240u, accepted);
}

static void test_source_maps(void)
{
    _Static_assert(COM_TX_IPDU_COUNT == 7u, "Two NORMAL and five TP sources");
    /* The type belongs to the row, not its ordinal in the Com table. */
    for (uint32 left = 0u; left < 6u; ++left) {
        for (uint32 right = left + 1u; right < 7u; ++right) {
            check_source_maps(left, right);
        }
    }
    Com_TxIPduConfigType rows[7];
    (void)memcpy(rows, Com_TxIPdus, sizeof(rows));
    for (uint32 row = 0u; row < 7u; ++row) {
        rows[row].PduRId = 7u;
        TEST_ASSERT_FALSE(valid_sources(rows));
        rows[row].PduRId = 65535u;
        TEST_ASSERT_FALSE(valid_sources(rows));
        rows[row].PduRId = Com_TxIPdus[row].PduRId;
        TEST_ASSERT_TRUE(valid_sources(rows));
    }
}

static void invalid_sweep(void)
{
    TEST_FAIL_MESSAGE("Invalid sweep selector");
}

/**
 * @brief Dispatch one explicit sweep. A typo must fail the CTest job.
 * @param[in] name Non-null argument borrowed for this call, empty if
 *     more than one argument was supplied.
 */
static void run_sweep(const char *name)
{
    if (strcmp(name, "sweep-sources") == 0) {
        RUN_TEST(test_source_maps);
    } else if (strcmp(name, "sweep-edges") == 0) {
        RUN_TEST(test_overflow_edges);
    } else if (strcmp(name, "sweep-mixed") == 0) {
        RUN_TEST(test_overflow_mixed);
    } else if (strcmp(name, "sweep-inner") == 0) {
        RUN_TEST(test_overflow_inner);
    } else if (strcmp(name, "sweep-inner-same") == 0) {
        RUN_TEST(test_overflow_inner_same);
    } else if (strcmp(name, "sweep-midpoint") == 0) {
        RUN_TEST(test_overflow_midpoint);
    } else if (strcmp(name, "sweep-midpoint-same") == 0) {
        RUN_TEST(test_overflow_midpoint_same);
    } else if (strcmp(name, "sweep-failures") == 0) {
        RUN_TEST(probe_pair);
        RUN_TEST(probe_unrelated);
        RUN_TEST(probe_budget);
        RUN_TEST(test_classic);
    } else {
        RUN_TEST(invalid_sweep);
    }
}
#endif /* TEST_STACK_SWEEPS */

int main(int argc, char **argv)
{
    /* Only Com reads the altered table. DET must stop inside Com_Init.
     * Without DET the valid Rx signal must still be unavailable. */
    if ((argc == 2) && (strcmp(argv[1], "com") == 0)) {
        static const Det_HookType hooks[] = { &host_det_print };
        static const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
        uint8 value = 0xCCu;
        Det_Init(&config);
        Det_Start();
        Com_Init(NULL_PTR);
        if ((Com_GetStatus() != COM_UNINIT) ||
            (Com_ReceiveSignal(0u, &value) != COM_SERVICE_NOT_AVAILABLE) ||
            (value != 0xCCu)) {
            return 1;
        }
        return 0;
    }
    Det_Init(&host_det_config);
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    UNITY_BEGIN();
#if defined(TEST_STACK_SWEEPS)
    if (argc == 1) {
        run_stack(FALSE);
    } else {
        run_sweep((argc == 2) ? argv[1] : "");
    }
#else
#if defined(TEST_SPECIFIC)
    run_stack(TRUE);
#else
    run_stack(FALSE);
#endif /* TEST_SPECIFIC */
#endif /* TEST_STACK_SWEEPS */
    return UNITY_END();
}
