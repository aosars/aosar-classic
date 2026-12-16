/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_can.c
 * @brief Validate data frames and decode the raw DLC on the host.
 */

#include "host_can.h"

#include "Can.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

boolean host_can_decode(const host_can_device *device,
                        const host_can_frame *frame, Can_HwType *mailbox,
                        PduInfoType *pdu)
{
    static const uint8 fd_lengths[] = { 12u, 16u, 20u, 24u, 32u, 48u, 64u };
    Can_ControllerStateType mode;

    if (device == NULL_PTR || frame == NULL_PTR || mailbox == NULL_PTR ||
        pdu == NULL_PTR ||
        Can_GetControllerMode(device->controller, &mode) != E_OK ||
        mode != CAN_CS_STARTED ||
        frame->mailbox.ControllerId != device->controller || frame->dlc > 15u ||
        frame->data == NULL_PTR) {
        return FALSE;
    }

    const boolean extended = frame->format == HOST_CAN_EXTENDED_DATA ||
                             frame->format == HOST_CAN_EXTENDED_FD;
    const boolean fd =
        frame->format == HOST_CAN_FD || frame->format == HOST_CAN_EXTENDED_FD;
    if ((!extended && !fd && frame->format != HOST_CAN_STANDARD_DATA) ||
        frame->mailbox.CanId > (extended ? AOSAR_CAN_EXTENDED_ID_MAX
                                         : AOSAR_CAN_STANDARD_ID_MAX)) {
        return FALSE;
    }

    /* Only FD changes the byte count for DLC 9 through 15. */
    PduLengthType length = frame->dlc;
    if (frame->dlc > 8u) {
        length = fd ? fd_lengths[frame->dlc - 9u] : AOSAR_CAN_CLASSIC_MAX_LEN;
    }
    if (frame->capacity < length) {
        return FALSE;
    }

    /* Pass invalid HRHs through so CanIf owns the diagnostic (RX-05). */
    *mailbox = frame->mailbox;
    if (extended) {
        mailbox->CanId |= AOSAR_CAN_EXTENDED_FLAG;
    }
    if (fd) {
        mailbox->CanId |= AOSAR_CAN_FD_FLAG;
    }
    pdu->SduDataPtr = frame->data;
    pdu->MetaDataPtr = NULL_PTR;
    pdu->SduLength = length;
    return TRUE;
}
