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
