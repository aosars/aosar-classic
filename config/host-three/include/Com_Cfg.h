/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.h
 * @brief Define Com pre-compile settings for the host-three ECU.
 */

#ifndef COM_CFG_H
#define COM_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Bind stop notifications for the group acceptance tests. */
#ifndef AOSAR_TEST_TX_STOP
#define AOSAR_TEST_TX_STOP STD_OFF
#endif /* !defined(AOSAR_TEST_TX_STOP) */
#if (AOSAR_TEST_TX_STOP) == STD_ON
#include "ComStack_Types.h"
#define COM_TX_ERROR_NOTIFICATION STD_ON
/**
 * @brief Report an unconfirmed user trigger on the final group stop.
 * @param[in] handle Application handle for this signal or signal group.
 * @note Synchronous outside TxIPdu. Serialize the same group.
 */
void Com_HostTxError(CbkHandleIdType handle);
#endif /* (AOSAR_TEST_TX_STOP) == STD_ON */

/** @brief Enable the CAN_ID_32 profile. */
#ifndef COM_META_DATA_SUPPORT
#define COM_META_DATA_SUPPORT STD_ON
#endif /* !defined(COM_META_DATA_SUPPORT) */

/** @brief Select the alternative transmit modes for host acceptance. */
#ifndef AOSAR_HOST_TX_MODES
#define AOSAR_HOST_TX_MODES STD_OFF
#endif /* !defined(AOSAR_HOST_TX_MODES) */

/* The reception fixture also exercises deferred CAN_ID_32 routes. */
#ifndef AOSAR_TEST_RX_METADATA
#define AOSAR_TEST_RX_METADATA STD_OFF
#endif /* !defined(AOSAR_TEST_RX_METADATA) */

/** @brief The reception fixture shares one application hook. */
#ifndef AOSAR_TEST_RX_CALLOUT
#define AOSAR_TEST_RX_CALLOUT STD_OFF
#endif /* !defined(AOSAR_TEST_RX_CALLOUT) */
#if (AOSAR_TEST_RX_CALLOUT) == STD_ON
#define COM_RX_CALLOUT_COUNT 1u
#elif (AOSAR_TEST_RX_CALLOUT) == STD_OFF
#define COM_RX_CALLOUT_COUNT 0u
#else
#error "Invalid AOSAR_TEST_RX_CALLOUT"
#endif /* (AOSAR_TEST_RX_CALLOUT) == STD_ON */

/** @brief Select host timing parameters for minimum delay acceptance. */
#ifndef AOSAR_HOST_TX_MDT
#define AOSAR_HOST_TX_MDT STD_OFF
#endif /* !defined(AOSAR_HOST_TX_MDT) */

#if (COM_META_DATA_SUPPORT) == STD_ON
#if (AOSAR_TEST_RX_METADATA) == STD_ON
#define COM_RX_METADATA_COUNT          7u
#define COM_RX_METADATA_DEFERRED_COUNT 4u
#define COM_RX_METADATA_SHADOW_COUNT   1u
#else
#define COM_RX_METADATA_COUNT 2u /**< ExtGroup and ExtWindow. */
#endif                           /* (AOSAR_TEST_RX_METADATA) == STD_ON */
#if (AOSAR_HOST_TX_MDT) == STD_ON
#define COM_TX_METADATA_COUNT 4u /**< Also exercise both Tx group formats. */
#define COM_TX_METADATA_SHADOW_COUNT 1u /**< FdRecordTx only. */
#else
#define COM_TX_METADATA_COUNT 2u /**< Command and FdStream. */
#endif                           /* (AOSAR_HOST_TX_MDT) == STD_ON */
#endif                           /* (COM_META_DATA_SUPPORT) == STD_ON */

/** @brief Select the N-Times routes without transmit update bits. */
#ifndef AOSAR_HOST_TX_N_TIMES
#define AOSAR_HOST_TX_N_TIMES STD_OFF
#endif /* !defined(AOSAR_HOST_TX_N_TIMES) */

/** @brief Select mixed and direct routes for Retry acceptance. */
#ifndef AOSAR_HOST_TX_RETRY
#define AOSAR_HOST_TX_RETRY STD_OFF
#endif /* !defined(AOSAR_HOST_TX_RETRY) */

/** @brief Select the explicit I-PDU send acceptance tables. */
#ifndef AOSAR_HOST_TX_TRIGGER
#define AOSAR_HOST_TX_TRIGGER STD_OFF
#endif /* !defined(AOSAR_HOST_TX_TRIGGER) */

/** @brief The trigger fixture adds a separate pull hook after the Tx hook. */
#ifndef AOSAR_TEST_TX_CALLOUT
#define AOSAR_TEST_TX_CALLOUT STD_OFF
#endif /* !defined(AOSAR_TEST_TX_CALLOUT) */
#if (AOSAR_TEST_TX_CALLOUT) == STD_ON
#if ((AOSAR_HOST_TX_TRIGGER) == STD_ON) || ((AOSAR_HOST_TX_MDT) == STD_ON)
#define COM_TX_CALLOUT_COUNT 2u
#else
#define COM_TX_CALLOUT_COUNT 1u
#endif /* Trigger or MDT timing profile */
#elif (AOSAR_TEST_TX_CALLOUT) == STD_OFF
#define COM_TX_CALLOUT_COUNT 0u
#else
#error "Invalid AOSAR_TEST_TX_CALLOUT"
#endif /* (AOSAR_TEST_TX_CALLOUT) == STD_ON */

/** @brief Opt in to successful Command and CAN FD transmissions. */
#ifndef AOSAR_HOST_TX_ACK
#define AOSAR_HOST_TX_ACK STD_OFF
#endif /* !defined(AOSAR_HOST_TX_ACK) */
#if (AOSAR_HOST_TX_ACK) == STD_ON
/** @brief Index zero receives Command. Index one receives CAN FD. */
#define COM_TX_ACK_CALLBACK_COUNT 2u
#elif (AOSAR_HOST_TX_ACK) == STD_OFF
#define COM_TX_ACK_CALLBACK_COUNT 0u
#else
#error "Invalid AOSAR_HOST_TX_ACK"
#endif /* (AOSAR_HOST_TX_ACK) == STD_ON */

/** @brief Transmit timeout notifications are off by default. */
#ifndef AOSAR_HOST_TX_NOTIFICATIONS
#define AOSAR_HOST_TX_NOTIFICATIONS STD_OFF
#endif /* !defined(AOSAR_HOST_TX_NOTIFICATIONS) */

#if (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON
/** @brief Application supplies the Command callback followed by FdByte. */
#define COM_TX_TIMEOUT_CALLBACK_COUNT 2u
#else
#define COM_TX_TIMEOUT_CALLBACK_COUNT 0u
#endif /* (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON */

/** @brief Optional application acknowledgement of accepted Rx signals. */
#ifndef AOSAR_HOST_RX_ACK
#define AOSAR_HOST_RX_ACK STD_OFF
#endif /* !defined(AOSAR_HOST_RX_ACK) */
#if (AOSAR_HOST_RX_ACK) == STD_ON
#define COM_RX_ACK_CALLBACK_COUNT 1u
#else
#define COM_RX_ACK_CALLBACK_COUNT 0u
#endif /* (AOSAR_HOST_RX_ACK) == STD_ON */

/** @brief Optional reception filters for the host-three signal set. */
#ifndef COM_RX_FILTER
#define COM_RX_FILTER STD_OFF
#endif /* !defined(COM_RX_FILTER) */

/* Invalid-value replacement is independent of application callbacks. */
#define COM_RX_INVALID STD_ON
#ifndef AOSAR_HOST_RX_INV
#define AOSAR_HOST_RX_INV STD_OFF
#endif /* !defined(AOSAR_HOST_RX_INV) */
#if (AOSAR_HOST_RX_INV) == STD_ON
#define COM_RX_INV_CALLBACK_COUNT 1u
#else
#define COM_RX_INV_CALLBACK_COUNT 0u
#endif /* (AOSAR_HOST_RX_INV) == STD_ON */

/** @brief Receive intervals are in 10 ms host ticks. */
#define COM_MAIN_RX_TIME_BASE_US 10000u
#define COM_RX_DM                STD_ON
#ifndef AOSAR_HOST_RX_NOTIFICATIONS
#define AOSAR_HOST_RX_NOTIFICATIONS STD_OFF
#endif /* !defined(AOSAR_HOST_RX_NOTIFICATIONS) */
#if (AOSAR_HOST_RX_NOTIFICATIONS) == STD_ON
#define COM_RX_TIMEOUT_CALLBACK_COUNT 1u
#else
#define COM_RX_TIMEOUT_CALLBACK_COUNT 0u
#endif /* (AOSAR_HOST_RX_NOTIFICATIONS) == STD_ON */
#ifndef COM_RX_TIMEOUT_DEM
#define COM_RX_TIMEOUT_DEM STD_OFF
#endif /* !defined(COM_RX_TIMEOUT_DEM) */
#if ((COM_RX_TIMEOUT_DEM) == STD_ON) || \
    (defined(COM_TX_TIMEOUT_DEM) && ((COM_TX_TIMEOUT_DEM) == STD_ON))
/** @brief Eligible Dem IDs shared by all reporting variants of this ECU. */
#define COM_TIMEOUT_EVENT_COUNT 6u
#endif /* Com deadline reporting */

/** @brief Development reports are off by default. */
#ifndef COM_DEV_ERROR_DETECT
#define COM_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(COM_DEV_ERROR_DETECT) */

/** @brief Directional groups with shared receive and transmit members. */
#define COM_IPDU_GROUP_COUNT              4u
#define COM_IPDU_GROUP_REF_COUNT          10u
#define ComConf_ComIPduGroup_VehicleRx    0u
#define ComConf_ComIPduGroup_BatteryRx    1u
#define ComConf_ComIPduGroup_VehicleTx    2u
#define ComConf_ComIPduGroup_DiagnosticTx 3u

/** @brief Receive I-PDUs selected by PduR. */
#define COM_RX_IPDU_COUNT             10u
#define ComConf_ComIPdu_StatusIPdu    2u
#define ComConf_ComIPdu_WheelIPdu     0u
#define ComConf_ComIPdu_BatteryIPdu   1u
#define ComConf_ComIPdu_FdStatusIPdu  4u
#define ComConf_ComIPdu_FdTailIPdu    3u
#define ComConf_ComIPdu_ExtGroupIPdu  5u
#define ComConf_ComIPdu_ExtWindowIPdu 6u
#define ComConf_ComIPdu_ExtNodeIPdu   7u
#define ComConf_ComIPdu_FdStreamIPdu  8u
#define ComConf_ComIPdu_FdPageIPdu    9u

/** @brief Signal groups use receive handles first, then transmit handles. */
#define COM_ENABLE_SIGNAL_GROUP_ARRAY_API STD_ON
#define COM_RX_SHADOW_COUNT               1u
#define COM_TX_SHADOW_COUNT               1u
#define COM_RX_SIGNAL_GROUP_COUNT         2u
#define COM_TX_SIGNAL_GROUP_COUNT         2u
#define COM_RX_MAX_GROUP_SIGNALS          3u
#define ComConf_ComSignalGroup_FdRecord   0u
#define ComConf_ComSignalGroup_FdPage     1u
#define ComConf_ComSignalGroup_FdRecordTx 2u
#define ComConf_ComSignalGroup_FdPageTx   3u
#define COM_FD_PAGE_LENGTH                62u

/** @brief Signal storage and application handles. */
#define COM_RX_ARRAY_BYTES               267u
#define COM_RX_SIGNAL_COUNT              33u
#define ComConf_ComSignal_StatusByte     1u
#define ComConf_ComSignal_WheelByte      2u
#define ComConf_ComSignal_BatteryByte    0u
#define ComConf_ComSignal_BatteryState   3u
#define ComConf_ComSignal_BatteryVoltage 4u
#define ComConf_ComSignal_FdStatusByte   5u
#define ComConf_ComSignal_FdTailValue    6u
#define ComConf_ComSignal_ExtGroupByte   7u
#define ComConf_ComSignal_ExtWindowByte  8u
#define ComConf_ComSignal_ExtNodeByte    9u
#define ComConf_ComSignal_FdSample       10u
#define ComConf_ComSignal_FdCounter      11u
#define ComConf_ComSignal_StatusOffset   12u
#define ComConf_ComSignal_FdDelta        13u
#define ComConf_ComSignal_FdTicks        14u
#define ComConf_ComSignal_FdPosition     15u
#define ComConf_ComSignal_FdTime         16u
#define ComConf_ComSignal_FdBalance      17u
#define ComConf_ComSignal_StatusReady    18u
#define ComConf_ComSignal_FdReady        19u
#define ComConf_ComSignal_FdSpeed        20u
#define ComConf_ComSignal_FdDistance     21u
#define ComConf_ComSignal_FdRaw          22u
#define ComConf_ComSignal_StatusTag      23u
#define ComConf_ComSignal_FdBlock        24u
#define ComConf_ComSignal_FdStream       25u
#define ComConf_ComSignal_FdCount        26u
#define ComConf_ComSignal_FdTag          27u
#define ComConf_ComSignal_FdMode         28u
#define ComConf_ComSignal_FdPageSeq      29u
#define ComConf_ComSignal_FdPageFlags    30u
#define ComConf_ComSignal_FdPageTag      31u
#define ComConf_ComSignal_FdPageCode     32u

/**
 * @brief Apply minimum delay to cyclic and repeated transmissions.
 * @see ECUC_Com_00788
 */
#ifndef COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION
#define COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION STD_ON
#endif /* !defined(COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) */

/**
 * @brief Request a retry after a synchronous lower-layer rejection.
 * @see ECUC_Com_00780
 */
#ifndef COM_RETRY_FAILED_TRANSMIT_REQUESTS
#define COM_RETRY_FAILED_TRANSMIT_REQUESTS STD_OFF
#endif /* !defined(COM_RETRY_FAILED_TRANSMIT_REQUESTS) */

/** @brief Transmit I-PDUs indexed by local confirmation handle. */
#define COM_TX_IPDU_COUNT          4u
#define ComConf_ComIPdu_Command    0u
#define ComConf_ComIPdu_FdData     1u
#define ComConf_ComIPdu_FdStreamTx 2u
#define ComConf_ComIPdu_FdPageTx   3u

/** @brief Application transmit handles follow the receive range. */
#define COM_TX_SIGNAL_COUNT             23u
#define ComConf_ComSignal_CommandState  ((COM_RX_SIGNAL_COUNT) + 0u)
#define ComConf_ComSignal_CommandValue  ((COM_RX_SIGNAL_COUNT) + 1u)
#define ComConf_ComSignal_CommandByte   ((COM_RX_SIGNAL_COUNT) + 2u)
#define ComConf_ComSignal_FdByte        ((COM_RX_SIGNAL_COUNT) + 3u)
#define ComConf_ComSignal_FdTrim        ((COM_RX_SIGNAL_COUNT) + 4u)
#define ComConf_ComSignal_FdDeltaTx     ((COM_RX_SIGNAL_COUNT) + 5u)
#define ComConf_ComSignal_FdTicksTx     ((COM_RX_SIGNAL_COUNT) + 6u)
#define ComConf_ComSignal_FdPositionTx  ((COM_RX_SIGNAL_COUNT) + 7u)
#define ComConf_ComSignal_FdTimeTx      ((COM_RX_SIGNAL_COUNT) + 8u)
#define ComConf_ComSignal_FdBalanceTx   ((COM_RX_SIGNAL_COUNT) + 9u)
#define ComConf_ComSignal_FdReadyTx     ((COM_RX_SIGNAL_COUNT) + 10u)
#define ComConf_ComSignal_FdSpeedTx     ((COM_RX_SIGNAL_COUNT) + 11u)
#define ComConf_ComSignal_FdDistanceTx  ((COM_RX_SIGNAL_COUNT) + 12u)
#define ComConf_ComSignal_FdRawTx       ((COM_RX_SIGNAL_COUNT) + 13u)
#define ComConf_ComSignal_FdBlockTx     ((COM_RX_SIGNAL_COUNT) + 14u)
#define ComConf_ComSignal_FdStreamTx    ((COM_RX_SIGNAL_COUNT) + 15u)
#define ComConf_ComSignal_FdCountTx     ((COM_RX_SIGNAL_COUNT) + 16u)
#define ComConf_ComSignal_FdTagTx       ((COM_RX_SIGNAL_COUNT) + 17u)
#define ComConf_ComSignal_FdModeTx      ((COM_RX_SIGNAL_COUNT) + 18u)
#define ComConf_ComSignal_FdPageSeqTx   ((COM_RX_SIGNAL_COUNT) + 19u)
#define ComConf_ComSignal_FdPageFlagsTx ((COM_RX_SIGNAL_COUNT) + 20u)
#define ComConf_ComSignal_FdPageTagTx   ((COM_RX_SIGNAL_COUNT) + 21u)
#define ComConf_ComSignal_FdPageCodeTx  ((COM_RX_SIGNAL_COUNT) + 22u)

/** @brief Synchronous Tx pulls in the single host partition. */
#ifndef COM_TRIGGER_TRANSMIT_SUPPORT
#define COM_TRIGGER_TRANSMIT_SUPPORT STD_ON
#endif /* !defined(COM_TRIGGER_TRANSMIT_SUPPORT) */
#define COM_TX_PARTITION 0u

#endif /* COM_CFG_H */
