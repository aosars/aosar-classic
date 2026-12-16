/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf.h
 * @brief Declare controller indications, PDU mode control and reception.
 */

#ifndef CANIF_H
#define CANIF_H

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Reporting module ID for Det. */
#define CANIF_MODULE_ID 60u

/** @name CanIf diagnostic codes
 * Only invalid length is a runtime error.
 * @{ */
#define CANIF_E_PARAM_CANID         10u
#define CANIF_E_PARAM_HOH           12u
#define CANIF_E_PARAM_CONTROLLERID  15u
#define CANIF_E_PARAM_POINTER       20u
#define CANIF_E_PARAM_CTRLMODE      21u
#define CANIF_E_PARAM_PDU_MODE      22u
#define CANIF_E_UNINIT              30u
#define CANIF_E_INVALID_DATA_LENGTH 61u
#define CANIF_E_INIT_FAILED         80u
/** @} */

/** @brief Opaque configuration type for the CanIf initialization service. */
typedef struct CanIf_ConfigType CanIf_ConfigType;

/**
 * @brief PDU mode on the single host channel. Transmission is unavailable.
 * @see SWS_CANIF_00137
 */
typedef enum
{
    CANIF_OFFLINE = 0x00,           /**< Block reception. */
    CANIF_TX_OFFLINE = 0x01,        /**< Permit reception when started. */
    CANIF_TX_OFFLINE_ACTIVE = 0x02, /**< Unsupported by the host. */
    CANIF_ONLINE = 0x03             /**< Also permits reception when started. */
} CanIf_PduModeType;

/**
 * @brief Validate receive filters and set the channel offline.
 *
 * @param[in] ConfigPtr Pass NULL_PTR to select the pre-compile table.
 * @pre Keep ingress closed until startup and mode selection are complete.
 * @note An invalid selection or table leaves CanIf uninitialized and
 *       triggers a terminating Det report if development detection is on.
 * @see SWS_CANIF_00001
 */
void CanIf_Init(const CanIf_ConfigType *ConfigPtr);

/**
 * @brief Reset the controller state and PDU mode and disable reception.
 *
 * @pre Close ingress and complete all callbacks before teardown.
 * @note A call before initialization leaves the state unchanged and
 *       triggers a terminating Det report if development detection is on.
 * @see SWS_CANIF_91002
 */
void CanIf_DeInit(void);

/**
 * @brief Record a controller transition confirmed by the driver.
 *
 * @param[in] ControllerId Configured controller handle.
 * @param[in] ControllerMode CAN_CS_STARTED, CAN_CS_STOPPED or CAN_CS_SLEEP.
 * @note Serialize transitions with reception. Sleep selects CANIF_OFFLINE.
 *       A stop changes CANIF_ONLINE to CANIF_TX_OFFLINE.
 * @warning Uninitialized or invalid calls leave the state unchanged and
 *          stop execution if development detection is on.
 * @see SWS_CANIF_00699
 */
void CanIf_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode);

/**
 * @brief Select a PDU mode for the started controller.
 *
 * @param[in] ControllerId Configured controller handle.
 * @param[in] PduModeRequest CANIF_OFFLINE, CANIF_TX_OFFLINE or CANIF_ONLINE.
 * @retval E_OK The mode was applied.
 * @retval E_NOT_OK The request was rejected. The previous mode is retained.
 * @note Call between indications with host ingress closed.
 * @warning With development detection on, an uninitialized module, invalid
 *          controller or unsupported mode stops execution through Det.
 * @see SWS_CANIF_00008
 */
Std_ReturnType CanIf_SetPduMode(uint8 ControllerId,
                                CanIf_PduModeType PduModeRequest);

/**
 * @brief Filter a received frame and dispatch a match to LSduR.
 *
 * @param[in] Mailbox Non-null pointer to the driver mailbox containing the
 *                    controller handle, HRH and encoded CAN ID.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload.
 *                       SduLength counts available bytes, excluding metadata.
 * @note Reentrant. The serial host does not exercise concurrent calls.
 *       CanIf borrows both arguments and the payload read-only
 *       until return. Inactive reception, FD or extended frames and filter
 *       misses cause no dispatch. A match forwards the actual byte count.
 * @warning Invalid arguments or uninitialized access stop execution when
 *          development detection is on. A matched length outside the allowed
 *          range always raises a runtime error and drops the frame.
 * @see SWS_CANIF_00006
 */
void CanIf_RxIndication(const Can_HwType *Mailbox,
                        const PduInfoType *PduInfoPtr);

#endif /* CANIF_H */
