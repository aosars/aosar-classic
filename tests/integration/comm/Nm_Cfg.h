/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Nm_Cfg.h
 * @brief Select one CanNm channel, independent of the ComM slot.
 */

#ifndef TEST_COMM_NM_CFG_H
#define TEST_COMM_NM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#define NM_BUSNM_CANNM_ENABLED  STD_ON
#define NM_BUSNM_OSEKNM_ENABLED STD_OFF
#define NM_CHANNEL_COUNT        1u

#endif /* TEST_COMM_NM_CFG_H */
