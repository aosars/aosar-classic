/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_schm.c
 * @brief Check Com exclusive area pairing without locking the host task.
 */

#include "SchM_Com.h"
#include "host_schm.h"

/* The serial task owns the counter and state between fixture resets.
 * An invalid transition freezes the first error for inspection. */
static host_schm_state pairing_state;
static size_t entry_count;

void SchM_Enter_Com_RxSignal(void)
{
    if (pairing_state == HOST_SCHM_IDLE) {
        pairing_state = HOST_SCHM_HELD;
        ++entry_count;
    } else if (pairing_state == HOST_SCHM_HELD) {
        pairing_state = HOST_SCHM_REENTRY;
    }
}

void SchM_Exit_Com_RxSignal(void)
{
    if (pairing_state == HOST_SCHM_HELD) {
        pairing_state = HOST_SCHM_IDLE;
    } else if (pairing_state == HOST_SCHM_IDLE) {
        pairing_state = HOST_SCHM_UNMATCHED_EXIT;
    }
}

void host_schm_reset(void)
{
    pairing_state = HOST_SCHM_IDLE;
    entry_count = 0u;
}

host_schm_state host_schm_status(void)
{
    return pairing_state;
}

size_t host_schm_entry_count(void)
{
    return entry_count;
}
