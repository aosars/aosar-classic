/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_RxConfig.h
 * @brief Describe the pre-compile mapping from Com I-PDUs to signals.
 */

#ifndef COM_RX_CONFIG_H
#define COM_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Com.h"
#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Receive lists indexed by the Com I-PDU handle. */
extern const Com_IPduConfigType Com_RxIPdus[];

/** @brief Number of entries in Com_RxIPdus. */
extern const uint32 Com_RxIPduCount;

/** @brief Signal handles grouped by I-PDU, each appearing exactly once. */
extern const Com_SignalIdType Com_RxSignalRefs[];

/** @brief Signal definitions indexed by handle, not by reference order. */
extern const Com_SignalConfigType Com_RxSignalConfigs[];

/** @brief Number of entries in each of the two signal tables. */
extern const uint32 Com_RxSignalCount;

/**
 * @brief Validate one signal list and mark the handles it owns.
 * @param[in] ipdu Non-null receive list from the selected configuration.
 * @param[in] length Available bytes at startup or the route minimum at build.
 * @param[in,out] assigned Zeroed once per ECU, one flag per signal handle.
 * @return FALSE on the first invalid mapping. Discard the flags on failure.
 */
static inline boolean Com_ValidateRxIPdu(const Com_IPduConfigType *ipdu,
                                         PduLengthType length,
                                         boolean *assigned)
{
    uint8 occupied[COM_MAX_IPDU_LENGTH] = { 0u };

    if (ipdu->Length == 0u || ipdu->Length > COM_MAX_IPDU_LENGTH ||
        ipdu->SignalCount == 0u || ipdu->FirstRef >= Com_RxSignalCount ||
        ipdu->SignalCount > Com_RxSignalCount - ipdu->FirstRef) {
        return FALSE;
    }

    const PduLengthType limit = length < ipdu->Length ? length : ipdu->Length;

    for (uint32 i = 0u; i < ipdu->SignalCount; ++i) {
        const Com_SignalIdType id = Com_RxSignalRefs[ipdu->FirstRef + i];

        if (id >= Com_RxSignalCount || assigned[id]) {
            return FALSE;
        }

        const Com_SignalConfigType *signal = &Com_RxSignalConfigs[id];
        if (!Com_ReserveSignal(signal, limit, occupied)) {
            return FALSE;
        }
        assigned[id] = TRUE;
    }
    return TRUE;
}

#endif /* COM_RX_CONFIG_H */
