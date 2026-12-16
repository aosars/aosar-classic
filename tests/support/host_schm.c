/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_schm.c
 * @brief Check Com exclusive area pairing without locking the host task.
 */

#include "SchM_Com.h"
#include "host_schm.h"

/* Keep the first error until reset. Distinct areas can nest in either
 * order but must be released in reverse (SWS_Rte_07252). */
typedef enum
{
    RX_SIGNAL,
    TX_IPDU
} host_com_area;

static host_com_area held[2];
static size_t depth;
static size_t entry_count;
static host_schm_state pairing_state;

static void enter_area(host_com_area area)
{
    if (pairing_state == HOST_SCHM_IDLE || pairing_state == HOST_SCHM_HELD) {
        if (depth == 2u || (depth == 1u && held[0] == area)) {
            pairing_state = HOST_SCHM_REENTRY;
            return;
        }
        held[depth] = area;
        ++depth;
        ++entry_count;
        pairing_state = HOST_SCHM_HELD;
    }
}

static void exit_area(host_com_area area)
{
    if (pairing_state == HOST_SCHM_IDLE || pairing_state == HOST_SCHM_HELD) {
        if (depth == 0u || held[depth - 1u] != area) {
            pairing_state = HOST_SCHM_UNMATCHED_EXIT;
            return;
        }
        --depth;
        if (depth == 0u) {
            pairing_state = HOST_SCHM_IDLE;
        }
    }
}

void SchM_Enter_Com_RxSignal(void)
{
    enter_area(RX_SIGNAL);
}

void SchM_Exit_Com_RxSignal(void)
{
    exit_area(RX_SIGNAL);
}

void SchM_Enter_Com_TxIPdu(void)
{
    enter_area(TX_IPDU);
}

void SchM_Exit_Com_TxIPdu(void)
{
    exit_area(TX_IPDU);
}

void host_schm_reset(void)
{
    pairing_state = HOST_SCHM_IDLE;
    depth = 0u;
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
