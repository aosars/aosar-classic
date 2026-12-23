/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_metadata.c
 * @brief Check the metadata and pull bindings even in cross builds.
 */

#include "CanIf_Cfg.h"
#include "Com_Cfg.h"
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"
#include "PduR_Cfg.h"
#if defined(AOSAR_CANTP_TABLES)
#include "Std_Types.h"
#endif /* AOSAR_CANTP_TABLES */

/* Frame routes also carry reverse FC on a one-way connection.
 * @see SWS_CanTp_00147 */
#if !defined(AOSAR_CANTP_TABLES)
#if ((LSDUR_TP_RX_ROUTE_COUNT) != 0) || ((LSDUR_TP_TX_ROUTE_COUNT) != 0)
#error "Transport frame routes require CanTp configuration"
#endif /* Nonzero transport frame count */
_Static_assert(((LSDUR_TP_RX_ROUTE_COUNT) == 0) &&
                   ((LSDUR_TP_TX_ROUTE_COUNT) == 0),
               "Transport frame routes require CanTp configuration");
#else
/* CanIf addresses the entire LSduR input or confirmation table with
 * one PduIdType. Reserve IF and NM handles before counting TP slots.
 * @see SWS_CanTp_00147, ECUC_CanTp_00258, ECUC_CanTp_00273,
 *      ECUC_CanTp_00286, ECUC_CanTp_00287 */
_Static_assert((uint64)(LSDUR_NM_ROUTE_COUNT) <= 65536u &&
                   (uint64)(LSDUR_RX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT)) &&
                   (uint64)(LSDUR_TP_RX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT) -
                        (LSDUR_RX_ROUTE_COUNT)),
               "LSduR inputs exceed the CanIf handle range");
_Static_assert((uint64)(LSDUR_NM_ROUTE_COUNT) <= 65536u &&
                   (uint64)(LSDUR_TX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT)) &&
                   (uint64)(LSDUR_TP_TX_ROUTE_COUNT) <=
                       (65536u - (LSDUR_NM_ROUTE_COUNT) -
                        (LSDUR_TX_ROUTE_COUNT)),
               "LSduR confirmations exceed the CanIf handle range");
#endif /* !defined(AOSAR_CANTP_TABLES) */

/* Both ends of a NORMAL path agree on no items or one CAN_ID_32.
 * Buffered TP uses its own SDU address binding.
 * SWS_PduR_00828, CP_SWS_LSduR_00009. */
#if ((PDUR_META_DATA_SUPPORT) != (COM_META_DATA_SUPPORT)) || \
    ((LSDUR_META_DATA_SUPPORT) != (COM_META_DATA_SUPPORT)) || \
    ((CANIF_META_DATA_SUPPORT) != (COM_META_DATA_SUPPORT))
#error "Inconsistent metadata switches"
#endif /* Host metadata profile */
_Static_assert(((PDUR_META_DATA_SUPPORT) == (COM_META_DATA_SUPPORT)) &&
                   ((LSDUR_META_DATA_SUPPORT) == (COM_META_DATA_SUPPORT)) &&
                   ((CANIF_META_DATA_SUPPORT) == (COM_META_DATA_SUPPORT)),
               "Inconsistent metadata switches");

/* NORMAL singlecast on this host binds both sides of PduR, LSduR and the
 * single HTH together. Compare preprocessor and C values in cross builds. */
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
#define HOST_PULL_SUPPORT STD_ON
#elif (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_OFF
#define HOST_PULL_SUPPORT STD_OFF
#else
#error "Invalid CanIfTriggerTransmitSupport"
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#if ((CAN_TRIGGER_TRANSMIT_ENABLE) != HOST_PULL_SUPPORT) || \
    ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) != HOST_PULL_SUPPORT) || \
    ((PDUR_TRIGGER_TRANSMIT_SUPPORT) != HOST_PULL_SUPPORT) || \
    ((COM_TRIGGER_TRANSMIT_SUPPORT) != HOST_PULL_SUPPORT)
#error "Inconsistent pull support"
#endif /* Host pull bindings */
_Static_assert(((CANIF_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT) &&
                   ((CAN_TRIGGER_TRANSMIT_ENABLE) == HOST_PULL_SUPPORT) &&
                   ((LSDUR_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT) &&
                   ((PDUR_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT) &&
                   ((COM_TRIGGER_TRANSMIT_SUPPORT) == HOST_PULL_SUPPORT),
               "Inconsistent pull support");

/* SWS_PduR_CONSTR_00842, SWS_LSduR_CONSTR_00001 (draft). */
_Static_assert(((COM_TX_PARTITION) == (PDUR_TX_PARTITION)) &&
                   ((PDUR_TX_PARTITION) == (LSDUR_TX_PARTITION)) &&
                   ((LSDUR_TX_PARTITION) == (CANIF_TX_PARTITION)),
               "Cross-partition transmission is unsupported");
