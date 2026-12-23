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
 * @note The host runs all services on one serial task. Reentrancy for
 * different PDU IDs permits synchronous nesting on that task only.
 * Do not call concurrently or directly from an ISR on this binding.
 * @note Router services remain available without a linked direction.
 * With DET off, reject unrouted handles without changing state or reading
 * caller buffers. Frame callbacks may still serve reverse flow control.
 * @warning With DET on, uninitialized router calls stop the host before
 * handle checks. After initialization an unrouted handle stops the host
 * with the matching invalid ID error.
 * @see SWS_CanTp_00031, SWS_CanTp_00293, SWS_CanTp_00076, SWS_CanTp_00078
 */

#ifndef CANTP_H
#define CANTP_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "CanTp_Cfg.h" /* IWYU pragma: export */

/** @brief Reserve one channel unless the ECU needs a larger static pool. */
#ifndef CANTP_CHANNEL_CAPACITY
#define CANTP_CHANNEL_CAPACITY 1u
#endif /* !defined(CANTP_CHANNEL_CAPACITY) */

/** @brief Report development errors only when requested by the ECU.
 * @see ECUC_CanTp_00239
 */
#ifndef CANTP_DEV_ERROR_DETECT
#define CANTP_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(CANTP_DEV_ERROR_DETECT) */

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

/** @brief Duplicate initialization. AOSAR assigns the numeric value.
 * @see SWS_BSW_00264, SWS_BSW_00073
 */
#define CANTP_E_ALREADY_INITIALIZED 0x21u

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

/** @brief Permit ECU tables to enable CAN FD, including eight-byte frames.
 * @see ECUC_CanTp_00305
 */
#ifndef CANTP_FLEXIBLE_DATA_RATE_SUPPORT
#define CANTP_FLEXIBLE_DATA_RATE_SUPPORT STD_ON
#endif /* !defined(CANTP_FLEXIBLE_DATA_RATE_SUPPORT) */
#if ((CANTP_FLEXIBLE_DATA_RATE_SUPPORT) != STD_ON) && \
    ((CANTP_FLEXIBLE_DATA_RATE_SUPPORT) != STD_OFF)
#error "Invalid CANTP_FLEXIBLE_DATA_RATE_SUPPORT"
#endif /* Invalid FD switch */

/** @brief Reject busy Tx channels unless the ECU enables pending requests.
 * @see ECUC_CanTp_00330
 */
#ifndef CANTP_PENDING_TX_NSDU_SUPPORT
#define CANTP_PENDING_TX_NSDU_SUPPORT STD_OFF
#endif /* !defined(CANTP_PENDING_TX_NSDU_SUPPORT) */

/** @brief Import configured IdsM events only when enabled by the ECU.
 * @see ECUC_CanTp_00318, SWS_BSW_00250
 */
#ifndef CANTP_ENABLE_SECURITY_EVENT_REPORTING
#define CANTP_ENABLE_SECURITY_EVENT_REPORTING STD_OFF
#endif /* !defined(CANTP_ENABLE_SECURITY_EVENT_REPORTING) */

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

#if defined(AOSAR_CANTP_TABLES)
/** @brief Immutable configuration supplied by the selected ECU. */
extern const CanTp_ConfigType CanTp_Config;
#endif /* AOSAR_CANTP_TABLES */

/**
 * @brief Initialize idle transport channels.
 * @param[in] CfgPtr Non-null, statically checked ECU tables borrowed
 * unchanged until shutdown or the next successful initialization.
 * Specific CAN_ID_32 routes use configured address octets and no
 * N-SDU metadata. Generic connections require both capabilities and
 * use CAN_ID_32 only for Normal Fixed and Mixed 29. Data and reverse
 * FC must agree on frame metadata.
 * @pre Run on the serial task with all other services excluded.
 * Drain lower confirmations and shut down before initializing again.
 * @post Success discards both directions on every channel. With DET off,
 * rejection preserves the previous configuration and channel state.
 * @note Synchronous, non-reentrant. Initialization checks local timing
 * and compiled capacities. The ECU checker validates peer mappings.
 * @warning With DET on, invalid configuration reports CANTP_E_INIT_FAILED.
 * A valid repeat resets the channels and reports CANTP_E_ALREADY_INITIALIZED.
 * Neither development error returns.
 * @see SWS_CanTp_00208, SWS_CanTp_00111, SWS_CanTp_00273
 */
void CanTp_Init(const CanTp_ConfigType *CfgPtr);

/**
 * @brief Close connections without notifying upper layers.
 * @pre Run on the serial task, excluding Init, MainFunction and all
 * other services. Drain pending lower confirmations before closing.
 * @post All channels are idle and the configuration is released.
 * @note Synchronous, non-reentrant. When already off with DET disabled,
 * the call has no effect.
 * @warning With DET on, shutdown while off reports CANTP_E_UNINIT
 * through Det_ReportError and never returns.
 * @see SWS_CanTp_00211
 */
void CanTp_Shutdown(void);

/**
 * @brief Submit an N-SDU for transmission.
 * @param[in] TxPduId Local Tx N-SDU handle.
 * @param[in] PduInfoPtr Non-null descriptor borrowed for this call.
 * Specific routes read only SduLength. It excludes metadata. SduDataPtr
 * may be null. CopyTxData supplies the payload. Generic routes require a
 * readable MetaDataPtr for the configured tuple (1, 2, 4 or 5 bytes).
 * The address is copied at acceptance. Each 16-bit item is in platform
 * order and must fit one wire octet.
 * @note Synchronous request, reentrant only for different TxPduIds.
 * Physical segmented transfers require a reverse flow control route.
 * When enabled, a busy channel queues a distinct ID in FIFO order.
 * Keep the payload available through confirmation, including queue time.
 * @retval E_OK Accepted for immediate or pending Tx. May complete inline.
 * @retval E_NOT_OK Rejected without taking ownership.
 * @warning With DET on, uninitialized use, invalid handles and a null
 * descriptor stop the host. Missing required metadata stops the host
 * only if the request reaches address validation.
 * @see SWS_CanTp_00212, SWS_CanTp_00299, SWS_CanTp_00334,
 * SWS_CanTp_00387, SWS_CanTp_00388
 */
Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief Cancel an active or pending transmission with cancellation enabled.
 * @param[in] TxPduId Local Tx N-SDU handle.
 * @note Synchronous, reentrant only for different TxPduIds.
 * @retval E_OK Cancelled with a negative confirmation.
 * @retval E_NOT_OK Cancellation rejected.
 * @warning With DET on, uninitialized use and invalid handles stop the
 * host. An idle handle reports CANTP_E_OPER_NOT_SUPPORTED with either
 * DET setting and returns E_NOT_OK.
 * @see SWS_CanTp_00246, SWS_CanTp_00254
 */
Std_ReturnType CanTp_CancelTransmit(PduIdType TxPduId);

/**
 * @brief Request cancellation before the final consecutive frame is due.
 * @param[in] RxPduId Local Rx N-SDU handle.
 * @note Synchronous, non-reentrant.
 * @retval E_OK Cancelled with a negative indication.
 * @retval E_NOT_OK Rejected during synchronous segment delivery, while
 * waiting for the final CF or after N_Ar or N_Cr expiry. A pending
 * timeout still takes effect. An idle or refused connection reports
 * CANTP_E_OPER_NOT_SUPPORTED.
 * @warning Uninitialized use or an invalid handle stops execution with
 * development checks enabled and returns E_NOT_OK otherwise.
 * @see SWS_CanTp_00257, SWS_CanTp_00260
 */
Std_ReturnType CanTp_CancelReceive(PduIdType RxPduId);

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
/**
 * @brief Change a parameter for subsequent receptions.
 * @param[in] id Local Rx N-SDU handle.
 * @param[in] parameter TP_BS or TP_STMIN.
 * @param[in] value BS in CFs (0..255, zero grants all) or encoded STmin
 * (0x00..0x7F or 0xF1..0xF9). When two CFs are possible, the decoded
 * gap must be strictly below 90% of N_Cr on this host.
 * @note Synchronous, non-reentrant.
 * @retval E_OK Parameter changed.
 * @retval E_NOT_OK Reception in progress or invalid request with DET off.
 * No parameter changes on rejection.
 * @warning With DET on, invalid requests stop the host. Busy is not an error.
 * @see SWS_CanTp_00302, SWS_CanTp_00303, SWS_CanTp_00304, SWS_CanTp_00338
 */
Std_ReturnType CanTp_ChangeParameter(PduIdType id, TPParameterType parameter,
                                     uint16 value);
#elif (CANTP_CHANGE_PARAMETER_API) != STD_OFF
#error Invalid CANTP_CHANGE_PARAMETER_API
#endif /* CANTP_CHANGE_PARAMETER_API */

#if (CANTP_READ_PARAMETER_API) == STD_ON
/**
 * @brief Read the current parameter even during reception.
 * @param[in] id Local Rx N-SDU handle.
 * @param[in] parameter TP_BS or TP_STMIN.
 * @param[out] value Non-null caller storage borrowed for this call.
 * @note Synchronous, non-reentrant.
 * @retval E_OK Stored the block size in frames or encoded STmin.
 * @retval E_NOT_OK Invalid request with DET off. Output unchanged.
 * @warning With DET on, invalid requests stop the host.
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
 * @param[in] PduInfoPtr Non-null descriptor and SduLength readable bytes
 * borrowed from LSduR until return, including address bytes, PCI and
 * padding. Dynamic CAN IDs require four readable CAN_ID_32 metadata bytes.
 * PduR receives each accepted data segment without PCI or padding.
 * Generic N-SDU items are borrowed only for StartOfReception. Wrong
 * CF or FC addresses never advance or extend the session.
 * Ignore unexpected FC. A matching CTS can fetch and submit a CF and
 * complete Tx inline. WAIT restarts N_Bs. A terminal FC error reports
 * a runtime diagnostic and confirms Tx failure before return.
 * @note Synchronous, reentrant only for different RxPduIds. Reject invalid
 * handles, pointers or uninitialized use without changing state.
 * @warning With DET on, these development errors stop the host.
 * @see SWS_CanTp_00214, SWS_CanTp_00331, SWS_CanTp_00333, SWS_CanTp_00336
 */
void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief Complete one data or flow-control frame.
 * @param[in] TxPduId Local Tx N-PDU confirmation handle.
 * @param[in] result E_OK on transmission, E_NOT_OK on failure.
 * @note Synchronous, reentrant only for different TxPduIds. Reject invalid
 * handles or uninitialized use without changing state.
 * @warning With DET on, these development errors stop the host.
 * @see SWS_CanTp_00215
 */
void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

#endif /* CANTP_H */
