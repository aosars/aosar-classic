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
 * @file Com.h
 * @brief Declare Com signal services and I-PDU group control.
 */

#ifndef COM_H
#define COM_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Reporting module ID for Det. */
#define COM_MODULE_ID 50u

/** @name Development errors for lifecycle and signal services
 * @{ */
#define COM_E_PARAM         0x01u
#define COM_E_UNINIT        0x02u
#define COM_E_PARAM_POINTER 0x03u
#define COM_E_INIT_FAILED   0x04u
/** @} */

/** @name Runtime errors
 * Skipped TP transmissions and lost retained IF buffers are distinct.
 * Classical CAN and CAN FD do not enable retained IF buffers.
 * @see SWS_Com_91015
 * @{ */
#define COM_E_SKIPPED_TRANSMISSION 0x05u
#define COM_E_IPDU_LOST            0x06u
/** @} */

/** @name Signal service results
 * The serial host never returns COM_BUSY.
 * @{ */
#define COM_SERVICE_NOT_AVAILABLE 0x80u
#define COM_BUSY                  0x81u
/** @} */

/**
 * @brief Application signal handle in the shared receive and transmit range.
 * @see SWS_Com_00820
 */
typedef uint16 Com_SignalIdType;

/**
 * @brief Signal group handle, independent of I-PDU groups.
 * @see SWS_Com_00821
 */
typedef uint16 Com_SignalGroupIdType;

/**
 * @brief Zero-based I-PDU group handle.
 * @see SWS_Com_00822
 */
typedef uint16 Com_IpduGroupIdType;

/* MISRA C:2025 D4.5 deviation. AUTOSAR specifies both the COM_INIT
 * status and the Com_Init service. Renaming either would break callers. */
/**
 * @brief Availability of the Com services.
 * @see SWS_Com_00819
 */
typedef enum
{
    COM_UNINIT = 0, /**< Reset, failed initialization or deinitialized. */
    COM_INIT        /**< All configured I-PDUs and signals are ready. */
} Com_StatusType;

/** @brief Opaque configuration type for the Com initialization interface. */
typedef struct Com_ConfigType Com_ConfigType;

/** @brief Metadata support defaults to off.
 * @see ECUC_Com_10004 */
#ifndef COM_META_DATA_SUPPORT
#define COM_META_DATA_SUPPORT STD_OFF
#endif /* !defined(COM_META_DATA_SUPPORT) */

/** @brief A zero count omits TP transmit services and storage. */
#ifndef COM_TX_TP_COUNT
#define COM_TX_TP_COUNT 0u
#endif /* !defined(COM_TX_TP_COUNT) */

/** @brief A zero count omits TP receive services and storage. */
#ifndef COM_RX_TP_COUNT
#define COM_RX_TP_COUNT 0u
#endif /* !defined(COM_RX_TP_COUNT) */

/** @brief No Rx hooks unless the ECU specifies an application table. */
#ifndef COM_RX_CALLOUT_COUNT
#define COM_RX_CALLOUT_COUNT 0u
#endif /* !defined(COM_RX_CALLOUT_COUNT) */

#if (COM_RX_CALLOUT_COUNT) > 0
/**
 * @brief Filter one complete frame or TP SDU before unpacking.
 * @param[in] PduId Local receive handle of a started I-PDU.
 * @param[in] PduInfoPtr Non-null borrowed descriptor. The full SduLength
 *            bytes and any configured metadata are read-only until return.
 * @retval TRUE Process the frame.
 * @retval FALSE Drop a frame or apply TP invalid actions after the shared
 *               deadline reset.
 * @note Runs synchronously outside SchM in the receive indication caller's
 *       context. Do not block or retain pointers. The host is serial.
 *       Shared hooks must tolerate concurrent calls for different handles.
 *       Only Com_SendSignal, Com_SendSignalGroup, Com_TriggerIPDUSend and
 *       Com_TriggerIPDUSendWithMetaData may be called. Prevent cycles.
 * @see SWS_Com_00700, SWS_Com_00816, SWS_Com_00381, ECUC_Com_00387
 */
typedef boolean (*Com_RxIpduCalloutType)(PduIdType PduId,
                                         const PduInfoType *PduInfoPtr);

/** @brief Application-owned Rx hooks in ECU order, all non-null. */
extern const Com_RxIpduCalloutType Com_RxIpduCallouts[COM_RX_CALLOUT_COUNT];
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */

/** @brief Omitted Rx notification tables have no application slots. */
#ifndef COM_RX_ACK_CALLBACK_COUNT
#define COM_RX_ACK_CALLBACK_COUNT 0u
#endif /* !defined(COM_RX_ACK_CALLBACK_COUNT) */
#ifndef COM_RX_INV_CALLBACK_COUNT
#define COM_RX_INV_CALLBACK_COUNT 0u
#endif /* !defined(COM_RX_INV_CALLBACK_COUNT) */
#ifndef COM_RX_TIMEOUT_CALLBACK_COUNT
#define COM_RX_TIMEOUT_CALLBACK_COUNT 0u
#endif /* !defined(COM_RX_TIMEOUT_CALLBACK_COUNT) */

#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
/**
 * @brief Notify the application of a successful signal reception.
 * @param[in] ComUserCbkHandleId Configured user handle, including zero.
 * @note Runs outside SchM during indication or the next receive tick.
 *       Do not block, reenter scheduling or change the controller lifecycle.
 * @see SWS_Com_91019
 */
typedef void (*Com_RxAckCallbackType)(CbkHandleIdType ComUserCbkHandleId);

/** @brief Application callbacks in ECU order. All entries must be bound. */
extern const Com_RxAckCallbackType
    Com_RxAckCallbacks[COM_RX_ACK_CALLBACK_COUNT];
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */

#if (COM_RX_INV_CALLBACK_COUNT) > 0u
/**
 * @brief Report an invalid reception without publishing the invalid value.
 * @param[in] ComUserCbkHandleId Configured user handle, including zero.
 * @note Runs outside SchM during indication or the next receive tick.
 *       Do not block, reenter scheduling or change the controller lifecycle.
 * @see SWS_Com_91021
 */
typedef void (*Com_RxInvCallbackType)(CbkHandleIdType ComUserCbkHandleId);

/** @brief Application callbacks in ECU order. All entries must be bound. */
extern const Com_RxInvCallbackType
    Com_RxInvCallbacks[COM_RX_INV_CALLBACK_COUNT];
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */

#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
/**
 * @brief Observe a receive timeout after the configured data action.
 * @param[in] ComUserCbkHandleId User handle independent of the signal ID.
 * @note Called outside SchM. Do not block, reenter the scheduler or
 *       change the controller lifecycle.
 * @see SWS_Com_91020
 */
typedef void (*Com_RxTimeoutCallbackType)(CbkHandleIdType ComUserCbkHandleId);

/** @brief Application functions in ECU order. All entries must be bound. */
extern const Com_RxTimeoutCallbackType
    Com_RxTimeoutCallbacks[COM_RX_TIMEOUT_CALLBACK_COUNT];
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */

/** @brief Existing ECUs omit the optional Tx success callback table. */
#ifndef COM_TX_ACK_CALLBACK_COUNT
#define COM_TX_ACK_CALLBACK_COUNT 0u
#endif /* !defined(COM_TX_ACK_CALLBACK_COUNT) */

#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
/**
 * @brief Acknowledge a successful signal or signal group transmission.
 * @param[in] ComUserCbkHandleId Application handle, including zero.
 * @note Synchronous outside TxIPdu in the serial confirmation caller or,
 *       for inline results, in the Tx task after PduR returns E_OK.
 *       Signal writes are allowed. Do not block, reenter scheduling or
 *       change the controller lifecycle. Each periodic success or completed
 *       N-Times request notifies once.
 * @see SWS_Com_91016, SWS_Com_00883
 */
typedef void (*Com_TxAckCallbackType)(CbkHandleIdType ComUserCbkHandleId);

/** @brief Application functions in ECU order. All entries must be bound. */
extern const Com_TxAckCallbackType
    Com_TxAckCallbacks[COM_TX_ACK_CALLBACK_COUNT];
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */

/** @brief Default to no timeout callbacks, including Dem-only ECUs. */
#ifndef COM_TX_TIMEOUT_CALLBACK_COUNT
#define COM_TX_TIMEOUT_CALLBACK_COUNT 0u
#endif /* !defined(COM_TX_TIMEOUT_CALLBACK_COUNT) */

#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
/**
 * @brief Notify the application synchronously when a transmit deadline expires.
 * @param[in] ComUserCbkHandleId User handle of the affected signal. Zero is
 *            valid and the handle is independent of the signal ID.
 * @note Called by the serial transmit task outside exclusive areas. Do not
 *       block, reenter scheduling or change the controller lifecycle.
 *       Com_SendSignal() may queue a request for the next tick.
 * @see SWS_Com_91018
 */
typedef void (*Com_TxTimeoutCallbackType)(CbkHandleIdType ComUserCbkHandleId);

/** @brief Application functions in ECU order. Every entry must be non-null. */
extern const Com_TxTimeoutCallbackType
    Com_TxTimeoutCallbacks[COM_TX_TIMEOUT_CALLBACK_COUNT];
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */

/**
 * @brief Load initial values and start only ungrouped I-PDUs.
 *
 * @param[in] config Pass NULL_PTR to select the pre-compile table.
 * @pre Stop communication and complete all active calls before startup.
 * @note Non-reentrant. The serial host task owns initialization.
 * @warning Invalid configuration leaves Com uninitialized. Development
 *          detection reports COM_E_INIT_FAILED to Det and stops execution.
 * @see SWS_Com_00432
 */
void Com_Init(const Com_ConfigType *config);

/**
 * @brief Disable signal services and scheduling until the next Com_Init().
 *
 * @pre Drain or abort driver writes, finish all retained copies and
 *      active calls. No old completion may reach a new initialization.
 * @note Non-reentrant. The serial host task owns teardown.
 * @warning If already uninitialized, Com leaves the state unchanged.
 *          Development detection reports COM_E_UNINIT and stops execution.
 * @see SWS_Com_00130
 */
void Com_DeInit(void);

/**
 * @brief Read the current module status.
 * @retval COM_INIT Initialization completed successfully.
 * @retval COM_UNINIT Com is not ready, including before the first init.
 * @note Synchronous and reentrant. No initialization or reporting required.
 * @see SWS_Com_00194
 */
Com_StatusType Com_GetStatus(void);

/**
 * @brief Start a group without resetting already active I-PDUs.
 * @param[in] IpduGroupId Configured receive or transmit group.
 * @param[in] initialize TRUE restores initial data on activation.
 *                       FALSE preserves buffered values.
 * @note Synchronous. Serialize calls for the same group.
 * @warning Invalid handles and uninitialized access are ignored. Development
 *          detection reports the error and stops execution.
 * @see SWS_Com_91001
 */
void Com_IpduGroupStart(Com_IpduGroupIdType IpduGroupId, boolean initialize);

/**
 * @brief Stop I-PDUs that lose their last active group.
 * @param[in] IpduGroupId Configured receive or transmit group.
 * @note Synchronous. Serialize calls for the same group. A stopped I-PDU
 *       retains data but discards pending Com requests and deadlines.
 *       On the last stop, deliver configured Tx error callbacks for
 *       unconfirmed user triggers before returning, outside TxIPdu.
 *       A callback can start another group without losing notifications.
 * @warning Invalid handles and uninitialized access are ignored. Development
 *          detection reports the error and stops execution.
 * @see SWS_Com_91002, SWS_Com_00479, SWS_Com_91017
 */
void Com_IpduGroupStop(Com_IpduGroupIdType IpduGroupId);

/**
 * @brief Enable reception monitoring without reloading active deadlines.
 * @param[in] IpduGroupId Configured group. Ignore stopped and Tx groups.
 * @note Synchronous. Serialize calls for the same group.
 * @warning Uninitialized access or an invalid handle stops execution
 *          when development error detection is enabled.
 * @see SWS_Com_91004
 */
void Com_EnableReceptionDM(Com_IpduGroupIdType IpduGroupId);

/**
 * @brief Withdraw a group's monitoring request without stopping reception.
 * @param[in] IpduGroupId Configured group. Ignore stopped and Tx groups.
 * @note Synchronous. Other enabled groups keep shared deadlines active.
 *       Serialize calls for the same group.
 * @warning Uninitialized access or an invalid handle stops execution
 *          when development error detection is enabled.
 * @see SWS_Com_91003
 */
void Com_DisableReceptionDM(Com_IpduGroupIdType IpduGroupId);

/**
 * @brief Receive complete signals according to the I-PDU processing mode.
 *
 * @param[in] RxPduId Com receive I-PDU handle selected by PduR.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload of
 *                       SduLength readable bytes. Borrow the descriptor
 *                       through return. Only a retained IF route keeps the
 *                       payload available until PduR_ComReleaseRxBuffer.
 *                       Configured routes also require four readable
 *                       CAN_ID_32 bytes at MetaDataPtr in platform order.
 * @note Reentrant only for different RxPduId values. The serial host
 *       does not exercise concurrent calls. IMMEDIATE publishes on arrival
 *       or after a successful asynchronous copy.
 *       DEFERRED stages accepted values for Com_MainFunctionRx_Host().
 *       A configured Rx callout sees the full frame outside SchM. A veto
 *       refreshes only active I-PDU monitoring and preserves pending data.
 *       Stopped I-PDUs, incomplete signals, cleared update bits and
 *       filter misses preserve previously accepted values.
 * @warning An uninitialized module, invalid handle or null pointer prevents
 *          the update and stops execution if development detection is on.
 * @see SWS_Com_00123, SWS_Com_00700, SWS_Com_00816
 */
void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

#if (COM_RX_TP_COUNT) > 0
/**
 * @brief Reserve one buffered TP reception without consuming the preview.
 * @param[in] id Com receive handle configured for TP.
 * @param[in] info Caller-owned preview borrowed until return. May be NULL_PTR
 * if neither data nor addressing is supplied. Nonempty data requires a
 * payload pointer. Supply all configured address bytes at MetaDataPtr.
 * @param[in] TpSduLength Total payload bytes, zero if unknown.
 * @param[out] bufferSizePtr Caller-owned length, non-null. Receives the full
 * capacity in bytes on success only. No input or output pointer is retained.
 * @retval BUFREQ_OK Reserved until the end indication or final group stop.
 * @retval BUFREQ_E_OVFL The declared length exceeds the configured capacity.
 * @retval BUFREQ_E_NOT_OK Stopped, busy or invalid request. No new session.
 * @note Synchronous. Serialize calls on the same I-PDU.
 * With DET enabled, development errors terminate the caller.
 * @see SWS_Com_00691, SWS_Com_00654, SWS_Com_00655, SWS_Com_00657,
 *      SWS_Com_00721, SWS_Com_00818, SWS_Com_00874
 */
BufReq_ReturnType Com_StartOfReception(PduIdType id, const PduInfoType *info,
                                       PduLengthType TpSduLength,
                                       PduLengthType *bufferSizePtr);

/**
 * @brief Append one segment or query the remaining capacity.
 * @param[in] id Com receive handle with an active TP session.
 * @param[in] info Non-null caller descriptor borrowed for this call.
 * SduDataPtr supplies SduLength readable bytes disjoint from Com storage.
 * For a zero-byte query SduDataPtr may be NULL_PTR.
 * @param[out] bufferSizePtr Non-null caller storage for remaining bytes,
 * written only on success.
 * @retval BUFREQ_OK All bytes copied or capacity returned.
 * @retval BUFREQ_E_NOT_OK Invalid request. No bytes copied or cursor change.
 * @note Synchronous. Serialize calls on the same I-PDU.
 * With DET enabled, development errors terminate the caller.
 * @see SWS_Com_00692, SWS_Com_00782
 */
BufReq_ReturnType Com_CopyRxData(PduIdType id, const PduInfoType *info,
                                 PduLengthType *bufferSizePtr);

/**
 * @brief End one TP reception. Ignore stopped or inactive sessions.
 * @param[in] id Com receive handle configured for TP.
 * @param[in] result E_OK for a complete SDU or E_NOT_OK on failure.
 * A known length mismatch counts as failure. Only success refreshes shared
 * monitoring and invokes the hook. Failure or veto applies invalid actions.
 * @note Serialize each session through return. Distinct handles may overlap.
 * After a stop drain old callbacks before starting another session.
 * With DET enabled, development errors terminate the caller.
 * @see SWS_Com_00650, SWS_Com_00935, SWS_Com_00720, SWS_Com_00838,
 *      SWS_Com_00839, SWS_Com_00882
 */
void Com_TpRxIndication(PduIdType id, Std_ReturnType result);
#endif /* (COM_RX_TP_COUNT) > 0 */

/**
 * @brief Read the published value or the last group snapshot.
 *
 * @param[in] SignalId Receive handle outside serialized groups.
 * @param[out] SignalDataPtr Non-null, aligned pointer to one writable object
 *                           of the configured type. For UINT8_N provide a
 *                           buffer of at least ComSignalLength bytes.
 * @retval E_OK The signal value was copied to the caller.
 * @retval COM_SERVICE_NOT_AVAILABLE A stopped I-PDU still supplies the last or
 *         initial value. Invalid calls leave the output unchanged.
 * @warning With development detection enabled, an uninitialized module,
 *          invalid handle or null output triggers a non-returning Det report.
 * @note Reentrant. The serial host reads between injections and does not
 *       exercise concurrent calls.
 * @note Com_ReceiveSignalGroup() refreshes the shared member snapshot.
 * @see SWS_Com_00198
 */
uint8 Com_ReceiveSignal(Com_SignalIdType SignalId, void *SignalDataPtr);

/**
 * @brief Read a published dynamic array or group snapshot and its length.
 * @param[in] SignalId Configured UINT8_DYN receive handle.
 * @param[out] SignalDataPtr Writable buffer, non-null even at zero capacity.
 * @param[in,out] Length Non-null pointer to a writable uint32. Supply the
 *                       available bytes on each call. Receive the value length
 *                       in bytes, which may exceed the supplied capacity.
 * @pre Keep the buffer and length object valid and disjoint until return.
 *      The buffer must hold at least the input capacity in bytes.
 * @retval E_OK Complete value copied.
 * @retval E_NOT_OK Insufficient capacity, even for a stopped I-PDU. Only
 *         Length is updated. Check the buffer capacity before retrying.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or stopped I-PDU.
 *         Invalid calls leave both outputs unchanged. With enough space,
 *         a stopped I-PDU still supplies its buffered value and length.
 * @note Synchronous and reentrant. Neither pointer is retained.
 * @note Com_ReceiveSignalGroup() refreshes the shared member snapshot.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00690, SWS_Com_00711, SWS_Com_00712, SWS_Com_00724
 */
uint8 Com_ReceiveDynSignal(Com_SignalIdType SignalId, void *SignalDataPtr,
                           uint32 *Length);

/**
 * @brief Snapshot the last published group for subsequent member reads.
 * @param[in] SignalGroupId Receive group configured for shadow access.
 * @retval E_OK Snapshot updated.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or stopped I-PDU.
 *         Stopped I-PDUs still supply their last or initial values.
 *         Invalid calls leave the snapshot unchanged.
 * @note Synchronous and reentrant. Members share one snapshot per group.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00201, SWS_Com_00051, SWS_Com_00461
 */
uint8 Com_ReceiveSignalGroup(Com_SignalGroupIdType SignalGroupId);

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
/**
 * @brief Copy one complete published group in wire order, including gaps.
 * @param[in] SignalGroupId Receive group configured for array access.
 * @param[out] SignalGroupArrayPtr Non-null buffer for ArrayLength bytes.
 *             Invalid calls leave it unchanged.
 * @retval E_OK Group copied.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or stopped I-PDU.
 *         Stopped I-PDUs still supply the last or initial bytes.
 * @note Synchronous and reentrant.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00854, SWS_Com_00855, SWS_Com_00856, SWS_Com_00857
 */
uint8 Com_ReceiveSignalGroupArray(Com_SignalGroupIdType SignalGroupId,
                                  uint8 *SignalGroupArrayPtr);
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */

#if (COM_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Read a signal and its published or shadow ID together.
 * @param[in] SignalId Receive handle outside serialized groups.
 * @param[out] SignalDataPtr Non-null object as for Com_ReceiveSignal().
 * @param[out] MetaDataPtr Non-null output for the configured metadata
 *             (four CAN_ID_32 bytes or 1, 2, 4 or 5 TP address bytes),
 *             separate from the signal. Both outputs are borrowed until return.
 * @retval E_OK Copied the value and ID from the same snapshot.
 * @retval COM_SERVICE_NOT_AVAILABLE Stopped reads still copy both outputs.
 *         Invalid calls including fixed routes leave both unchanged.
 * @note Reentrant, nonblocking task or callback read on the serial host.
 *       Concurrent calls are untested. Development errors halt with DET enabled.
 * @see SWS_Com_91005, SWS_Com_00888
 */
uint8 Com_ReceiveSignalWithMetaData(Com_SignalIdType SignalId,
                                    void *SignalDataPtr, uint8 *MetaDataPtr);

/**
 * @brief Read a dynamic signal and its published or shadow ID together.
 * @param[in] SignalId Dynamic receive handle outside serialized groups.
 * @param[out] SignalDataPtr Non-null buffer with at least *Length writable bytes.
 * @param[in,out] Length Non-null byte capacity on entry, actual size on return.
 * @param[out] MetaDataPtr Non-null output for the configured metadata
 *             (four CAN_ID_32 bytes or 1, 2, 4 or 5 TP address bytes).
 * @retval E_OK Copied the bytes, length and ID from the same snapshot.
 * @retval E_NOT_OK Insufficient space. Only Length changes, even if stopped.
 * @retval COM_SERVICE_NOT_AVAILABLE Stopped reads still copy all outputs.
 *         Invalid calls including fixed routes leave all outputs unchanged.
 * @note Reentrant, nonblocking task or callback read on the serial host.
 *       Concurrent calls are untested. Supply disjoint caller storage
 *       until return. Development errors halt with DET enabled.
 * @see SWS_Com_91006
 */
uint8 Com_ReceiveDynSignalWithMetaData(Com_SignalIdType SignalId,
                                       void *SignalDataPtr, uint32 *Length,
                                       uint8 *MetaDataPtr);

/**
 * @brief Refresh all shadow members and return the captured ID.
 * @param[in] SignalGroupId Receive group with shadow access.
 * @param[out] MetaDataPtr Non-null output for the configured metadata
 *             (four CAN_ID_32 bytes or 1, 2, 4 or 5 TP address bytes),
 *             borrowed from the caller until return.
 * @retval E_OK Updated the shared shadow and copied its ID.
 * @retval COM_SERVICE_NOT_AVAILABLE Stopped reads still refresh both.
 *         Invalid calls including fixed routes change neither.
 * @note Reentrant, nonblocking task or callback read on the serial host.
 *       Concurrent calls are untested. Development errors halt with DET enabled.
 * @see SWS_Com_91007
 */
uint8 Com_ReceiveSignalGroupWithMetaData(Com_SignalGroupIdType SignalGroupId,
                                         uint8 *MetaDataPtr);

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
/**
 * @brief Read the complete serialized group and its published ID.
 * @param[in] SignalGroupId Receive group with array access.
 * @param[out] SignalGroupArrayPtr Non-null output for ArrayLength bytes,
 *             including gaps.
 * @param[out] MetaDataPtr Non-null output for the configured metadata
 *             (four CAN_ID_32 bytes or 1, 2, 4 or 5 TP address bytes).
 * @retval E_OK Copied the array and ID from the same snapshot.
 * @retval COM_SERVICE_NOT_AVAILABLE Stopped reads still copy both outputs.
 *         Invalid calls including fixed routes leave both unchanged.
 * @note Reentrant, nonblocking task or callback read on the serial host.
 *       Concurrent calls are untested. Supply disjoint caller storage
 *       until return. Development errors halt with DET enabled.
 * @see SWS_Com_91008
 */
uint8 Com_ReceiveSignalGroupArrayWithMetaData(
    Com_SignalGroupIdType SignalGroupId, uint8 *SignalGroupArrayPtr,
    uint8 *MetaDataPtr);
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/** @brief No Tx hooks unless the ECU specifies an application table. */
#ifndef COM_TX_CALLOUT_COUNT
#define COM_TX_CALLOUT_COUNT 0u
#endif /* !defined(COM_TX_CALLOUT_COUNT) */

#if (COM_TX_IPDU_COUNT) > 0u
#if (COM_TX_CALLOUT_COUNT) > 0
/**
 * @brief Process a private I-PDU at request, dispatch or NORMAL pull.
 * @param[in] PduId Started local transmit handle.
 * @param[in,out] PduInfoPtr Non-null private image borrowed until return.
 *                Only the SduLength payload bytes may change. Preserve the
 *                descriptor and optional metadata. Read only the configured
 *                address (four CAN_ID_32 bytes or 1, 2, 4 or 5 TP bytes).
 *                Edits affect the current dispatch or pull only. Entry
 *                edits are discarded.
 * @retval TRUE Accept this request or submission. Ignored for pulls.
 * @retval FALSE Veto this request or submission. Ignored for pulls.
 * @note Synchronous outside SchM in the caller's context or Tx task.
 *       Never block or retain pointers. Shared hooks must tolerate different
 *       handles. Integrators must exclude recursive trigger chains.
 *       Only Com_SendSignal, Com_SendSignalGroup, Com_TriggerIPDUSend and
 *       Com_TriggerIPDUSendWithMetaData are permitted. Never re-enter
 *       a non-reentrant service.
 * @see SWS_Com_00346, SWS_Com_00221, SWS_Com_00492, SWS_Com_00719
 * @see SWS_Com_00381, ECUC_Com_00387, ECUC_Com_00765
 */
typedef boolean (*Com_TxIpduCalloutType)(PduIdType PduId,
                                         PduInfoType *PduInfoPtr);

/** @brief Application-owned Tx hooks in ECU order, all non-null. */
extern const Com_TxIpduCalloutType Com_TxIpduCallouts[COM_TX_CALLOUT_COUNT];
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */

/**
 * @brief Select a configured transmit mode until the next signal evaluation.
 * @param[in] PduId Local transmit I-PDU handle.
 * @param[in] Mode TRUE selects ComTxModeTrue, FALSE selects ComTxModeFalse.
 * @note Reentrant for different I-PDUs. Switching a running I-PDU to DIRECT
 *       requests a send on the next tick. An unchanged selection has no effect.
 * @warning Development detection stops the host on uninitialized access,
 *          an invalid handle or an unconfigured selection.
 * @see SWS_Com_00784, SWS_Com_00582, SWS_Com_00881
 */
void Com_SwitchIpduTxMode(PduIdType PduId, boolean Mode);

/**
 * @brief Request one transmission of the committed I-PDU image.
 * @param[in] PduId Local transmit I-PDU handle.
 * @retval E_OK Request accepted for the next eligible Tx tick.
 * @retval E_NOT_OK Stopped or vetoed by the Tx hook. With DET off, also
 *                  uninitialized Com or an invalid handle.
 * @note Synchronous, non-reentrant. MDT may defer submission. This request
 *       neither commits group shadows nor starts a repetition sequence.
 * @warning Development detection stops the host on uninitialized access
 *          or an invalid handle. Stopped I-PDUs retain no request.
 * @see SWS_Com_00348, SWS_Com_00861, SWS_Com_00388, SWS_Com_00492
 */
Std_ReturnType Com_TriggerIPDUSend(PduIdType PduId);

#if (COM_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Request one transmission with temporary I-PDU metadata.
 * @param[in] PduId Local transmit I-PDU handle.
 * @param[in] MetaData Non-null caller storage borrowed until return. Supply
 *                     four CAN_ID_32 bytes in platform order or the configured
 *                     TP address (1, 2, 4 or 5 bytes).
 *                     A fixed-ID I-PDU consumes no bytes.
 * @retval E_OK Request accepted for the next eligible Tx tick.
 * @retval E_NOT_OK Stopped or vetoed by the Tx hook. With DET off, also
 *                  uninitialized Com, an invalid handle or a null pointer.
 * @warning Development detection stops the host on uninitialized access,
 *          an invalid handle or a null pointer.
 * @note Synchronous, non-reentrant on the serial host. Copies metadata
 *       under TxIPdu without waiting for the bus. Dispatch samples the
 *       payload. The last explicit request selects metadata for retries.
 * @see SWS_Com_00858, SWS_Com_00862, SWS_Com_00887, SWS_Com_00492
 */
Std_ReturnType Com_TriggerIPDUSendWithMetaData(PduIdType PduId,
                                               const uint8 *MetaData);
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/**
 * @brief Write a standalone signal or stage a member in its group shadow.
 *
 * @param[in] SignalId Transmit handle outside serialized groups.
 * @param[in] SignalDataPtr Non-null, aligned pointer to the configured
 *                          type. UINT8_N reads exactly ComSignalLength
 *                          bytes. Input is borrowed until return.
 * @retval E_OK Update accepted. Transmission may still fail.
 * @retval COM_SERVICE_NOT_AVAILABLE A stopped I-PDU buffers the value without
 *         triggering a send. Invalid calls leave the buffer unchanged.
 * @note Reentrant. The active mode determines when updates are sent.
 *       Group writes require a group commit. Plain writes retain the ID.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00197, SWS_Com_00061
 */
uint8 Com_SendSignal(Com_SignalIdType SignalId, const void *SignalDataPtr);

/**
 * @brief Update the dynamic tail and length in the I-PDU or group shadow.
 * @param[in] SignalId Configured UINT8_DYN transmit handle.
 * @param[in] SignalDataPtr Non-null input borrowed until return. If Length
 *                          does not exceed ComSignalLength, the buffer must
 *                          contain at least Length readable bytes.
 * @param[in] Length Actual byte count, possibly zero.
 * @retval E_OK Update accepted.
 * @retval E_NOT_OK Length exceeds ComSignalLength. No input bytes are
 *                  read and no update is made.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or stopped I-PDU.
 *         A stopped I-PDU buffers a valid update without triggering a send.
 * @note Asynchronous and reentrant. Commit group writes with
 *       either group send service before transmission.
 * @warning Development detection stops the host on uninitialized access,
 *          a null input or an invalid handle.
 * @see SWS_Com_00627, SWS_Com_00757
 */
uint8 Com_SendDynSignal(Com_SignalIdType SignalId, const void *SignalDataPtr,
                        uint32 Length);

#if (COM_META_DATA_SUPPORT) == STD_ON
/**
 * @brief Write a signal and its persistent ID, or stage both in the shadow.
 * @param[in] SignalId Transmit handle outside serialized groups.
 * @param[in] SignalDataPtr Non-null configured object borrowed until return.
 *            UINT8_N requires ComSignalLength readable bytes.
 * @param[in] MetaDataPtr Non-null caller storage borrowed until return. Supply
 *            four CAN_ID_32 bytes in platform order or the configured
 *            TP address (1, 2, 4 or 5 bytes).
 * @retval E_OK Update accepted.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or missing slot. A stopped
 *         I-PDU retains a valid update but queues no transmission.
 * @note Asynchronous and reentrant. Scheduling follows Com_SendSignal().
 * @warning DET stops the host on invalid arguments or uninitialized access.
 * @see SWS_Com_91009, SWS_Com_00887
 */
uint8 Com_SendSignalWithMetaData(Com_SignalIdType SignalId,
                                 const void *SignalDataPtr,
                                 const uint8 *MetaDataPtr);

/**
 * @brief Update the dynamic signal and ID together, staging group members.
 * @param[in] SignalId Transmit UINT8_DYN handle outside serialized groups.
 * @param[in] SignalDataPtr Non-null input borrowed until return. Provide
 *            Length readable bytes when Length fits ComSignalLength.
 * @param[in] Length Actual byte count, possibly zero.
 * @param[in] MetaDataPtr Non-null caller storage borrowed until return. Supply
 *            four CAN_ID_32 bytes in platform order or the configured
 *            TP address (1, 2, 4 or 5 bytes).
 * @retval E_OK Update accepted.
 * @retval E_NOT_OK Excess length. Neither input is read or committed.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or missing slot. A stopped
 *         I-PDU retains a valid update but queues no transmission.
 * @note Asynchronous and reentrant. Scheduling follows Com_SendDynSignal().
 * @warning DET stops the host on invalid arguments or uninitialized access.
 * @see SWS_Com_91010, SWS_Com_00887
 */
uint8 Com_SendDynSignalWithMetaData(Com_SignalIdType SignalId,
                                    const void *SignalDataPtr, uint32 Length,
                                    const uint8 *MetaDataPtr);

/**
 * @brief Commit the shadow and override any staged ID.
 * @param[in] SignalGroupId Transmit group configured for shadow access.
 * @param[in] MetaDataPtr Non-null caller storage borrowed until return. Supply
 *            four CAN_ID_32 bytes in platform order or the configured
 *            TP address (1, 2, 4 or 5 bytes).
 * @retval E_OK Group and ID committed.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or missing slot. A stopped
 *         I-PDU retains a valid update but queues no transmission.
 * @note Asynchronous and reentrant. Scheduling follows Com_SendSignalGroup().
 * @warning DET stops the host on invalid arguments or uninitialized access.
 * @see SWS_Com_91011, SWS_Com_00887
 */
uint8 Com_SendSignalGroupWithMetaData(Com_SignalGroupIdType SignalGroupId,
                                      const uint8 *MetaDataPtr);

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
/**
 * @brief Commit the serialized group and its persistent ID together.
 * @param[in] SignalGroupId Transmit group configured for array access.
 * @param[in] SignalGroupArrayPtr Non-null ArrayLength bytes in wire order,
 *            including gaps, borrowed until return.
 * @param[in] MetaDataPtr Non-null caller storage borrowed until return. Supply
 *            four CAN_ID_32 bytes in platform order or the configured
 *            TP address (1, 2, 4 or 5 bytes).
 * @retval E_OK Group and ID committed.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or missing slot. A stopped
 *         I-PDU retains a valid update but queues no transmission.
 * @note Asynchronous and reentrant. See Com_SendSignalGroupArray().
 * @warning DET stops the host on invalid arguments or uninitialized access.
 * @see SWS_Com_91012, SWS_Com_00887
 */
uint8 Com_SendSignalGroupArrayWithMetaData(Com_SignalGroupIdType SignalGroupId,
                                           const uint8 *SignalGroupArrayPtr,
                                           const uint8 *MetaDataPtr);
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/**
 * @brief Write the invalid value to the I-PDU or group shadow.
 * @param[in] SignalId Transmit handle outside serialized groups.
 * @retval E_OK The invalid value was accepted.
 * @retval COM_SERVICE_NOT_AVAILABLE No invalid value, stopped I-PDU or invalid
 *         call. A stopped I-PDU buffers the value without triggering a send.
 * @note Reentrant. Scheduling and update bits follow Com_SendSignal().
 * @warning Development detection stops the host on uninitialized access or
 *          an invalid signal handle.
 * @see SWS_Com_00203, SWS_Com_00642, SWS_Com_00643
 */
uint8 Com_InvalidateSignal(Com_SignalIdType SignalId);

/**
 * @brief Commit the shadow values and any staged ID, then apply the trigger.
 * @param[in] SignalGroupId Transmit group configured for shadow access.
 * @retval E_OK Group committed.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or stopped I-PDU.
 *         Stopped I-PDUs retain the commit without triggering a send.
 * @note Asynchronous and reentrant. Serialize writers of the same group.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00200, SWS_Com_00050
 */
uint8 Com_SendSignalGroup(Com_SignalGroupIdType SignalGroupId);

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
/**
 * @brief Commit the complete serialized group and apply its trigger.
 * @param[in] SignalGroupId Transmit group configured for array access.
 * @param[in] SignalGroupArrayPtr Non-null input of ArrayLength bytes in wire
 *            order, including gaps. Borrowed until return.
 * @retval E_OK Group committed.
 * @retval COM_SERVICE_NOT_AVAILABLE Invalid call or stopped I-PDU.
 *         Stopped I-PDUs retain the commit without requesting transmission.
 * @note Asynchronous and reentrant.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00851, SWS_Com_00852, SWS_Com_00853
 */
uint8 Com_SendSignalGroupArray(Com_SignalGroupIdType SignalGroupId,
                               const uint8 *SignalGroupArrayPtr);
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */

/**
 * @brief Commit invalid members and consume any staged shadow ID.
 * @param[in] SignalGroupId Transmit signal group handle.
 * @retval E_OK Group committed.
 * @retval COM_SERVICE_NOT_AVAILABLE No invalid member, stopped I-PDU or
 *         invalid call. A stopped I-PDU still receives the commit.
 * @note Asynchronous and reentrant.
 * @warning Development detection stops the host on invalid arguments or
 *          uninitialized access.
 * @see SWS_Com_00557, SWS_Com_00645
 */
uint8 Com_InvalidateSignalGroup(Com_SignalGroupIdType SignalGroupId);

/**
 * @brief Copy a dispatched or independently requested transmit image.
 * @param[in] TxPduId Local NORMAL transmit I-PDU handle.
 * @param[in,out] PduInfoPtr Non-null descriptor with a non-null payload of
 *                SduLength writable bytes. On success SduLength holds the
 *                number of bytes copied. Caller storage is borrowed only
 *                until return. Caller metadata is untouched.
 * @retval E_OK Copied the edited image before configured bit clearing.
 * @retval E_NOT_OK Stopped I-PDU, short buffer or busy retained handle.
 *                  With DET off, also invalid calls. No descriptor or
 *                  output changes.
 * @note Synchronous. Serialize calls for the same I-PDU. A started
 *       I-PDU runs its pull hook even if the output is too small.
 *       A nested pull uses dispatch edits and the sampled persistent ID.
 *       The hook cannot veto delivery. MDT and queued sends are unaffected.
 *       A successful independent pull on a retained handle reserves its
 *       next confirmation. Return one result before pulling again.
 * @warning Invalid handles, null pointers and uninitialized calls stop
 *          execution when development error detection is enabled.
 * @see SWS_Com_00001, SWS_Com_00647, SWS_Com_00869, SWS_Com_00884
 * @see SWS_Com_00766, SWS_Com_00395, SWS_Com_00578, SWS_Com_00475
 */
Std_ReturnType Com_TriggerTransmit(PduIdType TxPduId, PduInfoType *PduInfoPtr);

#if (COM_TX_TP_COUNT) > 0
/**
 * @brief Copy one segment of the frozen TP transmit SDU.
 * @param[in] id Com transmit handle configured for TP.
 * @param[in] info Non-null descriptor borrowed for this call. SduDataPtr
 * supplies SduLength writable bytes disjoint from Com storage. It may be
 * null for a zero-byte state change or query. Metadata is not copied.
 * @param[in] retry Borrowed state or NULL_PTR for immediate release.
 * TpDataState must be TP_DATACONF, TP_DATARETRY or TP_CONFPENDING.
 * TxTpDataCnt rewinds bytes within the unconfirmed range.
 * @param[out] availableDataPtr Non-null caller storage for the remaining
 * byte count. Rejection leaves both outputs and the cursor unchanged.
 * @retval BUFREQ_OK Copied the full request or processed a query.
 * @retval BUFREQ_E_BUSY Insufficient remaining data.
 * @retval BUFREQ_E_NOT_OK Invalid request or no active transfer.
 * @note Synchronous and reentrant. DET stops on development errors.
 * @see SWS_Com_00693, SWS_Com_00783, SWS_COMTYPE_00027, SWS_Com_91014
 */
BufReq_ReturnType Com_CopyTxData(PduIdType id, const PduInfoType *info,
                                 const RetryInfoType *retry,
                                 PduLengthType *availableDataPtr);

/**
 * @brief Release an accepted TP image on its single final result.
 * @param[in] id Com transmit handle configured for TP.
 * @param[in] result E_OK for success or E_NOT_OK for failure.
 * @note Synchronous and reentrant, including inline completion. Drain old callbacks
 * before route reuse. Stopped sessions cannot credit a later transmission.
 * DET stops on development errors. Failed confirmations do not start Retry.
 * Success notifications run after release of the TP session.
 * @see SWS_Com_00725, SWS_Com_00937, SWS_Com_00662, SWS_Com_00883
 */
void Com_TpTxConfirmation(PduIdType id, Std_ReturnType result);
#endif /* (COM_TX_TP_COUNT) > 0 */

/**
 * @brief Process the result of an earlier I-PDU transmission.
 *
 * @param[in] TxPduId NORMAL transmit I-PDU handle selected by PduR.
 * @param[in] result E_OK for success or E_NOT_OK for failure.
 * @note Reentrant for different TxPduId values only. The host serializes
 *       callbacks with transmit scheduling. Success clears confirmation
 *       bits and stops monitoring, or restarts it for NONE-only I-PDUs.
 *       Neither result consumes a queued request. Success notifications
 *       run outside TxIPdu, including for inline completion.
 * @warning Invalid handles, invalid results and uninitialized calls stop
 *          execution with DET enabled. With DET off Com ignores these calls.
 * @see SWS_Com_00124, SWS_Com_91014, SWS_Com_00880, SWS_Com_00697
 */
void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);
#endif /* (COM_TX_IPDU_COUNT) > 0u */

#endif /* COM_H */
