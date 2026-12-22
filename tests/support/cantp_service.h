/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file cantp_service.h
 * @brief Exercise router entries with and without transport routes.
 */
#ifndef AOSAR_TEST_CANTP_SERVICE_H
#define AOSAR_TEST_CANTP_SERVICE_H

#include "CanTp.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#if (CANTP_DEV_ERROR_DETECT) == STD_ON
#include <string.h>

/**
 * @brief Invoke one router entry in a development stop subprocess.
 * @param[in] mode Non-null command string borrowed until return.
 * @param[in] sduId Local N-SDU handle for PduR calls.
 * @param[in] frameId Local N-PDU handle for LSduR calls.
 * @warning A matching error stops the host. Any return fails the probe.
 */
static inline void cantp_probe_service(const char *mode, PduIdType sduId,
                                       PduIdType frameId)
{
    uint8 bytes[8] = { 1u, 0xABu, 0u, 0u, 0u, 0u, 0u, 0u };
    const PduInfoType frame = { .SduDataPtr = bytes, .SduLength = 8u };
    const PduInfoType request = { .SduLength = 1u };
    if (strcmp(mode, "tx") == 0) {
        (void)CanTp_Transmit(sduId, &request);
    } else if (strcmp(mode, "cancel_tx") == 0) {
        (void)CanTp_CancelTransmit(sduId);
    } else if (strcmp(mode, "cancel_rx") == 0) {
        (void)CanTp_CancelReceive(sduId);
    } else if (strcmp(mode, "rx") == 0) {
        CanTp_RxIndication(frameId, &frame);
    } else if (strcmp(mode, "confirm") == 0) {
        CanTp_TxConfirmation(frameId, E_OK);
    } else {
        /* Unknown probes must not produce a matching report. */
    }
}
#else
#include "unity.h"

/**
 * @brief Check rejection with DET off. The caller checks side effects.
 * @param[in] sduId Local N-SDU unavailable in both directions.
 * @param[in] frameId Local N-PDU unavailable in both directions.
 */
static inline void cantp_check_rejection(PduIdType sduId, PduIdType frameId)
{
    const PduInfoType request = { .SduLength = 1u };
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_Transmit(sduId, &request));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelTransmit(sduId));
    TEST_ASSERT_EQUAL(E_NOT_OK, CanTp_CancelReceive(sduId));
    uint8 bytes[8] = { 1u, 0xABu, 0u, 0u, 0u, 0u, 0u, 0u };
    const PduInfoType frame = { .SduDataPtr = bytes, .SduLength = 8u };
    CanTp_RxIndication(frameId, &frame);
    CanTp_TxConfirmation(frameId, E_OK);
}
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

#endif /* AOSAR_TEST_CANTP_SERVICE_H */
