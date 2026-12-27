/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_tx_stop.c
 * @brief Resolve the group test callback in the table checker only.
 */

#include "Com_Cfg.h"
#include "ComStack_Types.h"

void Com_HostTxError(CbkHandleIdType handle)
{
    /* Validation checks bindings without calling the application. */
    (void)handle;
}
