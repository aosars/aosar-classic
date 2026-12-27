/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_invalid_config.c
 * @brief Exercise each module's own table checks before host integration.
 */

#include "CanIf.h"
#include "CanSM_CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "Can_GeneralTypes.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR.h"
#include "LSduR_CanIf.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "PduR.h"
#include "PduR_LSduR.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Std_Types.h"

#include "host_schm.h"
#include "rx_trace.h"

#include <stdio.h>
#include <string.h>

/* Duplicate the first filter key, routing destination or signal handle.
 * Both Tx cases need valid Com Rx tables to reach Tx initialization. */
const CanIf_RxPduConfigType CanIf_RxPdus[] = {
    { .CanId = 0x123u, .MinLength = 4u, .LSduRId = 0u },
    { .CanId = 0x123u, .MinLength = 4u, .LSduRId = 1u },
};
const uint32 CanIf_RxPduCount = 2u;
const CanIf_TxPduConfigType CanIf_TxPdus[] = {
    { CANIF_HTH, 0x321u, 3u, 0u, FALSE }, { CANIF_HTH, 0x322u, 2u, 1u, FALSE }
};
const PduIdType LSduR_RxDestinations[] = { 0u, 0u };
const uint32 LSduR_RxDestinationCount = 2u;
const PduIdType LSduR_TxDestinations[] = { 1u, 0u };
const PduIdType LSduR_TxConfirmations[] = { 1u, 0u };
const PduIdType PduR_RxDestinations[] = { 0u, 0u };
const uint32 PduR_RxDestinationCount = 2u;
const PduIdType PduR_TxDestinations[] = { 1u, 0u };
const PduIdType PduR_TxConfirmations[] = { 0u, 1u };
const Com_RxIPduConfigType Com_RxIPdus[] = {
    { .Layout = { 4u, 0u, 1u, COM_NORMAL }, .SignalProcessing = COM_IMMEDIATE },
    { .Layout = { 2u, 1u, 1u, COM_NORMAL }, .SignalProcessing = COM_IMMEDIATE }
};
const uint32 Com_RxIPduCount = 2u;
#if ((TEST_INVALID_TX_FILL) == STD_ON) || ((TEST_INVALID_TX_TIMEOUT) == STD_ON)
const Com_SignalIdType Com_RxSignalRefs[] = { 0u, 1u };
#else
const Com_SignalIdType Com_RxSignalRefs[] = { 0u, 0u };
#endif /* invalid Tx fill or timeout */
const Com_SignalConfigType Com_RxSignalConfigs[] = {
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR }
};
const uint32 Com_RxSignalCount = 2u;

/* One module per process. Observe the first downstream call directly so an
 * uninitialized downstream module cannot hide a routing error. */
static boolean unexpected_call;

void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    (void)ControllerId;
    (void)ControllerMode;
    unexpected_call = TRUE;
}

void CanSM_ControllerBusOff(uint8 ControllerId)
{
    (void)ControllerId;
    unexpected_call = TRUE;
}

void trace_lsdur(PduIdType id, const PduInfoType *pdu)
{
    (void)id;
    (void)pdu;
    unexpected_call = TRUE;
}

void trace_pdur(PduIdType id, const PduInfoType *pdu)
{
    (void)id;
    (void)pdu;
    unexpected_call = TRUE;
}

void trace_com(PduIdType id, const PduInfoType *pdu)
{
    (void)id;
    (void)pdu;
    unexpected_call = TRUE;
}

Std_ReturnType trace_runtime_error(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    unexpected_call = TRUE;
    return Det_ReportRuntimeError(module, instance, api, error);
}

static Std_ReturnType observe_stop(uint16 module, uint8 instance, uint8 api,
                                   uint8 error)
{
    if (unexpected_call) {
        return E_NOT_OK;
    }
    printf("%u %u %u %u\n", (unsigned)module, (unsigned)instance, (unsigned)api,
           (unsigned)error);
    fflush(stdout);
    return E_OK;
}

int main(int argc, char **argv)
{
    static const Det_HookType hooks[] = { observe_stop };
    const Det_ConfigType config = { hooks, 1u, hooks, 1u };
    uint8 data[4] = { 0x5Au };
    const PduInfoType pdu = { data, NULL_PTR, sizeof(data) };

    if (argc != 2) {
        return 1;
    }
    Det_Init(&config);
    Det_Start();

    /* With development detection on, only the Init report may stop the
     * process. With it off, probe readiness through the public services. */
    if (strcmp(argv[1], "canif") == 0) {
        CanIf_Init(NULL_PTR);
        CanIf_ControllerModeIndication(0u, CAN_CS_STARTED);
        if (CanIf_SetPduMode(0u, CANIF_TX_OFFLINE) != E_NOT_OK) {
            return 1;
        }
    } else if (strcmp(argv[1], "lsdur") == 0) {
        LSduR_Init(NULL_PTR);
        LSduR_CanIfRxIndication(0u, &pdu);
    } else if (strcmp(argv[1], "pdur") == 0) {
        PduR_Init(NULL_PTR);
        PduR_LSduRRxIndication(0u, &pdu);
    } else if (strcmp(argv[1], "com") == 0) {
        uint8 value = 0xCCu;
        Com_Init(NULL_PTR);
        if (Com_GetStatus() != COM_UNINIT ||
            Com_ReceiveSignal(0u, &value) != COM_SERVICE_NOT_AVAILABLE ||
            value != 0xCCu || host_schm_entry_count() != 0u) {
            return 1;
        }
    } else {
        return 1;
    }
    if (unexpected_call) {
        return 1;
    }
    puts("rejected");
    return 0;
}
