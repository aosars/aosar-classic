/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file LSduR_OsekNm.h
 * @brief Request singlecast transmission of a network management PDU.
 */

#ifndef LSDUR_OSEKNM_H
#define LSDUR_OSEKNM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"

#if (LSDUR_NM_ROUTE_COUNT) > 0u
/**
 * @brief Route one OsekNm request through the configured CanIf handle.
 * @param[in] TxPduId NM source handle.
 * @param[in] PduInfoPtr Payload borrowed until return.
 * @retval E_OK CanIf accepted the write for asynchronous confirmation.
 * @retval E_NOT_OK Invalid route or payload, offline or busy.
 */
Std_ReturnType LSduR_OsekNmTransmit(PduIdType TxPduId,
                                    const PduInfoType *PduInfoPtr);
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */

#endif /* LSDUR_OSEKNM_H */
