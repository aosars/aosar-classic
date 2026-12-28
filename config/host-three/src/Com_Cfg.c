/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.c
 * @brief Bind Com receive and transmit handles for the host-three ECU.
 */

#include "Com_Cfg.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_GroupConfig.h"
#include "ComStack_Types.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#if ((COM_RX_TIMEOUT_DEM) == STD_ON) || ((COM_TX_TIMEOUT_DEM) == STD_ON)
#include "Dem.h"
#endif /* Com deadline reporting */
#include "PduR_Cfg.h"
#include "Std_Types.h"
#include "config_table.h"
#include "TxProvision.h"

#include <stdint.h>

#if defined(COM_TIMEOUT_EVENT_COUNT) && ((COM_TIMEOUT_EVENT_COUNT) > 0u)
/* Dem assigns the IDs. Only the subset usable by Com is listed here. */
AOSAR_TABLE_CONST uint32 AOSAR_TABLE(Com_TimeoutEventIds,
                                     COM_TIMEOUT_EVENT_COUNT) = {
    DemConf_DemEventParameter_BatteryVoltage,
    DemConf_DemEventParameter_FdPageTx,
    DemConf_DemEventParameter_FdRecordTx,
    DemConf_DemEventParameter_CommandState,
    DemConf_DemEventParameter_CommandByte,
    DemConf_DemEventParameter_FdRecord,
};
#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(Com_TimeoutEventIds, COM_TIMEOUT_EVENT_COUNT);
#endif /* AOSAR_COUNT_ROWS */
#endif /* Nonempty event table */

_Static_assert((AOSAR_HOST_TX_ACK) ==
                   (((COM_TX_ACK_CALLBACK_COUNT) > 0u) ? STD_ON : STD_OFF),
               "Inconsistent Tx acknowledgement selection");
_Static_assert((AOSAR_TEST_TX_CALLOUT) ==
                   (((COM_TX_CALLOUT_COUNT) > 0) ? STD_ON : STD_OFF),
               "Inconsistent Tx callout selection");
#if (COM_TX_CALLOUT_COUNT) > 0
_Static_assert((((AOSAR_HOST_TX_TRIGGER) == STD_ON) ||
                ((AOSAR_HOST_TX_MDT) == STD_ON)) ==
                   ((COM_TX_CALLOUT_COUNT) == 2u),
               "Inconsistent pull callout selection");
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
_Static_assert((AOSAR_TEST_RX_CALLOUT) ==
                   (((COM_RX_CALLOUT_COUNT) > 0) ? STD_ON : STD_OFF),
               "Inconsistent Rx callout selection");

AOSAR_TABLE_CONST Com_IpduGroupConfigType AOSAR_TABLE(Com_IpduGroups,
                                                      COM_IPDU_GROUP_COUNT) = {
    AOSAR_AT(ComConf_ComIPduGroup_VehicleRx){ COM_GROUP_RX, 0u, 4u },
    AOSAR_AT(ComConf_ComIPduGroup_BatteryRx){ COM_GROUP_RX, 4u, 1u },
    AOSAR_AT(ComConf_ComIPduGroup_VehicleTx){ COM_GROUP_TX, 5u, 4u },
    AOSAR_AT(ComConf_ComIPduGroup_DiagnosticTx){ COM_GROUP_TX, 9u, 1u },
};

AOSAR_TABLE_CONST PduIdType AOSAR_TABLE(Com_IpduGroupMembers,
                                        COM_IPDU_GROUP_REF_COUNT) = {
    ComConf_ComIPdu_BatteryIPdu,  ComConf_ComIPdu_FdTailIPdu,
    ComConf_ComIPdu_FdStreamIPdu, ComConf_ComIPdu_FdPageIPdu,
    ComConf_ComIPdu_BatteryIPdu,  ComConf_ComIPdu_Command,
    ComConf_ComIPdu_FdPageTx,     ComConf_ComIPdu_FdStreamTx,
    ComConf_ComIPdu_FdData,       ComConf_ComIPdu_FdData,
};

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(Com_IpduGroups) ==
                   ((COM_IPDU_GROUP_COUNT) * sizeof(Com_IpduGroups[0])),
               "Unexpected Com I-PDU group count");
_Static_assert(sizeof(Com_IpduGroupMembers) ==
                   ((COM_IPDU_GROUP_REF_COUNT) *
                    sizeof(Com_IpduGroupMembers[0])),
               "Unexpected Com group membership count");
#endif /* AOSAR_COUNT_ROWS */

#if (COM_META_DATA_SUPPORT) == STD_ON
/* The host uses little-endian encoded IDs, including IDE and FDF. */
#if (AOSAR_TEST_RX_METADATA) == STD_ON
static const Com_CanId32Type Com_BatteryDefault = { { 0x77u, 0x07u, 0u, 0u } };
static const Com_MetaDataConfigType Com_BatteryId = {
    .Slot = 0u,
    .DefaultValue = &Com_BatteryDefault,
};
static const Com_CanId32Type Com_StatusDefault = { { 0x23u, 0x01u, 0u, 0u } };
static const Com_MetaDataConfigType Com_StatusId = {
    .Slot = 1u,
    .DefaultValue = &Com_StatusDefault,
};
static const Com_CanId32Type Com_FdTailDefault = { { 0x56u, 0x04u, 0u,
                                                     0x40u } };
static const Com_MetaDataConfigType Com_FdTailId = {
    .Slot = 2u,
    .DefaultValue = &Com_FdTailDefault,
};
static const Com_CanId32Type Com_FdStreamDefault = { { 0x23u, 0x04u, 0u,
                                                       0x40u } };
static const Com_MetaDataConfigType Com_FdStreamId = {
    .Slot = 5u,
    .DefaultValue = &Com_FdStreamDefault,
};
static const Com_CanId32Type Com_FdPageDefault = { { 0x24u, 0x04u, 0u,
                                                     0x40u } };
static const Com_MetaDataConfigType Com_FdPageId = {
    .Slot = 6u,
    .DefaultValue = &Com_FdPageDefault,
};
/* The fixture inserts Battery, Status and FdTail before ExtGroup. */
#define COM_EXT_GROUP_SLOT 3u
#else
#define COM_EXT_GROUP_SLOT 0u
#endif /* (AOSAR_TEST_RX_METADATA) == STD_ON */
static const Com_CanId32Type Com_GroupDefault = { { 0x03u, 0xFFu, 0xFFu,
                                                    0x9Fu } };
static const Com_CanId32Type Com_WindowDefault = { { 0xF9u, 0xFFu, 0xFFu,
                                                     0xDFu } };
static const Com_MetaDataConfigType Com_GroupId = {
    .Slot = COM_EXT_GROUP_SLOT,
    .DefaultValue = &Com_GroupDefault,
};
static const Com_MetaDataConfigType Com_WindowId = {
    .Slot = COM_EXT_GROUP_SLOT + 1u,
    .DefaultValue = &Com_WindowDefault,
};
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

AOSAR_TABLE_CONST Com_RxIPduConfigType AOSAR_TABLE(Com_RxIPdus,
                                                   COM_RX_IPDU_COUNT) = {
    AOSAR_AT(ComConf_ComIPdu_StatusIPdu){
#if (COM_RX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .MetaData = &Com_StatusId,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Layout = { .Length = 4u, .FirstRef = 0u, .SignalCount = 4u },
        .SignalProcessing = COM_IMMEDIATE,
    },
    AOSAR_AT(ComConf_ComIPdu_WheelIPdu){
        .Layout = { .Length = 2u, .FirstRef = 4u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    },
    AOSAR_AT(ComConf_ComIPdu_BatteryIPdu){
#if (COM_RX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .MetaData = &Com_BatteryId,
        .DeferredSlot = 1u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Layout = { .Length = 3u, .FirstRef = 5u, .SignalCount = 3u },
        .SignalProcessing = COM_DEFERRED,
    },
    AOSAR_AT(ComConf_ComIPdu_FdStatusIPdu){
        .Layout = { .Length = 4u, .FirstRef = 8u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    },
    AOSAR_AT(ComConf_ComIPdu_FdTailIPdu){
#if (COM_RX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .MetaData = &Com_FdTailId,
        .DeferredSlot = 2u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Layout = { .Length = 64u, .FirstRef = 9u, .SignalCount = 16u },
        .SignalProcessing = COM_DEFERRED,
    },
    AOSAR_AT(ComConf_ComIPdu_ExtGroupIPdu){
#if (COM_RX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if (COM_META_DATA_SUPPORT) == STD_ON
        .MetaData = &Com_GroupId,
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        .Layout = { .Length = 1u, .FirstRef = 25u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    },
    AOSAR_AT(ComConf_ComIPdu_ExtWindowIPdu){
#if (COM_META_DATA_SUPPORT) == STD_ON
        .MetaData = &Com_WindowId,
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
        .Layout = { .Length = 2u, .FirstRef = 26u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    },
    AOSAR_AT(ComConf_ComIPdu_FdPageIPdu){
#if (COM_RX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .MetaData = &Com_FdPageId,
        .DeferredSlot = 4u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Layout = { .Length = 64u, .FirstRef = 29u, .SignalCount = 4u },
        .SignalProcessing = COM_DEFERRED,
    },
    AOSAR_AT(ComConf_ComIPdu_FdStreamIPdu){
#if (COM_RX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_RX_CALLOUT_COUNT) > 0 */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_TEST_RX_METADATA) == STD_ON)
        .MetaData = &Com_FdStreamId,
        .DeferredSlot = 3u,
#endif /* Metadata support and AOSAR_TEST_RX_METADATA */
        .Layout = { .Length = 64u, .FirstRef = 28u, .SignalCount = 1u },
        .SignalProcessing = COM_DEFERRED,
    },
    AOSAR_AT(ComConf_ComIPdu_ExtNodeIPdu){
        .Layout = { .Length = 3u, .FirstRef = 27u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    }
};

#if (COM_RX_METADATA_SHADOW_COUNT) > 0
AOSAR_TABLE_CONST uint16 AOSAR_TABLE(Com_RxShadowSlots, COM_RX_SHADOW_COUNT) = {
    AOSAR_AT(ComConf_ComSignalGroup_FdRecord) 1u,
};
#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(Com_RxShadowSlots) ==
                   ((COM_RX_SHADOW_COUNT) * sizeof(Com_RxShadowSlots[0])),
               "Unexpected Com_RxShadowSlots length");
#endif /* AOSAR_COUNT_ROWS */
#endif /* (COM_RX_METADATA_SHADOW_COUNT) > 0 */

/* The prior extern declaration fixes the group array size. Count the
 * supplied rows in a separate literal without that bound. */
#define COM_RX_GROUP_ROWS \
    { \
        AOSAR_AT(ComConf_ComSignalGroup_FdPage){ \
            .FirstRef = 30u, \
            .SignalCount = 3u, \
            .ArrayStart = 2u, \
            .ArrayLength = COM_FD_PAGE_LENGTH, \
        }, \
        AOSAR_AT(ComConf_ComSignalGroup_FdRecord){ .FirstRef = 22u, \
                                                   .SignalCount = 3u }, \
    }

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof((const Com_SignalGroupConfigType[])COM_RX_GROUP_ROWS) ==
                   ((COM_RX_SIGNAL_GROUP_COUNT) *
                    sizeof(Com_SignalGroupConfigType)),
               "Unexpected Com_RxSignalGroups length");
#else
const Com_SignalGroupConfigType Com_RxSignalGroups[COM_RX_SIGNAL_GROUP_COUNT] =
    COM_RX_GROUP_ROWS;
#endif /* AOSAR_COUNT_ROWS */

AOSAR_TABLE_CONST Com_SignalIdType AOSAR_TABLE(Com_RxSignalRefs,
                                               COM_RX_SIGNAL_COUNT) = {
    ComConf_ComSignal_StatusByte,    ComConf_ComSignal_StatusOffset,
    ComConf_ComSignal_StatusReady,   ComConf_ComSignal_StatusTag,
    ComConf_ComSignal_WheelByte,     ComConf_ComSignal_BatteryVoltage,
    ComConf_ComSignal_BatteryByte,   ComConf_ComSignal_BatteryState,
    ComConf_ComSignal_FdStatusByte,  ComConf_ComSignal_FdTailValue,
    ComConf_ComSignal_FdSample,      ComConf_ComSignal_FdCounter,
    ComConf_ComSignal_FdDelta,       ComConf_ComSignal_FdTicks,
    ComConf_ComSignal_FdTime,        ComConf_ComSignal_FdBalance,
    ComConf_ComSignal_FdPosition,    ComConf_ComSignal_FdReady,
    ComConf_ComSignal_FdSpeed,       ComConf_ComSignal_FdDistance,
    ComConf_ComSignal_FdRaw,         ComConf_ComSignal_FdBlock,
    ComConf_ComSignal_FdCount,       ComConf_ComSignal_FdTag,
    ComConf_ComSignal_FdMode,        ComConf_ComSignal_ExtGroupByte,
    ComConf_ComSignal_ExtWindowByte, ComConf_ComSignal_ExtNodeByte,
    ComConf_ComSignal_FdStream,      ComConf_ComSignal_FdPageSeq,
    ComConf_ComSignal_FdPageFlags,   ComConf_ComSignal_FdPageTag,
    ComConf_ComSignal_FdPageCode,
};

/* Pre-encoded -1000.0 marks an invalid measurement in either precision. */
#define FD_SPEED_INVALID    UINT32_C(0xC47A0000)
#define FD_DISTANCE_INVALID UINT64_C(0xC08F400000000000)

static const uint8 Com_StreamInit[] = { 0xAAu };
static const uint8 Com_StreamInvalid[] = { 0xDEu, 0xADu };
static const uint8 Com_StreamFallback[] = { 0xFFu, 0u, 0xFFu };
static const Com_ArrayConfigType Com_Stream = {
    .Length = 63u,
    .Initial = COM_ARRAY_VALUE(Com_StreamInit),
    .Invalid = COM_ARRAY_VALUE(Com_StreamInvalid),
    .Substitute = COM_ARRAY_VALUE(Com_StreamFallback),
};

static const Com_ArrayConfigType Com_ByteArray = { .Length = 1u };
static const uint8 Com_BlockInvalid[] = { 0xDEu, 0xADu, 0x00u, 0xFFu,
                                          0x00u, 0xBEu, 0xEFu };
static const uint8 Com_BlockFallback[] = { 0xEEu, 0u, 0u, 0u, 0u, 0u, 0x42u };
static const Com_ArrayConfigType Com_FdBlock = {
    .Length = 7u,
    .Invalid = COM_ARRAY_VALUE(Com_BlockInvalid),
    .Substitute = COM_ARRAY_VALUE(Com_BlockFallback),
};

AOSAR_TABLE_CONST Com_SignalConfigType AOSAR_TABLE(Com_RxSignalConfigs,
                                                   COM_RX_SIGNAL_COUNT) = {
    AOSAR_AT(ComConf_ComSignal_FdPageSeq){
        .BitPosition = 0u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
    },
    AOSAR_AT(ComConf_ComSignal_FdPageFlags){
        .BitPosition = 504u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
    },
    AOSAR_AT(ComConf_ComSignal_FdPageTag){
        .BitPosition = 320u,
        .Endianness = COM_OPAQUE,
        .Type = COM_UINT8_N,
        .Array = &Com_ByteArray,
    },
    AOSAR_AT(ComConf_ComSignal_FdPageCode){
        .BitPosition = 23u,
        .BitSize = 16u,
        .Endianness = COM_BIG_ENDIAN,
        .Type = COM_UINT16,
        .InitialValue = 0x1234u,
    },
    AOSAR_AT(ComConf_ComSignal_FdCount){
        .BitPosition = 4u,
        .BitSize = 12u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT16,
    },
    AOSAR_AT(ComConf_ComSignal_FdTag){
        .BitPosition = 16u,
        .Endianness = COM_OPAQUE,
        .Type = COM_UINT8_N,
        .Array = &Com_ByteArray,
    },
    AOSAR_AT(ComConf_ComSignal_FdMode){
        .BitPosition = 392u,
        .BitSize = 4u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
    },
    AOSAR_AT(ComConf_ComSignal_StatusByte){
        .BitPosition = 0u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_StatusOffset){
        .BitPosition = 16u,
        .BitSize = 7u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_SINT8,
        .InitialValue = 0,
    },
    AOSAR_AT(ComConf_ComSignal_StatusReady){
        .BitPosition = 23u,
        .BitSize = 1u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_BOOLEAN,
        .InitialValue = FALSE,
    },
    AOSAR_AT(ComConf_ComSignal_FdStream){
        .BitPosition = 8u,
        .Endianness = COM_OPAQUE,
        .Type = COM_UINT8_DYN,
        .Array = &Com_Stream,
    },
    AOSAR_AT(ComConf_ComSignal_StatusTag){
        .BitPosition = 8u,
        .Endianness = COM_OPAQUE,
        .Type = COM_UINT8_N,
        .Array = &Com_ByteArray,
    },
    AOSAR_AT(ComConf_ComSignal_WheelByte){
        .BitPosition = 8u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_BatteryByte){
        .BitPosition = 16u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0x42u,
    },
    AOSAR_AT(ComConf_ComSignal_BatteryState){
        .BitPosition = 0u,
        .BitSize = 4u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_BatteryVoltage){
        .BitPosition = 4u,
        .BitSize = 12u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT16,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdStatusByte){
        .BitPosition = 24u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdBlock){
        .BitPosition = 400u,
        .Endianness = COM_OPAQUE,
        .Type = COM_UINT8_N,
        .Array = &Com_FdBlock,
    },
    AOSAR_AT(ComConf_ComSignal_FdSpeed){
        .BitPosition = 283u,
        .BitSize = 32u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_FLOAT32,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdDistance){
        .BitPosition = 27u,
        .BitSize = 64u,
        .Endianness = COM_BIG_ENDIAN,
        .Type = COM_FLOAT64,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdRaw){
        .BitPosition = 96u,
        .BitSize = 32u,
        .Endianness = COM_OPAQUE,
        .Type = COM_FLOAT32,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdTime){
        .BitPosition = 131u,
        .BitSize = 64u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT64,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdBalance){
        .BitPosition = 211u,
        .BitSize = 64u,
        .Endianness = COM_BIG_ENDIAN,
        .Type = COM_SINT64,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdTicks){
        .BitPosition = 323u,
        .BitSize = 32u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT32,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdPosition){
        .BitPosition = 363u,
        .BitSize = 32u,
        .Endianness = COM_BIG_ENDIAN,
        .Type = COM_SINT32,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdReady){
        .BitPosition = 465u,
        .BitSize = 1u,
        .Endianness = COM_BIG_ENDIAN,
        .Type = COM_BOOLEAN,
        .InitialValue = FALSE,
    },
    AOSAR_AT(ComConf_ComSignal_FdDelta){
        .BitPosition = 459u,
        .BitSize = 10u,
        .Endianness = COM_BIG_ENDIAN,
        .Type = COM_SINT16,
        .InitialValue = 0,
    },
    AOSAR_AT(ComConf_ComSignal_FdTailValue){
        .BitPosition = 496u,
        .BitSize = 16u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT16,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdSample){
        .BitPosition = 480u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_FdCounter){
        .BitPosition = 472u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_ExtGroupByte){
        .BitPosition = 0u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_ExtWindowByte){
        .BitPosition = 8u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_ExtNodeByte){
        .BitPosition = 16u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    }
};

#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
const Com_RxAckConfigType Com_RxAcks[COM_RX_SIGNAL_COUNT] = {
    [ComConf_ComSignal_FdCount] = { TRUE, 0u, 0x713u },
    [ComConf_ComSignal_StatusByte] = { TRUE, 0u, 0u },
    [ComConf_ComSignal_BatteryState] = { TRUE, 0u, 0x711u },
    [ComConf_ComSignal_BatteryByte] = { TRUE, 0u, 0x712u },
    [ComConf_ComSignal_FdSample] = { TRUE, 0u, 0xFFFFu },
};
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */

#if (COM_RX_FILTER) == STD_ON
const Com_RxFilterType Com_RxFilters[COM_RX_SIGNAL_COUNT] = {
    [ComConf_ComSignal_FdPageFlags] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_X,
        .Params.Masked = { .Mask = 0xFFu, .X = 0xDDu },
    },
    [ComConf_ComSignal_FdMode] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_X,
        .Params.Masked = { .Mask = 0xFu, .X = 0xDu },
    },
    [ComConf_ComSignal_StatusReady] = {
        .Algorithm = COM_FILTER_MASKED_NEW_EQUALS_X,
        .Params.Masked = { .Mask = 0xFFu, .X = 0xFFu },
    },
    [ComConf_ComSignal_FdReady] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD,
        .Params.Masked = { .Mask = 1u },
    },
    [ComConf_ComSignal_StatusOffset] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_X,
        .Params.Masked = { .Mask = 0xFFu, .X = 0x7Eu },
    },
    [ComConf_ComSignal_FdBlock] = {
        .Algorithm = COM_FILTER_ONE_EVERY_N,
        .Params.EveryN = { .Period = 2u, .Offset = 0u },
    },
    [ComConf_ComSignal_FdDistance] = {
        .Algorithm = COM_FILTER_ONE_EVERY_N,
        .Params.EveryN = { .Period = 2u, .Offset = 0u },
    },
    [ComConf_ComSignal_FdRaw] = { .Algorithm = COM_FILTER_NEVER },
    [ComConf_ComSignal_FdTime] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_X,
        .Params.Masked = { .Mask = -1, .X = UINT32_MAX },
    },
    [ComConf_ComSignal_FdBalance] = {
        .Algorithm = COM_FILTER_NEW_IS_OUTSIDE,
        .Params.Range = { .Min = INT32_MIN, .Max = UINT32_MAX },
    },
    [ComConf_ComSignal_FdTicks] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD,
        .Params.Masked = { .Mask = 0x80000000u },
    },
    [ComConf_ComSignal_FdPosition] = {
        .Algorithm = COM_FILTER_NEW_IS_WITHIN,
        .Params.Range = { .Min = 0x80000000u, .Max = 0xFFFFFFFFu },
    },
    [ComConf_ComSignal_FdDelta] = {
        .Algorithm = COM_FILTER_NEW_IS_WITHIN,
        .Params.Range = { .Min = -100, .Max = 100u },
    },
    [ComConf_ComSignal_BatteryState] = {
        .Algorithm = COM_FILTER_NEW_IS_WITHIN,
        .Params.Range = { .Min = 5u, .Max = 10u },
    },
    [ComConf_ComSignal_BatteryVoltage] = {
        .Algorithm = COM_FILTER_NEW_IS_OUTSIDE,
        .Params.Range = { .Min = 0x400u, .Max = 0x7FFu },
    },
    [ComConf_ComSignal_BatteryByte] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_X,
        .Params.Masked = { .Mask = 0xF0u, .X = 0xF0u },
    },
    [ComConf_ComSignal_FdStatusByte] = {
        .Algorithm = COM_FILTER_MASKED_NEW_EQUALS_X,
        /* Only the low eight bits participate (SWS_Com_00866). */
        .Params.Masked = { .Mask = 0xFFF0u, .X = 0xFF70u },
    },
    [ComConf_ComSignal_FdSample] = {
        .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD,
        .Params.Masked = { .Mask = 0xF0u },
    },
    [ComConf_ComSignal_FdCounter] = {
        .Algorithm = COM_FILTER_ONE_EVERY_N,
        .Params.EveryN = { .Period = 3u, .Offset = 0u },
    },
    [ComConf_ComSignal_ExtNodeByte] = { .Algorithm = COM_FILTER_NEVER },
};
#endif /* (COM_RX_FILTER) == STD_ON */

const Com_RxInvalidConfigType Com_RxInvalid[COM_RX_SIGNAL_COUNT] = {
    [ComConf_ComSignal_FdPageFlags] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = 0xFEu,
    },
    [ComConf_ComSignal_FdCount] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = 0xFFEu,
    },
    [ComConf_ComSignal_FdMode] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = 0xEu,
    },
    [ComConf_ComSignal_FdStream] = { .Action = COM_INVALID_REPLACE },
    [ComConf_ComSignal_FdBlock] = { .Action = COM_INVALID_REPLACE },
    [ComConf_ComSignal_FdSpeed] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = FD_SPEED_INVALID,
    },
    [ComConf_ComSignal_FdDistance] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = FD_DISTANCE_INVALID,
    },
    [ComConf_ComSignal_FdTime] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = UINT64_MAX - 1u,
    },
    [ComConf_ComSignal_FdTicks] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = 0xFFFFFFFEu,
    },
    [ComConf_ComSignal_FdDelta] = {
        .Action = COM_INVALID_REPLACE,
        .InvalidValue = (Com_SignalValueType)-512,
    },
    [ComConf_ComSignal_BatteryByte] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = 0xFFu,
    },
    [ComConf_ComSignal_FdTailValue] = {
        .Action = COM_INVALID_REPLACE, .InvalidValue = 0xFFFFu,
    },
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
    [ComConf_ComSignal_StatusByte] = {
        .Action = COM_INVALID_NOTIFY, .InvalidValue = 0xFFu, .Handle = 0u,
    },
    [ComConf_ComSignal_FdSample] = {
        .Action = COM_INVALID_NOTIFY, .InvalidValue = 0xFFu, .Handle = 0xFFFFu,
    },
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
};

/* The shared battery timer uses the two independent minima, 10 and 5.
 * The FD sample has its own timer and update bit in byte 61. */
const Com_RxPolicyType Com_RxPolicies[COM_RX_SIGNAL_COUNT] = {
    [ComConf_ComSignal_FdPageFlags] = {
        .HasUpdateBit = TRUE, .UpdateBitPosition = 15u,
        .TimeoutTicks = 3u, .Action = COM_RX_REPLACE,
    },
    [ComConf_ComSignal_FdCount] = {
        .HasUpdateBit = TRUE, .UpdateBitPosition = 0u,
        .TimeoutTicks = 3u, .Action = COM_RX_REPLACE,
#if (COM_RX_TIMEOUT_DEM) == STD_ON
        .TimeoutEvent = DemConf_DemEventParameter_FdRecord,
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
    },
    [ComConf_ComSignal_FdReady] = {
        .TimeoutTicks = 3u, .Action = COM_RX_REPLACE,
    },
    [ComConf_ComSignal_FdStream] = {
        .TimeoutTicks = 3u, .Action = COM_RX_SUBSTITUTE,
        .HasUpdateBit = TRUE, .UpdateBitPosition = 7u,
    },
    [ComConf_ComSignal_FdBlock] = {
        .TimeoutTicks = 3u, .Action = COM_RX_SUBSTITUTE,
    },
    [ComConf_ComSignal_FdSpeed] = {
        .TimeoutTicks = 3u, .Action = COM_RX_SUBSTITUTE,
        .SubstituteValue = UINT32_C(0xBF800000), /* -1.0 */
    },
    [ComConf_ComSignal_FdTime] = {
        .TimeoutTicks = 3u, .Action = COM_RX_SUBSTITUTE,
        .SubstituteValue = UINT64_C(0x8000000000000001),
    },
    [ComConf_ComSignal_FdTicks] = {
        .TimeoutTicks = 3u, .Action = COM_RX_SUBSTITUTE,
        .SubstituteValue = 0x80000001u,
    },
    [ComConf_ComSignal_FdDelta] = {
        .TimeoutTicks = 3u, .Action = COM_RX_SUBSTITUTE,
        .SubstituteValue = (Com_SignalValueType)-7,
    },
    [ComConf_ComSignal_BatteryState] = {
        .FirstTimeoutTicks = 10u, .TimeoutTicks = 5u,
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
        .Notify = TRUE, .Handle = 0u,
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    [ComConf_ComSignal_BatteryVoltage] = {
        .FirstTimeoutTicks = 20u, .TimeoutTicks = 10u,
        .Action = COM_RX_REPLACE,
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
        .Notify = TRUE, .Handle = 0x701u,
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
        .TimeoutEvent = DemConf_DemEventParameter_BatteryVoltage,
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
    },
    [ComConf_ComSignal_BatteryByte] = {
        .FirstTimeoutTicks = 15u, .TimeoutTicks = 8u,
        .Action = COM_RX_SUBSTITUTE, .SubstituteValue = 0xA5u,
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
        .Notify = TRUE, .Handle = 0x702u,
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    [ComConf_ComSignal_FdTailValue] = {
        .TimeoutTicks = 3u, .Action = COM_RX_REPLACE,
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
        .Notify = TRUE, .Handle = 0x703u,
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    [ComConf_ComSignal_FdSample] = {
        .TimeoutTicks = 5u, .Action = COM_RX_REPLACE,
        .HasUpdateBit = TRUE, .UpdateBitPosition = 495u,
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
        .Notify = TRUE, .Handle = 0xFFFFu,
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    [ComConf_ComSignal_FdCounter] = {
        .FirstTimeoutTicks = 1u, .TimeoutTicks = 0u, .Action = COM_RX_REPLACE,
    },
};

#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(Com_RxIPdus, COM_RX_IPDU_COUNT);
AOSAR_CHECK_TABLE(Com_RxSignalRefs, COM_RX_SIGNAL_COUNT);
AOSAR_CHECK_TABLE(Com_RxSignalConfigs, COM_RX_SIGNAL_COUNT);
#endif /* AOSAR_COUNT_ROWS */
const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;

#if (COM_TX_IPDU_COUNT) > 0u
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
static const Com_TxModeConfigType Com_Once = { .Mode = COM_DIRECT };
#elif (AOSAR_TEST_TX_STOP) == STD_ON
static const Com_TxModeConfigType Com_CommandRepeat = {
    .Mode = COM_DIRECT,
    .NumberOfRepetitions = 1u,
    .RepetitionPeriodTicks = 1u,
};
#elif (AOSAR_HOST_TX_TRIGGER) == STD_ON
static const Com_TxModeConfigType Com_PageCycle = {
    .Mode = COM_PERIODIC,
    .PeriodTicks = 10u,
};
#elif (AOSAR_HOST_TX_MDT) == STD_ON
static const Com_TxModeConfigType Com_MdtCycle = {
    .Mode = COM_PERIODIC,
    .PeriodTicks = 3u,
};
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
#if ((AOSAR_HOST_TX_MODES) == STD_ON) || ((AOSAR_HOST_TX_MDT) == STD_ON) || \
    ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || \
    ((AOSAR_HOST_TX_RETRY) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
static const Com_TxModeConfigType Com_Silent = { .Mode = COM_NONE };
static const Com_FilterType Com_CommandEnabled = {
    .Algorithm = COM_FILTER_MASKED_NEW_EQUALS_X,
    .Params.Masked = { .Mask = 0xFF, .X = 2 },
};
#endif /* Host transmit mode or timing variant */
#if (AOSAR_HOST_TX_MODES) == STD_ON
static const Com_FilterType Com_RecordEnabled = {
    .Algorithm = COM_FILTER_NEW_IS_WITHIN,
    .Params.Range = { .Min = 3, .Max = 5 },
};
static const Com_FilterType Com_NegativeTrim = {
    .Algorithm = COM_FILTER_MASKED_NEW_EQUALS_X,
    .Params.Masked = { .Mask = 0x80, .X = 0x80 },
};
static const Com_FilterType Com_PageChanged = {
    .Algorithm = COM_FILTER_MASKED_NEW_DIFFERS_MASKED_OLD,
    .Params.Masked = { .Mask = 0xFFFF },
};
static const Com_FilterType Com_Alternate = {
    .Algorithm = COM_FILTER_ONE_EVERY_N,
    .Params.EveryN = { .Period = 2u, .Offset = 1u },
};
#endif /* (AOSAR_HOST_TX_MODES) == STD_ON */

#if (COM_META_DATA_SUPPORT) == STD_ON
/* Platform order. Command supplies the full ID, FdStream only its low byte. */
static const Com_CanId32Type Com_CommandDefault = { { 0x21u, 0x04u, 0u, 0u } };
static const Com_CanId32Type Com_StreamDefault = { { 0x23u, 0u, 0u, 0u } };
static const Com_MetaDataConfigType Com_CommandId = {
    .Slot = 0u,
    .DefaultValue = &Com_CommandDefault,
};
static const Com_MetaDataConfigType Com_StreamId = {
#if (AOSAR_HOST_TX_MDT) == STD_ON
    .Slot = 2u,
#else
    .Slot = 1u,
#endif /* (AOSAR_HOST_TX_MDT) == STD_ON */
    .DefaultValue = &Com_StreamDefault,
};
#if (AOSAR_HOST_TX_MDT) == STD_ON
static const Com_CanId32Type Com_PageDefault = { { 0x24u, 0u, 0u, 0u } };
static const Com_CanId32Type Com_DataDefault = { { 0x22u, 0u, 0u, 0u } };
static const Com_MetaDataConfigType Com_PageId = {
    .Slot = 3u,
    .DefaultValue = &Com_PageDefault,
};
static const Com_MetaDataConfigType Com_DataId = {
    .Slot = 1u,
    .DefaultValue = &Com_DataDefault,
};
#endif /* (AOSAR_HOST_TX_MDT) == STD_ON */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

AOSAR_TABLE_CONST Com_TxIPduConfigType AOSAR_TABLE(Com_TxIPdus,
                                                   COM_TX_IPDU_COUNT) = {
    AOSAR_AT(ComConf_ComIPdu_Command){
#if (COM_TX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if ((COM_TX_CALLOUT_COUNT) > 1) && ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .TriggerTransmitCalloutSlot = 2u,
#endif /* Trigger profile with pull callout */
#if (COM_META_DATA_SUPPORT) == STD_ON
        .MetaData = &Com_CommandId,
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (AOSAR_HOST_TX_RETRY) == STD_ON
        .MinimumDelayTicks = 3u,
#endif /* (AOSAR_HOST_TX_RETRY) == STD_ON */
#if ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || \
    ((AOSAR_HOST_TX_RETRY) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .ModeTrue = { .Mode = COM_MIXED,
#if (AOSAR_HOST_TX_TRIGGER) == STD_ON
                      .PeriodTicks = 8u,
#else
                      .PeriodTicks = 4u,
#endif /* (AOSAR_HOST_TX_TRIGGER) == STD_ON */
                      .RepetitionPeriodTicks = 2u,
                      .NumberOfRepetitions = 2u },
        .ModeFalse = &Com_Silent,
#elif (AOSAR_HOST_TX_MDT) == STD_ON
        .MinimumDelayTicks = 4u,
        .ModeTrue = { .Mode = COM_MIXED, .PeriodTicks = 10u },
        .ModeFalse = &Com_Silent,
#elif (AOSAR_HOST_TX_MODES) == STD_ON
        .ModeTrue = { .Mode = COM_MIXED, .PeriodTicks = 3u, .OffsetTicks = 2u },
        .ModeFalse = &Com_Silent,
#elif (AOSAR_TEST_TX_STOP) == STD_ON
        .ModeFalse = &Com_CommandRepeat,
#endif /* Host transmit mode or timing variant */
        .Layout = { .Length = HOST_COMMAND_BYTES,
                    .FirstRef = 0u,
                    .SignalCount = 3u },
        .TriggerTransmit = HOST_PULL_COMMAND,
        .PduRId = PduRConf_PduRSrcPdu_Command,
#if (AOSAR_TEST_PULL) == STD_ON
        .UnusedAreasDefault = 0xA5u,
#endif /* (AOSAR_TEST_PULL) == STD_ON */
#if (AOSAR_HOST_TX_RETRY) == STD_ON
        .FirstTimeoutTicks = 12u,
#elif ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .FirstTimeoutTicks = 8u,
#else
        .FirstTimeoutTicks = 5u,
#endif /* (AOSAR_HOST_TX_RETRY) == STD_ON */
    },
    AOSAR_AT(ComConf_ComIPdu_FdPageTx){
#if (COM_TX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if ((COM_TX_CALLOUT_COUNT) > 1) && ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .TriggerTransmitCalloutSlot = 2u,
#endif /* Trigger profile with pull callout */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_HOST_TX_MDT) == STD_ON)
        .MetaData = &Com_PageId,
#endif /* Metadata on MDT group routes */
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .ModeTrue = { .Mode = COM_DIRECT,
                      .RepetitionPeriodTicks = 1u,
                      .NumberOfRepetitions = 255u },
        .ModeFalse = &Com_Once,
#elif (AOSAR_HOST_TX_RETRY) == STD_ON
        .FirstTimeoutTicks = 1u,
        .ModeTrue = { .Mode = COM_DIRECT,
                      .RepetitionPeriodTicks = 2u,
                      .NumberOfRepetitions = 1u },
#elif (AOSAR_HOST_TX_TRIGGER) == STD_ON
        .MinimumDelayTicks = 3u,
        .ModeTrue = { .Mode = COM_NONE },
        .ModeFalse = &Com_PageCycle,
#elif (AOSAR_HOST_TX_MDT) == STD_ON
        .MinimumDelayTicks = 4u,
        .ModeFalse = &Com_MdtCycle,
#elif (AOSAR_HOST_TX_MODES) == STD_ON
        .ModeTrue = { .Mode = COM_PERIODIC, .PeriodTicks = 3u },
        .ModeFalse = &Com_Silent,
#elif (AOSAR_TEST_TX_STOP) == STD_ON
        /* Keep the first cycle beyond the 64 dynamic-length cases. */
        .ModeTrue = { .Mode = COM_MIXED,
                      .PeriodTicks = 100u,
                      .OffsetTicks = 100u },
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
        .Layout = { .Length = 64u, .FirstRef = 19u, .SignalCount = 4u },
        .TriggerTransmit = HOST_PULL_FD,
        .PduRId = PduRConf_PduRSrcPdu_FdPage,
#if (AOSAR_TEST_PULL) == STD_ON
        .UnusedAreasDefault = 0xFFu,
#endif /* (AOSAR_TEST_PULL) == STD_ON */
#if ((COM_TX_CALLOUT_COUNT) > 1) && ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .ClearUpdateBit = COM_CLEAR_ON_TRIGGER_TRANSMIT,
#elif ((AOSAR_HOST_TX_N_TIMES) == STD_OFF) && ((AOSAR_HOST_TX_RETRY) == STD_OFF)
        .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT,
#endif /* Trigger profile with pull callout */
    },
    AOSAR_AT(ComConf_ComIPdu_FdStreamTx){
#if (COM_TX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if ((COM_TX_CALLOUT_COUNT) > 1) && ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .TriggerTransmitCalloutSlot = 2u,
#endif /* Trigger profile with pull callout */
#if (COM_META_DATA_SUPPORT) == STD_ON
        .MetaData = &Com_StreamId,
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .ModeTrue = { .Mode = COM_DIRECT,
                      .RepetitionPeriodTicks = 2u,
                      .NumberOfRepetitions = 1u },
#elif ((AOSAR_HOST_TX_MDT) == STD_ON) || ((AOSAR_HOST_TX_RETRY) == STD_ON)
        .MinimumDelayTicks = 3u,
#elif (AOSAR_HOST_TX_MODES) == STD_ON
        .ModeTrue = { .Mode = COM_DIRECT },
        .ModeFalse = &Com_Silent,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
        .Layout = { .Length = 64u, .FirstRef = 18u, .SignalCount = 1u },
        .TriggerTransmit = HOST_PULL_FD,
        .PduRId = PduRConf_PduRSrcPdu_FdStream,
#if (AOSAR_TEST_PULL) == STD_ON
        .UnusedAreasDefault = 0xDAu,
#endif /* (AOSAR_TEST_PULL) == STD_ON */
#if (AOSAR_HOST_TX_N_TIMES) == STD_OFF
        .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_OFF */
    },
    AOSAR_AT(ComConf_ComIPdu_FdData){
#if (COM_TX_CALLOUT_COUNT) > 0
        .CalloutSlot = 1u,
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if ((COM_TX_CALLOUT_COUNT) > 0) && ((AOSAR_HOST_TX_MDT) == STD_ON)
        .TriggerTransmitCalloutSlot = 2u,
#endif /* MDT pull binding */
#if ((COM_META_DATA_SUPPORT) == STD_ON) && ((AOSAR_HOST_TX_MDT) == STD_ON)
        .MetaData = &Com_DataId,
#endif /* Metadata on MDT group routes */
#if (AOSAR_HOST_TX_RETRY) == STD_ON
        .MinimumDelayTicks = 3u,
#endif /* (AOSAR_HOST_TX_RETRY) == STD_ON */
#if ((AOSAR_HOST_TX_RETRY) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .ModeTrue = { .Mode = COM_DIRECT,
                      .RepetitionPeriodTicks = 5u,
                      .NumberOfRepetitions = 2u },
        .ModeFalse = &Com_Silent,
#elif (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .MinimumDelayTicks = 3u,
        .ModeTrue = { .Mode = COM_DIRECT,
                      .RepetitionPeriodTicks = 2u,
                      .NumberOfRepetitions = 2u },
        .ModeFalse = &Com_Silent,
#elif (AOSAR_HOST_TX_MDT) == STD_ON
        .MinimumDelayTicks = 7u,
        .ModeFalse = &Com_MdtCycle,
#elif (AOSAR_HOST_TX_MODES) == STD_ON
        .ModeTrue = { .Mode = COM_DIRECT },
        .ModeFalse = &Com_Silent,
#endif /* Host transmit mode or timing variant */
        .Layout = { .Length = 64u, .FirstRef = 3u, .SignalCount = 15u },
        .TriggerTransmit = HOST_PULL_DATA,
        .PduRId = PduRConf_PduRSrcPdu_FdData,
#if (AOSAR_TEST_PULL) == STD_ON
        .UnusedAreasDefault = 0x5Au,
#endif /* (AOSAR_TEST_PULL) == STD_ON */
#if ((AOSAR_HOST_TX_RETRY) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .FirstTimeoutTicks = 17u,
#elif (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .FirstTimeoutTicks = 10u,
#else
        .ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION,
        .FirstTimeoutTicks = 5u,
#endif /* Retry or explicit send variant */
    }
};

#if (COM_TX_METADATA_SHADOW_COUNT) > 0
AOSAR_TABLE_CONST uint16 AOSAR_TABLE(Com_TxShadowSlots, COM_TX_SHADOW_COUNT) = {
    AOSAR_AT(ComConf_ComSignalGroup_FdRecordTx -
             (COM_RX_SIGNAL_GROUP_COUNT)) 1u,
};
#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(Com_TxShadowSlots) ==
                   ((COM_TX_SHADOW_COUNT) * sizeof(Com_TxShadowSlots[0])),
               "Unexpected Com_TxShadowSlots length");
#endif /* AOSAR_COUNT_ROWS */
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */

#define COM_TX_GROUP_ROWS \
    { \
        AOSAR_AT(ComConf_ComSignalGroup_FdPageTx - \
                 (COM_RX_SIGNAL_GROUP_COUNT)){ \
            .FirstRef = 20u, \
            .SignalCount = 3u, \
            .ArrayStart = 2u, \
            .ArrayLength = COM_FD_PAGE_LENGTH, \
        }, \
        AOSAR_AT(ComConf_ComSignalGroup_FdRecordTx - \
                 (COM_RX_SIGNAL_GROUP_COUNT)){ \
            .FirstRef = 15u, \
            .SignalCount = 3u, \
        }, \
    }

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof((const Com_SignalGroupConfigType[])COM_TX_GROUP_ROWS) ==
                   ((COM_TX_SIGNAL_GROUP_COUNT) *
                    sizeof(Com_SignalGroupConfigType)),
               "Unexpected Com_TxSignalGroups length");
#else
const Com_SignalGroupConfigType Com_TxSignalGroups[COM_TX_SIGNAL_GROUP_COUNT] =
    COM_TX_GROUP_ROWS;
#endif /* AOSAR_COUNT_ROWS */

AOSAR_TABLE_CONST Com_SignalIdType AOSAR_TABLE(Com_TxSignalRefs,
                                               COM_TX_SIGNAL_COUNT) = {
    ComConf_ComSignal_CommandByte,   ComConf_ComSignal_CommandState,
    ComConf_ComSignal_CommandValue,  ComConf_ComSignal_FdByte,
    ComConf_ComSignal_FdTrim,        ComConf_ComSignal_FdDeltaTx,
    ComConf_ComSignal_FdTicksTx,     ComConf_ComSignal_FdPositionTx,
    ComConf_ComSignal_FdTimeTx,      ComConf_ComSignal_FdBalanceTx,
    ComConf_ComSignal_FdReadyTx,     ComConf_ComSignal_FdSpeedTx,
    ComConf_ComSignal_FdDistanceTx,  ComConf_ComSignal_FdRawTx,
    ComConf_ComSignal_FdBlockTx,     ComConf_ComSignal_FdCountTx,
    ComConf_ComSignal_FdTagTx,       ComConf_ComSignal_FdModeTx,
    ComConf_ComSignal_FdStreamTx,    ComConf_ComSignal_FdPageSeqTx,
    ComConf_ComSignal_FdPageFlagsTx, ComConf_ComSignal_FdPageTagTx,
    ComConf_ComSignal_FdPageCodeTx,
};

#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
/* Both Command signals share a callback but carry distinct user handles. */
static const Com_TxTimeoutNotificationType Com_StateTimeout = { 0u, 0u };
static const Com_TxTimeoutNotificationType Com_ByteTimeout = { 0u, 0xFFFFu };
static const Com_TxTimeoutNotificationType Com_FdByteTimeout = { 1u, 0x412u };
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */

#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
/* CommandState is PENDING. Group bindings use the first reference. */
static const Com_TxNotificationType Com_StateAck = { 0u, 0u };
static const Com_TxNotificationType Com_ByteAck = { 0u, 0xFFFFu };
static const Com_TxNotificationType Com_FdByteAck = { 1u, 0x412u };
static const Com_TxNotificationType Com_RecordAck = { 1u, 0x413u };
static const Com_TxNotificationType Com_PageAck = { 1u, 0x414u };
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */

AOSAR_TABLE_CONST Com_TxSignalConfigType
    AOSAR_TABLE(Com_TxSignalConfigs, COM_TX_SIGNAL_COUNT) = {
    AOSAR_AT(ComConf_ComSignal_FdPageSeqTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 0u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8,
        },
        .TransferProperty = COM_PENDING,
    },
    AOSAR_AT(ComConf_ComSignal_FdPageFlagsTx - (COM_RX_SIGNAL_COUNT)) {
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
        .AckNotification = &Com_PageAck,
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
        .Layout = {
            .BitPosition = 504u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8,
        },
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .TransferProperty = COM_TRIGGERED_ON_CHANGE,
#elif (AOSAR_HOST_TX_RETRY) == STD_ON
        .TimeoutTicks = 3u,
#if (COM_TX_TIMEOUT_DEM) == STD_ON
        .TimeoutEvent = DemConf_DemEventParameter_FdPageTx,
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
        .TransferProperty = COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION,
#else
        .TransferProperty = COM_TRIGGERED,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
#if (AOSAR_TEST_TX_STOP) == STD_ON
        .ErrorCallback = &Com_HostTxError,
        .ErrorHandle = 2u,
#endif /* (AOSAR_TEST_TX_STOP) == STD_ON */
#if ((AOSAR_HOST_TX_N_TIMES) == STD_OFF) && ((AOSAR_HOST_TX_RETRY) == STD_OFF)
        .HasUpdateBit = TRUE, .UpdateBitPosition = 15u,
#endif /* N-Times and Retry off */
        .HasInvalidValue = TRUE, .InvalidValue = 0xFEu,
    },
    AOSAR_AT(ComConf_ComSignal_FdPageTagTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 320u, .Endianness = COM_OPAQUE,
            .Type = COM_UINT8_N, .Array = &Com_ByteArray,
        },
        .TransferProperty = COM_PENDING,
    },
    AOSAR_AT(ComConf_ComSignal_FdPageCodeTx - (COM_RX_SIGNAL_COUNT)) {
#if (AOSAR_HOST_TX_MODES) == STD_ON
        .Filter = &Com_PageChanged,
#endif /* (AOSAR_HOST_TX_MODES) == STD_ON */
        .Layout = {
            .BitPosition = 23u, .BitSize = 16u, .Endianness = COM_BIG_ENDIAN,
            .Type = COM_UINT16, .InitialValue = 0x1234u,
        },
        .TransferProperty = COM_PENDING,
    },
    AOSAR_AT(ComConf_ComSignal_FdCountTx - (COM_RX_SIGNAL_COUNT)) {
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
        .AckNotification = &Com_RecordAck,
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
        .Layout = {
            .BitPosition = 4u, .BitSize = 12u, .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT16,
        },
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .GroupTransferProperty = COM_GROUP_PENDING,
        .TransferProperty = COM_TRIGGERED_ON_CHANGE,
#elif (AOSAR_HOST_TX_TRIGGER) == STD_ON
        .GroupTransferProperty = COM_GROUP_TRIGGERED_ON_CHANGE,
        .TransferProperty = COM_TRIGGERED_ON_CHANGE,
#elif (AOSAR_HOST_TX_RETRY) == STD_ON
        .TransferProperty = COM_TRIGGERED_WITHOUT_REPETITION,
#else
        .TransferProperty = COM_TRIGGERED,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
#if (AOSAR_TEST_TX_STOP) == STD_ON
        .ErrorCallback = &Com_HostTxError,
        .ErrorHandle = 1u,
#endif /* (AOSAR_TEST_TX_STOP) == STD_ON */
#if ((AOSAR_HOST_TX_RETRY) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .TimeoutTicks = 17u,
#if (COM_TX_TIMEOUT_DEM) == STD_ON
        .TimeoutEvent = DemConf_DemEventParameter_FdRecordTx,
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#elif (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .TimeoutTicks = 11u,
#elif (AOSAR_TEST_TX_STOP) == STD_ON
        .TimeoutTicks = 7u,
#else
        .TimeoutTicks = 3u,
#endif /* Retry or explicit send variant */
#if ((AOSAR_HOST_TX_N_TIMES) == STD_OFF) && \
    ((AOSAR_HOST_TX_RETRY) == STD_OFF) && ((AOSAR_HOST_TX_TRIGGER) == STD_OFF)
        .HasUpdateBit = TRUE, .UpdateBitPosition = 0u,
#endif /* FdData without repetitions */
        .HasInvalidValue = TRUE, .InvalidValue = 0xFFEu,
    },
    AOSAR_AT(ComConf_ComSignal_FdTagTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 16u, .Endianness = COM_OPAQUE,
            .Type = COM_UINT8_N, .Array = &Com_ByteArray,
        },
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .GroupTransferProperty = COM_GROUP_TRIGGERED_ON_CHANGE,
#elif (AOSAR_HOST_TX_TRIGGER) == STD_ON
        .GroupTransferProperty = COM_GROUP_PENDING,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
        .TransferProperty = COM_PENDING,
    },
    AOSAR_AT(ComConf_ComSignal_FdModeTx - (COM_RX_SIGNAL_COUNT)) {
#if (AOSAR_HOST_TX_MODES) == STD_ON
        .Filter = &Com_RecordEnabled,
#endif /* (AOSAR_HOST_TX_MODES) == STD_ON */
        .Layout = {
            .BitPosition = 392u, .BitSize = 4u, .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8,
        },
#if ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .GroupTransferProperty = COM_GROUP_TRIGGERED_ON_CHANGE,
#endif /* N-Times or explicit send variant */
        .TransferProperty = COM_PENDING, .HasInvalidValue = TRUE, .InvalidValue = 0xEu,
    },
    AOSAR_AT(ComConf_ComSignal_CommandState - (COM_RX_SIGNAL_COUNT)) {
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
        .AckNotification = &Com_StateAck,
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if ((AOSAR_HOST_TX_MODES) == STD_ON) || ((AOSAR_HOST_TX_MDT) == STD_ON) || \
    ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || \
    ((AOSAR_HOST_TX_RETRY) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .Filter = &Com_CommandEnabled,
#endif /* Host transmit mode or timing variant */
        .Layout = {
            .BitPosition = 0u, .BitSize = 4u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 1u,
        },
        .TransferProperty = COM_PENDING,
#if (AOSAR_HOST_TX_RETRY) == STD_ON
        .TimeoutTicks = 12u,
#if (COM_TX_TIMEOUT_DEM) == STD_ON
        .TimeoutEvent = DemConf_DemEventParameter_CommandState,
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#elif ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || ((AOSAR_HOST_TX_TRIGGER) == STD_ON)
        .TimeoutTicks = 7u,
#else
        .TimeoutTicks = 3u,
#endif /* (AOSAR_HOST_TX_RETRY) == STD_ON */
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &Com_StateTimeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    AOSAR_AT(ComConf_ComSignal_CommandValue - (COM_RX_SIGNAL_COUNT)) {
        .HasInvalidValue = TRUE, .InvalidValue = 0xFFFu,
        .Layout = {
            .BitPosition = 4u, .BitSize = 12u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT16, .InitialValue = 0u,
        },
#if ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || ((AOSAR_HOST_TX_RETRY) == STD_ON)
        .TransferProperty = COM_TRIGGERED_WITHOUT_REPETITION,
#else
        .TransferProperty = COM_PENDING,
#endif /* N-Times or Retry */
        .TimeoutTicks = 15u,
    },
    AOSAR_AT(ComConf_ComSignal_CommandByte - (COM_RX_SIGNAL_COUNT)) {
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
        .AckNotification = &Com_ByteAck,
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
        .Layout = {
            .BitPosition = 16u, .BitSize = 8u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 0x7Eu,
        },
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .TransferProperty = COM_TRIGGERED_ON_CHANGE,
#else
        .TransferProperty = COM_TRIGGERED,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
#if (AOSAR_TEST_TX_STOP) == STD_ON
        .ErrorCallback = &Com_HostTxError,
        .ErrorHandle = 0u,
#endif /* (AOSAR_TEST_TX_STOP) == STD_ON */
        .TimeoutTicks = 13u,
#if (COM_TX_TIMEOUT_DEM) == STD_ON
        .TimeoutEvent = DemConf_DemEventParameter_CommandByte,
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &Com_ByteTimeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    AOSAR_AT(ComConf_ComSignal_FdTrim - (COM_RX_SIGNAL_COUNT)) {
#if (AOSAR_HOST_TX_MODES) == STD_ON
        .Filter = &Com_NegativeTrim,
#endif /* (AOSAR_HOST_TX_MODES) == STD_ON */
        .Layout = {
            .BitPosition = 496u, .BitSize = 7u, .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_SINT8, .InitialValue = 0,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = (Com_SignalValueType)-64,
    },
    AOSAR_AT(ComConf_ComSignal_FdStreamTx - (COM_RX_SIGNAL_COUNT)) {
#if (AOSAR_HOST_TX_MODES) == STD_ON
        .Filter = &Com_Alternate,
#endif /* (AOSAR_HOST_TX_MODES) == STD_ON */
        .Layout = {
            .BitPosition = 8u, .Endianness = COM_OPAQUE,
            .Type = COM_UINT8_DYN, .Array = &Com_Stream,
        },
#if (AOSAR_HOST_TX_TRIGGER) == STD_ON
        .TransferProperty = COM_PENDING,
#elif ((AOSAR_HOST_TX_N_TIMES) == STD_ON) || ((AOSAR_HOST_TX_RETRY) == STD_ON)
        .TransferProperty = COM_TRIGGERED_ON_CHANGE,
#else
        .TransferProperty = COM_TRIGGERED,
#endif /* (AOSAR_HOST_TX_TRIGGER) == STD_ON */
        .HasInvalidValue = TRUE,
#if (AOSAR_HOST_TX_N_TIMES) == STD_OFF
        .HasUpdateBit = TRUE, .UpdateBitPosition = 7u,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_OFF */
    },
    AOSAR_AT(ComConf_ComSignal_FdBlockTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 400u, .Endianness = COM_OPAQUE,
            .Type = COM_UINT8_N, .Array = &Com_FdBlock,
        },
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .TransferProperty = COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION,
#else
        .TransferProperty = COM_PENDING,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
        .HasInvalidValue = TRUE,
    },
    AOSAR_AT(ComConf_ComSignal_FdSpeedTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 283u, .BitSize = 32u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_FLOAT32, .InitialValue = 0u,
        },
#if (AOSAR_HOST_TX_N_TIMES) == STD_ON
        .TransferProperty = COM_TRIGGERED_ON_CHANGE_WITHOUT_REPETITION,
#else
        .TransferProperty = COM_PENDING,
#endif /* (AOSAR_HOST_TX_N_TIMES) == STD_ON */
        .HasInvalidValue = TRUE, .InvalidValue = FD_SPEED_INVALID,
    },
    AOSAR_AT(ComConf_ComSignal_FdDistanceTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 27u, .BitSize = 64u,
            .Endianness = COM_BIG_ENDIAN,
            .Type = COM_FLOAT64, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = FD_DISTANCE_INVALID,
    },
    AOSAR_AT(ComConf_ComSignal_FdRawTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 96u, .BitSize = 32u,
            .Endianness = COM_OPAQUE,
            .Type = COM_FLOAT32, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
    },
    AOSAR_AT(ComConf_ComSignal_FdTimeTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 131u, .BitSize = 64u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT64, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = UINT64_MAX - 1u,
    },
    AOSAR_AT(ComConf_ComSignal_FdBalanceTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 211u, .BitSize = 64u,
            .Endianness = COM_BIG_ENDIAN,
            .Type = COM_SINT64, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = (Com_SignalValueType)INT64_MIN,
    },
    AOSAR_AT(ComConf_ComSignal_FdTicksTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 323u, .BitSize = 32u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT32, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = 0xFFFFFFFEu,
    },
    AOSAR_AT(ComConf_ComSignal_FdPositionTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 363u, .BitSize = 32u, .Endianness = COM_BIG_ENDIAN,
            .Type = COM_SINT32, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = (Com_SignalValueType)INT32_MIN,
    },
    AOSAR_AT(ComConf_ComSignal_FdReadyTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 465u, .BitSize = 1u, .Endianness = COM_BIG_ENDIAN,
            .Type = COM_BOOLEAN, .InitialValue = FALSE,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = FALSE,
    },
    AOSAR_AT(ComConf_ComSignal_FdDeltaTx - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 459u, .BitSize = 10u, .Endianness = COM_BIG_ENDIAN,
            .Type = COM_SINT16, .InitialValue = 0,
        },
        .TransferProperty = COM_PENDING,
        .HasInvalidValue = TRUE, .InvalidValue = (Com_SignalValueType)-512,
    },
    AOSAR_AT(ComConf_ComSignal_FdByte - (COM_RX_SIGNAL_COUNT)) {
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
        .AckNotification = &Com_FdByteAck,
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
        .HasInvalidValue = TRUE, .InvalidValue = 0xFFu,
        .Layout = {
            .BitPosition = 504u, .BitSize = 8u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 0u,
        },
        .TransferProperty = COM_TRIGGERED,
#if (AOSAR_TEST_TX_STOP) == STD_ON
        .ErrorCallback = &Com_HostTxError,
        .ErrorHandle = 3u,
#endif /* (AOSAR_TEST_TX_STOP) == STD_ON */
#if ((AOSAR_HOST_TX_N_TIMES) == STD_OFF) && \
    ((AOSAR_HOST_TX_RETRY) == STD_OFF) && ((AOSAR_HOST_TX_TRIGGER) == STD_OFF)
        .HasUpdateBit = TRUE,
        .UpdateBitPosition = 503u,
#endif /* FdData without repetitions */
        .TimeoutTicks = 19u,
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &Com_FdByteTimeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    }
};

#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(Com_TxIPdus, COM_TX_IPDU_COUNT);
AOSAR_CHECK_TABLE(Com_TxSignalRefs, COM_TX_SIGNAL_COUNT);
AOSAR_CHECK_TABLE(Com_TxSignalConfigs, COM_TX_SIGNAL_COUNT);
#endif /* AOSAR_COUNT_ROWS */
#endif /* (COM_TX_IPDU_COUNT) > 0u */
