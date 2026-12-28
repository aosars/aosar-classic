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
 * @file CanIf_Internal.h
 * @brief Share the serial controller state between CanIf services.
 */

#ifndef CANIF_INTERNAL_H
#define CANIF_INTERNAL_H

#include "CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_Config.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/* MISRA C:2025 D4.9 deviation for the DET-on void report. Keep one
 * call form: DET off must return from the caller without evaluating
 * diagnostics. Use side-effect-free arguments on both paths. */
#if (CANIF_DEV_ERROR_DETECT) == STD_ON
#include "Det.h" /* IWYU pragma: export */
_Static_assert((CANIF_DEV_ERROR_DETECT) == STD_ON,
               "Invalid CANIF_DEV_ERROR_DETECT");
#define CANIF_STOP_OR_RETURN_VOID(api, error) \
    ((void)Det_ReportError(CANIF_MODULE_ID, 0u, (api), (error)))
#define CANIF_STOP_OR_RETURN(api, error, value) \
    return Det_ReportError(CANIF_MODULE_ID, 0u, (api), (error))
#elif (CANIF_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((CANIF_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid CANIF_DEV_ERROR_DETECT");
#define CANIF_STOP_OR_RETURN_VOID(api, error)   return
#define CANIF_STOP_OR_RETURN(api, error, value) return (value)
#else
#error "Invalid CANIF_DEV_ERROR_DETECT"
#endif /* (CANIF_DEV_ERROR_DETECT) == STD_ON */

/** @brief Upper confirmation callback bound to an accepted write. */
typedef void (*CanIf_TxNotifyType)(PduIdType id, Std_ReturnType result);

/** @brief Mode and confirmation history of one controller. */
typedef struct
{
    Can_ControllerStateType ControllerMode; /**< Last controller state. */
    CanIf_PduModeType PduMode; /**< Current Rx and Tx permissions. */
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
    CanIf_NotifStatusType TxConfirmation; /**< Success latched for polling. */
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */
} CanIf_ControllerType;

/** @brief The serial task owns one pending entry per global Tx PDU. */
typedef struct
{
    boolean Initialized; /**< All channels passed initialization. */
    CanIf_ControllerType Controllers[CANIF_CONTROLLER_COUNT]; /**< By slot. */
#if (CANIF_TX_PDU_COUNT) > 0u
    /* A callback exists only for an accepted request. Receive-only users
     * can link the channel without a transmit callback implementation. */
    CanIf_TxNotifyType Pending[CANIF_TX_PDU_COUNT]; /**< Per-PDU callbacks. */
#endif /* (CANIF_TX_PDU_COUNT) > 0u */
} CanIf_ChannelType;

extern CanIf_ChannelType CanIf_Channel;

/**
 * @brief Access controller state after ID or ownership validation.
 * @param[in] id Valid controller ID.
 * @return State owned by CanIf until the next reset.
 */
static inline CanIf_ControllerType *CanIf_Controller(uint8 id)
{
    return &CanIf_Channel.Controllers[CanIf_ControllerIndex(id)];
}

/** @brief Both real and simulated transmission allow upper confirmations. */
static inline boolean CanIf_TxEnabled(CanIf_PduModeType mode)
{
#if (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
    return (mode == CANIF_ONLINE) || (mode == CANIF_TX_OFFLINE_ACTIVE);
#else
    return mode == CANIF_ONLINE;
#endif /* (CANIF_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
}

#if (CANIF_TX_PDU_COUNT) > 0u
/**
 * @brief Release an accepted request before notifying the upper layer.
 * @param[in] id Valid local transmit handle.
 * @param[in] result E_OK on completion or E_NOT_OK on controller stop.
 */
void CanIf_FinishTx(PduIdType id, Std_ReturnType result);
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#endif /* CANIF_INTERNAL_H */
