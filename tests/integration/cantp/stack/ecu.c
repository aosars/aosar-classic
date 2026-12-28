/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ecu.c
 * @brief Host CAN loopback with one data and reverse FC pair per route.
 */
#include "stack.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include <CanTp_Channels.h>
#include "CanTp_Config.h"
#include "Com.h"
#include "ComStack_Types.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_GroupConfig.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Platform_Types.h"
#include "Std_Types.h"

/* ADR-31. For Tx frame i the TP slot is i+1, the CanIf Tx row within
 * the TP suffix is i+2 and the confirmation slot is i+3 (modulo five).
 * The receive-only ECU drops the two IF Tx rows but still sends FC. */
const PduIdType PduR_RxDestinations[2] = { 0u, 1u };
const uint32 PduR_RxDestinationCount = 2u;
const PduIdType LSduR_RxDestinations[2] = { 0u, 1u };
const uint32 LSduR_RxDestinationCount = 2u;
#if (COM_TX_IPDU_COUNT) > 0u
const PduIdType PduR_TxDestinations[2] = { 0u, 1u };
const PduIdType PduR_TxConfirmations[2] = { 0u, 1u };
const PduIdType LSduR_TxDestinations[2] = { 0u, 1u };
const PduIdType LSduR_TxConfirmations[2] = { 0u, 1u };

const PduR_TpTxRouteType PduR_TpTxRoutes[5] = { { 0u, TRUE, FALSE },
                                                { 1u, TRUE, FALSE },
                                                { 2u, TRUE, FALSE },
                                                { 3u, TRUE, TRUE },
                                                { STACK_MIXED_TX_NSDU, TRUE,
                                                  TRUE } };
const PduIdType PduR_TpTxConfirmations[5] = { CLASSIC, FD, FIXED, NORMAL_FIXED,
                                              MIXED };
const PduIdType LSduR_TpTxDestinations[5] = { 3u, 4u, 5u, 6u, 2u };
#else
const PduIdType LSduR_TpTxDestinations[5] = { 1u, 2u, 3u, 4u, 0u };
#endif /* (COM_TX_IPDU_COUNT) > 0u */
const PduR_TpRxRouteType PduR_TpRxRoutes[5] = { { CLASSIC, FALSE },
                                                { FD, FALSE },
                                                { FIXED, FALSE },
                                                { NORMAL_FIXED, TRUE },
                                                { MIXED, TRUE } };
const PduIdType LSduR_TpRxDestinations[5] = { 4u, 2u, 0u, 1u, 3u };
const PduIdType LSduR_TpTxConfirmations[5] = { 2u, 3u, 4u, 0u, 1u };

/* ADR-07..09. The alternate ECU uses the two metadata-free Com
 * routes for specific dynamic IDs. Nonzero template octets must
 * disappear on Tx. Rx admits any pair so CanTp must check it. */
#if defined(TEST_SPECIFIC)
#define SPECIFIC_CAN_ID_32 TRUE
#define CLASSIC_ID         0x94CE55AAu
#define FD_ID              0xD4DA55AAu
/* ADR-20. Swap the bus for each generic route, keeping the two
 * specific routes above at a distinct priority. */
#define NORMAL_ID 0xD8DA0000u
#define NORMAL_DL 64u
#define MIXED_ID  0x98CE0000u
#define MIXED_DL  8u
#else
#define SPECIFIC_CAN_ID_32 FALSE
#define CLASSIC_ID         0x321u
#define FD_ID              0x40000322u
#define NORMAL_ID          0x98DA0000u
#define NORMAL_DL          8u
#define MIXED_ID           0xD8CE0000u
#define MIXED_DL           64u
#endif /* TEST_SPECIFIC */

const CanIf_RxPduConfigType CanIf_RxPdus[7] = {
    { .CanId = 1u, .MinLength = 1u, .LSduRId = 0u },
    { .CanId = 2u, .MinLength = 1u, .LSduRId = 1u },
#if defined(TEST_SPECIFIC)
    { .CanId = 0x94CE0000u,
      .MinLength = 1u,
      .LSduRId = 3u,
      .Match = CANIF_RX_MASK,
      .MaskOrUpper = 0xDFFF0000u,
      .UseCanId32 = TRUE },
    { .CanId = 0xD4DA0000u,
      .MinLength = 1u,
      .LSduRId = 4u,
      .Match = CANIF_RX_MASK,
      .MaskOrUpper = 0xDFFF0000u,
      .UseCanId32 = TRUE },
#else
    { .CanId = CLASSIC_ID, .MinLength = 1u, .LSduRId = 3u },
    { .CanId = FD_ID, .MinLength = 1u, .LSduRId = 4u },
#endif /* TEST_SPECIFIC */
    { .CanId = 0x323u, .MinLength = 1u, .LSduRId = 5u },
    { .CanId = NORMAL_ID,
      .MinLength = 1u,
      .LSduRId = 6u,
      .Match = CANIF_RX_MASK,
      .MaskOrUpper = 0xDFFF0000u,
      .UseCanId32 = TRUE },
    { .CanId = MIXED_ID,
      .MinLength = 1u,
      .LSduRId = 2u,
      .Match = CANIF_RX_MASK,
      .MaskOrUpper = 0xDFFF0000u,
      .UseCanId32 = TRUE },
};
const uint32 CanIf_RxPduCount = 7u;
const CanIf_TxPduConfigType CanIf_TxPdus[CANIF_TX_PDU_COUNT] = {
#if (LSDUR_TX_ROUTE_COUNT) > 0u
    { .CanId = 1u, .Hth = CANIF_HTH, .Length = 1u, .ConfirmationId = 0u },
    { .CanId = 2u, .Hth = CANIF_HTH, .Length = 1u, .ConfirmationId = 1u },
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */
    { .CanId = NORMAL_ID,
      .Hth = CANIF_HTH,
      .Length = NORMAL_DL,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 1u,
      .UseCanId32 = TRUE,
      .CanIdMask = 0xFFFF0000u },
    { .CanId = MIXED_ID,
      .Hth = CANIF_HTH,
      .Length = MIXED_DL,
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 2u,
      .UseCanId32 = TRUE,
      .CanIdMask = 0xFFFF0000u },
    { .CanId = CLASSIC_ID,
      .Hth = CANIF_HTH,
      .Length = 8u,
#if defined(TEST_SPECIFIC)
      .UseCanId32 = TRUE,
      .CanIdMask = 0xFFFF0000u,
#endif /* TEST_SPECIFIC */
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 3u },
    { .CanId = FD_ID,
      .Hth = CANIF_HTH,
      .Length = 64u,
#if defined(TEST_SPECIFIC)
      .UseCanId32 = TRUE,
      .CanIdMask = 0xFFFF0000u,
#endif /* TEST_SPECIFIC */
      .ConfirmationId = (LSDUR_TX_ROUTE_COUNT) + 4u },
    { .CanId = 0x323u,
      .Hth = CANIF_HTH,
      .Length = 8u,
      .ConfirmationId = LSDUR_TX_ROUTE_COUNT },
};

/* ADR-32. Rotate the first three Rx rows. Data indexes the local
 * direction. FcSlot indexes the opposite direction from one. */
static const CanTp_FrameType rx_frames[5] = {
    { 2u, FD_ID, 64u, SPECIFIC_CAN_ID_32 },
    { 3u, 0x323u, 8u, FALSE },
    { 1u, CLASSIC_ID, 8u, SPECIFIC_CAN_ID_32 },
    { 4u, NORMAL_ID, NORMAL_DL, TRUE },
    { 0u, MIXED_ID, MIXED_DL, TRUE }
};
static const CanTp_FrameType tx_frames[5] = {
    { 1u, CLASSIC_ID, 8u, SPECIFIC_CAN_ID_32 },
    { 2u, FD_ID, 64u, SPECIFIC_CAN_ID_32 },
    { 3u, 0x323u, 8u, FALSE },
    { 4u, NORMAL_ID, NORMAL_DL, TRUE },
    { 0u, MIXED_ID, MIXED_DL, TRUE }
};

/* Classic and FD compete with Mixed 29 for the same Tx channel. */
static const CanTp_RxNSduType rx[5] = {
    { .Link = { .Id = 0u,
                .CallbackId = 0u,
                .Length = 128u,
                .Channel = 0u,
#if defined(TEST_SPECIFIC)
                .NSa = { 0x12u, TRUE },
                .NTa = { 0x34u, TRUE },
                .Format = CANTP_MIXED29BIT,
                .NAe = { 0x56u, TRUE },
#endif /* TEST_SPECIFIC */
                .DataFrame = 2u,
                .FcSlot = 1u,
                .Padding = TRUE },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u,
      .Bs = 2u,
      .STmin = 1u },
    { .Link = { .Id = 1u,
                .CallbackId = 1u,
                .Length = 520u,
                .Channel = 0u,
#if defined(TEST_SPECIFIC)
                .NSa = { 0x12u, TRUE },
                .NTa = { 0x34u, TRUE },
                .Format = CANTP_NORMALFIXED,
#endif /* TEST_SPECIFIC */
                .DataFrame = 0u,
                .FcSlot = 2u },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u,
      .Bs = 2u,
      .STmin = 1u },
    { .Link = { .Id = 2u,
                .CallbackId = 2u,
                .Length = 12u,
                .Channel = 1u,
                .DataFrame = 1u,
                .FcSlot = 3u },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u,
      .Bs = 2u,
      .STmin = 1u },
    { .Link = { .Id = 3u,
                .CallbackId = 3u,
                .Length = 63u,
                .Channel = 1u,
                .DataFrame = 3u,
                .FcSlot = 4u,
                .Generic = TRUE,
                .NTa = { 0u, TRUE },
                .Format = CANTP_NORMALFIXED },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u,
      .Bs = 2u,
      .STmin = 1u },
    { .Link = { .Id = STACK_MIXED_RX_NSDU,
                .CallbackId = 4u,
                .Length = 520u,
                .Channel = 0u,
                .DataFrame = 4u,
                .FcSlot = 5u,
                .Generic = TRUE,
                .NTa = { 0u, TRUE },
                .NAe = { 0u, TRUE },
                .Format = CANTP_MIXED29BIT },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u,
      .Bs = 2u,
      .STmin = 1u },
};
#if (COM_TX_IPDU_COUNT) > 0u
static const CanTp_TxNSduType tx[5] = {
    { .Link = { .Id = 0u,
                .CallbackId = 0u,
                .Length = 128u,
                .Channel = 0u,
#if defined(TEST_SPECIFIC)
                .NSa = { 0x12u, TRUE },
                .NTa = { 0x34u, TRUE },
                .Format = CANTP_MIXED29BIT,
                .NAe = { 0x56u, TRUE },
#endif /* TEST_SPECIFIC */
                .DataFrame = 0u,
                .FcSlot = 3u,
                .Padding = TRUE },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = 1u,
                .CallbackId = 1u,
                .Length = 520u,
                .Channel = 0u,
#if defined(TEST_SPECIFIC)
                .NSa = { 0x12u, TRUE },
                .NTa = { 0x34u, TRUE },
                .Format = CANTP_NORMALFIXED,
#endif /* TEST_SPECIFIC */
                .DataFrame = 1u,
                .FcSlot = 1u },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = 2u,
                .CallbackId = 2u,
                .Length = 12u,
                .Channel = 1u,
                .DataFrame = 2u,
                .FcSlot = 2u },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = 3u,
                .CallbackId = 3u,
                .Length = 63u,
                .Channel = 1u,
                .DataFrame = 3u,
                .FcSlot = 4u,
                .Generic = TRUE,
                .NSa = { 0u, TRUE },
                .Format = CANTP_NORMALFIXED },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = STACK_MIXED_TX_NSDU,
                .CallbackId = 4u,
                .Length = 520u,
                .Channel = 0u,
                .DataFrame = 4u,
                .FcSlot = 5u,
                .Generic = TRUE,
                .NSa = { 0u, TRUE },
                .NAe = { 0u, TRUE },
                .Format = CANTP_MIXED29BIT },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
};
#endif /* (COM_TX_IPDU_COUNT) > 0u */
const CanTp_ConfigType CanTp_Config = {
    .ChannelCount = AOSAR_CANTP_CHANNEL_COUNT,
    .PeriodUs = 1000u,
    .PaddingByte = 0xA5u,
    .FlexibleDataRate = TRUE,
    .GenericConnections = TRUE,
    .DynId = TRUE,
    .RxFrames = CANTP_TABLE(rx_frames),
    .TxFrames = CANTP_TABLE(tx_frames),
#if (COM_TX_IPDU_COUNT) > 0u
    .Tx = CANTP_TABLE(tx),
#endif /* (COM_TX_IPDU_COUNT) > 0u */
    .Rx = CANTP_TABLE(rx),
};

#if (COM_TX_IPDU_COUNT) > 0u
const Com_IpduGroupConfigType Com_IpduGroups[2] = { { COM_GROUP_RX, 0u, 5u },
                                                    { COM_GROUP_TX, 5u, 5u } };
const PduIdType Com_IpduGroupMembers[10] = { CLASSIC,      FD,    FIXED,
                                             NORMAL_FIXED, MIXED, CLASSIC,
                                             FD,           FIXED, NORMAL_FIXED,
                                             MIXED };
#else
const Com_IpduGroupConfigType Com_IpduGroups[1] = { { COM_GROUP_RX, 0u, 5u } };
const PduIdType Com_IpduGroupMembers[5] = { CLASSIC, FD, FIXED, NORMAL_FIXED,
                                            MIXED };
#endif /* (COM_TX_IPDU_COUNT) > 0u */
/* A local Rx default is read before any frame supplies the CAN address.
 * Preserve both bytes of each item. Slot one uses a different tuple. */
static const Com_MetaDataValueType rx_normal = { { 0x11u, 1u, 0x22u, 2u, 0u } };
static const Com_MetaDataValueType initial = { { 0x11u, 0u, 0x22u, 0u,
                                                 0x43u } };
static const Com_MetaDataConfigType normal = {
    0u,
    &rx_normal,
    { COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16, COM_NO_ITEM }
};
static const Com_MetaDataConfigType mixed = {
    1u,
    &initial,
    { COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16, COM_ADDRESS_EXTENSION_8 }
};
static const Com_ArrayConfigType classic = { .Length = 128u };
static const Com_ArrayConfigType fd = { .Length = 520u };
static const Com_ArrayConfigType fixed_array = { .Length = 12u };
static const Com_ArrayConfigType normal_fixed_tail = { .Length = 56u };
static const Com_ArrayConfigType tail = { .Length = 512u };

const Com_RxIPduConfigType Com_RxIPdus[7] = {
    { .Layout = { 1u, 0u, 1u, COM_NORMAL } },
    { .Layout = { 1u, 1u, 1u, COM_NORMAL } },
    { .Layout = { 128u, 2u, 1u, COM_TP }, .TpSlot = 1u, .CalloutSlot = 1u },
    { .Layout = { 520u, 3u, 1u, COM_TP }, .TpSlot = 2u, .CalloutSlot = 1u },
    { .Layout = { 12u, 4u, 1u, COM_TP }, .TpSlot = 3u, .CalloutSlot = 1u },
    { .Layout = { 63u, 5u, 2u, COM_TP },
      .TpSlot = 4u,
      .MetaData = &normal,
      .TpAddressLength = 4u,
      .CalloutSlot = 1u },
    { .Layout = { 520u, 7u, 2u, COM_TP },
      .TpSlot = 5u,
      .MetaData = &mixed,
      .TpAddressLength = 5u,
      .CalloutSlot = 1u,
      .DeferredSlot = 1u,
      .SignalProcessing = COM_DEFERRED },
};
const uint32 Com_RxIPduCount = 7u;
const uint32 Com_RxSignalCount = 9u;
const Com_SignalIdType Com_RxSignalRefs[9] = { 0u,       1u,       RX_CLASSIC,
                                               RX_FD,    RX_FIXED, RX_TAG,
                                               RX_SHORT, RX_FLAG,  RX_TAIL };
const Com_SignalConfigType Com_RxSignalConfigs[9] = {
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &classic },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &fd },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &fixed_array },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 56u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &normal_fixed_tail },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 64u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &tail },
};
#if (COM_RX_TIMEOUT_DEM) == STD_ON
/* Keep the available events independent of the two signal references. */
#ifndef STACK_RX_EVENT
#define STACK_RX_EVENT 0x31u
#endif /* !defined(STACK_RX_EVENT) */
#ifndef STACK_FIRST_EVENT
#define STACK_FIRST_EVENT 0x31u
#endif /* !defined(STACK_FIRST_EVENT) */
#ifndef STACK_LAST_EVENT
#define STACK_LAST_EVENT 0x62u
#endif /* !defined(STACK_LAST_EVENT) */
const uint32 Com_TimeoutEventIds[COM_TIMEOUT_EVENT_COUNT] = {
    STACK_FIRST_EVENT, STACK_LAST_EVENT
};
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */

const Com_RxPolicyType Com_RxPolicies[9] = {
    [RX_TAG] = { .HasUpdateBit = TRUE, .UpdateBitPosition = 55u },
    [RX_FLAG] = { .HasUpdateBit = TRUE, .UpdateBitPosition = 56u },
    [RX_TAIL] = { .Notify = TRUE,
                  .FirstTimeoutTicks = 3u,
                  .TimeoutTicks = 3u,
#if (COM_RX_TIMEOUT_DEM) == STD_ON
                  .TimeoutEvent = STACK_RX_EVENT,
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
                  .Handle = RX_TAIL }
};

#if (COM_TX_IPDU_COUNT) > 0u
#if ((COM_TX_TIMEOUT_DEM) == STD_ON) && !defined(STACK_TX_EVENT)
#define STACK_TX_EVENT 0x62u
#endif /* Tx Dem reporting with the default event */

/* Only the negative Com_Init fixtures set either high byte. */
#ifndef STACK_TX_SA_HIGH
#define STACK_TX_SA_HIGH 0u
#endif /* !defined(STACK_TX_SA_HIGH) */
#ifndef STACK_TX_TA_HIGH
#define STACK_TX_TA_HIGH 0u
#endif /* !defined(STACK_TX_TA_HIGH) */
static const Com_MetaDataValueType tx_pair = { { 255u, STACK_TX_SA_HIGH, 0u,
                                                 STACK_TX_TA_HIGH, 0u } };
static const Com_MetaDataValueType tx_initial = { { 1u, 0u, 2u, 0u, 3u } };
static const Com_MetaDataConfigType tx_normal = {
    0u, &tx_pair, { COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16, COM_NO_ITEM }
};
static const Com_MetaDataConfigType tx_mixed = {
    1u,
    &tx_initial,
    { COM_SOURCE_ADDRESS_16, COM_TARGET_ADDRESS_16, COM_ADDRESS_EXTENSION_8 }
};
static const Com_TxModeConfigType silent = { .Mode = COM_NONE };
static const Com_TxTimeoutNotificationType timeout = { 0u, TX_FLAG };
/* Serial application counter, reset in setUp before starting Com. */
uint32 tp_stop_count;

static void stopped(CbkHandleIdType handle)
{
    (void)handle;
    ++tp_stop_count;
}

/* The first NORMAL and TP sources default to their respective starts.
 * Only the Com initialization tests override these two bindings. */
#ifndef STACK_NORMAL_SOURCE
#define STACK_NORMAL_SOURCE 0u
#endif /* !defined(STACK_NORMAL_SOURCE) */
#ifndef STACK_TP_SOURCE
#define STACK_TP_SOURCE 2u
#endif /* !defined(STACK_TP_SOURCE) */
const Com_TxIPduConfigType Com_TxIPdus[7] = {
    { .Layout = { 1u, 0u, 1u, COM_NORMAL }, .PduRId = STACK_NORMAL_SOURCE },
    { .Layout = { 1u, 1u, 1u, COM_NORMAL }, .PduRId = 1u },
    { .Layout = { 128u, 2u, 1u, COM_TP },
      .PduRId = STACK_TP_SOURCE,
      .TpSlot = 1u },
    { .Layout = { 520u, 3u, 1u, COM_TP }, .PduRId = 3u, .TpSlot = 2u },
    { .Layout = { 12u, 4u, 1u, COM_TP },
      .PduRId = 4u,
      .TpSlot = 3u,
      .ModeTrue = { .Mode = COM_DIRECT,
                    .NumberOfRepetitions = 2u,
                    .RepetitionPeriodTicks = 2u },
      .ModeFalse = &silent },
    { .Layout = { 63u, 5u, 2u, COM_TP },
      .PduRId = 5u,
      .TpSlot = 4u,
      .MetaData = &tx_normal,
      .TpAddressLength = 4u,
      .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT },
    { .Layout = { 520u, 7u, 2u, COM_TP },
      .PduRId = 6u,
      .TpSlot = 5u,
      .MetaData = &tx_mixed,
      .TpAddressLength = 5u,
      .CalloutSlot = 1u,
      .CancelOnTimeout = TRUE,
      .MinimumDelayTicks = 3u,
      .FirstTimeoutTicks = 6u,
      .ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION },
};
const Com_SignalIdType Com_TxSignalRefs[9] = { COM_RX_SIGNAL_COUNT,
                                               COM_RX_SIGNAL_COUNT + 1u,
                                               TX_CLASSIC,
                                               TX_FD,
                                               TX_FIXED,
                                               TX_TAG,
                                               TX_SHORT,
                                               TX_FLAG,
                                               TX_TAIL };
const Com_TxSignalConfigType Com_TxSignalConfigs[9] = {
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR } },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR } },
    { .Layout = { 0u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &classic } },
    { .Layout = { 0u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &fd } },
    { .Layout = { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &fixed_array },
      .TransferProperty = COM_TRIGGERED,
      .ErrorCallback = &stopped },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .HasUpdateBit = TRUE,
      .UpdateBitPosition = 55u },
    { .Layout = { 56u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u,
                  &normal_fixed_tail } },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .HasUpdateBit = TRUE,
      .UpdateBitPosition = 56u,
      .TimeoutTicks = 6u,
#if (COM_TX_TIMEOUT_DEM) == STD_ON
      .TimeoutEvent = STACK_TX_EVENT,
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
      .TimeoutNotification = &timeout },
    { .Layout = { 64u, 0u, COM_OPAQUE, COM_UINT8_DYN, 0u, &tail } },
};
#endif /* (COM_TX_IPDU_COUNT) > 0u */
