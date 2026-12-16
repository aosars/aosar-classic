/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_can.c
 * @brief Validate standard Classical CAN frames for synchronous host use.
 */

#include "host_can.h"

#include "Can.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

boolean host_can_decode(const host_can_device *device,
                        const host_can_frame *frame, PduInfoType *pdu)
{
    Can_ControllerStateType mode;

    if (device == NULL_PTR || frame == NULL_PTR || pdu == NULL_PTR ||
        Can_GetControllerMode(device->controller, &mode) != E_OK ||
        mode != CAN_CS_STARTED ||
        frame->mailbox.ControllerId != device->controller ||
        frame->format != HOST_CAN_STANDARD_DATA ||
        frame->mailbox.CanId > 0x7FFu || frame->dlc > 15u ||
        frame->data == NULL_PTR) {
        return FALSE;
    }

    /* Classical CAN uses eight bytes for raw DLC 8 through 15. */
    const PduLengthType length = frame->dlc > 8u ? 8u : frame->dlc;
    if (frame->capacity < length) {
        return FALSE;
    }

    /* Pass invalid HRHs through so CanIf owns the diagnostic (RX-05). */
    pdu->SduDataPtr = frame->data;
    pdu->MetaDataPtr = NULL_PTR;
    pdu->SduLength = length;
    return TRUE;
}
