/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_schm.h
 * @brief Inspect Com exclusive area pairing in the serial host fixture.
 */

#ifndef AOSAR_TEST_HOST_SCHM_H
#define AOSAR_TEST_HOST_SCHM_H

#include <stddef.h>

/** @brief Pairing state. The first error persists until host_schm_reset(). */
typedef enum
{
    HOST_SCHM_IDLE,          /**< No outstanding entry. */
    HOST_SCHM_HELD,          /**< One entry awaits its matching exit. */
    HOST_SCHM_REENTRY,       /**< The same area was entered twice. */
    HOST_SCHM_UNMATCHED_EXIT /**< An exit had no corresponding entry. */
} host_schm_state;

/**
 * @brief Clear pairing state and the entry counter for the next case.
 * @pre Inspect the previous result with no active Com operation.
 */
void host_schm_reset(void);

/**
 * @brief Inspect the exclusive area without clearing a recorded error.
 * @return Current pairing state or the first error since reset.
 */
host_schm_state host_schm_status(void);

/**
 * @brief Count successful entries by the serial task.
 * @return Number of entries since reset, including reads and writes.
 */
size_t host_schm_entry_count(void);

#endif /* AOSAR_TEST_HOST_SCHM_H */
