/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_can_complete.c
 * @brief Deliver successful writes to CanIf on an explicit host event.
 */

#include "Aosar_HostCan.h"
#include "CanIf_Cfg.h"
#include "Std_Types.h"

#ifdef CANIF_TX_PDU_COUNT
#include "CanIf.h"
#include "host_can_tx.h"
#endif /* defined(CANIF_TX_PDU_COUNT) */

/* Keep the callback dependency out of receive-only programs. */
boolean Aosar_HostCanComplete(Aosar_HostCanFrameType *Frame)
{
#ifdef CANIF_TX_PDU_COUNT
    if (Frame == NULL_PTR || Can_Confirming || !Can_TakeTxFrame(Frame)) {
        return FALSE;
    }

    /* The saved handle identifies this write even if the callback starts
     * another one on the same HTH (SWS_Can_00276, SWS_Can_00016). */
    Can_Confirming = TRUE;
    CanIf_TxConfirmation(Frame->SwPduHandle);
    Can_Confirming = FALSE;
    return TRUE;
#else
    (void)Frame;
    return FALSE;
#endif /* defined(CANIF_TX_PDU_COUNT) */
}
