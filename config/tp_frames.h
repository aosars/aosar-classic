/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file tp_frames.h
 * @brief Check the ECU frame bindings below the N-SDU router.
 */
#ifndef AOSAR_TP_FRAMES_H
#define AOSAR_TP_FRAMES_H

#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "CanTp.h"
#include "CanTp_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "LSduR_CanTp.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "Std_Types.h"

#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
/**
 * @brief Match an input filter to its CanTp frame and address mask.
 * @param[in] slot Local TP slot below LSDUR_TP_RX_ROUTE_COUNT.
 * @param[in] filter Non-null validated CanIf row borrowed for this call.
 * @pre The ECU frame table and LSduR suffix have equal counts.
 * @retval TRUE The route preserves IDE, FDF and the configured ID fields.
 * @retval FALSE Wrong destination, minimum length or addressing.
 */
static inline boolean valid_tp_input(uint32 slot,
                                     const CanIf_RxPduConfigType *filter)
{
    const PduIdType index = LSduR_TpRxDestinations[slot];
    if (index >= CanTp_Config.RxFrames.Count) {
        return FALSE;
    }
    const CanTp_FrameType *frame = &CanTp_Config.RxFrames.Items[index];
    if ((frame->LSduRId != slot) || (filter->MinLength != 1u)) {
        return FALSE;
    }
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (filter->UseCanId32 != frame->CanId32) {
        return FALSE;
    }
    if (frame->CanId32) {
        const Can_IdType mask = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG |
                                (AOSAR_CAN_EXTENDED_ID_MAX & 0xFFFF0000u);
        return (filter->Match == CANIF_RX_MASK) &&
               (filter->MaskOrUpper == mask) &&
               ((filter->CanId & mask) == (frame->CanId & mask));
    }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    return !frame->CanId32 && (filter->Match == CANIF_RX_EXACT) &&
           (filter->CanId == frame->CanId);
}
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Follow each frame through CanIf back to its CanTp confirmation.
 * @param[in] frames Non-null validated Tx table borrowed for this call.
 * @pre The frame table and LSduR confirmation suffix have equal counts.
 * @retval TRUE Every direct write has matching capacity, ID and callback.
 * @retval FALSE Missing, inconsistent or pull-only frame binding.
 */
static inline boolean valid_tp_outputs(const CanTp_FrameTableType *frames)
{
    const uint32 base = (LSDUR_TX_ROUTE_COUNT) + (LSDUR_NM_ROUTE_COUNT);
    for (uint32 index = 0u; index < frames->Count; ++index) {
        const CanTp_FrameType *frame = &frames->Items[index];
        if (frame->LSduRId >= (LSDUR_TP_TX_ROUTE_COUNT)) {
            return FALSE;
        }
        const PduIdType id = LSduR_TpTxDestinations[frame->LSduRId];
        if (id >= (CANIF_TX_PDU_COUNT)) {
            return FALSE;
        }
        const CanIf_TxPduConfigType *out = &CanIf_TxPdus[id];
        const uint32 callback = out->ConfirmationId;
        const uint32 slot = callback - base;
        if (!CanIf_IsValidTxPdu(out) || out->TriggerTransmit ||
            (out->Length != frame->Length) || (out->CanId != frame->CanId) ||
            (slot >= (LSDUR_TP_TX_ROUTE_COUNT)) ||
            (LSduR_TpTxConfirmations[slot] != index)) {
            return FALSE;
        }
#if (CANIF_META_DATA_SUPPORT) == STD_ON
        if ((out->UseCanId32 != frame->CanId32) ||
            (frame->CanId32 && ((out->CanIdMask & 0xFFFFu) != 0u))) {
            return FALSE;
        }
#else
        if (frame->CanId32) {
            return FALSE;
        }
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */
    }
    return TRUE;
}
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */

#endif /* AOSAR_TP_FRAMES_H */
