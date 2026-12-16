/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_can_tx.c
 * @brief Simulate a single Classical CAN and CAN FD transmit mailbox.
 */

#include "Can.h"
#include "Aosar_HostCan.h"
#include "host_can_tx.h"

#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Std_Types.h"

#include <string.h>

/* One host task owns the controller and mailbox. No pending frame survives
 * a stop or bus-off (SWS_Can_00282, SWS_Can_00273). */
boolean Can_Confirming;
static boolean Can_Started;
static boolean Can_Pending;
static Aosar_HostCanFrameType Can_Mailbox;

boolean Aosar_HostCanIsConfirming(void)
{
    return Can_Confirming;
}

void Aosar_HostCanSetMode(Can_ControllerStateType Mode)
{
    Can_Started = Mode == CAN_CS_STARTED;
    if (!Can_Started) {
        Can_Pending = FALSE;
    }
}

#if CANIF_TX_PDU_COUNT > 0u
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
#endif /* CANIF_TX_PDU_COUNT > 0u */

Std_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo)
{
#if CANIF_TX_PDU_COUNT > 0u
    if (!Can_Started || Hth != CANIF_HTH || PduInfo == NULL_PTR ||
        PduInfo->sdu == NULL_PTR ||
        (PduInfo->id & ~AOSAR_CAN_FD_FLAG) > AOSAR_CAN_STANDARD_ID_MAX) {
        return E_NOT_OK;
    }
    const uint8 length = Can_WireLength(PduInfo->length);
    if (length == 0u || (length > AOSAR_CAN_CLASSIC_MAX_LEN &&
                         (PduInfo->id & AOSAR_CAN_FD_FLAG) == 0u)) {
        return E_NOT_OK;
    }
    if (Can_Pending) {
        return CAN_BUSY;
    }

    /* Copy before returning ownership to the caller (SWS_Can_00212).
     * Clear unused bytes so a short frame never exposes a prior payload. */
    Can_Mailbox = (Aosar_HostCanFrameType){ .CanId = PduInfo->id,
                                            .SwPduHandle = PduInfo->swPduHandle,
                                            .Length = length };
    memcpy(Can_Mailbox.Data, PduInfo->sdu, PduInfo->length);
    Can_Pending = TRUE;
    return E_OK;
#else
    /* Receive-only ECUs have no transmit hardware object. */
    (void)Hth;
    (void)PduInfo;
    return E_NOT_OK;
#endif /* CANIF_TX_PDU_COUNT > 0u */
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
