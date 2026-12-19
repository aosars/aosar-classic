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
    /* MISRA C:2025 R21.8 deviation for this host stop only. SWS_Det_00026
     * requires termination. _Exit skips application exit handlers and
     * lets the stop tests distinguish status 70 from a crash. */
    _Exit(70);
}
