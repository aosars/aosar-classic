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
 * @file Com_MetaData.h
 * @brief Private argument checks for metadata access, before taking SchM.
 */

#ifndef COM_META_DATA_H
#define COM_META_DATA_H

#include "Com_Cfg.h"
#include "Std_Types.h"

#if (COM_META_DATA_SUPPORT) == STD_ON
/** @name Service IDs for metadata access
 * @{ */
#define COM_SID_RX_SIGNAL_METADATA 0x49u
#define COM_SID_RX_DYN_METADATA    0x4Au
#define COM_SID_RX_GROUP_METADATA  0x4Bu
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
#define COM_SID_RX_ARRAY_METADATA 0x4Cu
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
/** @} */

/**
 * @brief Validate receive access without reading or publishing any data.
 * @param[in] service Receive service ID selecting the handle domain.
 * @param[in] id Signal or group handle in that domain.
 * @param[in] data Caller output, omitted for shadow group capture.
 * @param[in] length Caller capacity in bytes, required only for dynamic data.
 * @param[in] metaData Caller output for one CAN_ID_32 item.
 * @note All pointers are borrowed for this call and checked for presence only.
 * @retval E_OK Access is valid. No value has been copied.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call with DET off.
 * @see SWS_Com_91005, SWS_Com_91006, SWS_Com_91007, SWS_Com_91008
 */
uint8 Com_CheckRxMetaData(uint8 service, uint16 id, const void *data,
                          const uint32 *length, const uint8 *metaData);

#if (COM_TX_IPDU_COUNT) > 0u
/** @name Transmit service IDs for metadata access
 * @{ */
#define COM_SID_TX_SIGNAL_METADATA 0x4Du
#define COM_SID_TX_DYN_METADATA    0x4Eu
#define COM_SID_TX_GROUP_METADATA  0x4Fu
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
#define COM_SID_TX_ARRAY_METADATA 0x50u
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
/** @} */

/**
 * @brief Validate transmit access before inspecting any caller bytes.
 * @param[in] service Transmit service ID selecting the handle domain.
 * @param[in] id Signal or group handle in that domain.
 * @param[in] data Caller input, omitted for shadow group commit.
 * @param[in] lengthBytes Dynamic data length, ignored for other services.
 * @param[in] metaData Caller input for one CAN_ID_32 item.
 * @note Both pointers are borrowed for this call and checked for presence only.
 * @retval E_OK Access is valid. No update has been committed.
 * @retval E_NOT_OK Dynamic data exceeds its configured maximum.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call with DET off.
 * @see SWS_Com_91009, SWS_Com_91010, SWS_Com_91011, SWS_Com_91012
 */
uint8 Com_CheckTxMetaData(uint8 service, uint16 id, const void *data,
                          uint32 lengthBytes, const uint8 *metaData);
#endif /* (COM_TX_IPDU_COUNT) > 0u */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#endif /* COM_META_DATA_H */
