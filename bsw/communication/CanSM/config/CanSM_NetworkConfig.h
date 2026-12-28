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
 * @file CanSM_NetworkConfig.h
 * @brief Bind controller groups and bus-off policy to ComM channels.
 */

#ifndef CANSM_NETWORKCONFIG_H
#define CANSM_NETWORKCONFIG_H

#include "CanSM_Cfg.h"
#include "CanIf_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/* Check the lower bounds against signed zero so a negative period cannot
 * become a large unsigned divisor. The startup configuration must remain
 * an integer constant expression for the compile-time assertion. */
#define CANSM_TIMING_MINIMA_MET(periodMs, retryMs, retryCount) \
    (((periodMs) > 0) && ((retryMs) >= 0) && ((retryCount) >= 0))

/** @brief A CanIf transceiver reference and its CanTrcvPnEnabled setting. */
typedef struct
{
    uint8 Id;          /**< CanIf transceiver handle. */
    boolean PnEnabled; /**< Use partial network wakeup checks. */
} CanSM_TransceiverConfigType;

/** @brief Networks consume consecutive groups in CanSM_ControllerIds. */
typedef struct
{
    NetworkHandleType Handle; /**< Network handle shared with ComM. */
    uint16 ControllerCount;   /**< Entries in CanSM_ControllerIds. */
    const CanSM_TransceiverConfigType *Transceiver; /**< NULL_PTR if absent. */
    uint8 BorCounterL1ToL2;           /**< Retry count selecting L2. */
    uint16 BorTimeL1Ms;               /**< L1 Tx holdoff in ms. */
    uint16 BorTimeL2Ms;               /**< L2 Tx holdoff in ms. */
    uint16 BorTimeTxEnsuredMs;        /**< Timed recovery check in ms. */
    boolean BorTxConfirmationPolling; /**< Check Tx success by polling. */
    uint16 BusOffEvent;               /**< Zero omits the optional Dem event. */
} CanSM_NetworkConfigType;

/* In the unlinked row check, let existing ECU definitions with [] infer
 * their size. A prior bound would make their sizeof assertions tautologies. */
#ifndef AOSAR_COUNT_ROWS
extern const CanSM_NetworkConfigType CanSM_NetworkConfigs[CANSM_NETWORK_COUNT];
extern const uint8 CanSM_ControllerIds[CANSM_CONTROLLER_COUNT];

#ifndef CANSM_SINGLE_NETWORK
#define CANSM_SINGLE_NETWORK STD_OFF
#endif /* !defined(CANSM_SINGLE_NETWORK) */
#if (CANSM_SINGLE_NETWORK) == STD_ON
_Static_assert((CANSM_SINGLE_NETWORK) == STD_ON,
               "Invalid CANSM_SINGLE_NETWORK");
_Static_assert((CANSM_NETWORK_COUNT) == 1u, "Expected one network");
#elif (CANSM_SINGLE_NETWORK) == STD_OFF
_Static_assert((CANSM_SINGLE_NETWORK) == STD_OFF,
               "Invalid CANSM_SINGLE_NETWORK");
#else
#error "Invalid CANSM_SINGLE_NETWORK"
#endif /* (CANSM_SINGLE_NETWORK) == STD_ON */

#ifndef CANSM_SINGLE_CONTROLLER
#define CANSM_SINGLE_CONTROLLER STD_OFF
#endif /* !defined(CANSM_SINGLE_CONTROLLER) */
#if (CANSM_SINGLE_CONTROLLER) == STD_ON
_Static_assert((CANSM_SINGLE_CONTROLLER) == STD_ON,
               "Invalid CANSM_SINGLE_CONTROLLER");
_Static_assert((CANSM_CONTROLLER_COUNT) == 1u, "Expected one controller");
#elif (CANSM_SINGLE_CONTROLLER) == STD_OFF
_Static_assert((CANSM_SINGLE_CONTROLLER) == STD_OFF,
               "Invalid CANSM_SINGLE_CONTROLLER");
#else
#error "Invalid CANSM_SINGLE_CONTROLLER"
#endif /* (CANSM_SINGLE_CONTROLLER) == STD_ON */

_Static_assert(((CANSM_NETWORK_COUNT) > 0u) &&
                   ((CANSM_NETWORK_COUNT) <= (CANSM_CONTROLLER_COUNT)) &&
                   ((CANSM_CONTROLLER_COUNT) <= 256u),
               "Invalid controller partition");

#ifdef CANSM_TX_DRAIN
_Static_assert((CANSM_CONTROLLER_COUNT) == 1u,
               "Use a controller-specific drain for multiple controllers");
#ifdef CANSM_CONTROLLER_TX_DRAIN
#error "Select just one CanSM drain binding"
#endif /* defined(CANSM_CONTROLLER_TX_DRAIN) */
#endif /* defined(CANSM_TX_DRAIN) */

/**
 * @brief Check controller slices, network IDs and enabled services.
 * @retval TRUE Each nonempty slice owns distinct entries in the ID table.
 * @retval FALSE Invalid count, duplicate binding or unsupported option.
 * @note Counts may depend on enum constants. Omit a duplicate check only
 *       for an explicit singleton whose count is confirmed by C.
 */
static inline boolean CanSM_ValidConfig(void)
{
    uint32 count = 0u;
    for (uint32 i = 0u; i < (CANSM_NETWORK_COUNT); ++i) {
        const CanSM_NetworkConfigType *cfg = &CanSM_NetworkConfigs[i];
        boolean invalid = cfg->ControllerCount == 0u;
#if (CANSM_TRCV_SUPPORT) == STD_OFF
        invalid = invalid || (cfg->Transceiver != NULL_PTR);
#endif /* (CANSM_TRCV_SUPPORT) == STD_OFF */
#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF
        invalid = invalid || cfg->BorTxConfirmationPolling;
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_OFF */
        if (invalid) {
            return FALSE;
        }
        count += cfg->ControllerCount;
#if (CANSM_SINGLE_NETWORK) == STD_OFF
        for (uint32 j = 0u; j < i; ++j) {
            const CanSM_NetworkConfigType *other = &CanSM_NetworkConfigs[j];
            boolean duplicate = cfg->Handle == other->Handle;
#if (CANSM_TRCV_SUPPORT) == STD_ON
            duplicate =
                duplicate || ((cfg->Transceiver != NULL_PTR) &&
                              (other->Transceiver != NULL_PTR) &&
                              (cfg->Transceiver->Id == other->Transceiver->Id));
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */
            if (duplicate) {
                return FALSE;
            }
        }
#endif /* (CANSM_SINGLE_NETWORK) == STD_OFF */
    }
#if (CANSM_SINGLE_CONTROLLER) == STD_OFF
    for (uint32 i = 1u; i < (CANSM_CONTROLLER_COUNT); ++i) {
        for (uint32 j = 0u; j < i; ++j) {
            if (CanSM_ControllerIds[i] == CanSM_ControllerIds[j]) {
                return FALSE;
            }
        }
    }
#endif /* (CANSM_SINGLE_CONTROLLER) == STD_OFF */
    return count == (CANSM_CONTROLLER_COUNT);
}
#endif /* !defined(AOSAR_COUNT_ROWS) */

#endif /* CANSM_NETWORKCONFIG_H */
