/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_det_stop.c
 * @brief Terminate the host process after a Det development report.
 */

#include "Det_Platform.h"

#include <stdlib.h>

_Noreturn void Aosar_DetStop(void)
{
    /* MISRA C:2025 R21.8 deviation, host only. SWS_Det_00026 requires a
     * stop without resuming application code. _Exit skips exit handlers
     * and preserves the status checked by the host stop tests. */
    _Exit(70);
}
