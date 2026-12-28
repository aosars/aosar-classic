/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receiver_hooks.h
 * @brief Declare synchronous callouts for the serial C99 application.
 */

#ifndef AOSAR_TEST_RECEIVER_HOOKS_H
#define AOSAR_TEST_RECEIVER_HOOKS_H

#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Count FD tail indications and submit a pending trim update.
 * @param[in] id Local Rx I-PDU handle.
 * @param[in] pdu Non-null descriptor and bytes borrowed for this call.
 * @retval TRUE Accept the frame.
 * @retval FALSE Unexpected tail length or trim write failure.
 */
boolean receiver_filter(PduIdType id, const PduInfoType *pdu);

/**
 * @brief Mark byte zero of the outgoing FD page copy.
 * @param[in] id Local Tx I-PDU handle.
 * @param[in,out] pdu Non-null descriptor and writable bytes borrowed for
 *     this call. Rejection leaves the payload unchanged.
 * @retval TRUE Submit the frame.
 * @retval FALSE Unexpected page length or contents.
 */
boolean receiver_mark_page(PduIdType id, PduInfoType *pdu);

#endif /* AOSAR_TEST_RECEIVER_HOOKS_H */
