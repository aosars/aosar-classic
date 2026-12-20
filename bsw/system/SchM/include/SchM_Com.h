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
 * @file SchM_Com.h
 * @brief Declare Com exclusive areas and the host schedules.
 */

#ifndef SCHM_COM_H
#define SCHM_COM_H

#include "Com_Cfg.h"
#include "SchM_Com_Type.h" /* IWYU pragma: export */

#ifdef __cplusplus
extern "C" {
#endif /* defined(__cplusplus) */

/**
 * @brief Begin a read or write of the Com receive signal store.
 *
 * @pre The caller does not hold this area.
 * @note Pair each entry with SchM_Exit_Com_RxSignal() in the same context.
 *       The serial host binding provides no lock.
 * @see SWS_Rte_07250, SWS_Rte_CONSTR_09047
 */
void SchM_Enter_Com_RxSignal(void);

/**
 * @brief End access to the Com receive signal store.
 *
 * @pre The caller holds this area.
 * @note Exit before diagnostics, callbacks or blocking operations.
 *       The test binding records unmatched exits.
 * @see SWS_Rte_07253
 */
void SchM_Exit_Com_RxSignal(void);

/**
 * @brief Protect transmit images, trigger flags and deadlines.
 * @pre The caller does not hold this area.
 * @note Pair with SchM_Exit_Com_TxIPdu() in the same context.
 * @see SWS_Rte_07250
 */
void SchM_Enter_Com_TxIPdu(void);

/**
 * @brief Release the transmit area before callbacks, PduR or Det.
 * @pre The caller holds this area.
 * @see SWS_Rte_07253
 */
void SchM_Exit_Com_TxIPdu(void);

/**
 * @brief Publish deferred signals, then advance receive deadlines.
 * @note Non-reentrant. Call once per receive tick. Returns silently while
 *       Com is uninitialized. Callbacks and Dem run outside RxSignal.
 * @see SWS_Com_00398, SWS_Com_00664
 */
void Com_MainFunctionRx_Host(void);

#if (COM_TX_IPDU_COUNT) > 0u
/**
 * @brief Advance Tx timers, notify timeouts and submit due I-PDUs.
 *
 * @note Non-reentrant and non-blocking. Call only from the scheduler task,
 *       once per Tx tick. Returns silently before Com initialization.
 *       With Retry enabled, synchronous rejection by PduR schedules a retry
 *       for the next tick. A failed confirmation does not.
 *       Select temporary overrides before timeout notifications. After
 *       notifications, each attempt samples the current payload, length
 *       and persistent ID together before its own dispatch hook.
 * @see SWS_Com_00399, SWS_Com_00478, SWS_Com_00773, SWS_Com_00774
 * @see SWS_Com_00832, SWS_Com_00887, SWS_Com_00719
 */
void Com_MainFunctionTx_Host(void);
#endif /* (COM_TX_IPDU_COUNT) > 0u */

#ifdef __cplusplus
}
#endif /* defined(__cplusplus) */

#endif /* SCHM_COM_H */
