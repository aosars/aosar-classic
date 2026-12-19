/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file host_can_tx.c
 * @brief Simulate a CAN controller with one Classical CAN or CAN FD mailbox.
 */

#include "Can.h"
#include "Aosar_HostCan.h"
#include "host_can_tx.h"

#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "Can_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Std_Types.h"

#include <string.h>

#if (CAN_SET_BAUDRATE_API) == STD_ON
_Static_assert((CAN_SET_BAUDRATE_API) == STD_ON,
               "Invalid CAN_SET_BAUDRATE_API");
#elif (CAN_SET_BAUDRATE_API) == STD_OFF
_Static_assert((CAN_SET_BAUDRATE_API) == STD_OFF,
               "Invalid CAN_SET_BAUDRATE_API");
#else
#error "Invalid CAN_SET_BAUDRATE_API"
#endif /* (CAN_SET_BAUDRATE_API) == STD_ON */

/* One host task owns the controller and mailbox. No pending frame survives
 * a stop or bus-off (SWS_Can_00282, SWS_Can_00273). */
boolean Can_Confirming;
static Can_ControllerStateType Can_Mode;
static uint16 Can_BaudRateConfigID;
static boolean Can_Pending;
static boolean Can_Draining;
static Aosar_HostCanFrameType Can_Mailbox;

boolean Aosar_HostCanDrainTx(boolean Drain)
{
    Can_Draining = Drain && Can_Pending;
    return !Can_Draining;
}

boolean Aosar_HostCanIsConfirming(void)
{
    return Can_Confirming;
}

void Can_Init(const Can_ConfigType *Config)
{
    if (Config == NULL_PTR && Can_Mode == CAN_CS_UNINIT) {
        Can_BaudRateConfigID = CanConf_CanControllerBaudrateConfig_500k_2M;
        Can_Mode = CAN_CS_STOPPED;
    }
}

void Can_DeInit(void)
{
    if (!Can_Confirming && Can_Mode != CAN_CS_STARTED) {
        Can_Mode = CAN_CS_UNINIT;
    }
}

#if (CAN_SET_BAUDRATE_API) == STD_ON
Std_ReturnType Can_SetBaudrate(uint8 Controller, uint16 BaudRateConfigID)
{
    static const uint16 nominalKbps[CAN_BAUDRATE_CONFIG_COUNT] = {
        [CanConf_CanControllerBaudrateConfig_500k_2M] = 500u,
        [CanConf_CanControllerBaudrateConfig_500k_4M] = 500u,
        [CanConf_CanControllerBaudrateConfig_250k_2M] = 250u
    };
    if ((Controller != (CANIF_CONTROLLER_ID)) || (Can_Mode == CAN_CS_UNINIT) ||
        Can_Confirming || (BaudRateConfigID >= (CAN_BAUDRATE_CONFIG_COUNT)) ||
        (nominalKbps[BaudRateConfigID] == 0u)) {
        return E_NOT_OK;
    }
    /* Only a change of nominal bit timing needs a controller reset. */
    if (Can_Mode != CAN_CS_STOPPED &&
        nominalKbps[BaudRateConfigID] != nominalKbps[Can_BaudRateConfigID]) {
        return E_NOT_OK;
    }
    Can_BaudRateConfigID = BaudRateConfigID;
    return E_OK;
}
#endif /* (CAN_SET_BAUDRATE_API) == STD_ON */

Std_ReturnType Can_GetControllerMode(uint8 Controller,
                                     Can_ControllerStateType *ControllerModePtr)
{
    if ((Controller != (CANIF_CONTROLLER_ID)) ||
        (ControllerModePtr == NULL_PTR) || (Can_Mode == CAN_CS_UNINIT)) {
        return E_NOT_OK;
    }
    *ControllerModePtr = Can_Mode;
    return E_OK;
}

static boolean Can_IsTransitionValid(Can_ControllerStateType target)
{
    /* Logical sleep must be left via STOPPED (SWS_Can_00405). */
    switch (target) {
    case CAN_CS_STARTED:
        return Can_Mode == CAN_CS_STOPPED;
    case CAN_CS_STOPPED:
        return Can_Mode == CAN_CS_STARTED || Can_Mode == CAN_CS_SLEEP;
    case CAN_CS_SLEEP:
        return Can_Mode == CAN_CS_STOPPED || Can_Mode == CAN_CS_SLEEP;
    default:
        return FALSE;
    }
}

Std_ReturnType Can_SetControllerMode(uint8 Controller,
                                     Can_ControllerStateType Transition)
{
    if ((Controller != (CANIF_CONTROLLER_ID)) || Can_Confirming ||
        !Can_IsTransitionValid(Transition)) {
        return E_NOT_OK;
    }

    Can_Mode = Transition;
    if (Transition == CAN_CS_STOPPED) {
        Can_Pending = FALSE;
        Can_Draining = FALSE;
    }
    Can_Confirming = TRUE;
    CanIf_ControllerModeIndication(Controller, Transition);
    Can_Confirming = FALSE;
    return E_OK;
}

boolean Aosar_HostCanBusOff(uint8 Controller)
{
    if ((Controller != (CANIF_CONTROLLER_ID)) || Can_Confirming ||
        (Can_Mode != CAN_CS_STARTED)) {
        return FALSE;
    }

    /* No completion source survives bus-off (SWS_Can_00273). */
    Can_Mode = CAN_CS_STOPPED;
    Can_Pending = FALSE;
    Can_Draining = FALSE;
    Can_Confirming = TRUE;
    CanIf_ControllerBusOff(Controller);
    Can_Confirming = FALSE;
    return TRUE;
}

#if (CANIF_TX_PDU_COUNT) > 0u
/* Round up to the next encodable DLC. The mailbox initializer supplies
 * zero padding without reading beyond the caller's data (SWS_Can_00502). */
static uint8 Can_WireLength(uint8 length)
{
    static const uint8 sizes[] = { 12u, 16u, 20u, 24u, 32u, 48u, 64u };

    if (length <= AOSAR_CAN_CLASSIC_MAX_LEN) {
        return length;
    }
    for (uint32 i = 0u; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        if (length <= sizes[i]) {
            return sizes[i];
        }
    }
    return 0u;
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

Std_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo)
{
#if (CANIF_TX_PDU_COUNT) > 0u
    if ((Can_Mode != CAN_CS_STARTED) || (Hth != (CANIF_HTH)) ||
        (PduInfo == NULL_PTR) || (PduInfo->sdu == NULL_PTR) ||
        ((PduInfo->id & ~AOSAR_CAN_FD_FLAG) > AOSAR_CAN_STANDARD_ID_MAX)) {
        return E_NOT_OK;
    }
    const uint8 length = Can_WireLength(PduInfo->length);
    if (length == 0u || (length > AOSAR_CAN_CLASSIC_MAX_LEN &&
                         (PduInfo->id & AOSAR_CAN_FD_FLAG) == 0u)) {
        return E_NOT_OK;
    }
    if (Can_Pending || Can_Draining) {
        return CAN_BUSY;
    }

    /* Copy before returning ownership to the caller (SWS_Can_00212).
     * Clear unused bytes so a short frame never exposes a prior payload. */
    Can_Mailbox =
        (Aosar_HostCanFrameType){ .CanId = PduInfo->id,
                                  .SwPduHandle = PduInfo->swPduHandle,
                                  .Length = length,
                                  .BaudRateConfigID = Can_BaudRateConfigID };
    memcpy(Can_Mailbox.Data, PduInfo->sdu, PduInfo->length);
    Can_Pending = TRUE;
    return E_OK;
#else
    /* Receive-only ECUs have no transmit hardware object. */
    (void)Hth;
    (void)PduInfo;
    return E_NOT_OK;
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
}

boolean Can_TakeTxFrame(Aosar_HostCanFrameType *frame)
{
    if (!Can_Pending) {
        return FALSE;
    }
    *frame = Can_Mailbox;
    Can_Pending = FALSE;
    return TRUE;
}
