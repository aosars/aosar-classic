/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_com.c
 * @brief Read the recovered Com object built with the host ABI.
 */

#ifdef EXPECTED_FD_EVENT
#include "Dem.h"
#endif /* defined(EXPECTED_FD_EVENT) */
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "Std_Types.h"

#include <stdlib.h>

/**
 * @brief Check the selected ECU independently of its table initializers.
 * @retval EXIT_SUCCESS The selected layout, timing and bindings match.
 * @retval EXIT_FAILURE The object has stale layout, policy or event data.
 */
int main(void)
{
#ifdef EXPECTED_FD_EVENT
    /* Check all owners independently of the ECU's symbolic definitions. */
#ifdef TEST_PAGE_REMAP
    const uint32 page = 46u;
#else
    const uint32 page = 47u;
#endif /* defined(TEST_PAGE_REMAP) */
#ifdef TEST_DEFAULT_EVENTS
    const uint32 retryEvents[3] = { 0u };
#else
    const uint32 retryEvents[3] = { page, 48u, 49u };
#endif /* defined(TEST_DEFAULT_EVENTS) */
#ifdef TEST_REDUCED_RX
    const uint32 record = 49u;
#else
    const uint32 record = EXPECTED_FD_EVENT;
#endif /* defined(TEST_REDUCED_RX) */
    const uint32 expected[] = {
        1u,
        page,
        48u,
        49u,
#ifndef TEST_REDUCED_TX
        50u,
#endif /* !defined(TEST_REDUCED_TX) */
#ifndef TEST_REDUCED_RX
        EXPECTED_FD_EVENT,
#endif /* !defined(TEST_REDUCED_RX) */
    };
    _Static_assert((COM_TIMEOUT_EVENT_COUNT) ==
                       (sizeof(expected) / sizeof(expected[0])),
                   "Unexpected Dem table");
    _Static_assert(DemConf_DemEventParameter_FdRecord == EXPECTED_FD_EVENT,
                   "Unexpected FD event in Dem.h");
    for (uint32 i = 0u; i < (COM_TIMEOUT_EVENT_COUNT); ++i) {
        if ((Com_TimeoutEventIds[i] != expected[i]) ||
            !Com_ValidTimeoutEvent(expected[i], 1u)) {
            return EXIT_FAILURE;
        }
    }
    if (Com_ValidTimeoutEvent(51u, 1u)) {
        return EXIT_FAILURE;
    }
    const uint32 base = COM_RX_SIGNAL_COUNT;
    if ((Com_RxPolicies[ComConf_ComSignal_BatteryVoltage].TimeoutEvent != 1u) ||
        (Com_RxPolicies[ComConf_ComSignal_FdCount].TimeoutEvent != record) ||
        (Com_TxSignalConfigs[ComConf_ComSignal_FdPageFlagsTx - base]
             .TimeoutEvent != retryEvents[0]) ||
        (Com_TxSignalConfigs[ComConf_ComSignal_FdCountTx - base].TimeoutEvent !=
         retryEvents[1]) ||
        (Com_TxSignalConfigs[ComConf_ComSignal_CommandState - base]
             .TimeoutEvent != retryEvents[2]) ||
        (Com_TxSignalConfigs[ComConf_ComSignal_CommandByte - base]
             .TimeoutEvent != EXPECTED_BYTE_EVENT)) {
        return EXIT_FAILURE;
    }
#else
    if ((Com_RxIPduCount != 2u) || (Com_RxSignalCount != 2u) ||
        (Com_RxIPdus[0].Layout.Length != 4u) ||
        (Com_RxIPdus[1].Layout.Length != EXPECTED_LENGTH) ||
        (Com_RxIPdus[1].Layout.FirstRef != 1u) ||
        (Com_RxIPdus[1].Layout.SignalCount != 1u) ||
        (Com_RxSignalRefs[1] != 1u) ||
        (Com_RxSignalConfigs[1].BitPosition != EXPECTED_POSITION) ||
        (Com_RxSignalConfigs[1].BitSize != 8u)) {
        return EXIT_FAILURE;
    }
    _Static_assert(COM_TX_IPDU_COUNT == EXPECTED_TX_COUNT,
                   "Unexpected number of Tx I-PDUs");
#if EXPECTED_TX_COUNT > 0u
    _Static_assert(EXPECTED_TX_COUNT == 2u, "Expected both Tx I-PDUs");
    if ((Com_TxIPdus[0].UnusedAreasDefault != 0u) ||
#ifdef EXPECTED_TIMEOUT_INDEX
        (Com_TxIPdus[1].UnusedAreasDefault != 0u) ||
#else
        (Com_TxIPdus[1].UnusedAreasDefault != 255u) ||
#endif /* defined(EXPECTED_TIMEOUT_INDEX) */
        (Com_TxIPdus[0].FirstTimeoutTicks != 5u) ||
        (Com_TxSignalConfigs[0].TimeoutTicks != 3u) ||
        (Com_TxSignalConfigs[1].TimeoutTicks != 0u) ||
        (Com_TxSignalConfigs[2].TimeoutTicks != 7u)) {
        return EXIT_FAILURE;
    }
#ifdef EXPECTED_TIMEOUT_INDEX
    const Com_TxTimeoutNotificationType *binding =
        Com_TxSignalConfigs[3].TimeoutNotification;
    if ((binding == NULL_PTR) ||
        (binding->CallbackIndex != EXPECTED_TIMEOUT_INDEX) ||
        (binding->Handle != 0x412u)) {
        return EXIT_FAILURE;
    }
#endif /* defined(EXPECTED_TIMEOUT_INDEX) */
#endif /* EXPECTED_TX_COUNT > 0u */
#endif /* defined(EXPECTED_FD_EVENT) */
    return EXIT_SUCCESS;
}
