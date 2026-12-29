/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file status_crc.h
 * @brief Recompute the checksum of a complete test block after a field edit.
 */

#ifndef TEST_DEM_STATUS_CRC_H
#define TEST_DEM_STATUS_CRC_H

#include <Aosar_DemNvM_Cfg.h>
#include "Std_Types.h"

/* The caller supplies a writable array covering the configured block. */
static inline void status_crc(uint8 *data)
{
    uint32 value = 0xffffffffu;
    for (uint32 i = 0u; i < ((AOSAR_DEM_NVM_BYTES) - 4u); ++i) {
        value ^= data[i];
        for (uint32 j = 0u; j < 8u; ++j) {
            value = ((value & 1u) == 0u) ? (value >> 1u)
                                         : ((value >> 1u) ^ 0xedb88320u);
        }
    }
    value ^= 0xffffffffu;
    for (uint32 i = 0u; i < 4u; ++i) {
        data[(AOSAR_DEM_NVM_BYTES) - 4u + i] = (uint8)(value & 0xffu);
        value >>= 8u;
    }
}

#endif /* TEST_DEM_STATUS_CRC_H */
