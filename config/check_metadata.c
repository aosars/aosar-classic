/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_metadata.c
 * @brief Check the direct metadata profile even in cross builds.
 */

#include "CanIf_Cfg.h"
#include "Com_Cfg.h"
#include "LSduR_Cfg.h"
#include "PduR_Cfg.h"

/* The direct routers pass one unchanged descriptor. Both ends of every
 * path must agree on either no items or a single CAN_ID_32 item.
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
