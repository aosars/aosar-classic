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
 * @file CanTp.c
 * @brief Own the lifetime of a serial CanTp instance.
 */

#include "CanTp.h"
#include "CanTp_Cfg.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "Std_Types.h"
#if defined(AOSAR_CANTP_TABLES)
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#endif /* AOSAR_CANTP_TABLES */
#if !defined(AOSAR_CANTP_TABLES) || ((PDUR_TP_TX_ROUTE_COUNT) == 0) || \
    ((PDUR_TP_RX_ROUTE_COUNT) == 0) || \
    ((CANTP_CHANGE_PARAMETER_API) == STD_ON) || \
    ((CANTP_READ_PARAMETER_API) == STD_ON)
#include "ComStack_Types.h"
#endif /* Router rejection or parameter services */
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
#include "IdsM.h"
#endif /* Enabled security event references */
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"

/** @name Service IDs for lifecycle development errors
 * @see SWS_CanTp_00208, SWS_CanTp_00211
 * @{ */
#define CANTP_SID_INIT     0x01u
#define CANTP_SID_SHUTDOWN 0x02u
/** @} */

_Static_assert((CANTP_DEV_ERROR_DETECT) == STD_ON,
               "Invalid CANTP_DEV_ERROR_DETECT");
#elif (CANTP_DEV_ERROR_DETECT) == STD_OFF
_Static_assert((CANTP_DEV_ERROR_DETECT) == STD_OFF,
               "Invalid CANTP_DEV_ERROR_DETECT");
#else
#error "Invalid CANTP_DEV_ERROR_DETECT"
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */

/** @name Local receive parameter service IDs
 * @see SWS_CanTp_00302, SWS_CanTp_00323
 * @{ */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
#define CANTP_SID_CHANGE_PARAMETER 0x4Bu
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
#if (CANTP_READ_PARAMETER_API) == STD_ON
#define CANTP_SID_READ_PARAMETER 0x0Bu
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
/** @} */

/* Reject switches that select different paths in preprocessing and C.
 * @see ECUC_CanTp_00330, ECUC_CanTp_00318 */
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
_Static_assert((CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON,
               "Invalid CANTP_PENDING_TX_NSDU_SUPPORT");
#elif (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF
_Static_assert((CANTP_PENDING_TX_NSDU_SUPPORT) == STD_OFF,
               "Invalid CANTP_PENDING_TX_NSDU_SUPPORT");
#else
#error Invalid CANTP_PENDING_TX_NSDU_SUPPORT
#endif /* CANTP_PENDING_TX_NSDU_SUPPORT */

#if (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON
_Static_assert((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON,
               "Invalid CANTP_ENABLE_SECURITY_EVENT_REPORTING");
#elif (CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_OFF
_Static_assert((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_OFF,
               "Invalid CANTP_ENABLE_SECURITY_EVENT_REPORTING");
#else
#error Invalid CANTP_ENABLE_SECURITY_EVENT_REPORTING
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING */

_Static_assert(((CANTP_CHANNEL_CAPACITY) > 0) &&
                   ((CANTP_CHANNEL_CAPACITY) <= 65535u),
               "Invalid CanTp channel capacity");

#if defined(AOSAR_CANTP_TABLES)
/* A standalone transport can be linked to a peer instead of PduR.
 * Check the compiled directions here too. A reverse FC frame does
 * not require an upper N-SDU in the same direction.
 * @see SWS_CanTp_00076, SWS_CanTp_00078, SWS_CanTp_00147 */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
_Static_assert((PDUR_TP_RX_ROUTE_COUNT) > 0, "Missing Rx N-SDUs");
#else
_Static_assert((PDUR_TP_RX_ROUTE_COUNT) == 0, "Unexpected Rx N-SDUs");
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
_Static_assert((PDUR_TP_TX_ROUTE_COUNT) > 0, "Missing Tx N-SDUs");
#else
_Static_assert((PDUR_TP_TX_ROUTE_COUNT) == 0, "Unexpected Tx N-SDUs");
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
_Static_assert((LSDUR_TP_RX_ROUTE_COUNT) > 0, "Missing Rx frames");
#elif (LSDUR_TP_RX_ROUTE_COUNT) == 0
_Static_assert((LSDUR_TP_RX_ROUTE_COUNT) == 0, "Unexpected Rx frames");
#else
#error Negative LSDUR_TP_RX_ROUTE_COUNT
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
_Static_assert((LSDUR_TP_TX_ROUTE_COUNT) > 0, "Missing Tx frames");
#elif (LSDUR_TP_TX_ROUTE_COUNT) == 0
_Static_assert((LSDUR_TP_TX_ROUTE_COUNT) == 0, "Unexpected Tx frames");
#else
#error Negative LSDUR_TP_TX_ROUTE_COUNT
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* AOSAR_CANTP_TABLES */

#define CANTP_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

CanTp_RuntimeType CanTp_Runtime;

#define CANTP_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
/* MISRA C:2025 R20.10 (Advisory). Resolve short names only in the
 * CanTp and IdsM namespaces. The local declarator requires both to be
 * identifiers, so trailing arithmetic cannot change either value.
 * Each decision must be unique even if the IdsM symbols are identical.
 * @see ECUC_CanTp_00319, SWS_BSW_00251, SWS_IdsM_91031 */
#define CANTP_BIND_EVENT(key, name) \
    CANTP_EVENT_CASE(CANTP_SEV_##key, IdsMConf_IdsMEvent_##name, id##key##name)

/* The assertion checks the published constant before narrowing. Zero
 * is valid, so absence has no numeric sentinel. */
#define CANTP_EVENT_CASE(decision, id, local) \
    case (decision): { \
        _Static_assert((id) == (IdsM_SecurityEventIdType)(id), \
                       "Invalid IdsM event ID"); \
        const IdsM_SecurityEventIdType local = (id); \
        IdsM_ReportSecurityEvent((local), NULL_PTR, 0u, 1u, 1u, NULL_PTR); \
    } break

void CanTp_ReportSecurityEvent(CanTp_SecurityEventType event)
{
    switch (event) {
        CANTP_SECURITY_EVENT_REFS(CANTP_BIND_EVENT)
    default:
        /* The ECU omitted this event reference. */
        break;
    }
}
#endif /* Enabled security event references */

/* Clear the entire pool even when the next configuration is smaller.
 * No pending direction survives or notifies PduR during a reset.
 * @see SWS_CanTp_00030, SWS_CanTp_00200, SWS_CanTp_00202, SWS_CanTp_00273 */
static void CanTp_ResetChannels(void)
{
    /* Resetting every FIFO head discards all pending rows. Enqueue
     * replaces both the request and next link before exposing a row. */
    const CanTp_ChannelType idle = { 0 };
    for (uint32 i = 0u; i < (CANTP_CHANNEL_CAPACITY); ++i) {
        CanTp_Runtime.Channels[i] = idle;
    }
#if defined(AOSAR_CANTP_TABLES) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    /* Discard borrowed ECU rows before releasing the configuration. */
    CanTp_Runtime.Overflow.Count = 0u;
    CanTp_Runtime.Overflow.Due = 0u;
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    for (uint32 i = 0u; i < (LSDUR_TP_TX_ROUTE_COUNT); ++i) {
        CanTp_Runtime.Frames[i] = CANTP_FRAME_FREE;
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
        CanTp_Runtime.OverflowUs[i] = 0u;
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    }
#endif /* Configured Tx frames */
}

void CanTp_Init(const CanTp_ConfigType *CfgPtr)
{
    /* The ECU checker owns wire and peer validation. Check the compiled
     * directions before walking the tables or releasing a live session.
     * Reverse FC uses a frame slot, not an opposite PduR N-SDU.
     * @see SWS_CanTp_00111, SWS_CanTp_00170, SWS_CanTp_00293 */
#if defined(AOSAR_CANTP_TABLES)
    const boolean valid =
        (CfgPtr != NULL_PTR) &&
        (CfgPtr->Rx.Count <= (PDUR_TP_RX_ROUTE_COUNT)) &&
        (CfgPtr->Tx.Count <= (PDUR_TP_TX_ROUTE_COUNT)) &&
        (CfgPtr->RxFrames.Count == (LSDUR_TP_RX_ROUTE_COUNT)) &&
        (CfgPtr->TxFrames.Count == (LSDUR_TP_TX_ROUTE_COUNT)) &&
        CanTp_ValidateChannels(CfgPtr);
#elif (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const boolean valid = (CfgPtr != NULL_PTR) &&
                          (CfgPtr->Rx.Count <= CANTP_PARAMETER_CAPACITY) &&
                          CanTp_ValidateChannels(CfgPtr);
#else
    const boolean valid = CanTp_ValidateChannels(CfgPtr);
#endif /* AOSAR_CANTP_TABLES */
    if (valid) {
        CanTp_ResetChannels();
        CanTp_Runtime.Config = CfgPtr;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
        for (uint32 i = 0u; i < CfgPtr->Rx.Count; ++i) {
            const CanTp_ParametersType defaults = {
                .Bs = CfgPtr->Rx.Items[i].Bs, .STmin = CfgPtr->Rx.Items[i].STmin
            };
            CanTp_Runtime.Parameters[i] = defaults;
        }
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
        /* Reset connections before the non-returning development stop.
         * @see SWS_CanTp_00111, SWS_CanTp_00273, SWS_BSW_00264 */
        if (CanTp_Runtime.State == CANTP_ON) {
            (void)Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_INIT,
                                  CANTP_E_ALREADY_INITIALIZED);
        }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
        CanTp_Runtime.State = CANTP_ON;
    }
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    else {
        (void)Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_INIT,
                              CANTP_E_INIT_FAILED);
    }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}

void CanTp_Shutdown(void)
{
    if (CanTp_Runtime.State == CANTP_ON) {
        CanTp_ResetChannels();
        CanTp_Runtime.Config = NULL_PTR;
        CanTp_Runtime.State = CANTP_OFF;
    }
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    else {
        (void)Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_SHUTDOWN,
                              CANTP_E_UNINIT);
    }
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}

#if ((CANTP_CHANGE_PARAMETER_API) == STD_ON) || \
    ((CANTP_READ_PARAMETER_API) == STD_ON)
/**
 * @brief Resolve a sparse local handle to a dense receive table row.
 * @param[in] id Rx N-SDU ID, independent of frame and PduR handles.
 * @param[in] parameter Requested receive parameter.
 * @param[in] service Calling service ID for development diagnostics.
 * @param[out] index Non-null caller storage borrowed for this call.
 * @retval TRUE Found the row and validated the selector.
 * @retval FALSE Invalid request with DET off, index untouched.
 * @warning With DET on, invalid requests stop the host.
 * @see SWS_CanTp_00293, SWS_CanTp_00305, SWS_CanTp_00324,
 * SWS_CanTp_00357, SWS_CanTp_00358, ECUC_CanTp_00301
 */
static boolean CanTp_ParameterIndex(PduIdType id, TPParameterType parameter,
                                    uint8 service, uint32 *index)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, service, CANTP_E_UNINIT)) {
        return FALSE;
    }
    uint32 i = 0u;
    while ((i < cfg->Rx.Count) && (cfg->Rx.Items[i].Link.Id != id)) {
        ++i;
    }
    if (CanTp_Invalid(i == cfg->Rx.Count, service, CANTP_E_INVALID_RX_ID)) {
        return FALSE;
    }
    if (CanTp_Invalid((parameter != TP_BS) && (parameter != TP_STMIN), service,
                      CANTP_E_PARAM_ID)) {
        return FALSE;
    }
    *index = i;
    return TRUE;
}
#endif /* Parameter services */

#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
Std_ReturnType CanTp_ChangeParameter(PduIdType id, TPParameterType parameter,
                                     uint16 value)
{
    uint32 index;
    if (!CanTp_ParameterIndex(id, parameter, CANTP_SID_CHANGE_PARAMETER,
                              &index)) {
        return E_NOT_OK;
    }
    const CanTp_RxNSduType *sdu = &CanTp_Runtime.Config->Rx.Items[index];
    const boolean valid =
        (parameter == TP_BS) ? (value <= 255u) : CanTp_ValidSTmin(sdu, value);
    if (CanTp_Invalid(!valid, CANTP_SID_CHANGE_PARAMETER,
                      CANTP_E_PARAM_CONFIG)) {
        return E_NOT_OK;
    }
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
    /* Only this N-SDU is locked. A refused FF awaiting OVFLW has
     * no accepted reception, and Tx and other rows remain independent.
     * @see SWS_CanTp_00303, SWS_CanTp_00304 */
    const CanTp_ReceptionType *rx =
        &CanTp_Runtime.Channels[sdu->Link.Channel].Receiver;
    if (CanTp_Runtime.Parameters[index].Restarting || (rx->Sdu == sdu)) {
        return E_NOT_OK;
    }
#endif /* Configured Rx N-SDUs */
    if (parameter == TP_BS) {
        CanTp_Runtime.Parameters[index].Bs = (uint8)value;
    } else {
        CanTp_Runtime.Parameters[index].STmin = (uint8)value;
    }
    return E_OK;
}
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

#if (CANTP_READ_PARAMETER_API) == STD_ON
Std_ReturnType CanTp_ReadParameter(PduIdType id, TPParameterType parameter,
                                   uint16 *value)
{
    uint32 index;
    if (!CanTp_ParameterIndex(id, parameter, CANTP_SID_READ_PARAMETER,
                              &index)) {
        return E_NOT_OK;
    }
    if (CanTp_Invalid(value == NULL_PTR, CANTP_SID_READ_PARAMETER,
                      CANTP_E_PARAM_POINTER)) {
        return E_NOT_OK;
    }
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    const CanTp_ParametersType *row = &CanTp_Runtime.Parameters[index];
#else
    const CanTp_RxNSduType *row = &CanTp_Runtime.Config->Rx.Items[index];
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    *value = (parameter == TP_BS) ? row->Bs : row->STmin;
    return E_OK;
}
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */

#if !defined(AOSAR_CANTP_TABLES) || ((PDUR_TP_TX_ROUTE_COUNT) == 0) || \
    ((PDUR_TP_RX_ROUTE_COUNT) == 0)
/* A layout used for scheduling or parameter access cannot supply a
 * missing route. Check initialization first, without reading caller data.
 * MISRA C:2025 R17.11 deviation. With DET on these unrouted services
 * and their helper always stop. R17.10 excludes _Noreturn on non-void
 * functions. Keep callback declarations compatible with C99 and DET off.
 * @see SWS_CanTp_00031, SWS_CanTp_00293, SWS_CanTp_00254, SWS_CanTp_00260 */
static Std_ReturnType CanTp_RejectUnrouted(uint8 service, uint8 error)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    const uint8 reason =
        (CanTp_Runtime.Config == NULL_PTR) ? CANTP_E_UNINIT : error;
    return Det_ReportError(CANTP_MODULE_ID, 0u, service, reason);
#else
    (void)service;
    (void)error;
    return E_NOT_OK;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}
#endif /* No transport tables or a missing N-SDU direction */

#if !defined(AOSAR_CANTP_TABLES) || ((PDUR_TP_TX_ROUTE_COUNT) == 0)
Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    (void)TxPduId;
    (void)PduInfoPtr;
    return CanTp_RejectUnrouted(CANTP_SID_TX, CANTP_E_INVALID_TX_ID);
}

Std_ReturnType CanTp_CancelTransmit(PduIdType TxPduId)
{
    (void)TxPduId;
    return CanTp_RejectUnrouted(CANTP_SID_CANCEL, CANTP_E_INVALID_TX_ID);
}
#endif /* No linked Tx N-SDUs */

#if !defined(AOSAR_CANTP_TABLES) || ((PDUR_TP_RX_ROUTE_COUNT) == 0)
Std_ReturnType CanTp_CancelReceive(PduIdType RxPduId)
{
    (void)RxPduId;
    return CanTp_RejectUnrouted(CANTP_SID_CANCEL_RX, CANTP_E_INVALID_RX_ID);
}
#endif /* No linked Rx N-SDUs */

#if !defined(AOSAR_CANTP_TABLES)
/* With tables, both callbacks stay in the transport units. Even a
 * one-way data route can require the other direction for FC.
 * @see SWS_CanTp_00076, SWS_CanTp_00078 */
void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    (void)RxPduId;
    (void)PduInfoPtr;
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    (void)CanTp_RejectUnrouted(CANTP_SID_RX, CANTP_E_INVALID_RX_ID);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}

void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    (void)TxPduId;
    (void)result;
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    (void)CanTp_RejectUnrouted(CANTP_SID_CONFIRM, CANTP_E_INVALID_TX_ID);
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}
#endif /* !defined(AOSAR_CANTP_TABLES) */

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */
