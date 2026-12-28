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
 * @file CanIf.h
 * @brief Declare controller indications, PDU modes and CAN data services.
 */

#ifndef CANIF_H
#define CANIF_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "CanIf_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Reporting module ID for Det. */
#define CANIF_MODULE_ID 60u

/** @name CanIf diagnostic codes
 * Length and stopped-channel reports are runtime errors.
 * @{ */
#define CANIF_E_PARAM_CANID           10u
#define CANIF_E_PARAM_HOH             12u
#define CANIF_E_PARAM_LPDU            13u
#define CANIF_E_PARAM_CONTROLLERID    15u
#define CANIF_E_PARAM_POINTER         20u
#define CANIF_E_PARAM_CTRLMODE        21u
#define CANIF_E_PARAM_PDU_MODE        22u
#define CANIF_E_UNINIT                30u
#define CANIF_E_INVALID_TXPDUID       50u
#define CANIF_E_INVALID_DATA_LENGTH   61u
#define CANIF_E_DATA_LENGTH_MISMATCH  62u
#define CANIF_E_STOPPED               70u
#define CANIF_E_INIT_FAILED           80u
#define CANIF_E_TXPDU_LENGTH_EXCEEDED 90u
/** @} */

/** @brief Opaque configuration type for the CanIf initialization service. */
typedef struct CanIf_ConfigType CanIf_ConfigType;

/**
 * @brief PDU mode of one configured controller.
 * @see SWS_CANIF_00137
 */
typedef enum
{
    CANIF_OFFLINE = 0x00,           /**< Block both directions. */
    CANIF_TX_OFFLINE = 0x01,        /**< Permit reception when started. */
    CANIF_TX_OFFLINE_ACTIVE = 0x02, /**< Simulate Tx while receiving. */
    CANIF_ONLINE = 0x03             /**< Permit both directions when started. */
} CanIf_PduModeType;

/**
 * @brief Controller confirmation history.
 * @see SWS_CANIF_00201
 */
typedef enum
{
    CANIF_NO_NOTIFICATION = 0x00,   /**< No completed write since start. */
    CANIF_TX_RX_NOTIFICATION = 0x01 /**< A write completed since start. */
} CanIf_NotifStatusType;

/**
 * @brief Validate the frame tables and set every channel offline.
 *
 * @param[in] ConfigPtr Pass NULL_PTR to select the pre-compile table.
 * @pre Keep ingress closed until startup and mode selection are complete.
 * @note An invalid selection or table leaves CanIf uninitialized and
 *       triggers a terminating Det report if development detection is on.
 * @see SWS_CANIF_00001
 */
void CanIf_Init(const CanIf_ConfigType *ConfigPtr);

/**
 * @brief Disable communication and reset all channels.
 *
 * @pre Close ingress, complete or stop all writes and drain callbacks.
 * @note A call before initialization leaves the state unchanged and
 *       triggers a terminating Det report if development detection is on.
 * @see SWS_CANIF_91002
 */
void CanIf_DeInit(void);

/**
 * @brief Request a driver transition without assuming completion.
 * @param[in] ControllerId Configured controller handle.
 * @param[in] ControllerMode CAN_CS_STARTED, CAN_CS_STOPPED or CAN_CS_SLEEP.
 * @retval E_OK Request accepted. The indication may arrive before return.
 * @retval E_NOT_OK Invalid request or driver rejection.
 * @note Stop blocks writes and sleep blocks both directions. Starting
 *       does not select CANIF_ONLINE. Serialize requests per controller.
 * @warning Invalid handles, modes and pre-init calls terminate through
 *          Det when development checks are enabled.
 * @see SWS_CANIF_00003, SWS_CANIF_00865, SWS_CANIF_00866
 */
Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerStateType ControllerMode);

/**
 * @brief Query the current driver mode on the serial task.
 * @param[in] ControllerId Configured controller handle.
 * @param[out] ControllerModePtr Non-null storage for the actual mode.
 * @retval E_OK Driver supplied the mode.
 * @retval E_NOT_OK Invalid request or unavailable driver. Output unchanged.
 * @warning Invalid handles, null outputs and pre-init calls terminate through
 *          Det when development checks are enabled.
 * @see SWS_CANIF_00229
 */
Std_ReturnType
CanIf_GetControllerMode(uint8 ControllerId,
                        Can_ControllerStateType *ControllerModePtr);

/**
 * @brief Close outstanding writes and forward a driver bus-off event.
 * @param[in] ControllerId Configured controller that has stopped.
 * @pre The driver has canceled the mailbox. Serialize controller events.
 * @note Notify the configured upper layer even if transmission was blocked.
 *       Invalid indications leave the channel unchanged.
 * @warning Invalid handles and pre-init calls terminate through
 *          Det when development checks are enabled.
 * @see SWS_CANIF_00218, SWS_CANIF_00724
 */
void CanIf_ControllerBusOff(uint8 ControllerId);

/**
 * @brief Record a controller transition confirmed by the driver.
 *
 * @param[in] ControllerId Configured controller handle.
 * @param[in] ControllerMode CAN_CS_STARTED, CAN_CS_STOPPED or CAN_CS_SLEEP.
 * @pre Stop the controller before sleep. Serialize all driver events.
 * @note Sleep selects CANIF_OFFLINE. A stop blocks real and simulated Tx
 *       with CANIF_TX_OFFLINE and fails each outstanding write once.
 * @warning Uninitialized or invalid calls leave the state unchanged and
 *          stop execution if development detection is on.
 * @note Deliver each valid indication to the configured upper layer after
 *       local state changes and any failed transmission confirmations.
 * @see SWS_CANIF_00699, SWS_CANIF_00711
 */
void CanIf_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode);

#if (CANIF_SET_BAUDRATE_API) == STD_ON
/**
 * @brief Forward a baud rate selection to the configured driver.
 * @param[in] ControllerId Configured CanIf controller handle.
 * @param[in] BaudRateConfigID Profile ID validated by the CAN driver.
 * @retval E_OK The driver accepted the change.
 * @retval E_NOT_OK CanIf is uninitialized or the request was rejected.
 * @note Call from task context. Serialize calls for the same controller.
 * @warning With development checks enabled, invalid handles and calls
 *          before initialization terminate through Det.
 * @see SWS_CANIF_00867, SWS_CANIF_00868, SWS_CANIF_00869
 */
Std_ReturnType CanIf_SetBaudrate(uint8 ControllerId, uint16 BaudRateConfigID);
#endif /* (CANIF_SET_BAUDRATE_API) == STD_ON */

/**
 * @brief Select a PDU mode for the started controller.
 *
 * @param[in] ControllerId Configured controller handle.
 * @param[in] PduModeRequest Requested mode, subject to configured support.
 * @retval E_OK The mode was applied.
 * @retval E_NOT_OK The request was rejected. The previous mode is retained.
 * @note Close ingress and drain writes before a planned mode change.
 * @warning With development detection on, an uninitialized module, invalid
 *          controller or unsupported mode stops execution through Det.
 * @see SWS_CANIF_00008
 */
Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest);

/**
 * @brief Read the PDU mode independently of the controller mode.
 * @param[in] ControllerId Configured controller handle.
 * @param[out] PduModePtr Non-null storage for the current PDU mode.
 * @retval E_OK Mode stored.
 * @retval E_NOT_OK Invalid request or uninitialized CanIf. Output unchanged.
 * @warning Invalid handles, null outputs and pre-init calls terminate through
 *          Det when development checks are enabled.
 * @see SWS_CANIF_00009
 */
Std_ReturnType CanIf_GetPduMode(uint8 ControllerId,
                                CanIf_PduModeType *PduModePtr);

#if (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON
/**
 * @brief Poll successful writes without consuming the result.
 * @param[in] ControllerId Configured controller handle.
 * @retval CANIF_TX_RX_NOTIFICATION A write completed since the last start.
 * @retval CANIF_NO_NOTIFICATION No completion or invalid request.
 * @note Call at task level. A stop or bus-off clears the history.
 * @warning Invalid handles and pre-init calls terminate through
 *          Det when development checks are enabled.
 * @see SWS_CANIF_00734, SWS_CANIF_00739
 */
CanIf_NotifStatusType CanIf_GetTxConfirmationState(uint8 ControllerId);
#endif /* (CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) == STD_ON */

/**
 * @brief Filter a received frame and dispatch a match to LSduR.
 *
 * @param[in] Mailbox Non-null pointer to the driver mailbox containing the
 *                    controller handle, HRH and encoded CAN ID.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload.
 *                       SduLength counts available bytes, excluding metadata.
 * @note Reentrant. The serial host does not exercise concurrent calls.
 *       CanIf borrows both arguments and the payload read-only
 *       until return. On the selected HRH an exact ID takes precedence
 *       over a range. A length failure never selects another filter.
 *       A match forwards the actual byte count, up to 8 or 64 for FD.
 *       On CAN_ID_32 routes, the synchronous indication borrows the
 *       encoded mailbox ID in platform order, separate from the payload.
 * @warning Invalid arguments or uninitialized access stop execution when
 *          development detection is on. A matched length outside the allowed
 *          range always raises a runtime error and drops the frame.
 * @see SWS_CANIF_00006, SWS_CANIF_00848, SWS_CANIF_00851
 */
void CanIf_RxIndication(const Can_HwType *Mailbox,
                        const PduInfoType *PduInfoPtr);

#if (CANIF_TX_PDU_COUNT) > 0u
/**
 * @brief Submit a Classical CAN or CAN FD frame for real or simulated Tx.
 *
 * @param[in] TxPduId CanIf transmit handle for the selected HTH and CAN ID.
 * @param[in] PduInfoPtr Descriptor borrowed until return. Only pull routes
 *                       accept a null SDU. Supplied bytes are sent directly.
 *                       SduLength is 1 to the configured maximum, at most
 *                       8 bytes for Classical CAN or 64 for CAN FD.
 *                       CAN_ID_32 routes also borrow four readable bytes
 *                       at MetaDataPtr in platform order until return.
 * @retval E_OK Driver accepted the write or CanIf confirmed it inline.
 * @retval E_NOT_OK Invalid request, inactive channel or driver rejection.
 * @note Reentrant for different TxPduId values only. Requires CAN_CS_STARTED.
 *       CANIF_ONLINE allows one outstanding hardware write per handle.
 *       CANIF_TX_OFFLINE_ACTIVE confirms immediately without a driver call.
 * @warning Invalid length raises a runtime report. Development errors
 *          terminate execution on the host when detection is enabled.
 * @see SWS_CANIF_00005, SWS_CANIF_00072
 */
Std_ReturnType CanIf_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/**
 * @brief Fetch the current payload synchronously from LSduR.
 * @param[in] TxPduId Local software handle saved by the driver.
 * @param[in,out] PduInfoPtr Borrow the caller's non-null descriptor and
 *                           non-null writable SDU until return. SduLength
 *                           gives capacity in bytes on entry and bytes
 *                           copied on success.
 * @retval E_OK Payload delivered. Caller metadata is untouched.
 * @retval E_NOT_OK Rejected. The host leaves descriptor and SDU unchanged.
 * @note Reentrant for different handles only. No confirmation is generated.
 * @warning Development errors terminate execution with host DET enabled.
 * @see SWS_CANIF_00883, SWS_CANIF_00884, SWS_CANIF_00885
 */
Std_ReturnType CanIf_TriggerTransmit(PduIdType TxPduId,
                                     PduInfoType *PduInfoPtr);
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

/**
 * @brief Complete an outstanding write and forward success to LSduR.
 *
 * @param[in] CanTxPduId Software handle saved by Can_Write.
 * @note Reentrant driver callback. The host serializes all completions.
 *       Ignore a valid handle without an outstanding write. Offline
 *       completions release the handle without forwarding success.
 * @warning Invalid handles and uninitialized calls cannot reach LSduR.
 *          Development detection terminates execution on the host.
 * @see SWS_CANIF_00007
 */
void CanIf_TxConfirmation(PduIdType CanTxPduId);
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#endif /* CANIF_H */
