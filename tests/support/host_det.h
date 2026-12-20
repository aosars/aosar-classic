/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_det.h
 * @brief Expose the bounded Det log to serial host tests.
 */

#ifndef AOSAR_TEST_HOST_DET_H
#define AOSAR_TEST_HOST_DET_H

#include "Det.h"
#include "Std_Types.h"

#include <stddef.h>

/** @brief Maximum number of records retained between clears. */
enum
{
    HOST_DET_CAPACITY = 16
};

/** @brief Report category determines whether Det returns to its caller. */
typedef enum
{
    HOST_DET_DEVELOPMENT, /**< Reported before the host stops. */
    HOST_DET_RUNTIME      /**< Reported to a returning callout. */
} host_det_class;

/** @brief One report copied in arrival order by a host hook. */
typedef struct
{
    host_det_class kind; /**< Development or runtime report. */
    uint16 module_id;    /**< Reporting module. */
    uint8 instance_id;   /**< Instance selected by the reporting service. */
    uint8 api_id;        /**< Service that detected the error. */
    uint8 error_id;      /**< Error code local to the module. */
} host_det_event;

/** @brief Process-lifetime hook lists for the single host test task. */
extern const Det_ConfigType host_det_config;

/**
 * @brief Discard all records and reset the overflow flag.
 * @pre Check host_det_overflowed() before clearing the previous case.
 */
void host_det_clear(void);

/**
 * @brief Inspect the size of the current log.
 * @return Retained records, limited to HOST_DET_CAPACITY.
 */
size_t host_det_count(void);

/**
 * @brief Check whether any records were lost since the last clear.
 * @retval TRUE At least one report was dropped. The test must fail.
 * @retval FALSE All reports fit in the log.
 */
boolean host_det_overflowed(void);

/**
 * @brief Inspect a recorded report without removing it.
 * @param[in] index Zero-based position in arrival order.
 * @return Read-only record borrowed until the next clear, or NULL_PTR for
 *         an index outside the retained log.
 */
const host_det_event *host_det_get(size_t index);

/**
 * @brief Print and flush one diagnostic before the host stops.
 * @param[in] module Reporting module.
 * @param[in] instance Module instance.
 * @param[in] api Service identifier.
 * @param[in] error Development error.
 * @retval E_OK The hook completed.
 */
Std_ReturnType host_det_print(uint16 module, uint8 instance, uint8 api,
                              uint8 error);

#endif /* AOSAR_TEST_HOST_DET_H */
