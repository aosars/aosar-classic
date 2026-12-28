/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_binding.c
 * @brief Link the native LIGHT ECU from an external C99 application.
 */

#include "ComM.h"
#include "ComM_BswM.h"
#include <ComM_Cfg.h>
#include "BswM_CanSM.h"
#include "Can.h"
#include "CanIf.h"
#include "CanSM.h"
#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"
#include "SchM_CanSM.h"
#include "SchM_ComM.h"
#include "Std_Types.h"

#define NETWORK ComMConf_ComMChannel_Powertrain
#define USER_A  ComMConf_ComMUser_Diagnostics
#define USER_B  ComMConf_ComMUser_Telemetry

void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState)
{
    (void)Network;
    (void)CurrentState;
}

static boolean advance(ComM_ModeType expected)
{
    Aosar_ComMMainFunction(NETWORK);
    CanSM_MainFunction();
    ComM_ModeType current;
    return (ComM_GetCurrentComMode(USER_B, &current) == E_OK) &&
           (current == expected);
}

int main(void)
{
    Can_Init(NULL_PTR);
    CanIf_Init(NULL_PTR);
    ComM_Init(NULL_PTR);
    CanSM_Init(NULL_PTR);
    CanSM_MainFunction();
    ComM_CommunicationAllowed(NETWORK, TRUE);
    if ((ComM_RequestComMode(USER_A, COMM_FULL_COMMUNICATION) != E_OK) ||
        !advance(COMM_FULL_COMMUNICATION) ||
        (ComM_RequestComMode(USER_B, COMM_FULL_COMMUNICATION) != E_OK) ||
        (ComM_RequestComMode(USER_A, COMM_NO_COMMUNICATION) != E_OK)) {
        return 1;
    }
    for (unsigned i = 0u; i < 6u; ++i) {
        if (!advance(COMM_FULL_COMMUNICATION)) {
            return 2;
        }
    }
    if ((ComM_RequestComMode(USER_B, COMM_NO_COMMUNICATION) != E_OK) ||
        !advance(COMM_FULL_COMMUNICATION) ||
        !advance(COMM_FULL_COMMUNICATION) || !advance(COMM_NO_COMMUNICATION)) {
        return 3;
    }
    ComM_DeInit();
    ComM_Init(NULL_PTR);
    if ((ComM_RequestComMode(USER_B, COMM_FULL_COMMUNICATION) != E_OK) ||
        !advance(COMM_NO_COMMUNICATION)) {
        return 4;
    }
    return 0;
}
