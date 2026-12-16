/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_TxConfig.h
 * @brief Describe direct transmission and deadline monitoring.
 */

#ifndef COM_TX_CONFIG_H
#define COM_TX_CONFIG_H

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Maximum transmit I-PDU size in bytes for the host subset. */
#define COM_MAX_TX_IPDU_LENGTH 64u

/**
 * @brief Signal update policy for DIRECT mode.
 * @see SWS_Com_00625
 */
typedef enum
{
    COM_PENDING,  /**< Update the field only. */
    COM_TRIGGERED /**< Also request transmission on the next tick. */
} Com_TransferPropertyType;

/** @brief Signal packing and trigger policy. */
typedef struct
{
    Com_SignalConfigType Layout;               /**< Field and initial value. */
    Com_TransferPropertyType TransferProperty; /**< Effect of each update. */
} Com_TxSignalConfigType;

/** @brief One direct I-PDU with precomputed deadlines in scheduler ticks. */
typedef struct
{
    Com_IPduConfigType Layout; /**< Range in Com_TxSignalRefs. */
    PduIdType PduRId;          /**< PduR transmit source handle. */
    uint32 FirstTimeoutTicks;  /**< Initial interval after startup. */
    uint32 TimeoutTicks;       /**< Subsequent interval. @see SWS_Com_00879 */
} Com_TxIPduConfigType;

/** @brief Indexed by the Com transmit confirmation handle. */
extern const Com_TxIPduConfigType Com_TxIPdus[];

/** @brief Application signal handles grouped by transmit I-PDU. */
extern const Com_SignalIdType Com_TxSignalRefs[];

/** @brief Indexed by signal handle minus COM_RX_SIGNAL_COUNT. */
extern const Com_TxSignalConfigType Com_TxSignalConfigs[];

#ifdef COM_TX_IPDU_COUNT
/**
 * @brief Validate the layout and transfer properties of a direct I-PDU.
 * @param[in] layout Non-null list of transmit signal references.
 * @param[in,out] assigned Zeroed once per ECU, one flag per transmit signal.
 * @retval TRUE Valid layout and transfer properties. Signals are assigned.
 * @retval FALSE Invalid input. Discard the assignment flags.
 */
static inline boolean Com_ValidateTxIPdu(const Com_IPduConfigType *layout,
                                         boolean *assigned)
{
    uint8 occupied[COM_MAX_TX_IPDU_LENGTH] = { 0u };
    boolean triggered = FALSE;

    if (layout->Length == 0u || layout->Length > COM_MAX_TX_IPDU_LENGTH ||
        layout->FirstRef >= COM_TX_SIGNAL_COUNT ||
        layout->SignalCount > COM_TX_SIGNAL_COUNT - layout->FirstRef) {
        return FALSE;
    }

    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 id = Com_TxSignalRefs[layout->FirstRef + i];

        if (id < COM_RX_SIGNAL_COUNT) {
            return FALSE;
        }
        const uint32 index = id - COM_RX_SIGNAL_COUNT;
        if (index >= COM_TX_SIGNAL_COUNT || assigned[index]) {
            return FALSE;
        }

        const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
        if (!Com_ReserveSignal(&signal->Layout, layout->Length, occupied)) {
            return FALSE;
        }
        if (signal->TransferProperty == COM_TRIGGERED) {
            triggered = TRUE;
        } else if (signal->TransferProperty != COM_PENDING) {
            return FALSE;
        }
        assigned[index] = TRUE;
    }
    /* No periodic or explicit I-PDU trigger exists in this host profile. */
    return triggered;
}
#endif /* defined(COM_TX_IPDU_COUNT) */

#endif /* COM_TX_CONFIG_H */
