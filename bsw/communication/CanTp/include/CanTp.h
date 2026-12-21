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
 * @file CanTp.h
 * @brief Declare CAN transport services and frame callbacks.
 */

#ifndef CANTP_H
#define CANTP_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "CanTp_Cfg.h" /* IWYU pragma: export */

/** @brief CAN transport layer module identifier. */
#define CANTP_MODULE_ID 35u

/** @name Development errors
 * @see SWS_CanTp_00293
 * @{ */
#define CANTP_E_PARAM_CONFIG  0x01u
#define CANTP_E_PARAM_ID      0x02u
#define CANTP_E_PARAM_POINTER 0x03u
#define CANTP_E_INIT_FAILED   0x04u
#define CANTP_E_UNINIT        0x20u
#define CANTP_E_INVALID_TX_ID 0x30u
#define CANTP_E_INVALID_RX_ID 0x40u
/** @} */

/** @name Runtime errors
 * @see SWS_CanTp_00352
 * @{ */
#define CANTP_E_PADDING                             0x70u
#define CANTP_E_INVALID_TATYPE                      0x90u
#define CANTP_E_OPER_NOT_SUPPORTED                  0xA0u
#define CANTP_E_COM                                 0xB0u
#define CANTP_E_RX_COM                              0xC0u
#define CANTP_E_TX_COM                              0xD0u
#define CANTP_E_CANTPNAR_TIMEOUT_OCCURRED           0xD1u
#define CANTP_E_CANTPNAS_TIMEOUT_OCCURRED           0xD2u
#define CANTP_E_CANTPNBR_TIMEOUT_OCCURRED           0xD3u
#define CANTP_E_CANTPNBS_TIMEOUT_OCCURRED           0xD4u
#define CANTP_E_CANTPNCR_TIMEOUT_OCCURRED           0xD5u
#define CANTP_E_CANTPNCS_TIMEOUT_OCCURRED           0xD6u
#define CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED 0xD7u
#define CANTP_E_FC_OVERFLOW_RECEIVED                0xD8u
#define CANTP_E_FC_OVERFLOW_TRANSMITTED             0xD9u
#define CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED 0xDAu
/** @} */

/** @name Optional pre-compile parameter services
 * @see ECUC_CanTp_00299, ECUC_CanTp_00300
 * @{ */
#ifndef CANTP_CHANGE_PARAMETER_API
#define CANTP_CHANGE_PARAMETER_API STD_ON
#endif /* !defined(CANTP_CHANGE_PARAMETER_API) */
#ifndef CANTP_READ_PARAMETER_API
#define CANTP_READ_PARAMETER_API STD_ON
#endif /* !defined(CANTP_READ_PARAMETER_API) */
/** @} */

/**
 * @brief Opaque, read-only transport configuration.
 * @see SWS_CanTp_00340
 */
typedef struct CanTp_ConfigType CanTp_ConfigType;

/**
 * @brief Initialize idle transport channels.
 * @param[in] CfgPtr Non-null ECU configuration borrowed until shutdown.
 * @pre Call before any frame or SDU service. Serialize initialization.
 * @note Synchronous, non-reentrant. Report invalid ECU configuration.
 * @see SWS_CanTp_00208
 */
void CanTp_Init(const CanTp_ConfigType *CfgPtr);

/**
 * @brief Close connections without notifying upper layers.
 * @pre Drain pending lower confirmations before closing the active ECU.
 * @note Synchronous, non-reentrant. Development checks report uninitialized use.
 * @see SWS_CanTp_00211
 */
void CanTp_Shutdown(void);

/**
 * @brief Submit an N-SDU for transmission.
 * @param[in] TxPduId Local Tx N-SDU handle.
 * @param[in] PduInfoPtr Non-null descriptor borrowed for this call.
 * SduLength excludes metadata. SduDataPtr may be null for a length-only
 * request. CopyTxData supplies the payload. Generic routes require a
 * readable MetaDataPtr for the configured tuple (1, 2, 4 or 5 bytes).
 * @note Synchronous request, reentrant only for different TxPduIds.
 * @retval E_OK Request accepted. Completion can be synchronous.
 * @retval E_NOT_OK Rejected without taking ownership.
 * @see SWS_CanTp_00212
 */
Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief Cancel an active transmission with cancellation enabled.
 * @param[in] TxPduId Local Tx N-SDU handle.
 * @note Synchronous, reentrant only for different TxPduIds.
 * @retval E_OK Cancelled with a negative confirmation.
 * @retval E_NOT_OK Cancellation rejected.
 * @see SWS_CanTp_00246
 */
Std_ReturnType CanTp_CancelTransmit(PduIdType TxPduId);

/**
 * @brief Request cancellation before the final consecutive frame is due.
 * @param[in] RxPduId Local Rx N-SDU handle.
 * @note Synchronous, non-reentrant.
 * @retval E_OK Cancelled with a negative indication.
 * @retval E_NOT_OK Cancellation rejected.
 * @see SWS_CanTp_00257
 */
Std_ReturnType CanTp_CancelReceive(PduIdType RxPduId);

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/**
 * @brief Change a parameter for subsequent receptions.
 * @param[in] id Local Rx N-SDU handle.
 * @param[in] parameter TP_BS or TP_STMIN.
 * @param[in] value Block size in frames or encoded STmin.
 * @note Synchronous, non-reentrant.
 * @retval E_OK Parameter changed.
 * @retval E_NOT_OK Busy or invalid request. No change.
 * @see SWS_CanTp_00302
 */
Std_ReturnType CanTp_ChangeParameter(PduIdType id, TPParameterType parameter,
                                     uint16 value);
#elif (CANTP_CHANGE_PARAMETER_API) != STD_OFF
#error Invalid CANTP_CHANGE_PARAMETER_API
#endif /* CANTP_CHANGE_PARAMETER_API */

#if (CANTP_READ_PARAMETER_API) == STD_ON
/**
 * @brief Read the current reception parameter.
 * @param[in] id Local Rx N-SDU handle.
 * @param[in] parameter TP_BS or TP_STMIN.
 * @param[out] value Non-null caller storage borrowed for this call.
 * @note Synchronous, non-reentrant.
 * @retval E_OK Stored the block size in frames or encoded STmin.
 * @retval E_NOT_OK Rejected without writing the output.
 * @see SWS_CanTp_00323
 */
Std_ReturnType CanTp_ReadParameter(PduIdType id, TPParameterType parameter,
                                   uint16 *value);
#elif (CANTP_READ_PARAMETER_API) != STD_OFF
#error Invalid CANTP_READ_PARAMETER_API
#endif /* CANTP_READ_PARAMETER_API */

/**
 * @brief Indicate one data or flow-control frame from LSduR.
 * @param[in] RxPduId Local Rx N-PDU handle.
 * @param[in] PduInfoPtr Non-null frame and optional CAN_ID_32 borrowed
 * from the lower layer until return. SduLength counts payload bytes.
 * @note Synchronous, reentrant only for different RxPduIds. Reject invalid
 * handles, pointers or uninitialized use and report development errors.
 * @see SWS_CanTp_00214
 */
void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief Complete one data or flow-control frame.
 * @param[in] TxPduId Local Tx N-PDU confirmation handle.
 * @param[in] result E_OK on transmission, E_NOT_OK on failure.
 * @note Synchronous, reentrant only for different TxPduIds. Reject invalid
 * handles or uninitialized use and report development errors.
 * @see SWS_CanTp_00215
 */
void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

#endif /* CANTP_H */
