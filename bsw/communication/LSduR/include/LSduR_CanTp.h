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
 * @file LSduR_CanTp.h
 * @brief Route CAN transport frames independently of PduR IF traffic.
 */
#ifndef LSDUR_CANTP_H
#define LSDUR_CANTP_H

#include "LSduR_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Incoming frame handles follow the IF and NM inputs. */
#ifndef LSDUR_TP_RX_ROUTE_COUNT
#define LSDUR_TP_RX_ROUTE_COUNT 0u
#endif /* !defined(LSDUR_TP_RX_ROUTE_COUNT) */

/** @brief Transport confirmation handles follow IF and NM confirmations. */
#ifndef LSDUR_TP_TX_ROUTE_COUNT
#define LSDUR_TP_TX_ROUTE_COUNT 0u
#endif /* !defined(LSDUR_TP_TX_ROUTE_COUNT) */

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Submit a single transport frame to CanIf.
 * @param[in] TxPduId Local transport source handle, starting at zero.
 * @param[in] PduInfoPtr Non-null caller descriptor with readable payload
 * bytes borrowed until return. Dynamic CAN IDs require a non-null
 * MetaDataPtr with four readable CAN_ID_32 bytes for the same duration.
 * @retval E_OK Accepted. Confirmation may occur before return.
 * @retval E_NOT_OK Offline, invalid arguments or lower rejection.
 * @note Synchronous on the serial task. Development errors stop with DET.
 * @see CP_SWS_LSduR_91009, CP_SWS_LSduR_00017
 */
Std_ReturnType LSduR_CanTpTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr);
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* LSDUR_CANTP_H */
