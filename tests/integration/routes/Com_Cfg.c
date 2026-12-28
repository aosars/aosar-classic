/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.c
 * @brief Keep TP signal IDs local while the PduR Tx prefix changes.
 */
#include "Com_Cfg.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_FilterConfig.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "Dem.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"
#include "config_table.h"
#include "route_ack.h"

static const Com_ArrayConfigType classic = { .Length = 10u };
static const Com_ArrayConfigType fd = { .Length = 69u };
static const Com_ArrayConfigType octets = { .Length = 8u };

AOSAR_TABLE_CONST uint32 AOSAR_TABLE(Com_TimeoutEventIds,
                                     COM_TIMEOUT_EVENT_COUNT) = {
    0x430u,
    0x431u,
    0x604u,
};

const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;
AOSAR_TABLE_CONST Com_RxIPduConfigType AOSAR_TABLE(Com_RxIPdus,
                                                   COM_RX_IPDU_COUNT) = {
    { .Layout = { 10u, 0u, 1u, COM_TP }, .TpSlot = 1u },
    { .Layout = { 69u, 1u, 1u, COM_TP }, .TpSlot = 2u },
    { .Layout = { 8u, 2u, 1u, COM_TP }, .TpSlot = 3u },
    { .Layout = { 8u, 3u, 1u, COM_TP }, .TpSlot = 4u },
    { .Layout = { 1u, 4u, 1u, COM_TP }, .TpSlot = 5u },
#if (COM_RX_IPDU_COUNT) > (COM_RX_TP_COUNT)
    { .Layout = { 1u, 5u, 1u, COM_NORMAL } },
    { .Layout = { 1u, 6u, 1u, COM_NORMAL } },
#endif /* (COM_RX_IPDU_COUNT) > (COM_RX_TP_COUNT) */
};
AOSAR_TABLE_CONST Com_SignalIdType AOSAR_TABLE(Com_RxSignalRefs,
                                               COM_RX_SIGNAL_COUNT) = {
    1u, 0u, 2u, 3u, 4u,
#if (COM_RX_IPDU_COUNT) > (COM_RX_TP_COUNT)
    5u, 6u,
#endif /* (COM_RX_IPDU_COUNT) > (COM_RX_TP_COUNT) */
};
AOSAR_TABLE_CONST Com_SignalConfigType AOSAR_TABLE(Com_RxSignalConfigs,
                                                   COM_RX_SIGNAL_COUNT) = {
    { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &fd },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &classic },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &octets },
    { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &octets },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
#if (COM_RX_IPDU_COUNT) > (COM_RX_TP_COUNT)
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
    { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
#endif /* (COM_RX_IPDU_COUNT) > (COM_RX_TP_COUNT) */
};

#if (COM_RX_FILTER) == STD_ON
/* Both segmented transfers pass. Filter the single-frame signal only. */
const Com_RxFilterType Com_RxFilters[COM_RX_SIGNAL_COUNT] = {
    [4] = { .Algorithm = COM_FILTER_MASKED_NEW_EQUALS_X,
            .Params.Masked = { .Mask = 0x80, .X = 0x80 } }
};
#endif /* (COM_RX_FILTER) == STD_ON */

#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(Com_RxIPdus, COM_RX_IPDU_COUNT);
AOSAR_CHECK_TABLE(Com_RxSignalRefs, COM_RX_SIGNAL_COUNT);
AOSAR_CHECK_TABLE(Com_RxSignalConfigs, COM_RX_SIGNAL_COUNT);
#endif /* AOSAR_COUNT_ROWS */

AOSAR_TABLE_CONST Com_TxIPduConfigType AOSAR_TABLE(Com_TxIPdus,
                                                   COM_TX_IPDU_COUNT) = {
    { .Layout = { 10u, 0u, 1u, COM_TP },
      .PduRId = (PDUR_TX_ROUTE_COUNT) + 0u,
#if (COM_CANCELLATION_SUPPORT) == STD_ON
      .CancelOnTimeout = TRUE,
#endif /* (COM_CANCELLATION_SUPPORT) == STD_ON */
      .FirstTimeoutTicks = 3u,
      .TpSlot = 1u },
    { .Layout = { 69u, 1u, 1u, COM_TP },
      .PduRId = (PDUR_TX_ROUTE_COUNT) + 1u,
#if (COM_CANCELLATION_SUPPORT) == STD_ON
      .CancelOnTimeout = TRUE,
#endif /* (COM_CANCELLATION_SUPPORT) == STD_ON */
      .FirstTimeoutTicks = 2u,
      .TpSlot = 2u },
    { .Layout = { 8u, 2u, 1u, COM_TP },
      .PduRId = (PDUR_TX_ROUTE_COUNT) + 2u,
      .TpSlot = 3u },
    { .Layout = { 1u, 3u, 1u, COM_TP },
      .PduRId = (PDUR_TX_ROUTE_COUNT) + 3u,
      .FirstTimeoutTicks = 1u,
      .TpSlot = 4u },
#if (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT)
    { .Layout = { 1u, 4u, 1u, COM_NORMAL }, .PduRId = 0u },
    { .Layout = { 1u, 5u, 1u, COM_NORMAL }, .PduRId = 1u },
#endif /* (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT) */
};
AOSAR_TABLE_CONST Com_SignalIdType AOSAR_TABLE(Com_TxSignalRefs,
                                               COM_TX_SIGNAL_COUNT) = {
    (COM_RX_SIGNAL_COUNT) + 1u, (COM_RX_SIGNAL_COUNT) + 0u,
    (COM_RX_SIGNAL_COUNT) + 2u, (COM_RX_SIGNAL_COUNT) + 3u,
#if (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT)
    (COM_RX_SIGNAL_COUNT) + 4u, (COM_RX_SIGNAL_COUNT) + 5u,
#endif /* (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT) */
};
#ifndef AOSAR_COUNT_ROWS
uint32 route_ack_count;
CbkHandleIdType route_ack_handle;
uint32 route_event_count;
route_event route_last;
route_event route_previous;

Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    ++route_event_count;
    route_previous = route_last;
    route_last = (route_event){ EventId, EventStatus };
    return E_OK;
}

static void record_ack(CbkHandleIdType handle)
{
    ++route_ack_count;
    route_ack_handle = handle;
}

const Com_TxAckCallbackType Com_TxAckCallbacks[COM_TX_ACK_CALLBACK_COUNT] = {
    &record_ack
};
#endif /* !defined(AOSAR_COUNT_ROWS) */

static const Com_TxNotificationType classic_ack = { 0u, 0x143u };
static const Com_TxNotificationType fd_ack = { 0u, 0x254u };
static const Com_TxNotificationType octets_ack = { 0u, 0x476u };
static const Com_TxNotificationType single_ack = { 0u, 0x587u };
#if (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT)
static const Com_TxNotificationType normal_ack = { 0u, 0x365u };
#endif /* (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT) */

AOSAR_TABLE_CONST Com_TxSignalConfigType AOSAR_TABLE(Com_TxSignalConfigs,
                                                     COM_TX_SIGNAL_COUNT) = {
    { .Layout = { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &fd },
      .TimeoutTicks = 3u,
      .TimeoutEvent = 0x431u,
      .AckNotification = &fd_ack },
    { .Layout = { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &classic },
      .TimeoutTicks = 2u,
      .TimeoutEvent = 0x430u,
      .AckNotification = &classic_ack },
    { .Layout = { 0u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &octets },
      .AckNotification = &octets_ack },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .TimeoutTicks = 1u,
      .TimeoutEvent = 0x604u,
      .AckNotification = &single_ack },
#if (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT)
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
      .AckNotification = &normal_ack },
    { .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR } },
#endif /* (COM_TX_IPDU_COUNT) > (COM_TX_TP_COUNT) */
};

#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(Com_TimeoutEventIds, COM_TIMEOUT_EVENT_COUNT);
AOSAR_CHECK_TABLE(Com_TxIPdus, COM_TX_IPDU_COUNT);
AOSAR_CHECK_TABLE(Com_TxSignalRefs, COM_TX_SIGNAL_COUNT);
AOSAR_CHECK_TABLE(Com_TxSignalConfigs, COM_TX_SIGNAL_COUNT);
#endif /* AOSAR_COUNT_ROWS */
