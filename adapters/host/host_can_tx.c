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
 * @brief Simulate one Classical CAN or CAN FD mailbox per controller.
 */

#include "Can.h"
#include "Aosar_HostCan.h"
#include "host_can_tx.h"

#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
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

/* The serial task owns each controller and its mailbox. Stop and bus-off
 * discard only that controller's frame (SWS_Can_00282, SWS_Can_00273). */
typedef struct
{
    Can_ControllerStateType Mode; /**< Uninitialized until Can_Init. */
    uint16 BaudRate;              /**< Current host profile index. */
    boolean Pending;              /**< A frame awaits a driver confirmation. */
    boolean Draining; /**< Hold writes until a mode switch or cancellation. */
#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON
    boolean Pulling; /**< Mailbox reserved during a synchronous SDU pull. */
#endif               /* (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON */
    Aosar_HostCanFrameType Frame; /**< Snapshot valid only while pending. */
} Can_HostControllerType;

boolean Can_Confirming;
static Can_HostControllerType Can_Controllers[CANIF_CONTROLLER_COUNT];

/**
 * @brief Resolve a physical ID without indexing by that ID.
 * @param[in] id Public controller ID.
 * @return Host state or NULL_PTR for an unknown controller.
 */
static Can_HostControllerType *Can_Controller(uint8 id)
{
    const uint32 index = CanIf_ControllerIndex(id);
    return (index < (CANIF_CONTROLLER_COUNT)) ? &Can_Controllers[index]
                                              : NULL_PTR;
}

boolean Aosar_HostCanDrainController(uint8 Controller, boolean Drain)
{
    Can_HostControllerType *state = Can_Controller(Controller);
    if (state == NULL_PTR) {
        return FALSE;
    }
    /* A bus-off member has already stopped. A peer still being drained
     * must not re-arm a hold on the stopped member before restart. */
    state->Draining = Drain && (state->Mode == CAN_CS_STARTED);
    return !Drain || !state->Pending;
}

boolean Aosar_HostCanDrainTx(boolean Drain)
{
    return Aosar_HostCanDrainController(CANIF_CONTROLLER_ID, Drain);
}

boolean Aosar_HostCanIsConfirming(void)
{
    return Can_Confirming;
}

void Can_Init(const Can_ConfigType *Config)
{
    if ((Config == NULL_PTR) && (Can_Controllers[0].Mode == CAN_CS_UNINIT)) {
        for (uint32 i = 0u; i < (CANIF_CONTROLLER_COUNT); ++i) {
            Can_Controllers[i] = (Can_HostControllerType){
                .Mode = CAN_CS_STOPPED,
                .BaudRate = CanConf_CanControllerBaudrateConfig_500k_2M
            };
        }
    }
}

void Can_DeInit(void)
{
    if (Can_Confirming) {
        return;
    }
    for (uint32 i = 0u; i < (CANIF_CONTROLLER_COUNT); ++i) {
        if (Can_Controllers[i].Mode == CAN_CS_STARTED) {
            return;
        }
    }
    for (uint32 i = 0u; i < (CANIF_CONTROLLER_COUNT); ++i) {
        Can_Controllers[i].Mode = CAN_CS_UNINIT;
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
    Can_HostControllerType *state = Can_Controller(Controller);
    if ((state == NULL_PTR) || (state->Mode == CAN_CS_UNINIT) ||
        Can_Confirming || (BaudRateConfigID >= (CAN_BAUDRATE_CONFIG_COUNT)) ||
        (nominalKbps[BaudRateConfigID] == 0u)) {
        return E_NOT_OK;
    }
    /* Only a change of nominal bit timing needs a controller reset. */
    if (state->Mode != CAN_CS_STOPPED &&
        nominalKbps[BaudRateConfigID] != nominalKbps[state->BaudRate]) {
        return E_NOT_OK;
    }
    state->BaudRate = BaudRateConfigID;
    return E_OK;
}
#endif /* (CAN_SET_BAUDRATE_API) == STD_ON */

Std_ReturnType Can_GetControllerMode(uint8 Controller,
                                     Can_ControllerStateType *ControllerModePtr)
{
    Can_HostControllerType *state = Can_Controller(Controller);
    if ((state == NULL_PTR) || (ControllerModePtr == NULL_PTR) ||
        (state->Mode == CAN_CS_UNINIT)) {
        return E_NOT_OK;
    }
    *ControllerModePtr = state->Mode;
    return E_OK;
}

static boolean Can_IsTransitionValid(Can_ControllerStateType mode,
                                     Can_ControllerStateType target)
{
    /* Logical sleep must be left via STOPPED (SWS_Can_00405). */
    switch (target) {
    case CAN_CS_STARTED:
        return mode == CAN_CS_STOPPED;
    case CAN_CS_STOPPED:
        return mode == CAN_CS_STARTED || mode == CAN_CS_SLEEP;
    case CAN_CS_SLEEP:
        return mode == CAN_CS_STOPPED || mode == CAN_CS_SLEEP;
    default:
        return FALSE;
    }
}

Std_ReturnType Can_SetControllerMode(uint8 Controller,
                                     Can_ControllerStateType Transition)
{
    Can_HostControllerType *state = Can_Controller(Controller);
    if ((state == NULL_PTR) || Can_Confirming ||
        !Can_IsTransitionValid(state->Mode, Transition)) {
        return E_NOT_OK;
    }

    state->Mode = Transition;
    if (Transition == CAN_CS_STOPPED) {
        state->Pending = FALSE;
        state->Draining = FALSE;
    }
    Can_Confirming = TRUE;
    CanIf_ControllerModeIndication(Controller, Transition);
    Can_Confirming = FALSE;
    return E_OK;
}

boolean Aosar_HostCanBusOff(uint8 Controller)
{
    Can_HostControllerType *state = Can_Controller(Controller);
    if ((state == NULL_PTR) || Can_Confirming ||
        (state->Mode != CAN_CS_STARTED)) {
        return FALSE;
    }

    /* No completion source survives bus-off (SWS_Can_00273). */
    state->Mode = CAN_CS_STOPPED;
    state->Pending = FALSE;
    state->Draining = FALSE;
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
 * @param[in,out] state Non-null controller owning the selected HTH.
 * @param[in] request Validated caller-owned descriptor borrowed until return.
 *                    A null SDU requires an enabled HTH.
 * @retval E_OK The mailbox now owns the frame.
 * @retval CAN_BUSY No free mailbox.
 * @retval E_NOT_OK Invalid length or failed pull.
 * @see SWS_Can_00212, SWS_Can_00503, SWS_Can_00504, SWS_Can_00506
 */
static Std_ReturnType Can_LoadMailbox(Can_HostControllerType *state,
                                      const Can_PduType *request)
{
    if (state->Pending || state->Draining) {
        return CAN_BUSY;
    }

#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON
    /* Reserve during the synchronous call without publishing a frame. */
    if (state->Pulling) {
        return CAN_BUSY;
    }
#endif /* (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON */
    /* Zero the unused bytes before writing, including FD padding. */
    state->Frame =
        (Aosar_HostCanFrameType){ .CanId = request->id,
                                  .SwPduHandle = request->swPduHandle,
                                  .BaudRateConfigID = state->BaudRate };
    uint8 length;
#if (CAN_TRIGGER_TRANSMIT_ENABLE) == STD_ON
    if (request->sdu == NULL_PTR) {
        /* The full mailbox is writable. Commit only on success and check
         * the returned byte count before narrowing. */
        PduInfoType pdu = { state->Frame.Data, NULL_PTR,
                            CAN_OBJECT_PAYLOAD_LENGTH };
        state->Pulling = TRUE;
        const Std_ReturnType result =
            CanIf_TriggerTransmit(request->swPduHandle, &pdu);
        state->Pulling = FALSE;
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
        (void)memcpy(state->Frame.Data, request->sdu, length);
    }
    state->Frame.Length = Can_WireLength(length);
    state->Pending = TRUE;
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
    if (Can_Controllers[0].Mode == CAN_CS_UNINIT) {
        error = CAN_E_UNINIT;
    } else if (!CanIf_IsHth(hth)) {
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
    } else {
        Can_HostControllerType *state =
            Can_Controller(CanIf_HohController(Hth));
        if ((state != NULL_PTR) &&
            Can_CheckLength(PduInfo->id, PduInfo->length) &&
            (state->Mode == CAN_CS_STARTED) && Can_IsValidId(PduInfo->id)) {
            result = Can_LoadMailbox(state, PduInfo);
        }
    }
    return result;
#else
    /* Receive-only ECUs have no transmit hardware object. */
    (void)Hth;
    (void)PduInfo;
#if (CAN_DEV_ERROR_DETECT) == STD_ON
    Can_ReportWriteError((Can_Controllers[0].Mode == CAN_CS_UNINIT)
                             ? CAN_E_UNINIT
                             : CAN_E_PARAM_HANDLE);
#endif /* (CAN_DEV_ERROR_DETECT) == STD_ON */
    return E_NOT_OK;
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
}

boolean Can_TakeTxFrame(uint8 controller, Aosar_HostCanFrameType *frame)
{
    Can_HostControllerType *state = Can_Controller(controller);
    if ((state == NULL_PTR) || !state->Pending) {
        return FALSE;
    }
    *frame = state->Frame;
    state->Pending = FALSE;
    return TRUE;
}
