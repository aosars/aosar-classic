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
#if (CANIF_TX_PDU_COUNT) > 0u
#include "ComStack_Types.h"
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
#include "Std_Types.h"

#if (CAN_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */

#include <string.h>

#if (CAN_DEV_ERROR_DETECT) == STD_ON
_Static_assert((CAN_DEV_ERROR_DETECT) == STD_ON, "Invalid driver DET");
#elif (CAN_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((CAN_DEV_ERROR_DETECT) == STD_OFF, "Invalid driver DET");
#else
#error "Invalid driver DET"
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */

_Static_assert(((CAN_OBJECT_PAYLOAD_LENGTH) == 8u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == 12u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == 16u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == 20u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == 24u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == 32u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == 48u) ||
                   ((CAN_OBJECT_PAYLOAD_LENGTH) == AOSAR_CAN_FD_MAX_LEN),
               "Invalid host mailbox capacity");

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

#if (CAN_DEV_ERROR_DETECT) == STD_ON
/**
 * @brief Report one Can_Write development error before rejecting the write.
 * @param[in] error Driver error ID.
 * @warning The host terminates here. A returning reporter cannot accept a write.
 */
static void Can_ReportWriteError(uint8 error)
{
    (void)Det_ReportError(CAN_MODULE_ID, 0u, 0x06u, error);
}
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */

#if (CANIF_TX_PDU_COUNT) > 0u
/* Direct driver callers bypass CanIf. Reject bit 29 in both formats and
 * bits 11 through 28 when IDE is clear. */
static boolean Can_IsValidId(Can_IdType id)
{
    const Can_IdType allowed =
        ((id & AOSAR_CAN_EXTENDED_FLAG) != 0u)
            ? (AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_EXTENDED_ID_MAX)
            : AOSAR_CAN_STANDARD_ID_MAX;
    return (id & ~(allowed | AOSAR_CAN_FD_FLAG)) == 0u;
}

/**
 * @brief Check the offered or pulled length before narrowing to a DLC input.
 * @param[in] id Resolved identifier including the CAN FD flag.
 * @param[in] lengthBytes Logical byte count before padding.
 * @retval TRUE The nonempty payload fits both the format and the HTH.
 * @retval FALSE Empty host frame or excessive length.
 * @warning Only excessive lengths raise a development error with DET on.
 * @see SWS_Can_00218, SWS_Can_00504
 */
static boolean Can_CheckLength(Can_IdType id, PduLengthType lengthBytes)
{
    const PduLengthType limitBytes = ((id & AOSAR_CAN_FD_FLAG) != 0u)
                                         ? AOSAR_CAN_FD_MAX_LEN
                                         : AOSAR_CAN_CLASSIC_MAX_LEN;
    const boolean fits = (lengthBytes <= limitBytes) &&
                         (lengthBytes <= (CAN_OBJECT_PAYLOAD_LENGTH));
#if (CAN_DEV_ERROR_DETECT) == STD_ON
    if (!fits) {
        Can_ReportWriteError(CAN_E_PARAM_DATA_LENGTH);
    }
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */
    return fits && (lengthBytes != 0u);
}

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

/**
 * @brief Reserve the mailbox, acquire the SDU and publish one frame.
 * @param[in] request Validated caller-owned descriptor borrowed until return.
 *                    A null SDU requires an enabled HTH.
 * @retval E_OK The mailbox now owns the frame.
 * @retval CAN_BUSY No free mailbox.
 * @retval E_NOT_OK Invalid length or failed pull.
 * @see SWS_Can_00212, SWS_Can_00503, SWS_Can_00504, SWS_Can_00506
 */
static Std_ReturnType Can_LoadMailbox(const Can_PduType *request)
{
    if (Can_Pending || Can_Draining) {
        return CAN_BUSY;
    }

#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON
    /* Reserve during the synchronous call without publishing a frame. */
    static boolean pulling;
    if (pulling) {
        return CAN_BUSY;
    }
#endif /* (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON */
    /* Zero the unused bytes before writing, including FD padding. */
    Can_Mailbox =
        (Aosar_HostCanFrameType){ .CanId = request->id,
                                  .SwPduHandle = request->swPduHandle,
                                  .BaudRateConfigID = Can_BaudRateConfigID };
    uint8 length;
#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON
    if (request->sdu == NULL_PTR) {
        /* The full mailbox is writable. Commit only on success and check
         * the returned byte count before narrowing. */
        PduInfoType pdu = { Can_Mailbox.Data, NULL_PTR,
                            CAN_OBJECT_PAYLOAD_LENGTH };
        pulling = TRUE;
        const Std_ReturnType result =
            CanIf_TriggerTransmit(request->swPduHandle, &pdu);
        pulling = FALSE;
        if (result != E_OK) {
            return E_NOT_OK;
        }
        /* A successful pull can change the length. Release the reservation
         * before any error report and keep the wide count until validated. */
        if (!Can_CheckLength(request->id, pdu.SduLength)) {
            return E_NOT_OK;
        }
        length = (uint8)pdu.SduLength;
    } else
#endif /* (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON */
    {
        length = request->length;
        memcpy(Can_Mailbox.Data, request->sdu, length);
    }
    Can_Mailbox.Length = Can_WireLength(length);
    Can_Pending = TRUE;
    return E_OK;
}

/**
 * @brief Check controller initialization, handle and pointers.
 * @param[in] hth Driver handle to validate.
 * @param[in] request Nullable descriptor borrowed only for this check.
 * @return Zero for valid arguments or the first development error.
 * @see SWS_Can_00216, SWS_Can_00217, SWS_Can_00219
 * @see SWS_Can_00505
 */
static uint8 Can_CheckWrite(Can_HwHandleType hth, const Can_PduType *request)
{
    uint8 error = 0u;
    if (Can_Mode == CAN_CS_UNINIT) {
        error = CAN_E_UNINIT;
    } else if (hth != (CANIF_HTH)) {
        error = CAN_E_PARAM_HANDLE;
    } else if (request == NULL_PTR) {
        error = CAN_E_PARAM_POINTER;
#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_OFF
    } else if (request->sdu == NULL_PTR) {
        error = CAN_E_PARAM_POINTER;
#endif /* (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_OFF */
    } else {
        /* Check length and controller readiness separately. */
    }
    return error;
}
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

Std_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo)
{
#if (CANIF_TX_PDU_COUNT) > 0u
    Std_ReturnType result = E_NOT_OK;
    const uint8 error = Can_CheckWrite(Hth, PduInfo);
    if (error != 0u) {
#if (CAN_DEV_ERROR_DETECT) == STD_ON
        Can_ReportWriteError(error);
#else
        /* Retain E_NOT_OK when development reports are disabled. */
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */
    } else if (Can_CheckLength(PduInfo->id, PduInfo->length) &&
               (Can_Mode == CAN_CS_STARTED) && Can_IsValidId(PduInfo->id)) {
        result = Can_LoadMailbox(PduInfo);
    } else {
        /* Invalid length, stopped controller or unsupported host ID. */
    }
    return result;
#else
    /* Receive-only ECUs have no transmit hardware object. */
    (void)Hth;
    (void)PduInfo;
#if (CAN_DEV_ERROR_DETECT) == STD_ON
    Can_ReportWriteError((Can_Mode == CAN_CS_UNINIT) ? CAN_E_UNINIT
                                                     : CAN_E_PARAM_HANDLE);
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */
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
