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
 * @brief Service IDs for signal and group metadata access.
 */

#ifndef COM_META_DATA_H
#define COM_META_DATA_H

#include "Com_Cfg.h"
#include "Com.h"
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
#endif /* (COM_TX_IPDU_COUNT) > 0u */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#endif /* COM_META_DATA_H */
