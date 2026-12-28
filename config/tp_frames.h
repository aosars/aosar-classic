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
#if ((CANIF_CONTROLLER_COUNT) > 1) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
/**
 * @brief Resolve an output after valid_tp_outputs has checked its bindings.
 * @param[in] frame Non-null Tx frame with a valid LSduR slot.
 * @return Controller ID selected by the CanIf destination.
 */
static inline uint8 tp_output_controller(const CanTp_FrameType *frame)
{
    const PduIdType id = LSduR_TpTxDestinations[frame->LSduRId];
    return CanIf_HohController(CanIf_TxPdus[id].Hth);
}

/**
 * @brief Match data and reverse FC to the same physical controller.
 * @param[in] cfg Non-null validated bindings with checked Tx destinations.
 * @param[in] index Local Rx frame index, valid for the complete call.
 * @param[in] owner Controller of the incoming frame.
 * @retval TRUE Every configured reverse frame has the same owner.
 * @retval FALSE A paired output uses another controller.
 */
static inline boolean valid_tp_controller(const CanTp_ConfigType *cfg,
                                          uint32 index, uint8 owner)
{
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if ((link->DataFrame == index) && (link->FcSlot != 0u)) {
            if (tp_output_controller(&cfg->TxFrames.Items[link->FcSlot - 1u]) !=
                owner) {
                return FALSE;
            }
        }
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Tx.Items[i].Link;
        if (link->FcSlot == (index + 1u)) {
            if (tp_output_controller(&cfg->TxFrames.Items[link->DataFrame]) !=
                owner) {
                return FALSE;
            }
        }
    }
    return TRUE;
}
#endif /* Multiple controllers and TP outputs */

#if (CANIF_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Check data and reverse FC reachability after CanIf selection.
 * @param[in] cfg Non-null validated ECU tables borrowed until return.
 * @param[in] index Local Rx frame handle within the table.
 * @param[in] filters Non-null CanIf_RxPduCount rows borrowed for this call.
 * @param[in] filter Dynamic mask row within filters, borrowed until return.
 * @retval TRUE Each required pair resolves to this route.
 * @retval FALSE A peer is excluded or another filter takes its frames.
 * @see SWS_CANIF_00847, SWS_CANIF_00852
 */
static inline boolean valid_tp_peers(const CanTp_ConfigType *cfg, uint32 index,
                                     const CanIf_RxPduConfigType *filters,
                                     const CanIf_RxPduConfigType *filter)
{
    const Can_IdType base = filter->CanId & 0xFFFF0000u;
    boolean bound = FALSE;
    boolean generic = FALSE;
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if (link->DataFrame == index) {
            const Can_IdType id = base | CanTp_ConfiguredPair(link);
            if (CanIf_FindRxPdu(filters, filter->Hrh, id) != filter) {
                return FALSE;
            }
            bound = TRUE;
            generic = generic || link->Generic;
        }
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Tx.Items[i].Link;
        if (link->FcSlot == (index + 1u)) {
            const Can_IdType id =
                base | CanTp_ReversePair(CanTp_ConfiguredPair(link));
            if (CanIf_FindRxPdu(filters, filter->Hrh, id) != filter) {
                return FALSE;
            }
            bound = TRUE;
            generic = generic || link->Generic;
        }
    }
    /* A spare handle has no fixed pair to justify a narrower mask. */
    if ((!bound || generic) && ((filter->MaskOrUpper & 0xFFFFu) != 0u)) {
        return FALSE;
    }
    if (generic) {
        /* All 65536 pairs are possible. Priority is constant per filter.
         * For an intersecting exact ID or mask, its low bits give a match.
         * A range starts in this block or includes the block's first ID. */
        for (uint32 i = 0u; i < CanIf_RxPduCount; ++i) {
            const CanIf_RxPduConfigType *other = &filters[i];
            const Can_IdType id =
                ((other->Match == CANIF_RX_RANGE) && (other->CanId < base))
                    ? base
                    : (base | (other->CanId & 0xFFFFu));
            if (CanIf_FindRxPdu(filters, filter->Hrh, id) != filter) {
                return FALSE;
            }
        }
    }
    return TRUE;
}
#endif /* (CANIF_META_DATA_SUPPORT) == STD_ON */

/**
 * @brief Match an input filter to its CanTp frame and address mask.
 * @param[in] cfg Non-null validated ECU tables borrowed until return.
 * @param[in] slot Local TP slot below LSDUR_TP_RX_ROUTE_COUNT.
 * @param[in] filters Non-null CanIf_RxPduCount rows borrowed until return.
 * @param[in] rxId CanIf index below CanIf_RxPduCount.
 * @pre The ECU frame table and LSduR suffix have equal counts.
 * @retval TRUE The route preserves IDE, FDF and the configured ID fields.
 * @retval FALSE Wrong destination, minimum length or addressing.
 */
static inline boolean valid_tp_input(const CanTp_ConfigType *cfg, uint32 slot,
                                     const CanIf_RxPduConfigType *filters,
                                     uint32 rxId)
{
    const CanIf_RxPduConfigType *filter = &filters[rxId];
    const PduIdType index = LSduR_TpRxDestinations[slot];
    if (index >= cfg->RxFrames.Count) {
        return FALSE;
    }
    const CanTp_FrameType *frame = &cfg->RxFrames.Items[index];
    if ((frame->LSduRId != slot) || (filter->MinLength != 1u)) {
        return FALSE;
    }
#if ((CANIF_CONTROLLER_COUNT) > 1) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
    if (!valid_tp_controller(cfg, index, CanIf_HohController(filter->Hrh))) {
        return FALSE;
    }
#endif /* Multiple controllers and TP outputs */
#if (CANIF_META_DATA_SUPPORT) == STD_ON
    if (filter->UseCanId32 != frame->CanId32) {
        return FALSE;
    }
    if (frame->CanId32) {
        const Can_IdType mask = AOSAR_CAN_EXTENDED_FLAG | AOSAR_CAN_FD_FLAG |
                                (AOSAR_CAN_EXTENDED_ID_MAX & 0xFFFF0000u);
        return (filter->Match == CANIF_RX_MASK) &&
               ((filter->MaskOrUpper & mask) == mask) &&
               ((filter->CanId & mask) == (frame->CanId & mask)) &&
               valid_tp_peers(cfg, index, filters, filter);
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
    const uint32 slots = LSDUR_TP_TX_ROUTE_COUNT;
    for (uint32 index = 0u; index < frames->Count; ++index) {
        const CanTp_FrameType *frame = &frames->Items[index];
        if (frame->LSduRId >= slots) {
            return FALSE;
        }
        const PduIdType id = LSduR_TpTxDestinations[frame->LSduRId];
        if (!CanIf_IsValidTxId(id)) {
            return FALSE;
        }
        const CanIf_TxPduConfigType *out = &CanIf_TxPdus[id];
        const uint32 callback = out->ConfirmationId;
        if (callback < base) {
            return FALSE;
        }
        const uint32 slot = callback - base;
        if (!CanIf_IsValidTxPdu(out) || out->TriggerTransmit ||
            (out->Length != frame->Length) || (out->CanId != frame->CanId) ||
            (slot >= slots) || (LSduR_TpTxConfirmations[slot] != index)) {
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
