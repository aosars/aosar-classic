/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file IdsM.h
 * @brief Supply only the IdsM boundary consumed by the CanTp peer.
 */
#ifndef IDSM_H
#define IDSM_H

#include "Platform_Types.h"

/** @brief Local ID, including zero.
 * @see SWS_IdsM_91031
 */
typedef uint16 IdsM_SecurityEventIdType;
/** @brief CanTp never supplies a timestamp, so no layout is needed. */
typedef struct IdsM_TimestampData IdsM_TimestampDataType;

/* Deliberately unrelated to the standardized event catalog numbers. */
#define IdsMConf_IdsMEvent_Wait       4u
#define IdsMConf_IdsMEvent_Ar         5u
#define IdsMConf_IdsMEvent_Cr         6u
#define IdsMConf_IdsMEvent_Overflow   7u
#define IdsMConf_IdsMEvent_Status     8u
#define IdsMConf_IdsMEvent_Bs         9u
#define IdsMConf_IdsMEvent_Unexpected 10u
#define IdsMConf_IdsMEvent_Padding    11u
#define IdsMConf_IdsMEvent_Functional 12u
#if defined(TEST_SEV_ZERO)
#define IdsMConf_IdsMEvent_Sequence 0u
#elif defined(TEST_SEV_RANGE)
#define IdsMConf_IdsMEvent_Sequence 65536u
#else
#define IdsMConf_IdsMEvent_Sequence 256u
#endif /* Test local ID range */

/**
 * @brief Check synchronous reports without borrowing payload or time data.
 * @param[in] securityEventId Local ID supplied by this header.
 * @param[in] contextData Always null.
 * @param[in] contextDataSize Zero bytes.
 * @param[in] contextDataVersion One for absent context.
 * @param[in] count One occurrence per call.
 * @param[in] timestamp Always null.
 * @see SWS_IdsM_91038
 */
void IdsM_ReportSecurityEvent(IdsM_SecurityEventIdType securityEventId,
                              const uint8 *contextData, uint16 contextDataSize,
                              uint16 contextDataVersion, uint16 count,
                              const IdsM_TimestampDataType *timestamp);

#endif /* IDSM_H */
