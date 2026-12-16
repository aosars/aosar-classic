/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receiver.c
 * @brief Use only public Classic interfaces from a C99 application.
 */

#include "receiver.h"

#include "Aosar_HostCan.h"
#include "Can.h"
#include "CanIf.h"
#include "CanSM.h"
#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR.h"
#include "PduR.h"
#include "SchM_Com.h"
#include "Std_Types.h"

#include <stdio.h>

#if !defined(_MSC_VER) && __STDC_VERSION__ != 199901L
#error "Compile the external receiver as C99"
#endif /* !defined(_MSC_VER) && __STDC_VERSION__ != 199901L */

static boolean matches(Com_SignalIdType id, unsigned expected)
{
    uint8 value = 0u;

    return Com_ReceiveSignal(id, &value) == E_OK && value == expected;
}

static boolean signals_match(unsigned status, unsigned wheel, unsigned battery)
{
    return matches(ComConf_ComSignal_StatusByte, status) &&
           matches(ComConf_ComSignal_WheelByte, wheel) &&
           matches(ComConf_ComSignal_BatteryByte, battery);
}

int receiver_start(void)
{
    Det_Init(NULL_PTR);
    Det_Start();
    PduR_Init(NULL_PTR);
    LSduR_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    if (Com_GetStatus() != COM_UNINIT) {
        return 1;
    }
    Com_Init(NULL_PTR);
    if (Com_GetStatus() != COM_INIT) {
        return 1;
    }
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    if (CanIf_SetControllerMode(CANIF_CONTROLLER_ID, CAN_CS_STARTED) != E_OK ||
        CanIf_SetPduMode(CANIF_CONTROLLER_ID, CANIF_TX_OFFLINE) != E_OK) {
        return 1;
    }
    if (!signals_match(0u, 0u, 0x42u)) {
        fputs("Unexpected initial signal values\n", stderr);
        return 1;
    }
    return 0;
}

int receiver_check(unsigned id, unsigned length, unsigned status,
                   unsigned wheel, unsigned battery)
{
    const Can_HwType mailbox = { id, 0u, CANIF_CONTROLLER_ID };
    uint8 data[] = { 0x5Au, 0x3Cu, 0xA5u, 0x11u };
    const PduInfoType pdu = { data, NULL_PTR, length };

    if (length > sizeof(data)) {
        return 1;
    }
    CanIf_RxIndication(&mailbox, &pdu);
    if (!signals_match(status, wheel, battery)) {
        fprintf(stderr, "Unexpected signal values after CAN ID 0x%03X\n", id);
        return 1;
    }
    return 0;
}

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
static unsigned timeouts;

static void receiver_timeout(CbkHandleIdType handle)
{
    const uint8 last = 0xA5u;

    ++timeouts;
    if (handle == 0x412u) {
        (void)Com_SendSignal(ComConf_ComSignal_FdByte, &last);
    }
}

const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = { receiver_timeout,
                                                             receiver_timeout };
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */

int receiver_send_fd(void)
{
    const uint8 last = 0xA5u;
    Aosar_HostCanFrameType frame;

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
    /* The offline write expires at T5. Only the C99 callback can queue
     * the replacement frame that reaches the driver at T6. */
    const uint8 first = 0x11u;
    if (Com_SendSignal(ComConf_ComSignal_FdByte, &first) != E_OK) {
        return 1;
    }
    for (unsigned i = 0u; i < 6u; ++i) {
        Com_MainFunctionTx_Host();
    }
    if (timeouts != 1u || Aosar_HostCanComplete(&frame)) {
        return 1;
    }
#else
    if (Com_SendSignal(ComConf_ComSignal_FdByte, &last) != E_OK) {
        return 1;
    }
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
    if (CanIf_SetPduMode(CANIF_CONTROLLER_ID, CANIF_ONLINE) != E_OK) {
        return 1;
    }
    Com_MainFunctionTx_Host();
    if (!Aosar_HostCanComplete(&frame) ||
        frame.CanId != (AOSAR_CAN_FD_FLAG | 0x422u) || frame.Length != 64u ||
        frame.Data[63] != last) {
        return 1;
    }
    for (unsigned i = 0u; i < 63u; ++i) {
        if (frame.Data[i] != 0u) {
            return 1;
        }
    }
    return 0;
}
