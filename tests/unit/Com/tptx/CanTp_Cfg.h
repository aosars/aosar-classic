/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanTp_Cfg.h
 * @brief The peer reserves a separate N-SDU handle range.
 */
#ifndef CANTP_CFG_H
#define CANTP_CFG_H

#include "Std_Types.h"

/* The Tx peer implements no receiver parameter services. */
#define CANTP_CHANGE_PARAMETER_API STD_OFF
#define CANTP_READ_PARAMETER_API   STD_OFF
#ifndef CANTP_TX_NSDU_COUNT
#define CANTP_TX_NSDU_COUNT 6u
#endif /* CANTP_TX_NSDU_COUNT */

#endif /* CANTP_CFG_H */
