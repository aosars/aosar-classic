/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM.c
 * @brief Track controller indications independently of CAN network modes.
 */

#include "CanSM.h"
#include "CanSM_CanIf.h"
#include "CanSM_Cfg.h"

#include "Can_GeneralTypes.h"
#include "Std_Types.h"

#if CANSM_DEV_ERROR_DETECT == STD_ON
#include "Det.h"
#define CANSM_REPORT(api, error) \
    ((void)Det_ReportError(CANSM_MODULE_ID, 0u, (api), (error)))
#else
#define CANSM_REPORT(api, error) ((void)0)
#endif /* CANSM_DEV_ERROR_DETECT == STD_ON */

/** @name Service IDs for development reports
 * @{ */
#define CANSM_SID_INIT            0x00u
#define CANSM_SID_BUS_OFF         0x04u
#define CANSM_SID_CONTROLLER_MODE 0x07u
/** @} */

#define CANSM_START_SEC_CONST_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

static const uint8 CanSM_ControllerIds[] = CANSM_CONTROLLER_IDS;

#define CANSM_STOP_SEC_CONST_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

_Static_assert(sizeof(CanSM_ControllerIds) / sizeof(CanSM_ControllerIds[0]) ==
                   CANSM_CONTROLLER_COUNT,
               "Every CanSM controller needs one CanIf reference");

#define CANSM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

static boolean CanSM_Initialized;
/* Configuration order. Before the first indication each entry is UNINIT. */
static Can_ControllerStateType CanSM_ControllerModes[CANSM_CONTROLLER_COUNT];

#define CANSM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

#define CANSM_START_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */

void CanSM_Init(const CanSM_ConfigType *ConfigPtr)
{
    if (ConfigPtr != NULL_PTR) {
        CANSM_REPORT(CANSM_SID_INIT, CANSM_E_PARAM_POINTER);
        return;
    }
    if (CanSM_Initialized) {
        return;
    }
    for (uint32 i = 0u; i < CANSM_CONTROLLER_COUNT; ++i) {
        CanSM_ControllerModes[i] = CAN_CS_UNINIT;
    }
    CanSM_Initialized = TRUE;
}

static void CanSM_RecordMode(uint8 controllerId, Can_ControllerStateType mode,
                             uint8 serviceId)
{
#if CANSM_DEV_ERROR_DETECT != STD_ON
    (void)serviceId;
#endif /* CANSM_DEV_ERROR_DETECT != STD_ON */
    if (!CanSM_Initialized) {
        CANSM_REPORT(serviceId, CANSM_E_UNINIT);
        return;
    }

    /* CanIf IDs need not be dense. Only main-function processing may
     * perform network state machine effects (SWS_CanSM_00428). */
    for (uint32 i = 0u; i < CANSM_CONTROLLER_COUNT; ++i) {
        if (CanSM_ControllerIds[i] == controllerId) {
            CanSM_ControllerModes[i] = mode;
            return;
        }
    }
    CANSM_REPORT(serviceId, CANSM_E_PARAM_CONTROLLER);
}

void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode)
{
    CanSM_RecordMode(ControllerId, ControllerMode, CANSM_SID_CONTROLLER_MODE);
}

void CanSM_ControllerBusOff(uint8 ControllerId)
{
    CanSM_RecordMode(ControllerId, CAN_CS_STOPPED, CANSM_SID_BUS_OFF);
}

#define CANSM_STOP_SEC_CODE
#include "CanSM_MemMap.h" /* IWYU pragma: keep */
