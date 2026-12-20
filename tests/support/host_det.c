/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_det.c
 * @brief Record synchronous Det reports in a fixed serial host log.
 */

#include "host_det.h"

#include "Det.h"
#include "Std_Types.h"

#include <stddef.h>
#include <stdio.h>

/* Only the serial test task accesses this log. Preserve the earliest
 * records and keep overflow visible until host_det_clear(). */
static host_det_event events[HOST_DET_CAPACITY];
static size_t count;
static boolean overflow;

static Std_ReturnType record(host_det_class kind, uint16 module_id,
                             uint8 instance_id, uint8 api_id, uint8 error_id)
{
    if (count == HOST_DET_CAPACITY) {
        overflow = TRUE;
    } else {
        events[count++] = (host_det_event){ .kind = kind,
                                            .module_id = module_id,
                                            .instance_id = instance_id,
                                            .api_id = api_id,
                                            .error_id = error_id };
    }
    return E_OK;
}

static Std_ReturnType record_development(uint16 module_id, uint8 instance_id,
                                         uint8 api_id, uint8 error_id)
{
    return record(HOST_DET_DEVELOPMENT, module_id, instance_id, api_id,
                  error_id);
}

static Std_ReturnType record_runtime(uint16 module_id, uint8 instance_id,
                                     uint8 api_id, uint8 error_id)
{
    return record(HOST_DET_RUNTIME, module_id, instance_id, api_id, error_id);
}

/* Det borrows these arrays across calls to the reporting services. */
static const Det_HookType error_hooks[] = { record_development };
static const Det_HookType runtime_callouts[] = { record_runtime };

const Det_ConfigType host_det_config = { .ErrorHooks = error_hooks,
                                         .ErrorHookCount = 1u,
                                         .RuntimeErrorCallouts =
                                             runtime_callouts,
                                         .RuntimeErrorCalloutCount = 1u };

void host_det_clear(void)
{
    count = 0u;
    overflow = FALSE;
}

size_t host_det_count(void)
{
    return count;
}

boolean host_det_overflowed(void)
{
    return overflow;
}

const host_det_event *host_det_get(size_t index)
{
    return index < count ? &events[index] : NULL_PTR;
}

Std_ReturnType host_det_print(uint16 module, uint8 instance, uint8 api,
                              uint8 error)
{
    (void)printf("%u %u %u %u\n", (unsigned)module, (unsigned)instance,
                 (unsigned)api, (unsigned)error);
    (void)fflush(stdout);
    return E_OK;
}
