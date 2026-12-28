/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_comm.c
 * @brief Own the serial controller lifecycle and gate receive ingress.
 */

#include "host_comm.h"

#include "host_can.h"

#include "Aosar_HostCan.h"
#include "Can.h"
#include "Can_GeneralTypes.h"
#include "CanIf.h"
#include "CanSM.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR.h"
#include "PduR.h"
#include "Std_Types.h"

#include <string.h>

/* Only the serial test task owns this state. The busy flag rejects callback
 * reentry and provides no synchronization between threads. */
static struct
{
    host_can_device *device; /**< Attached device or NULL_PTR when detached. */
    boolean ingress_open;    /**< Allow injection through CanIf. */
    host_rx_stop_reason reason; /**< Cause of the last ingress stop. */
    boolean busy;               /**< Reject nested fixture operations. */
} fixture;

/* The routers and CanSM remain initialized across host restarts. */
static boolean startup_complete;

static boolean host_comm_busy(void)
{
    return fixture.busy || Aosar_HostCanIsConfirming();
}

static boolean controller_in_mode(Can_ControllerStateType expected)
{
    Can_ControllerStateType mode;

    return CanIf_GetControllerMode(fixture.device->controller, &mode) == E_OK &&
           mode == expected;
}

host_comm_result host_comm_prepare(host_can_device *device,
                                   const Det_ConfigType *det)
{
    if (host_comm_busy() || fixture.device != NULL_PTR) {
        return HOST_COMM_BAD_STATE;
    }

    Det_Init(det);
    Det_Start();
    if ((device == NULL_PTR) || (device->controller != (CANIF_CONTROLLER_ID)) ||
        (device->hrh_count != (CANIF_HRH_COUNT))) {
        Det_Init(NULL_PTR);
        return HOST_COMM_BAD_CONFIG;
    }
    Can_ControllerStateType mode;
    if (Can_GetControllerMode(device->controller, &mode) == E_OK) {
        Det_Init(NULL_PTR);
        return HOST_COMM_DRIVER_BUSY;
    }

#if ((COM_DEV_ERROR_DETECT) == STD_ON) && COM_HAS_CALLBACKS
    /* Reject missing application bindings before a non-returning report. */
    if (!Com_ValidateCallbacks()) {
        Det_Init(NULL_PTR);
        return HOST_COMM_BAD_CONFIG;
    }
#endif /* ((COM_DEV_ERROR_DETECT) == STD_ON) && COM_HAS_CALLBACKS */
    if (!startup_complete) {
        PduR_Init(NULL_PTR);
        LSduR_Init(NULL_PTR);
        CanSM_Init(NULL_PTR);
        startup_complete = TRUE;
    }
    Com_Init(NULL_PTR);
    if (Com_GetStatus() != COM_INIT) {
        Det_Init(NULL_PTR);
        return HOST_COMM_BAD_CONFIG;
    }

    fixture.device = device;
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    return HOST_COMM_PREPARED;
}

host_rx_state host_rx_status(void)
{
    if (fixture.device == NULL_PTR) {
        return HOST_RX_UNINIT;
    }
    if (fixture.ingress_open) {
        return HOST_RX_RUNNING;
    }
    return fixture.reason == HOST_RX_NO_STOP ? HOST_RX_READY : HOST_RX_STOPPED;
}

host_rx_stop_reason host_rx_reason(void)
{
    return fixture.reason;
}

static boolean start_controller(void)
{
    const uint8 controller = fixture.device->controller;

    fixture.busy = TRUE;
    Std_ReturnType result = CanIf_SetControllerMode(controller, CAN_CS_STARTED);

    if (result == E_OK) {
        result = CanIf_SetPduMode(controller, CANIF_TX_OFFLINE);
        if (result != E_OK) {
            (void)CanIf_SetControllerMode(controller, CAN_CS_STOPPED);
        }
    }
    fixture.busy = FALSE;
    return result == E_OK;
}

boolean host_comm_start(void)
{
    if (host_comm_busy() || host_rx_status() != HOST_RX_READY) {
        return FALSE;
    }

    fixture.ingress_open = start_controller();
    return fixture.ingress_open;
}

boolean host_rx_stop(void)
{
    if (host_comm_busy() || !fixture.ingress_open) {
        return FALSE;
    }

    fixture.ingress_open = FALSE;
    fixture.reason = HOST_RX_REQUESTED;
    return TRUE;
}

boolean host_comm_tick(void (*task)(void))
{
    if (host_comm_busy() || fixture.device == NULL_PTR || task == 0) {
        return FALSE;
    }

    fixture.busy = TRUE;
    task();
    fixture.busy = FALSE;
    return TRUE;
}

boolean host_comm_bus_off(void)
{
    /* A running controller can go bus-off even with ingress closed. */
    if (host_comm_busy() || fixture.device == NULL_PTR ||
        !controller_in_mode(CAN_CS_STARTED)) {
        return FALSE;
    }

    /* Observers of a failed write must already see closed ingress. */
    fixture.busy = TRUE;
    fixture.ingress_open = FALSE;
    fixture.reason = HOST_RX_BUS_OFF;
    const boolean stopped = Aosar_HostCanBusOff(fixture.device->controller);
    fixture.busy = FALSE;
    return stopped;
}

boolean host_comm_recover_controller(void)
{
    if (host_comm_busy() || host_rx_status() != HOST_RX_STOPPED ||
        fixture.reason != HOST_RX_BUS_OFF ||
        !controller_in_mode(CAN_CS_STOPPED)) {
        return FALSE;
    }

    /* Recovery restores the controller only. RX-07 still needs resume. */
    return start_controller();
}

boolean host_rx_resume(void)
{
    if (host_comm_busy() || host_rx_status() != HOST_RX_STOPPED ||
        !controller_in_mode(CAN_CS_STARTED)) {
        return FALSE;
    }
    fixture.reason = HOST_RX_NO_STOP;
    fixture.ingress_open = TRUE;
    return TRUE;
}

boolean host_comm_teardown(void)
{
    if (host_comm_busy() || fixture.device == NULL_PTR) {
        return FALSE;
    }

    /* Stop the controller while callbacks can still reach initialized
     * modules. Det remains attached until all module calls have finished. */
    fixture.busy = TRUE;
    fixture.ingress_open = FALSE;
    if (controller_in_mode(CAN_CS_STARTED) &&
        CanIf_SetControllerMode(fixture.device->controller, CAN_CS_STOPPED) !=
            E_OK) {
        fixture.busy = FALSE;
        return FALSE;
    }
    CanIf_DeInit();
    Can_DeInit();
    Com_DeInit();
    Det_Init(NULL_PTR);
    fixture.device = NULL_PTR;
    fixture.reason = HOST_RX_NO_STOP;
    fixture.busy = FALSE;
    return TRUE;
}

boolean host_rx_inject(const host_can_frame *frame)
{
    Can_HwType mailbox;
    PduInfoType pdu;

    /* The controller can be started while ingress remains closed after
     * a stop request (RX-06) or bus-off recovery (RX-07). */
    if (host_comm_busy() || !fixture.ingress_open || (frame == NULL_PTR)) {
        return FALSE;
    }
    host_can_device receiver = *fixture.device;
#if (CANIF_CONTROLLER_COUNT) > 1
    /* The serial fixture owns ingress even for a separately started peer. */
    receiver.controller = frame->mailbox.ControllerId;
#endif /* (CANIF_CONTROLLER_COUNT) > 1 */
    if (!host_can_decode(&receiver, frame, &mailbox, &pdu)) {
        return FALSE;
    }

    fixture.busy = TRUE;
    CanIf_RxIndication(&mailbox, &pdu);
    fixture.busy = FALSE;
    return TRUE;
}

uint8 host_rx_read(Com_SignalIdType signal, uint64 *value)
{
    if (host_comm_busy() || fixture.device == NULL_PTR || value == NULL_PTR ||
        signal >= Com_RxSignalCount || Com_GetStatus() != COM_INIT) {
        return COM_SERVICE_NOT_AVAILABLE;
    }

#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
    /* Array members have no scalar read service. Reject them before Det
     * or a stopped-read status can be mistaken for a valid sample. */
    for (uint32 ref = 0u; ref < Com_RxSignalCount; ++ref) {
        if (Com_RxSignalRefs[ref] == signal &&
            Com_GroupForRef(Com_RxSignalGroups, COM_RX_SIGNAL_GROUP_COUNT,
                            ref) > (COM_RX_SHADOW_COUNT)) {
            return COM_SERVICE_NOT_AVAILABLE;
        }
    }
#endif /* (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT) */
    /* A valid stopped read supplies data with an unavailable status. */
    uint8 result;
    fixture.busy = TRUE;
    switch (Com_RxSignalConfigs[signal].Type) {
    case COM_FLOAT32: {
        float32 sample;
        uint32 bits;
        result = Com_ReceiveSignal(signal, &sample);
        memcpy(&bits, &sample, sizeof(bits));
        *value = bits;
        break;
    }
    case COM_FLOAT64: {
        float64 sample;
        result = Com_ReceiveSignal(signal, &sample);
        memcpy(value, &sample, sizeof(*value));
        break;
    }
    case COM_BOOLEAN: {
        boolean flag;
        result = Com_ReceiveSignal(signal, &flag);
        *value = flag ? 1u : 0u;
        break;
    }
    case COM_UINT8: {
        uint8 byte;
        result = Com_ReceiveSignal(signal, &byte);
        *value = byte;
        break;
    }
    case COM_UINT16: {
        uint16 word;
        result = Com_ReceiveSignal(signal, &word);
        *value = word;
        break;
    }
    case COM_SINT8: {
        sint8 byte;
        result = Com_ReceiveSignal(signal, &byte);
        *value = (uint64)byte;
        break;
    }
    case COM_SINT16: {
        sint16 word;
        result = Com_ReceiveSignal(signal, &word);
        *value = (uint64)word;
        break;
    }
    case COM_UINT32: {
        uint32 word;
        result = Com_ReceiveSignal(signal, &word);
        *value = word;
        break;
    }
    case COM_SINT32: {
        sint32 word;
        result = Com_ReceiveSignal(signal, &word);
        *value = (uint64)word;
        break;
    }
    case COM_UINT64:
        result = Com_ReceiveSignal(signal, value);
        break;
    case COM_SINT64: {
        sint64 word;
        result = Com_ReceiveSignal(signal, &word);
        *value = (uint64)word;
        break;
    }
    default:
        result = COM_SERVICE_NOT_AVAILABLE;
        break;
    }
    fixture.busy = FALSE;
    return result;
}
