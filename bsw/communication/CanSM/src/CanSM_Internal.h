/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Internal.h
 * @brief Share the serial network context with the scheduled state machine.
 */

#ifndef CANSM_INTERNAL_H
#define CANSM_INTERNAL_H

#include "CanSM_Cfg.h"
#include "Can_GeneralTypes.h"
#include "Rte_ComM_Type.h"
#include "Std_Types.h"

/** @brief Controller steps within the host network transitions. */
typedef enum
{
    CANSM_UNINITIALIZED,
    CANSM_INITIALIZING,
    CANSM_STOPPING,
    CANSM_SLEEPING,
    CANSM_NO_COM,
    CANSM_WAKING,
    CANSM_STARTING,
    CANSM_FULL_COM,
    CANSM_SILENT_COM
} CanSM_PhaseType;

/** @brief Controller observation and per-step request counters. */
typedef struct
{
    Can_ControllerStateType Mode; /**< Last indicated controller mode. */
    uint16 WaitTicks;             /**< Time left before the next attempt. */
    uint16 Attempts; /**< Saturates after one runtime report per step. */
} CanSM_ControllerType;

/** @brief One physical CAN network owned by the serial CanSM task. */
typedef struct
{
    CanSM_PhaseType Phase;   /**< Active state machine step. */
    ComM_ModeType Current;   /**< Communication mode exposed to ComM. */
    ComM_ModeType Requested; /**< Latest mode requested by ComM. */
    boolean Ready;  /**< Set only on completion of the first shutdown. */
    boolean BusOff; /**< A mode retry must not restart a faulted controller. */
    CanSM_ControllerType Controllers
        [CANSM_CONTROLLER_COUNT]; /**< First controller in this network. */
} CanSM_NetworkType;

extern CanSM_NetworkType CanSM_Network;
extern const uint8 CanSM_ControllerIds[];

#endif /* CANSM_INTERNAL_H */
