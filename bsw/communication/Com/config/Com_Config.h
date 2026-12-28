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
 * @file Com_Config.h
 * @brief Define the signal and I-PDU layouts shared by both directions.
 */

#ifndef COM_CONFIG_H
#define COM_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Com_Cfg.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#include <stddef.h>
#include <stdint.h>

/* ECUC_Com_10001, ECUC_Com_10032. The ECU may collect several declarations
 * in one header per role. Keep both optional includes private to Com and
 * the ECU tables. Only the callout file name is limited to 1..32 bytes. */
#ifdef COM_USER_CBK_HEADER_FILE
#include COM_USER_CBK_HEADER_FILE /* IWYU pragma: keep */
#endif                            /* defined(COM_USER_CBK_HEADER_FILE) */
#ifdef COM_USER_HEADER_INCLUDE
#include COM_USER_HEADER_INCLUDE /* IWYU pragma: keep */
#endif                           /* defined(COM_USER_HEADER_INCLUDE) */
#ifdef COM_USER_CBK_HEADER_FILE
_Static_assert((sizeof(COM_USER_CBK_HEADER_FILE) > 1u) &&
                   (sizeof(COM_USER_CBK_HEADER_FILE) <= 33u),
               "Invalid COM_USER_CBK_HEADER_FILE");
#endif /* defined(COM_USER_CBK_HEADER_FILE) */

/* Check the selected diagnostics path in both the table checker and Com. */
#if (COM_DEV_ERROR_DETECT) == STD_ON
_Static_assert((COM_DEV_ERROR_DETECT) == STD_ON,
               "Invalid COM_DEV_ERROR_DETECT");
#elif (COM_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((COM_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid COM_DEV_ERROR_DETECT");
#else
#error "Invalid COM_DEV_ERROR_DETECT"
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */

/* ECUC_Com_10018, ECUC_Com_10010. Always validate explicit periods.
 * Only a deadline validator needs the tick-only default. */
#ifdef COM_MAIN_RX_TIME_BASE_US
_Static_assert(((COM_MAIN_RX_TIME_BASE_US) > 0u) &&
                   ((uint64)(COM_MAIN_RX_TIME_BASE_US) <= UINT32_MAX),
               "Invalid COM_MAIN_RX_TIME_BASE_US");
#elif (COM_RX_DM) == STD_ON
#define COM_MAIN_RX_TIME_BASE_US 0u
#endif /* defined(COM_MAIN_RX_TIME_BASE_US) */
#ifdef COM_MAIN_TX_TIME_BASE_US
_Static_assert(((COM_MAIN_TX_TIME_BASE_US) > 0u) &&
                   ((uint64)(COM_MAIN_TX_TIME_BASE_US) <= UINT32_MAX),
               "Invalid COM_MAIN_TX_TIME_BASE_US");
#elif (COM_TX_IPDU_COUNT) > 0u
#define COM_MAIN_TX_TIME_BASE_US 0u
#endif /* defined(COM_MAIN_TX_TIME_BASE_US) */

/* Independent IF peer only. One slot per retained I-PDU in each direction,
 * default zero. Require the core DMA threshold in bytes (ECUC_EcuC_00094). */
#ifndef COM_RX_RETAINED_COUNT
#define COM_RX_RETAINED_COUNT 0u
#endif /* !defined(COM_RX_RETAINED_COUNT) */
#ifndef COM_TX_RETAINED_COUNT
#define COM_TX_RETAINED_COUNT 0u
#endif /* !defined(COM_TX_RETAINED_COUNT) */
/* SWS_Com_CONSTR_00960. TP and retained IF need distinct I-PDUs. */
#if (COM_RX_RETAINED_COUNT) > 0u
_Static_assert(((COM_RX_RETAINED_COUNT) > 0u) &&
                   ((COM_RX_RETAINED_COUNT) <= (COM_RX_IPDU_COUNT)) &&
                   ((COM_RX_TP_COUNT) <=
                    ((COM_RX_IPDU_COUNT) - (COM_RX_RETAINED_COUNT))),
               "Invalid COM_RX_RETAINED_COUNT");
#else
_Static_assert((COM_RX_RETAINED_COUNT) == 0u, "Invalid COM_RX_RETAINED_COUNT");
#endif /* (COM_RX_RETAINED_COUNT) > 0u */
#if (COM_TX_RETAINED_COUNT) > 0u
_Static_assert(((COM_TX_RETAINED_COUNT) > 0u) &&
                   ((COM_TX_RETAINED_COUNT) <= (COM_TX_IPDU_COUNT)) &&
                   ((COM_TX_TP_COUNT) <=
                    ((COM_TX_IPDU_COUNT) - (COM_TX_RETAINED_COUNT))),
               "Invalid COM_TX_RETAINED_COUNT");
#else
_Static_assert((COM_TX_RETAINED_COUNT) == 0u, "Invalid COM_TX_RETAINED_COUNT");
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#if ((COM_RX_RETAINED_COUNT) > 0u) || ((COM_TX_RETAINED_COUNT) > 0u)
_Static_assert(((COM_DMA_THRESHOLD) >= 1u) &&
                   ((uint64)(COM_DMA_THRESHOLD) <= 65535u),
               "Invalid COM_DMA_THRESHOLD");
#endif /* Retained IF buffers */

/* Rx and Tx share one 16-bit signal space. Check before adding counts.
 * Each I-PDU in this profile owns at least one signal reference.
 * @see SWS_Com_00820, ECUC_Com_00165, ECUC_Com_00518 */
_Static_assert(((uint64)(COM_RX_SIGNAL_COUNT) <= 65536u) &&
                   ((uint64)(COM_TX_SIGNAL_COUNT) <=
                    (65536u - (COM_RX_SIGNAL_COUNT))),
               "Com signal handles must fit Com_SignalIdType");
_Static_assert(((COM_RX_IPDU_COUNT) > 0u) &&
                   ((COM_RX_IPDU_COUNT) <= (COM_RX_SIGNAL_COUNT)),
               "Each Com Rx I-PDU requires a signal");
#if (COM_TX_IPDU_COUNT) > 0u
_Static_assert(((COM_TX_IPDU_COUNT) > 0u) &&
                   ((COM_TX_IPDU_COUNT) <= (COM_TX_SIGNAL_COUNT)),
               "Each Com Tx I-PDU requires a signal");
#else
_Static_assert(((COM_TX_IPDU_COUNT) == 0u) && ((COM_TX_SIGNAL_COUNT) == 0u) &&
                   ((COM_TX_TIMEOUT_CALLBACK_COUNT) == 0u),
               "Tx signals and timeout callbacks require Com Tx I-PDUs");
#endif /* (COM_TX_IPDU_COUNT) > 0u */

/* ECUC_Com_00345, ECUC_Com_00520. Each host group owns at least one
 * reference. Zero is reserved for standalone signals in the runtime map. */
#if (COM_RX_SHADOW_COUNT) > 0u
_Static_assert((COM_RX_SHADOW_COUNT) > 0u, "Invalid RX shadow count");
#else
_Static_assert((COM_RX_SHADOW_COUNT) == 0u, "Invalid RX shadow count");
#endif /* (COM_RX_SHADOW_COUNT) > 0u */
#if (COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)
_Static_assert(((COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON) &&
                   ((COM_RX_SIGNAL_GROUP_COUNT) > (COM_RX_SHADOW_COUNT)),
               "Invalid RX group access modes");
#elif (COM_RX_SIGNAL_GROUP_COUNT) == (COM_RX_SHADOW_COUNT)
_Static_assert((COM_RX_SIGNAL_GROUP_COUNT) == (COM_RX_SHADOW_COUNT),
               "Invalid RX group access modes");
#else
#error "Invalid RX group access modes"
#endif /* RX array groups */

/* Receive-only ECUs previously omitted the Tx layout header. */
#if ((COM_TX_IPDU_COUNT) == 0u) && !defined(COM_TX_SHADOW_COUNT)
#define COM_TX_SHADOW_COUNT 0u
#endif /* No Tx I-PDUs */
#if (COM_TX_SHADOW_COUNT) > 0u
_Static_assert((COM_TX_SHADOW_COUNT) > 0u, "Invalid TX shadow count");
#else
_Static_assert((COM_TX_SHADOW_COUNT) == 0u, "Invalid TX shadow count");
#endif /* (COM_TX_SHADOW_COUNT) > 0u */
#if (COM_TX_SIGNAL_GROUP_COUNT) > (COM_TX_SHADOW_COUNT)
_Static_assert(((COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON) &&
                   ((COM_TX_SIGNAL_GROUP_COUNT) > (COM_TX_SHADOW_COUNT)),
               "Invalid TX group access modes");
#elif (COM_TX_SIGNAL_GROUP_COUNT) == (COM_TX_SHADOW_COUNT)
_Static_assert((COM_TX_SIGNAL_GROUP_COUNT) == (COM_TX_SHADOW_COUNT),
               "Invalid TX group access modes");
#else
#error "Invalid TX group access modes"
#endif /* TX array groups */
_Static_assert(((uint64)(COM_RX_SIGNAL_GROUP_COUNT) <= (COM_RX_SIGNAL_COUNT)) &&
                   ((uint64)(COM_TX_SIGNAL_GROUP_COUNT) <=
                    (COM_TX_SIGNAL_COUNT)),
               "Each Com group requires a signal in its direction");
_Static_assert(((uint64)(COM_RX_SIGNAL_GROUP_COUNT) <= 65535u) &&
                   ((uint64)(COM_TX_SIGNAL_GROUP_COUNT) <=
                    (65535u - (COM_RX_SIGNAL_GROUP_COUNT))),
               "Signal groups must fit the one-based group index");
#if ((COM_RX_SIGNAL_GROUP_COUNT) == 0u) && !defined(COM_RX_MAX_GROUP_SIGNALS)
#define COM_RX_MAX_GROUP_SIGNALS 1u
#endif /* Standalone Rx signals only */
_Static_assert(((COM_RX_MAX_GROUP_SIGNALS) >= 1u) &&
                   ((COM_RX_MAX_GROUP_SIGNALS) <= (COM_RX_SIGNAL_COUNT)),
               "Invalid receive group capacity");

/* ComCancellationSupport defaults to true (ECUC_Com_10000). Individual
 * TP I-PDUs still have to opt in and provide a cancellable route. */
#ifndef COM_CANCELLATION_SUPPORT
#define COM_CANCELLATION_SUPPORT STD_ON
#endif /* !defined(COM_CANCELLATION_SUPPORT) */
#if (COM_CANCELLATION_SUPPORT) == STD_ON
_Static_assert((COM_CANCELLATION_SUPPORT) == STD_ON,
               "Invalid COM_CANCELLATION_SUPPORT");
#elif (COM_CANCELLATION_SUPPORT) == STD_OFF
_Static_assert((COM_CANCELLATION_SUPPORT) == STD_OFF,
               "Invalid COM_CANCELLATION_SUPPORT");
#else
#error "Invalid COM_CANCELLATION_SUPPORT"
#endif /* (COM_CANCELLATION_SUPPORT) == STD_ON */

/* Each direction opts into its own Dem fields and service dependency. */
#ifndef COM_RX_TIMEOUT_DEM
#define COM_RX_TIMEOUT_DEM STD_OFF
#endif /* !defined(COM_RX_TIMEOUT_DEM) */
#ifndef COM_TX_TIMEOUT_DEM
#define COM_TX_TIMEOUT_DEM STD_OFF
#endif /* !defined(COM_TX_TIMEOUT_DEM) */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
_Static_assert(((COM_TX_TIMEOUT_DEM) == STD_ON) && ((COM_TX_IPDU_COUNT) > 0u),
               "Invalid COM_TX_TIMEOUT_DEM or missing Tx I-PDUs");
#elif (COM_TX_TIMEOUT_DEM) == STD_OFF
_Static_assert((COM_TX_TIMEOUT_DEM) == STD_OFF, "Invalid COM_TX_TIMEOUT_DEM");
#else
#error "Invalid COM_TX_TIMEOUT_DEM"
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */

/* ECUC_Com_10047. Select BSW events supporting standard reporting and
 * Dem-side debouncing (SWS_Dem_01408). Omit for pre-resolved bindings. */
#ifdef COM_TIMEOUT_EVENT_COUNT
#if (COM_TIMEOUT_EVENT_COUNT) > 0u
_Static_assert(((uint64)(COM_TIMEOUT_EVENT_COUNT) <= 65535u) &&
                   ((COM_TIMEOUT_EVENT_COUNT) > 0u) &&
                   (((COM_RX_TIMEOUT_DEM) == STD_ON) ||
                    ((COM_TX_TIMEOUT_DEM) == STD_ON)),
               "Invalid COM_TIMEOUT_EVENT_COUNT or Dem reporting disabled");
#else
_Static_assert((COM_TIMEOUT_EVENT_COUNT) == 0u,
               "Invalid COM_TIMEOUT_EVENT_COUNT");
#endif /* (COM_TIMEOUT_EVENT_COUNT) > 0u */
#endif /* defined(COM_TIMEOUT_EVENT_COUNT) */

/* Preserve stop notifications for existing grouped TP configurations.
 * NORMAL-only ECUs opt in when they bind COM_TX_ERR callbacks. */
#ifndef COM_TX_ERROR_NOTIFICATION
#if ((COM_TX_TP_COUNT) > 0) && ((COM_IPDU_GROUP_COUNT) > 0u)
#define COM_TX_ERROR_NOTIFICATION STD_ON
#else
#define COM_TX_ERROR_NOTIFICATION STD_OFF
#endif /* TP with I-PDU groups */
#endif /* !defined(COM_TX_ERROR_NOTIFICATION) */
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
_Static_assert(((COM_TX_ERROR_NOTIFICATION) == STD_ON) &&
                   ((COM_TX_IPDU_COUNT) > 0u) && ((COM_IPDU_GROUP_COUNT) > 0u),
               "Tx error notifications require Tx I-PDUs and groups");
#elif (COM_TX_ERROR_NOTIFICATION) == STD_OFF
_Static_assert((COM_TX_ERROR_NOTIFICATION) == STD_OFF,
               "Invalid Tx error notification switch");
#else
#error "Invalid Tx error notification switch"
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

/* ECUC_Com_10034. C and the preprocessor must agree on layout and whether
 * every uint16 index fits. Only the partial table needs a range check. */
#if (COM_TX_ACK_CALLBACK_COUNT) == 0u
_Static_assert((COM_TX_ACK_CALLBACK_COUNT) == 0u,
               "Invalid Com Tx acknowledgement count");
#elif (COM_TX_ACK_CALLBACK_COUNT) == 65536u
_Static_assert(((COM_TX_ACK_CALLBACK_COUNT) == 65536u) &&
                   ((COM_TX_IPDU_COUNT) > 0u),
               "Invalid Com Tx acknowledgement count");
#elif (COM_TX_ACK_CALLBACK_COUNT) > 65536u
#error "Invalid Com Tx acknowledgement count"
#else
_Static_assert(((COM_TX_ACK_CALLBACK_COUNT) > 0u) &&
                   ((uint64)(COM_TX_ACK_CALLBACK_COUNT) <= 65535u) &&
                   ((COM_TX_IPDU_COUNT) > 0u),
               "Invalid Com Tx acknowledgement count");
#endif /* Com Tx acknowledgement capacity */

#if (COM_TX_TIMEOUT_CALLBACK_COUNT) == 0u
_Static_assert((COM_TX_TIMEOUT_CALLBACK_COUNT) == 0u,
               "Invalid Com Tx timeout callback count");
#elif (COM_TX_TIMEOUT_CALLBACK_COUNT) == 65536u
_Static_assert((COM_TX_TIMEOUT_CALLBACK_COUNT) == 65536u,
               "Invalid Com Tx timeout callback count");
#elif (COM_TX_TIMEOUT_CALLBACK_COUNT) > 65536u
#error "Invalid Com Tx timeout callback count"
#else
_Static_assert(((COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u) &&
                   ((uint64)(COM_TX_TIMEOUT_CALLBACK_COUNT) <= 65535u),
               "Invalid Com Tx timeout callback count");
#endif /* Com Tx timeout callback capacity */

/* Rx validates every enabled index against the C table size. The
 * preprocessor selects only presence or absence of the binding fields. */
#if (COM_RX_ACK_CALLBACK_COUNT) == 0u
_Static_assert((COM_RX_ACK_CALLBACK_COUNT) == 0u,
               "Invalid COM_RX_ACK_CALLBACK_COUNT");
#elif (COM_RX_ACK_CALLBACK_COUNT) <= 65536u
_Static_assert(((COM_RX_ACK_CALLBACK_COUNT) > 0u) &&
                   ((uint64)(COM_RX_ACK_CALLBACK_COUNT) <= 65536u),
               "Invalid COM_RX_ACK_CALLBACK_COUNT");
#else
#error "Invalid COM_RX_ACK_CALLBACK_COUNT"
#endif /* COM_RX_ACK_CALLBACK_COUNT */

#if (COM_RX_INV_CALLBACK_COUNT) == 0u
_Static_assert((COM_RX_INV_CALLBACK_COUNT) == 0u,
               "Invalid COM_RX_INV_CALLBACK_COUNT");
#elif (COM_RX_INV_CALLBACK_COUNT) <= 65536u
_Static_assert(((COM_RX_INV_CALLBACK_COUNT) > 0u) &&
                   ((uint64)(COM_RX_INV_CALLBACK_COUNT) <= 65536u),
               "Invalid COM_RX_INV_CALLBACK_COUNT");
#else
#error "Invalid COM_RX_INV_CALLBACK_COUNT"
#endif /* COM_RX_INV_CALLBACK_COUNT */

#if (COM_RX_TIMEOUT_CALLBACK_COUNT) == 0u
_Static_assert((COM_RX_TIMEOUT_CALLBACK_COUNT) == 0u,
               "Invalid COM_RX_TIMEOUT_CALLBACK_COUNT");
#elif (COM_RX_TIMEOUT_CALLBACK_COUNT) <= 65536u
_Static_assert(((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) &&
                   ((uint64)(COM_RX_TIMEOUT_CALLBACK_COUNT) <= 65536u),
               "Invalid COM_RX_TIMEOUT_CALLBACK_COUNT");
#else
#error "Invalid COM_RX_TIMEOUT_CALLBACK_COUNT"
#endif /* COM_RX_TIMEOUT_CALLBACK_COUNT */

/** @brief Derive the startup binding check from the ECU table sizes. */
#define COM_HAS_CALLBACKS \
    (((COM_TX_ACK_CALLBACK_COUNT) > 0u) || \
     ((COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u) || \
     ((COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u) || \
     ((COM_RX_ACK_CALLBACK_COUNT) > 0u) || ((COM_RX_INV_CALLBACK_COUNT) > 0u))

#if (COM_META_DATA_SUPPORT) == STD_ON
_Static_assert((COM_META_DATA_SUPPORT) == STD_ON, "Invalid ComMetaDataSupport");
_Static_assert(((COM_RX_METADATA_COUNT) <= (COM_RX_IPDU_COUNT)) &&
                   ((COM_TX_METADATA_COUNT) <= (COM_TX_IPDU_COUNT)),
               "Invalid Com metadata capacity");

/* The preprocessor sizes metadata storage and selects the Rx owner map.
 * A C-only constant must not silently select a zero-capacity path. */
#if (COM_RX_METADATA_COUNT) > 0
#define COM_HAS_RX_METADATA 1
_Static_assert((COM_RX_METADATA_COUNT) > 0, "Inconsistent Rx metadata count");
#elif (COM_RX_METADATA_COUNT) == 0
#define COM_HAS_RX_METADATA 0
_Static_assert((COM_RX_METADATA_COUNT) == 0, "Inconsistent Rx metadata count");
#else
#error "Negative Rx metadata count"
#endif /* (COM_RX_METADATA_COUNT) > 0 */

#if (COM_TX_METADATA_COUNT) > 0
#define COM_HAS_TX_METADATA 1
_Static_assert((COM_TX_METADATA_COUNT) > 0, "Inconsistent Tx metadata count");
#elif (COM_TX_METADATA_COUNT) == 0
#define COM_HAS_TX_METADATA 0
_Static_assert((COM_TX_METADATA_COUNT) == 0, "Inconsistent Tx metadata count");
#else
#error "Negative Tx metadata count"
#endif /* (COM_TX_METADATA_COUNT) > 0 */

/* The item layout is shared even when only one direction carries TP. */
#define COM_HAS_TP_METADATA \
    ((((COM_RX_TP_COUNT) > 0) && COM_HAS_RX_METADATA) || \
     (((COM_TX_TP_COUNT) > 0) && COM_HAS_TX_METADATA))
#if COM_HAS_TP_METADATA
/**
 * @brief Owned storage for one frame ID or SDU address, up to Mixed 29.
 * Only the configured prefix is exchanged with callers.
 * @see ECUC_EcuC_00075, ECUC_EcuC_00076
 */
typedef struct
{
    uint8 Bytes[5]; /**< Items in ECU order, no padding between items. */
} Com_MetaDataValueType;

/** @brief Ordered EcuC items for ECUs with TP address metadata.
 * @see ECUC_EcuC_00075, ECUC_EcuC_00076
 */
typedef enum
{
    COM_NO_ITEM,             /**< Unused trailing position. */
    COM_SOURCE_ADDRESS_16,   /**< N_SA in platform byte order. */
    COM_TARGET_ADDRESS_16,   /**< N_TA in platform byte order. */
    COM_ADDRESS_EXTENSION_8, /**< N_AE before the PCI. */
    COM_CAN_ID_32            /**< Frame identifier, never an N-SDU address. */
} Com_MetaDataItemType;
#else
/**
 * @brief Keep the four-byte default and slot layout on frame-only ECUs.
 * @see ECUC_Com_10022, ECUC_Com_10023, ECUC_Com_10024, SWS_Com_CONSTR_00891
 */
typedef struct
{
    uint8 Bytes[4]; /**< CAN_ID_32 in platform byte order. */
} Com_CanId32Type;

/** @brief Share the frame type when neither direction needs TP addresses. */
typedef Com_CanId32Type Com_MetaDataValueType;
#endif /* COM_HAS_TP_METADATA */

/** @brief Bind a metadata-bearing I-PDU to its mandatory default item. */
typedef struct
{
    uint16 Slot; /**< Dense index in local handle order, per direction. */
    const Com_MetaDataValueType *DefaultValue; /**< Static ECU default. */
#if COM_HAS_TP_METADATA
    Com_MetaDataItemType Items[3]; /**< Ordered items, then COM_NO_ITEM. */
#endif                             /* COM_HAS_TP_METADATA */
} Com_MetaDataConfigType;

#if COM_HAS_TP_METADATA
/**
 * @brief Match the complete host item sequence, including unused positions.
 * @param[in] transport TRUE for a TP I-PDU, FALSE for a frame I-PDU.
 * @param[in] item ECU binding borrowed for this check, null if unaddressed.
 * @param[in] lengthBytes N-SDU address bytes, zero on frame routes.
 * @retval TRUE The binding matches the configured route and byte count.
 * @retval FALSE Missing default, extra, reordered or incompatible items.
 * @see ECUC_Com_10023, ECUC_Com_10024, SWS_Com_CONSTR_00891
 * @see ECUC_EcuC_00075, ECUC_EcuC_00076, constr_5059, TPS_ECUC_06086
 * @see SWS_CanTp_00331, SWS_CanTp_00334
 */
static inline boolean Com_ValidateTpAddress(boolean transport,
                                            const Com_MetaDataConfigType *item,
                                            uint8 lengthBytes)
{
    if (item == NULL_PTR) {
        return lengthBytes == 0u;
    }
    if (item->DefaultValue == NULL_PTR) {
        return FALSE;
    }
    const Com_MetaDataItemType *items = item->Items;
    if (transport && ((lengthBytes == 4u) || (lengthBytes == 5u))) {
        const Com_MetaDataItemType last =
            (lengthBytes == 5u) ? COM_ADDRESS_EXTENSION_8 : COM_NO_ITEM;
        return (items[0] == COM_SOURCE_ADDRESS_16) &&
               (items[1] == COM_TARGET_ADDRESS_16) && (items[2] == last);
    }
    if ((items[1] != COM_NO_ITEM) || (items[2] != COM_NO_ITEM)) {
        return FALSE;
    }
    if (!transport) {
        return (lengthBytes == 0u) && (items[0] == COM_CAN_ID_32);
    }
    return ((lengthBytes == 1u) && (items[0] == COM_ADDRESS_EXTENSION_8)) ||
           ((lengthBytes == 2u) && (items[0] == COM_TARGET_ADDRESS_16));
}
#endif /* COM_HAS_TP_METADATA */
#elif (COM_META_DATA_SUPPORT) == STD_OFF
#define COM_HAS_TP_METADATA 0
#define COM_HAS_RX_METADATA 0
#define COM_HAS_TX_METADATA 0
_Static_assert((COM_META_DATA_SUPPORT) == STD_OFF,
               "Invalid ComMetaDataSupport");
/* An ECU may retain explicit zero counts when it disables the feature.
 * Check the preprocessor selection and the C table sizes independently. */
#ifndef COM_RX_METADATA_COUNT
#define COM_RX_METADATA_COUNT 0u
#endif /* !defined(COM_RX_METADATA_COUNT) */
#ifndef COM_TX_METADATA_COUNT
#define COM_TX_METADATA_COUNT 0u
#endif /* !defined(COM_TX_METADATA_COUNT) */
#if ((COM_RX_METADATA_COUNT) != 0u) || ((COM_TX_METADATA_COUNT) != 0u)
#error "Com metadata disabled with nonzero slot counts"
#endif /* COM_RX_METADATA_COUNT or COM_TX_METADATA_COUNT nonzero */
_Static_assert(((COM_RX_METADATA_COUNT) == 0u) &&
                   ((COM_TX_METADATA_COUNT) == 0u),
               "Com metadata disabled with nonzero slot counts");
#else
#error "Invalid ComMetaDataSupport"
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/* ECUs without metadata-bearing Tx shadows need neither a map nor RAM. */
#ifndef COM_TX_METADATA_SHADOW_COUNT
#define COM_TX_METADATA_SHADOW_COUNT 0u
#endif /* !defined(COM_TX_METADATA_SHADOW_COUNT) */
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
_Static_assert((COM_HAS_TX_METADATA == 1) &&
                   ((COM_TX_METADATA_SHADOW_COUNT) > 0) &&
                   ((COM_TX_METADATA_SHADOW_COUNT) <= (COM_TX_SHADOW_COUNT)),
               "Invalid Tx metadata shadow capacity");
#elif (COM_TX_METADATA_SHADOW_COUNT) == 0
_Static_assert((COM_TX_METADATA_SHADOW_COUNT) == 0,
               "Inconsistent Tx metadata shadow count");
#else
#error "Negative Tx metadata shadow count"
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */

/* ECUs without metadata-bearing Rx shadows need neither a map nor RAM. */
#ifndef COM_RX_METADATA_SHADOW_COUNT
#define COM_RX_METADATA_SHADOW_COUNT 0u
#endif /* !defined(COM_RX_METADATA_SHADOW_COUNT) */
#if (COM_RX_METADATA_SHADOW_COUNT) > 0
_Static_assert((COM_HAS_RX_METADATA == 1) &&
                   ((COM_RX_METADATA_SHADOW_COUNT) > 0) &&
                   ((COM_RX_METADATA_SHADOW_COUNT) <= (COM_RX_SHADOW_COUNT)),
               "Invalid Rx metadata shadow capacity");
#elif (COM_RX_METADATA_SHADOW_COUNT) == 0
_Static_assert((COM_RX_METADATA_SHADOW_COUNT) == 0,
               "Inconsistent Rx metadata shadow count");
#else
#error "Negative Rx metadata shadow count"
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */

#ifndef COM_RX_METADATA_DEFERRED_COUNT
#define COM_RX_METADATA_DEFERRED_COUNT 0u
#endif /* !defined(COM_RX_METADATA_DEFERRED_COUNT) */
#if (COM_RX_METADATA_DEFERRED_COUNT) > 0
_Static_assert((COM_HAS_RX_METADATA == 1) &&
                   ((COM_RX_METADATA_DEFERRED_COUNT) > 0) &&
                   ((COM_RX_METADATA_DEFERRED_COUNT) <=
                    (COM_RX_METADATA_COUNT)),
               "Invalid deferred Rx metadata capacity");
#elif (COM_RX_METADATA_DEFERRED_COUNT) == 0
_Static_assert((COM_RX_METADATA_DEFERRED_COUNT) == 0,
               "Inconsistent deferred Rx metadata count");
#else
#error "Negative deferred Rx metadata count"
#endif /* (COM_RX_METADATA_DEFERRED_COUNT) > 0 */

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
_Static_assert((COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON,
               "Invalid COM_ENABLE_SIGNAL_GROUP_ARRAY_API");
#elif (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_OFF
_Static_assert((COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_OFF,
               "Invalid COM_ENABLE_SIGNAL_GROUP_ARRAY_API");
#else
#error "Invalid COM_ENABLE_SIGNAL_GROUP_ARRAY_API"
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */

#if COM_HAS_CALLBACKS
/** @brief All configured notification services take one application handle. */
typedef void (*Com_CallbackType)(CbkHandleIdType handle);

/**
 * @brief Check the application bindings for one notification service.
 * @param[in] callbacks Non-null application-owned table of at least count
 *                      entries, borrowed only for this call.
 * @param[in] count Number of configured callbacks.
 * @retval TRUE All entries are bound.
 * @retval FALSE At least one entry is null.
 */
static inline boolean Com_CallbacksBound(const Com_CallbackType *callbacks,
                                         uint32 count)
{
    for (uint32 i = 0u; i < count; ++i) {
        if (callbacks[i] == NULL) {
            return FALSE;
        }
    }
    return TRUE;
}

/**
 * @brief Validate application bindings unavailable to the ECU table checker.
 * @retval TRUE All configured notification tables are complete.
 * @retval FALSE A configured callback is missing.
 */
static inline boolean Com_ValidateCallbacks(void)
{
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    if (!Com_CallbacksBound(Com_TxAckCallbacks, COM_TX_ACK_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
    if (!Com_CallbacksBound(Com_TxTimeoutCallbacks,
                            COM_TX_TIMEOUT_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
    if (!Com_CallbacksBound(Com_RxTimeoutCallbacks,
                            COM_RX_TIMEOUT_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
    if (!Com_CallbacksBound(Com_RxAckCallbacks, COM_RX_ACK_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    if (!Com_CallbacksBound(Com_RxInvCallbacks, COM_RX_INV_CALLBACK_COUNT)) {
        return FALSE;
    }
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
    return TRUE;
}
#endif /* COM_HAS_CALLBACKS */

/** @brief Maximum NORMAL I-PDU size in bytes on the CAN hosts. */
#define COM_MAX_IPDU_LENGTH 64u

/** @brief Application data type, independent of the encoded bit width. */
typedef enum
{
    COM_UINT8,
    COM_UINT16,
    COM_SINT8,
    COM_SINT16,
    COM_UINT32,
    COM_SINT32,
    COM_UINT64,
    COM_SINT64,
    COM_BOOLEAN,
    COM_FLOAT32,
    COM_FLOAT64,
    COM_UINT8_N,
    COM_UINT8_DYN
} Com_SignalType;

/** @brief Network byte order, independent of the CPU byte order. */
typedef enum
{
    COM_LITTLE_ENDIAN,
    COM_BIG_ENDIAN,
    COM_OPAQUE /**< Byte-aligned floats and byte arrays. */
} Com_SignalEndiannessType;

/** @brief Extended integer bits or an IEEE 754 encoding in the low bits. */
typedef uint64 Com_SignalValueType;

/** @brief Read-only bytes and their actual extent in an ECU table. */
typedef struct
{
    const uint8 *Data;    /**< Borrowed bytes or NULL_PTR if omitted. */
    PduLengthType Length; /**< Number of supplied bytes. */
} Com_ArrayValueType;

/** @brief Use with a uint8 array object, never with a pointer. */
#define COM_ARRAY_VALUE(bytes) { (bytes), sizeof(bytes) }

/**
 * @brief Byte array without a length prefix.
 * @see ECUC_Com_00437
 */
typedef struct
{
    PduLengthType Length;          /**< Fixed size or maximum dynamic size. */
    Com_ArrayValueType Initial;    /**< Default is zeros or empty. */
    Com_ArrayValueType Invalid;    /**< Required if invalidation is enabled. */
    Com_ArrayValueType Substitute; /**< Default is zeros or empty. */
} Com_ArrayConfigType;

/** @brief One scalar or array field, standalone or grouped. */
typedef struct
{
    uint32 BitPosition; /**< MSB for big endian, LSB otherwise. */
    uint8 BitSize;      /**< Scalar width in bits, zero for arrays. */
    Com_SignalEndiannessType Endianness; /**< Packing order in the I-PDU. */
    Com_SignalType Type;              /**< Type used by the signal services. */
    Com_SignalValueType InitialValue; /**< Initial scalar bits. */
    const Com_ArrayConfigType *Array; /**< Only for byte arrays. */
} Com_SignalConfigType;

/**
 * @brief Byte arrays are always opaque.
 * @see SWS_Com_CONSTR_00553
 */
static inline boolean Com_IsArray(Com_SignalType type)
{
    return (type == COM_UINT8_N) || (type == COM_UINT8_DYN);
}

/** @brief Maximum field width in bits, zero for an unsupported type. */
static inline uint8 Com_TypeWidth(Com_SignalType type)
{
    switch (type) {
    case COM_BOOLEAN:
        /* The host maps a boolean object to a single payload bit. */
        return 1u;
    case COM_UINT8:
    case COM_SINT8:
        return 8u;
    case COM_UINT16:
    case COM_SINT16:
        return 16u;
    case COM_FLOAT32:
    case COM_UINT32:
    case COM_SINT32:
        return 32u;
    case COM_FLOAT64:
    case COM_UINT64:
    case COM_SINT64:
        return 64u;
    default:
        return 0u;
    }
}

/** @brief Floating-point signals retain their full representation. */
static inline boolean Com_IsFloat(Com_SignalType type)
{
    return (type == COM_FLOAT32) || (type == COM_FLOAT64);
}

/** @brief Whether the field needs sign extension on reception. */
static inline boolean Com_IsSigned(Com_SignalType type)
{
    return (type == COM_SINT8) || (type == COM_SINT16) ||
           (type == COM_SINT32) || (type == COM_SINT64);
}

/** @brief Mask the low scalar bits. Unsupported widths have no bits. */
static inline uint64 Com_FieldMask(uint8 width)
{
    uint64 mask = 0u;
    if ((width > 0u) && (width <= 64u)) {
        mask = UINT64_MAX >> (64u - width);
    }
    return mask;
}

/** @brief Extend the low field bits after byte-order conversion. */
static inline Com_SignalValueType
Com_FieldValue(const Com_SignalConfigType *signal, uint64 bits)
{
    const uint64 mask = Com_FieldMask(signal->BitSize);
    const uint64 field = bits & mask;
    if (Com_IsSigned(signal->Type) && (field > (mask >> 1u))) {
        return field | ~mask;
    }
    return field;
}

/** @brief Recover a signed value without an out-of-range unsigned cast. */
static inline sint64 Com_SignedValue(Com_SignalValueType value)
{
    const uint64 complement = ~value;
    return (value <= (uint64)INT64_MAX) ? (sint64)value
                                        : (-1 - (sint64)complement);
}

/** @brief Require a lossless round trip through the validated field. */
static inline boolean Com_ValueFits(const Com_SignalConfigType *signal,
                                    Com_SignalValueType value)
{
    return Com_FieldValue(signal, value) == value;
}

/** @brief Check the invalid value after validating the signal layout. */
static inline boolean Com_InvalidValueFits(const Com_SignalConfigType *signal,
                                           Com_SignalValueType scalar)
{
    if (Com_IsArray(signal->Type)) {
        return (scalar == 0u) && (signal->Array->Invalid.Data != NULL_PTR);
    }
    return Com_ValueFits(signal, scalar);
}

/**
 * @brief Select the lower interface independently of length and signal type.
 * @see ECUC_Com_00761
 */
typedef enum
{
    COM_NORMAL = 0, /**< Direct or TriggerTransmit interface. */
    COM_TP = 1      /**< Buffered transport interface. */
} Com_IPduType;

/**
 * @brief Range in the directional reference list.
 * @see ECUC_Com_00518
 */
typedef struct
{
    PduLengthType Length; /**< Configured I-PDU length in bytes. */
    uint32 FirstRef;      /**< Index of the first signal reference. */
    uint32 SignalCount;   /**< Number of references owned by this I-PDU. */
    Com_IPduType Type;    /**< Defaults to NORMAL for existing ECU tables. */
} Com_IPduConfigType;

#if ((COM_RX_RETAINED_COUNT) > 0u) || ((COM_TX_RETAINED_COUNT) > 0u)
/**
 * @brief Project KeepLocalPduBuffer and PduBufferAlignment together.
 * @see ECUC_EcuC_00087, ECUC_EcuC_00088, SWS_Com_CONSTR_00960
 */
typedef struct
{
    uint32 Slot; /**< One-based in handle order, zero for a borrowed SDU. */
    uint32 Alignment; /**< Bytes. Zero without retention, otherwise 1/2/4/8. */
} Com_RetentionType;

/**
 * @brief Check the alignment profile before indexing either pool.
 * @param[in] item Non-null retention settings from the ECU table.
 * @param[in] type Interface selected by the I-PDU.
 * @param[in] count Available slots in this direction.
 * @retval TRUE Borrowed or supported retained NORMAL payload.
 * @retval FALSE Inconsistent slot, alignment or interface.
 */
static inline boolean Com_ValidRetention(const Com_RetentionType *item,
                                         Com_IPduType type, uint32 count)
{
    if (item->Slot == 0u) {
        return item->Alignment == 0u;
    }
    const uint32 bytes = item->Alignment;
    return (type == COM_NORMAL) && (item->Slot <= count) &&
           ((bytes == 1u) || (bytes == 2u) || (bytes == 4u) || (bytes == 8u));
}
#endif /* Retained IF buffers */

/**
 * @brief Check both intervals before selecting any shared minimum.
 * @param[in] firstTicks First interval, ignored if periodTicks is zero.
 * @param[in] periodTicks Recurring interval, zero disables monitoring.
 * @param[in] baseUs Microseconds per tick, zero for tick-only tables.
 * @retval TRUE Disabled, tick-only or both intervals at most 3600 s.
 * @retval FALSE An enabled interval exceeds the ECUC range.
 * @see ECUC_Com_00183, ECUC_Com_00263, SWS_Com_00333
 */
static inline boolean Com_ValidDeadlines(uint32 firstTicks, uint32 periodTicks,
                                         uint32 baseUs)
{
    const uint32 longest =
        (firstTicks > periodTicks) ? firstTicks : periodTicks;
    return (periodTicks == 0u) ||
           (((uint64)longest * baseUs) <= UINT64_C(3600000000));
}

#if !defined(AOSAR_COUNT_ROWS) && \
    (((COM_RX_TIMEOUT_DEM) == STD_ON) || ((COM_TX_TIMEOUT_DEM) == STD_ON))
#if defined(COM_TIMEOUT_EVENT_COUNT) && ((COM_TIMEOUT_EVENT_COUNT) > 0u)
/** @brief Increasing DemEventId values, kept wide until validation. */
extern const uint32 Com_TimeoutEventIds[COM_TIMEOUT_EVENT_COUNT];

/**
 * @brief Check the ECU event subset once before searching it.
 * @retval TRUE All IDs are distinct, ordered and in 1..65535.
 * @retval FALSE An ID is invalid or out of order.
 * @see ECUC_Dem_00659, SWS_Dem_00925
 */
static inline boolean Com_ValidateTimeoutEvents(void)
{
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (COM_TIMEOUT_EVENT_COUNT); ++i) {
        const uint32 id = Com_TimeoutEventIds[i];
        if ((id <= previous) || (id > 65535u)) {
            return FALSE;
        }
        previous = id;
    }
    return TRUE;
}
#endif /* Nonempty event table */

/**
 * @brief Check a signal or group reference before narrowing its Dem ID.
 * @param[in] event Zero omits the reference. Several owners may share an ID.
 * @param[in] periodTicks Regular interval of this owner, zero if disabled.
 * @pre Validate a nonempty event table before checking its references.
 * @retval TRUE Omitted, or monitored and eligible for reporting.
 * @retval FALSE Unmonitored or invalid binding.
 * @see ECUC_Com_10046, ECUC_Com_10047
 */
static inline boolean Com_ValidTimeoutEvent(uint32 event, uint32 periodTicks)
{
    if (event == 0u) {
        return TRUE;
    }
    if ((event > 65535u) || (periodTicks == 0u)) {
        return FALSE;
    }
#ifndef COM_TIMEOUT_EVENT_COUNT
    return TRUE;
#else
#if (COM_TIMEOUT_EVENT_COUNT) > 0u
    /* Search only during layout validation, never on the report path. */
    uint32 low = 0u;
    uint32 high = (uint32)(COM_TIMEOUT_EVENT_COUNT);
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const uint32 id = Com_TimeoutEventIds[mid];
        if (id == event) {
            return TRUE;
        }
        if (id < event) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
#endif /* (COM_TIMEOUT_EVENT_COUNT) > 0u */
    return FALSE;
#endif /* !defined(COM_TIMEOUT_EVENT_COUNT) */
}
#endif /* Linked Com tables with Dem reporting */

/**
 * @brief Select the shortest enabled deadline in scheduler ticks.
 * @param[in] current Minimum so far, zero if none.
 * @param[in] candidate Next interval, zero disables this entry.
 * @return Minimum positive interval, or zero if neither is enabled.
 * @see SWS_Com_00333, SWS_Com_00445
 */
static inline uint32 Com_MinPositive(uint32 current, uint32 candidate)
{
    return ((current == 0u) || ((candidate != 0u) && (candidate < current)))
               ? candidate
               : current;
}

/**
 * @brief Reusable scratch space and packed TP storage budget per direction.
 * @note Borrow disjoint writable masks of MaskBytes bytes from the caller.
 * Discard the pass on any error. Reserve separate Rx and Tx storage.
 */
typedef struct
{
    uint8 *Occupied; /**< Writable signal and update masks, MaskBytes bytes. */
    uint8 *Members;  /**< Group mask. May be NULL_PTR without local groups. */
    PduLengthType MaskBytes;  /**< Capacity of each mask in bytes. */
    PduLengthType TpCapacity; /**< SDU budget in bytes, zero disables TP. */
    PduLengthType TpBytes;    /**< Next free TP byte, initially zero. */
} Com_LayoutCheckType;

/**
 * @brief Reserve the next disjoint SDU span and reset the signal mask.
 * @param[in] layout Non-null ECU entry borrowed for this call.
 * @param[in,out] check Non-null caller-owned layout pass, borrowed for this call.
 * @retval TRUE The mask covers this I-PDU. Only TP advances the offset.
 * @retval FALSE Unknown interface or invalid size. No state changes.
 */
static inline boolean Com_ReserveIPdu(const Com_IPduConfigType *layout,
                                      Com_LayoutCheckType *check)
{
    const PduLengthType length = layout->Length;
    if ((length == 0u) || (length > check->MaskBytes) ||
        (check->Occupied == NULL_PTR)) {
        return FALSE;
    }
    if (layout->Type == COM_TP) {
        if ((check->TpBytes > check->TpCapacity) ||
            (length > (check->TpCapacity - check->TpBytes))) {
            return FALSE;
        }
        check->TpBytes += length;
    } else if ((layout->Type != COM_NORMAL) || (length > COM_MAX_IPDU_LENGTH)) {
        return FALSE;
    } else {
        /* NORMAL uses the frame image, outside the TP pool. */
    }
    for (PduLengthType i = 0u; i < length; ++i) {
        check->Occupied[i] = 0u;
    }
    return TRUE;
}

/**
 * @brief Clear the group mask without disturbing I-PDU reservations.
 * @param[in,out] check Non-null caller-owned pass borrowed for this call.
 * @param[in] length Validated I-PDU size in bytes, at most MaskBytes.
 * @retval TRUE The first length bytes of Members are cleared.
 * @retval FALSE Missing or identical mask pointer. Neither mask changes.
 */
static inline boolean Com_ResetMemberMask(const Com_LayoutCheckType *check,
                                          PduLengthType length)
{
    if ((check->Members == NULL_PTR) || (check->Members == check->Occupied)) {
        return FALSE;
    }
    for (PduLengthType i = 0u; i < length; ++i) {
        check->Members[i] = 0u;
    }
    return TRUE;
}

/**
 * @brief Consecutive entries in one directional signal reference list.
 * The first entry carries group-wide policies. Wire bits need not be
 * contiguous and the order of signal handles is independent of the list.
 */
typedef struct
{
    uint32 FirstRef;           /**< Index of the first signal reference. */
    uint32 SignalCount;        /**< Number of references in the group. */
    PduLengthType ArrayStart;  /**< First I-PDU byte in the serialized group. */
    PduLengthType ArrayLength; /**< Zero selects shadow access. */
} Com_SignalGroupConfigType;

/** @brief Resolve a validated reference once at initialization. */
static inline uint16 Com_GroupForRef(const Com_SignalGroupConfigType *groups,
                                     uint32 count, uint32 ref)
{
    for (uint32 i = 0u; i < count; ++i) {
        if ((ref >= groups[i].FirstRef) &&
            ((ref - groups[i].FirstRef) < groups[i].SignalCount)) {
            return (uint16)(i + 1u);
        }
    }
    return 0u;
}

/** @brief Validate unique membership and containment in one I-PDU. */
static inline boolean
Com_ValidateSignalGroups(const Com_SignalGroupConfigType *groups, uint32 count,
                         uint32 total, const Com_IPduConfigType *ipdu)
{
    const uint32 end = ipdu->FirstRef + ipdu->SignalCount;
    for (uint32 i = 0u; i < count; ++i) {
        const uint32 first = groups[i].FirstRef;
        const uint32 size = groups[i].SignalCount;
        if ((size == 0u) || (first >= total) || (size > (total - first))) {
            return FALSE;
        }
        if (((first + size) <= ipdu->FirstRef) || (first >= end)) {
            continue;
        }
        if ((first < ipdu->FirstRef) || (size > (end - first))) {
            return FALSE;
        }
        for (uint32 j = 0u; j < i; ++j) {
            if ((groups[j].FirstRef < (first + size)) &&
                (first < (groups[j].FirstRef + groups[j].SignalCount))) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

/**
 * @brief Map a field offset to the LSB-zero bit number in the payload.
 * @param[in] signal Non-null signal definition with a valid byte order.
 * @param[in] offset Bit offset from the start in network order.
 * @return Physical bit position, possibly beyond the I-PDU during validation.
 */
static inline uint32 Com_BitPosition(const Com_SignalConfigType *signal,
                                     uint32 offset)
{
    /* Reverse the low three bits before and after advancing to follow
     * big-endian sawtooth numbering (System Template section 6.2.2). */
    const uint32 start = signal->BitPosition;
    const uint8 reverse = (signal->Endianness == COM_BIG_ENDIAN) ? 7u : 0u;

    return ((start ^ reverse) + offset) ^ reverse;
}

/**
 * @brief Locate the first byte of a signal in the I-PDU.
 * @param[in] signal Non-null signal definition borrowed for this call.
 * @return Zero-based byte index, possibly outside the I-PDU during validation.
 */
static inline uint32 Com_StartByte(const Com_SignalConfigType *signal)
{
    const uint32 position = signal->BitPosition;
    return position / 8u;
}

/**
 * @brief Select one bit within its payload byte.
 * @param[in] position Absolute I-PDU bit index, numbered from each byte's LSB.
 * @return Byte mask with only bit (position % 8) set.
 */
static inline uint8 Com_BitMask(uint32 position)
{
    return (uint8)(1u << (position % 8u));
}

/**
 * @brief Reserve one physical bit for signal data or an update flag.
 * @param[in] position LSB-zero bit index within the I-PDU.
 * @param[in] length Configured length in bytes.
 * @param[in,out] occupied Same byte masks as Com_ReserveSignal().
 * @return FALSE for an out-of-range or already occupied bit.
 */
static inline boolean Com_ReserveBit(uint32 position, PduLengthType length,
                                     uint8 *occupied)
{
    const uint32 byte = position / 8u;
    const uint8 mask = Com_BitMask(position);
    if ((byte >= length) || ((occupied[byte] & mask) != 0u)) {
        return FALSE;
    }
    occupied[byte] |= mask;
    return TRUE;
}

/**
 * @brief Reserve a configured update bit or check an unused position.
 * @param[in] present TRUE when the entry owns an update bit.
 * @param[in] position Physical bit index, zero if absent.
 * @param[in] length Configured I-PDU length in bytes.
 * @param[in,out] occupied Non-null masks of length bytes for this call.
 * @retval TRUE Reserved a free bit or found an empty binding.
 * @retval FALSE Stale position, collision or bit outside the I-PDU.
 * @see ECUC_Com_00344, ECUC_Com_00257
 */
static inline boolean Com_ReserveUpdateBit(boolean present, uint32 position,
                                           PduLengthType length,
                                           uint8 *occupied)
{
    return present ? Com_ReserveBit(position, length, occupied)
                   : (position == 0u);
}

/** @brief Dynamic values carry their own size, including zero. */
static inline boolean Com_ArrayValueFits(const Com_ArrayValueType *value,
                                         PduLengthType length, boolean dynamic)
{
    if (value->Data == NULL_PTR) {
        return value->Length == 0u;
    }
    return dynamic ? (value->Length <= length) : (value->Length == length);
}

/** @brief Reserve whole opaque bytes, including bytes beyond bit 255. */
static inline boolean Com_ReserveArray(const Com_SignalConfigType *signal,
                                       PduLengthType limit, uint8 *occupied)
{
    const Com_ArrayConfigType *array = signal->Array;
    const uint32 start = Com_StartByte(signal);
    const boolean dynamic = signal->Type == COM_UINT8_DYN;
    /* SWS_Com_CONSTR_00105, SWS_Com_CONSTR_00443, SWS_Com_CONSTR_00553. */
    if ((array == NULL_PTR) || (signal->BitSize != 0u) ||
        (signal->InitialValue != 0u) || (signal->Endianness != COM_OPAQUE) ||
        ((signal->BitPosition % 8u) != 0u) || (start > limit) ||
        (array->Length > (limit - start)) ||
        !Com_ArrayValueFits(&array->Initial, array->Length, dynamic) ||
        !Com_ArrayValueFits(&array->Invalid, array->Length, dynamic) ||
        !Com_ArrayValueFits(&array->Substitute, array->Length, dynamic)) {
        return FALSE;
    }
    /* Reserve the entire tail, including unused capacity. This also
     * keeps update bits before the array (SWS_Com_CONSTR_00755). */
    const uint32 size = dynamic ? (limit - start) : array->Length;
    for (uint32 i = 0u; i < size; ++i) {
        if (occupied[start + i] != 0u) {
            return FALSE;
        }
        occupied[start + i] = 0xFFu;
    }
    return TRUE;
}

/**
 * @brief Check a signal field and reserve its bits in the I-PDU.
 * @param[in] signal Non-null signal definition.
 * @param[in] limit Available bytes in both the I-PDU and occupied array.
 * @param[in,out] occupied Byte masks cleared once per I-PDU.
 * @return FALSE on invalid layout. Discard the masks on failure.
 */
static inline boolean Com_ReserveSignal(const Com_SignalConfigType *signal,
                                        PduLengthType limit, uint8 *occupied)
{
    if (Com_IsArray(signal->Type)) {
        return Com_ReserveArray(signal, limit, occupied);
    }
    /* Float widths follow the type (ECUC_Com_00158). Check all widths
     * before computing a field mask (SWS_Com_CONSTR_00785). */
    const uint8 width = Com_TypeWidth(signal->Type);
    if ((signal->Array != NULL_PTR) || (signal->BitSize == 0u) ||
        (signal->BitSize > width) ||
        (Com_IsFloat(signal->Type) && (signal->BitSize != width)) ||
        !Com_ValueFits(signal, signal->InitialValue)) {
        return FALSE;
    }
    if (signal->Endianness == COM_OPAQUE) {
        /* Opaque floats occupy whole bytes (SWS_Com_00472). */
        if (!Com_IsFloat(signal->Type) || ((signal->BitPosition % 8u) != 0u)) {
            return FALSE;
        }
    } else if ((signal->Endianness != COM_LITTLE_ENDIAN) &&
               (signal->Endianness != COM_BIG_ENDIAN)) {
        return FALSE;
    } else {
        /* Both byte orders use the physical bit checks below. */
    }

    /* The last bit must fit even in the linearized big-endian order. */
    const uint32 reverse = (signal->Endianness == COM_BIG_ENDIAN) ? 7u : 0u;
    const uint32 last = (uint32)signal->BitSize - 1u;
    if ((signal->BitPosition ^ reverse) > (UINT32_MAX - last)) {
        return FALSE;
    }
    /* Check physical bits, including fields crossing a byte boundary
     * in opposite directions (SWS_Com_CONSTR_00102). */
    for (uint32 bit = 0u; bit < signal->BitSize; ++bit) {
        const uint32 position = Com_BitPosition(signal, bit);
        if (!Com_ReserveBit(position, limit, occupied)) {
            return FALSE;
        }
    }
    return TRUE;
}

/**
 * @brief The prefix must fit the shortest frame. Only one dynamic
 * tail is allowed, even with zero capacity.
 * @see SWS_Com_CONSTR_00754
 */
static inline boolean Com_ReserveIPduSignal(const Com_SignalConfigType *signal,
                                            PduLengthType minimum,
                                            PduLengthType maximum,
                                            boolean *hasDynamic,
                                            uint8 *occupied)
{
    if (signal->Type == COM_UINT8_DYN) {
        if (*hasDynamic || (Com_StartByte(signal) > minimum)) {
            return FALSE;
        }
        *hasDynamic = TRUE;
        return Com_ReserveSignal(signal, maximum, occupied);
    }
    return Com_ReserveSignal(signal, minimum, occupied);
}

/** @brief Record only members with a fixed, nonempty wire representation. */
static inline boolean Com_ReserveArrayMember(const Com_SignalConfigType *field,
                                             PduLengthType length, uint8 *bits)
{
    boolean reserved = FALSE;
    if ((field->Type != COM_UINT8_DYN) &&
        ((field->Array == NULL_PTR) || (field->Array->Length != 0u))) {
        reserved = Com_ReserveSignal(field, length, bits);
    }
    return reserved;
}

/**
 * @brief Require exclusive ownership of the exact byte span.
 * @note Holes are payload too. No other signal or update bit may occupy them.
 * @see SWS_Com_00841
 */
static inline boolean
Com_ValidateArrayLayout(const Com_SignalGroupConfigType *group, boolean shadow,
                        const uint8 *members, const uint8 *occupied,
                        PduLengthType length)
{
    const uint32 start = group->ArrayStart;
    if (shadow) {
        return (start == 0u) && (group->ArrayLength == 0u);
    }
    if ((group->ArrayLength == 0u) || (start >= length) ||
        (group->ArrayLength > (length - start))) {
        return FALSE;
    }
    const uint32 end = start + group->ArrayLength;
    if (((members[start] & 1u) == 0u) || ((members[end - 1u] & 0x80u) == 0u)) {
        return FALSE;
    }
    for (uint32 i = 0u; i < length; ++i) {
        if (members[i] != (((i >= start) && (i < end)) ? occupied[i] : 0u)) {
            return FALSE;
        }
    }
    return TRUE;
}

#endif /* COM_CONFIG_H */
