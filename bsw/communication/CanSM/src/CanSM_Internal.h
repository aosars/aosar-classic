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
 * @file CanSM_Internal.h
 * @brief Share the serial network context with the scheduled state machine.
 */

#ifndef CANSM_INTERNAL_H
#define CANSM_INTERNAL_H

#include "CanSM_Cfg.h"
#include "CanSM_NetworkConfig.h"
#include "Can_GeneralTypes.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

/* MISRA C:2025 D4.9 deviation for the DET-on void report. Keep one
 * call form: DET off must return from the caller without evaluating
 * diagnostics. Use side-effect-free arguments on both paths. */
#if (CANSM_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"
_Static_assert((CANSM_DEV_ERROR_DETECT) == STD_ON,
               "Invalid CANSM_DEV_ERROR_DETECT");
#define CANSM_STOP_OR_RETURN_VOID(api, error) \
    ((void)Det_ReportError(CANSM_MODULE_ID, 0u, (api), (error)))
#define CANSM_STOP_OR_RETURN(api, error, value) \
    return Det_ReportError(CANSM_MODULE_ID, 0u, (api), (error))
#elif (CANSM_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((CANSM_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid CANSM_DEV_ERROR_DETECT");
#define CANSM_STOP_OR_RETURN_VOID(api, error)   return
#define CANSM_STOP_OR_RETURN(api, error, value) return (value)
#else
#error "Invalid CANSM_DEV_ERROR_DETECT"
#endif /* (CANSM_DEV_ERROR_DETECT) == STD_ON */

/** @brief Controller steps within the host network transitions. */
typedef enum
{
    CANSM_UNINITIALIZED,
    CANSM_INITIALIZING,
    CANSM_CLEAR_WUF,
    CANSM_STOPPING,
    CANSM_DOWN_NORMAL,
    CANSM_DOWN_STANDBY,
    CANSM_SLEEPING,
    CANSM_CHECK_SLEEP,
    CANSM_CHECK_TIMEOUT,
    CANSM_NO_COM,
    CANSM_UP_NORMAL,
    CANSM_WAKING,
    CANSM_STARTING,
    CANSM_BUS_OFF_CHECK,
    CANSM_NO_BUS_OFF,
    CANSM_BAUD_STOPPING,
    CANSM_BAUD_STARTING,
    CANSM_TIMEOUT_STOPPING,
    CANSM_TIMEOUT_STARTING,
    CANSM_BOR_STOPPING,
    CANSM_BOR_RESTARTING,
    CANSM_TX_OFF,
    CANSM_SILENT_BOR,
    CANSM_ENTERING_SILENT,
    CANSM_SILENT_COM
} CanSM_PhaseType;

/** @brief EcuM triggers share the controller steps used by PRE_FULLCOM. */
typedef enum
{
    CANSM_WAKE_IDLE,
    CANSM_WAKE_START,
    CANSM_WAKE_VALIDATING,
    CANSM_WAKE_WAIT,
    CANSM_WAKE_STOP
} CanSM_WakeupType;

/** @brief Wait for an indication without polling an accepted request. */
typedef struct
{
    uint16 WaitTicks; /**< Ticks before the next attempt. */
    uint16 Attempts;  /**< Saturates after one runtime report per step. */
    boolean Accepted; /**< Last request accepted by CanIf. */
} CanSM_RequestType;

/** @brief Controller observation and per-step request counters. */
typedef struct
{
    uint8 Id;                     /**< CanIf controller handle. */
    Can_ControllerStateType Mode; /**< Last indicated controller mode. */
    CanSM_RequestType Request;    /**< Retry state for this controller. */
    boolean TxBlockPending; /**< Retry a rejected Tx block until stopped. */
#if (CANSM_TRCV_SUPPORT) == STD_ON
    uint16 SleepAttempts; /**< Missing sleep indications across PN cycles. */
#endif                    /* (CANSM_TRCV_SUPPORT) == STD_ON */
} CanSM_ControllerType;

/** @brief Network state with an exclusive slice of the controller array. */
typedef struct
{
    const CanSM_NetworkConfigType *Config; /**< Borrowed network table entry. */
    CanSM_ControllerType *Controllers; /**< First controller in this network. */
    CanSM_PhaseType Phase;             /**< Active state machine step. */
    CanSM_WakeupType Wake;             /**< Wakeup validation progress. */
    ComM_ModeType Current;   /**< Communication mode exposed to ComM. */
    ComM_ModeType Requested; /**< Latest mode requested by ComM. */
#if (CANSM_SET_BAUDRATE_API) == STD_ON
    boolean BaudPending;    /**< A new profile awaits processing. */
    boolean BaudUnresolved; /**< All controllers must agree before restart. */
    uint16 BaudRetryTicks;  /**< Ticks before retrying a profile. */
    uint16 BaudRequest;     /**< Latest request awaiting stable Full. */
    uint16 BaudTarget; /**< Retained across asynchronous stop indications. */
#endif                 /* (CANSM_SET_BAUDRATE_API) == STD_ON */
    boolean TxTimeout; /**< Latched only in NO_BUS_OFF. */
#if (CANSM_TRCV_SUPPORT) == STD_ON
    CanSM_RequestType TrcvRequest;  /**< Transceiver retry state. */
    boolean TrcvIndicated;          /**< Expected indication received. */
#endif                              /* (CANSM_TRCV_SUPPORT) == STD_ON */
    boolean NoComIndicationPending; /**< Explicit No request. */
    boolean Ready;        /**< Set only on completion of the first shutdown. */
    boolean BusOff;       /**< Latched by CanIf until the next main function. */
    uint8 Retries;        /**< Consecutive Full recoveries, saturated at L2. */
    uint16 RecoveryTicks; /**< Tx holdoff survives Silent and shutdown. */
    uint16 CheckTicks;    /**< Remaining transmission check time. */
} CanSM_NetworkType;

/** @brief Stop and sleep close Tx even if a prior PDU request failed. */
static inline void CanSM_UpdateMode(CanSM_ControllerType *controller,
                                    Can_ControllerStateType mode)
{
    controller->Mode = mode;
    if ((mode == CAN_CS_STOPPED) || (mode == CAN_CS_SLEEP)) {
        controller->TxBlockPending = FALSE;
    }
}

/** @brief All PRE_NOCOM steps accept an EcuM wakeup trigger. */
static inline boolean CanSM_ShuttingDown(CanSM_PhaseType phase)
{
    return (phase >= CANSM_CLEAR_WUF) && (phase <= CANSM_CHECK_TIMEOUT);
}

#if (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON
/** @brief Serial ECU-wide request, reset to active by CanSM_Init. */
extern boolean CanSM_EcuPassive;
#endif /* (CANSM_TX_OFFLINE_ACTIVE_SUPPORT) == STD_ON */
/* The serial host task owns the network and controller state. Init
 * binds the zeroed state to the tables. DeInit clears the networks. */
extern CanSM_NetworkType CanSM_Networks[CANSM_NETWORK_COUNT];

#endif /* CANSM_INTERNAL_H */
