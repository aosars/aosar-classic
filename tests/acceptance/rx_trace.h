/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file rx_trace.h
 * @brief Observe the serial host receive chain in acceptance builds only.
 *
 * The two-route fixture forwards each call to the corresponding service.
 * The invalid configuration fixture treats any dispatch as a failure.
 * Descriptors and payloads are borrowed read-only until return.
 */

#ifndef AOSAR_TEST_RX_TRACE_H
#define AOSAR_TEST_RX_TRACE_H

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Count driver indications and identify the original descriptor.
 * @param[in] mailbox Non-null driver mailbox borrowed for the call.
 * @param[in] pdu Non-null descriptor with a readable payload.
 * @see CanIf_RxIndication
 */
void trace_canif(const Can_HwType *mailbox, const PduInfoType *pdu);

/**
 * @brief Record delivery from CanIf to LSduR.
 * @param[in] id CanIf receive handle.
 * @param[in] pdu Original non-null descriptor.
 * @see LSduR_CanIfRxIndication
 */
void trace_lsdur(PduIdType id, const PduInfoType *pdu);

/**
 * @brief Record delivery from LSduR to PduR.
 * @param[in] id PduR input handle.
 * @param[in] pdu Original non-null descriptor.
 * @see PduR_LSduRRxIndication
 */
void trace_pdur(PduIdType id, const PduInfoType *pdu);

/**
 * @brief Count RxSignal entries during delivery to Com.
 * @param[in] id Com receive I-PDU handle.
 * @param[in] pdu Original non-null descriptor.
 * @see Com_RxIndication
 */
void trace_com(PduIdType id, const PduInfoType *pdu);

/**
 * @brief Probe nested calls on the first RX-04 report and forward it to Det.
 * @param[in] module Reporting module.
 * @param[in] instance Reporting instance.
 * @param[in] api Reporting service.
 * @param[in] error Module-specific runtime error.
 * @retval E_OK Det completed the report.
 * @see Det_ReportRuntimeError
 */
Std_ReturnType trace_runtime_error(uint16 module, uint8 instance, uint8 api,
                                   uint8 error);

#endif /* AOSAR_TEST_RX_TRACE_H */
