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
 * @file host_can_complete.c
 * @brief Deliver successful writes to CanIf on an explicit host event.
 */

#include "Aosar_HostCan.h"
#include "CanIf_Cfg.h"
#include "Std_Types.h"

#if (CANIF_TX_PDU_COUNT) > 0u
#include "CanIf.h"
#include "host_can_tx.h"
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

/* Keep the callback dependency out of receive-only programs. */
boolean Aosar_HostCanCompleteController(uint8 Controller,
                                        Aosar_HostCanFrameType *Frame)
{
    boolean completed = FALSE;
#if (CANIF_TX_PDU_COUNT) > 0u
    if (Frame != NULL_PTR && !Can_Confirming) {
        completed = Can_TakeTxFrame(Controller, Frame);
    }
    if (completed) {
        /* Save the handle before the callback can reuse the same HTH
         * (SWS_Can_00276, SWS_Can_00016). */
        Can_Confirming = TRUE;
        CanIf_TxConfirmation(Frame->SwPduHandle);
        Can_Confirming = FALSE;
    }
#else
    (void)Controller;
    (void)Frame;
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
    return completed;
}

boolean Aosar_HostCanComplete(Aosar_HostCanFrameType *Frame)
{
    return Aosar_HostCanCompleteController(CANIF_CONTROLLER_ID, Frame);
}
