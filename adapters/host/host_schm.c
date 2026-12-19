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
 * @file host_schm.c
 * @brief Bind Com exclusive areas for one synchronous host task.
 */

#include "SchM_Com.h"

/* All Com operations run to completion on the same thread. */
void SchM_Enter_Com_RxSignal(void)
{
}

void SchM_Exit_Com_RxSignal(void)
{
}

void SchM_Enter_Com_TxIPdu(void)
{
}

void SchM_Exit_Com_TxIPdu(void)
{
}
