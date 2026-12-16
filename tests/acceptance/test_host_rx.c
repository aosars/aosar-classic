/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_host_rx.c
 * @brief Exercise the synchronous host receive contract in isolated processes.
 */

#include "rx_trace.h"

#include "host_can.h"
#include "host_comm.h"
#include "host_det.h"
#include "host_schm.h"

#include "Can.h"
#include "CanIf.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanIf.h"
#include "PduR_LSduR.h"
#include "Std_Types.h"
#include "unity.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Each process owns one fixture and one reusable driver buffer. */
static host_can_device device = { .controller = 0u, .hrh_count = 2u };
static uint8 data[] = { 0x5Au, 0x11u, 0x22u, 0x33u, 4u, 5u, 6u, 7u };
static host_can_frame frame = {
    .mailbox = { .CanId = 0x123u, .Hoh = 0u, .ControllerId = 0u },
    .format = HOST_CAN_STANDARD_DATA,
    .dlc = 4u,
    .data = data,
    .capacity = sizeof(data)
};

/** @brief Expected handles independent of the two host table permutations. */
typedef struct
{
    PduIdType canif; /**< Expected CanIf output handle. */
    PduIdType pdur;  /**< Expected PduR input handle. */
    PduIdType com;   /**< Expected Com input handle. */
} expected_route;

static const expected_route status_route = { .canif = 0u,
                                             .pdur = 1u,
                                             .com = 0u };
static const expected_route wheel_route = { .canif = 1u,
                                            .pdur = 0u,
                                            .com = 1u };

/** @brief Last handle and payload length at one observed callback. */
typedef struct
{
    unsigned calls;       /**< Indications at this hop. */
    PduIdType id;         /**< Last observed input handle. */
    PduLengthType length; /**< Last payload length in bytes. */
} hop;

/* Reset for each injection. The borrowed pointer never outlives CanIf. */
static struct
{
    unsigned indications;        /**< Frames delivered to CanIf. */
    const PduInfoType *borrowed; /**< Original descriptor for this injection. */
    hop lsdur;                   /**< Observations at the LSduR entry. */
    hop pdur;                    /**< Observations at the PduR entry. */
    hop com;                     /**< Observations at the Com entry. */
    size_t writes;               /**< RxSignal entries during delivery. */
    unsigned reports;            /**< Observed runtime error reports. */
    Std_ReturnType report_result; /**< Return code from Det. */
    boolean changed;              /**< Descriptor or lock invariant violated. */
    boolean reentered;            /**< Nested call violated the busy guard. */
} trace;

void trace_canif(const Can_HwType *mailbox, const PduInfoType *pdu)
{
    ++trace.indications;
    trace.borrowed = pdu;
    CanIf_RxIndication(mailbox, pdu);
    trace.borrowed = NULL_PTR;
}

static void record(hop *step, PduIdType id, const PduInfoType *pdu)
{
    ++step->calls;
    step->id = id;
    if (pdu == NULL_PTR) {
        trace.changed = TRUE;
        return;
    }
    step->length = pdu->SduLength;
    if (pdu != trace.borrowed || pdu->SduDataPtr != frame.data ||
        pdu->MetaDataPtr != NULL_PTR || host_schm_status() != HOST_SCHM_IDLE) {
        trace.changed = TRUE;
    }
}

void trace_lsdur(PduIdType id, const PduInfoType *pdu)
{
    record(&trace.lsdur, id, pdu);
    LSduR_CanIfRxIndication(id, pdu);
}

void trace_pdur(PduIdType id, const PduInfoType *pdu)
{
    record(&trace.pdur, id, pdu);
    PduR_LSduRRxIndication(id, pdu);
}

void trace_com(PduIdType id, const PduInfoType *pdu)
{
    record(&trace.com, id, pdu);

    /* Com enters RxSignal once per complete write. Exclude later reads. */
    const size_t before = host_schm_entry_count();
    Com_RxIndication(id, pdu);
    trace.writes += host_schm_entry_count() - before;
}

Std_ReturnType trace_runtime_error(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    ++trace.reports;
    if (trace.reports == 1u) {
        /* Probe reentry while the outer indication is still active. */
        uint16 value = 0xCCu;
        const uint8 result = host_rx_read(0u, &value);
        trace.reentered = host_rx_stop() || host_comm_teardown() ||
                          host_rx_inject(&frame) ||
                          result != COM_SERVICE_NOT_AVAILABLE || value != 0xCCu;
    }
    trace.report_result = Det_ReportRuntimeError(module, instance, api, error);
    return trace.report_result;
}

static void check_evidence(size_t reports)
{
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    TEST_ASSERT_FALSE(host_det_overflowed());
    TEST_ASSERT_EQUAL_UINT32(reports, host_det_count());
}

static Can_ControllerStateType driver_mode(void)
{
    Can_ControllerStateType mode = CAN_CS_UNINIT;

    (void)Can_GetControllerMode(device.controller, &mode);
    return mode;
}

void setUp(void)
{
    TEST_ASSERT_EQUAL_INT(HOST_RX_UNINIT, host_rx_status());
    check_evidence(0u);
    host_det_clear();
    host_schm_reset();
}

void tearDown(void)
{
    check_evidence(trace.reports);
    if (host_rx_status() != HOST_RX_UNINIT) {
        TEST_ASSERT_TRUE(host_comm_teardown());
    }
    check_evidence(trace.reports);
    TEST_ASSERT_EQUAL_INT(CAN_CS_UNINIT, driver_mode());
}

static void check_signals(uint8 status, uint8 wheel)
{
    uint16 value = 0xFFu;
    TEST_ASSERT_EQUAL_UINT8(E_OK, host_rx_read(0u, &value));
    TEST_ASSERT_EQUAL_HEX16(status, value);
    TEST_ASSERT_EQUAL_UINT8(E_OK, host_rx_read(1u, &value));
    TEST_ASSERT_EQUAL_HEX16(wheel, value);
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
}

static void check_hop(hop step, PduIdType id, PduLengthType length)
{
    TEST_ASSERT_EQUAL_UINT(1u, step.calls);
    TEST_ASSERT_EQUAL_UINT16(id, step.id);
    TEST_ASSERT_EQUAL_UINT32(length, step.length);
}

/* Check the entire driver buffer, including bytes outside the signal. */
static void inject_and_check_payload(boolean reached_canif)
{
    uint8 original[sizeof(data)];
    memcpy(original, data, sizeof(data));
    memset(&trace, 0, sizeof(trace));
    TEST_ASSERT_EQUAL_INT(reached_canif, host_rx_inject(&frame));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(original, data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT(reached_canif, trace.indications);
}

static void deliver(expected_route route, PduLengthType length)
{
    inject_and_check_payload(TRUE);
    check_hop(trace.lsdur, route.canif, length);
    check_hop(trace.pdur, route.pdur, length);
    check_hop(trace.com, route.com, length);
    TEST_ASSERT_FALSE(trace.changed);
    TEST_ASSERT_EQUAL_UINT32(1u, trace.writes);
    check_evidence(0u);
}

static boolean no_dispatch(size_t before)
{
    return trace.lsdur.calls == 0u && trace.pdur.calls == 0u &&
           trace.com.calls == 0u && host_schm_entry_count() == before &&
           host_schm_status() == HOST_SCHM_IDLE;
}

static void reject(boolean reached_canif)
{
    const size_t before = host_schm_entry_count();
    inject_and_check_payload(reached_canif);
    TEST_ASSERT_TRUE(no_dispatch(before));
}

static void reject_and_read(boolean reached_canif, uint8 status, uint8 wheel)
{
    reject(reached_canif);
    check_signals(status, wheel);
}

static void check_closed(void)
{
    uint16 sentinel = 0xCCu;
    TEST_ASSERT_EQUAL_INT(HOST_RX_UNINIT, host_rx_status());
    reject(FALSE);
    TEST_ASSERT_EQUAL_UINT8(COM_SERVICE_NOT_AVAILABLE,
                            host_rx_read(0u, &sentinel));
    TEST_ASSERT_EQUAL_HEX16(0xCCu, sentinel);
    check_evidence(0u);
}

static void prepare(void)
{
    check_evidence(0u);
    TEST_ASSERT_EQUAL_INT(HOST_COMM_PREPARED,
                          host_comm_prepare(&device, &host_det_config));
    TEST_ASSERT_EQUAL_INT(HOST_RX_READY, host_rx_status());
    reject_and_read(FALSE, 0u, 0u);
}

static void start(void)
{
    prepare();
    TEST_ASSERT_TRUE(host_comm_start());
    TEST_ASSERT_EQUAL_INT(HOST_RX_RUNNING, host_rx_status());
}

static void rx01_status(void)
{
    start();
    deliver(status_route, 4u);
    check_signals(0x5Au, 0u);
}

static void rx02_wheel(void)
{
    rx01_status();
    frame.mailbox.CanId = 0x456u;
    frame.dlc = 2u;
    data[0] = 0xF0u;
    data[1] = 0x3Cu;
    deliver(wheel_route, 2u);
    check_signals(0x5Au, 0x3Cu);
}

static void full_frame(void)
{
    frame.dlc = 8u;
    data[0] = 0xA5u;
    data[1] = 1u;
    data[2] = 2u;
    data[3] = 3u;
}

static void rx03_buffer_reuse(void)
{
    start();
    full_frame();
    frame.capacity = 7u;
    reject_and_read(FALSE, 0u, 0u);
    frame.capacity = sizeof(data);
    frame.format = HOST_CAN_FD;
    /* A short FD frame reaches CanIf but cannot match a Classical filter. */
    reject_and_read(TRUE, 0u, 0u);
    frame.dlc = 9u;
    reject_and_read(FALSE, 0u, 0u);
    frame.dlc = 8u;
    frame.format = HOST_CAN_EXTENDED_DATA;
    reject_and_read(FALSE, 0u, 0u);
    frame.format = HOST_CAN_REMOTE;
    reject_and_read(FALSE, 0u, 0u);
    frame.format = HOST_CAN_STANDARD_DATA;
    frame.dlc = 16u;
    reject_and_read(FALSE, 0u, 0u);
    frame.dlc = 8u;
    deliver(status_route, 8u);
    memset(data, 0, sizeof(data));
    check_signals(0xA5u, 0u);
    frame.dlc = 15u;
    deliver(status_route, 8u);
    check_signals(0u, 0u);
}

static void rx04_short_frame(void)
{
    rx01_status();
    data[0] = 0u;
    frame.dlc = 3u;
    reject_and_read(TRUE, 0x5Au, 0u);
    TEST_ASSERT_EQUAL_UINT(1u, trace.reports);
    TEST_ASSERT_FALSE(trace.reentered);
    TEST_ASSERT_EQUAL_INT(HOST_RX_RUNNING, host_rx_status());
    TEST_ASSERT_EQUAL_UINT8(E_OK, trace.report_result);
    TEST_ASSERT_EQUAL_UINT32(1u, host_det_count());
    const host_det_event *event = host_det_get(0u);
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_INT(HOST_DET_RUNTIME, event->kind);
    TEST_ASSERT_EQUAL_UINT16(60u, event->module_id);
    TEST_ASSERT_EQUAL_UINT8(0u, event->instance_id);
    TEST_ASSERT_EQUAL_UINT8(0x14u, event->api_id);
    TEST_ASSERT_EQUAL_UINT8(61u, event->error_id);
}

static void rx05_no_matching_route(void)
{
    start();
    frame.mailbox.CanId = 0x321u;
    reject_and_read(TRUE, 0u, 0u);
    frame.mailbox.CanId = 0x123u;
    frame.mailbox.Hoh = 1u;
    reject_and_read(TRUE, 0u, 0u);
    check_evidence(0u);
}

/* A started controller may still decode a valid frame. Decoding alone must
 * never dispatch it, even between bus-off recovery and explicit resume. */
static void check_stopped(void)
{
    PduInfoType pdu;
    const size_t before = host_schm_entry_count();

    TEST_ASSERT_EQUAL_INT(HOST_RX_STOPPED, host_rx_status());
    TEST_ASSERT_EQUAL_INT(CAN_CS_STARTED, driver_mode());
    memset(&trace, 0, sizeof(trace));
    Can_HwType mailbox;
    TEST_ASSERT_TRUE(host_can_decode(&device, &frame, &mailbox, &pdu));
    TEST_ASSERT_EQUAL_UINT32(8u, pdu.SduLength);
    TEST_ASSERT_EQUAL_UINT(0u, trace.indications);
    TEST_ASSERT_TRUE(no_dispatch(before));
    check_signals(0x5Au, 0u);
    reject_and_read(FALSE, 0x5Au, 0u);
}

static void rx06_stop_and_rebuild(void)
{
    rx01_status();
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_EQUAL_INT(HOST_RX_REQUESTED, host_rx_reason());
    TEST_ASSERT_FALSE(host_comm_start());
    TEST_ASSERT_FALSE(host_comm_recover_controller());
    full_frame();
    check_stopped();
    TEST_ASSERT_TRUE(host_rx_resume());
    check_signals(0x5Au, 0u);
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_TRUE(host_comm_teardown());
    check_closed();
    TEST_ASSERT_EQUAL_INT(CAN_CS_UNINIT, driver_mode());
    prepare();
}

static void rx07_preparation(void)
{
    device.hrh_count = 1u;
    TEST_ASSERT_EQUAL_INT(HOST_COMM_BAD_CONFIG,
                          host_comm_prepare(&device, &host_det_config));
    TEST_ASSERT_EQUAL_INT(CAN_CS_UNINIT, driver_mode());
    check_closed();

    device.hrh_count = 2u;
    Can_Init(NULL_PTR);
    TEST_ASSERT_EQUAL_INT(HOST_COMM_DRIVER_BUSY,
                          host_comm_prepare(&device, &host_det_config));
    check_closed();
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, driver_mode());

    Can_DeInit();
    start();
}

static void rx07_bus_off(void)
{
    rx01_status();
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_EQUAL_INT(HOST_RX_BUS_OFF, host_rx_reason());
    TEST_ASSERT_EQUAL_INT(CAN_CS_STOPPED, driver_mode());
    TEST_ASSERT_FALSE(host_rx_resume());
    full_frame();
    reject_and_read(FALSE, 0x5Au, 0u);
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    TEST_ASSERT_EQUAL_INT(HOST_RX_BUS_OFF, host_rx_reason());
    check_stopped();
    TEST_ASSERT_TRUE(host_rx_resume());
    TEST_ASSERT_EQUAL_INT(HOST_RX_NO_STOP, host_rx_reason());
    deliver(status_route, 8u);
    check_signals(0xA5u, 0u);

    /* A manual ingress stop must not hide a controller event. */
    TEST_ASSERT_TRUE(host_rx_stop());
    TEST_ASSERT_TRUE(host_comm_bus_off());
    TEST_ASSERT_FALSE(host_rx_resume());
    TEST_ASSERT_TRUE(host_comm_recover_controller());
    reject_and_read(FALSE, 0xA5u, 0u);
    TEST_ASSERT_TRUE(host_rx_resume());
}

static void rx08_incomplete_signal(void)
{
    start();
    frame.mailbox.CanId = 0x456u;
    frame.dlc = 2u;
    data[1] = 0x3Cu;
    deliver(wheel_route, 2u);

    const PduInfoType pdu = { data, NULL_PTR, 1u };
    data[1] = 0xFFu;
    const size_t before = host_schm_entry_count();
    Com_RxIndication(1u, &pdu);
    TEST_ASSERT_EQUAL_UINT32(before, host_schm_entry_count());
    TEST_ASSERT_EQUAL_INT(HOST_SCHM_IDLE, host_schm_status());
    check_signals(0u, 0x3Cu);
}

/* Fatal cases run as child processes. Only a complete, matching event with
 * no downstream dispatch may produce the expected output before Det stops. */
static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    const host_det_event *event = host_det_get(0u);

    if (no_dispatch(0u) && host_det_count() == 1u && !host_det_overflowed() &&
        event != NULL_PTR && event->kind == HOST_DET_DEVELOPMENT &&
        event->module_id == module && event->instance_id == instance &&
        event->api_id == api && event->error_id == error) {
        printf("%u %u %u %u\n", (unsigned)module, (unsigned)instance,
               (unsigned)api, (unsigned)error);
        fflush(stdout);
    }
    return E_OK;
}

static int invalid_input(const char *name)
{
    const Det_HookType hooks[] = { host_det_config.ErrorHooks[0],
                                   observe_stop };
    Det_ConfigType det = host_det_config;
    det.ErrorHooks = hooks;
    det.ErrorHookCount = 2u;
    if (host_comm_prepare(&device, &det) != HOST_COMM_PREPARED ||
        !host_comm_start()) {
        return 1;
    }

    const PduInfoType pdu = { data, NULL_PTR, 4u };
    if (strcmp(name, "RX-05-hrh") == 0) {
        frame.mailbox.Hoh = 2u;
        if (!host_rx_inject(&frame) || trace.indications != 1u) {
            return 1;
        }
    } else if (strcmp(name, "RX-08-lsdur") == 0) {
        LSduR_CanIfRxIndication(2u, &pdu);
    } else if (strcmp(name, "RX-08-pdur") == 0) {
        PduR_LSduRRxIndication(2u, &pdu);
    } else {
        return 1;
    }

    /* With detection off, check for writes before the reads enter RxSignal. */
    uint16 status = 0xFFu;
    uint16 wheel = 0xFFu;
    if (!no_dispatch(0u) || host_rx_read(0u, &status) != E_OK ||
        host_rx_read(1u, &wheel) != E_OK || status != 0u || wheel != 0u ||
        host_schm_status() != HOST_SCHM_IDLE || host_det_count() != 0u ||
        host_det_overflowed() || !host_comm_teardown()) {
        return 1;
    }
    puts("rejected");
    return 0;
}

int main(int argc, char **argv)
{
    static const struct
    {
        const char *name;      /**< Test name shown by Unity. */
        UnityTestFunction run; /**< Unity test entry point. */
    } cases[] = { { "RX-01", rx01_status },
                  { "RX-02", rx02_wheel },
                  { "RX-03", rx03_buffer_reuse },
                  { "RX-04", rx04_short_frame },
                  { "RX-05", rx05_no_matching_route },
                  { "RX-06", rx06_stop_and_rebuild },
                  { "RX-07", rx07_bus_off },
                  { "RX-07-prepare", rx07_preparation },
                  { "RX-08", rx08_incomplete_signal } };

    if (argc != 2) {
        return 1;
    }
    for (size_t i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            UNITY_BEGIN();
            UnityDefaultTestRun(cases[i].run, cases[i].name, __LINE__);
            return UNITY_END();
        }
    }
    return invalid_input(argv[1]);
}
