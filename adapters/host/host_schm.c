/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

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
