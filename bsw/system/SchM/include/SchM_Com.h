/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file SchM_Com.h
 * @brief Declare Com exclusive areas and the host transmit schedule.
 */

#ifndef SCHM_COM_H
#define SCHM_COM_H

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
 * @brief Protect packed transmit bytes and their trigger flags.
 * @pre The caller does not hold this area.
 * @note Pair with SchM_Exit_Com_TxIPdu() in the same context.
 * @see SWS_Rte_07250
 */
void SchM_Enter_Com_TxIPdu(void);

/**
 * @brief Release the transmit area before calling PduR or Det.
 * @pre The caller holds this area.
 * @see SWS_Rte_07253
 */
void SchM_Exit_Com_TxIPdu(void);

/**
 * @brief Submit each triggered DIRECT I-PDU once for the Host instance.
 *
 * @note Non-reentrant. The scheduler calls this once per transmit tick.
 *       Return silently before Com initialization. A rejected request
 *       is not retried. A new trigger requests a new transmission.
 * @see SWS_Com_00399
 */
void Com_MainFunctionTx_Host(void);

#endif /* SCHM_COM_H */
