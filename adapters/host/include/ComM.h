/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ComM.h
 * @brief Declare the ComM indication supplied by the host application.
 */

#ifndef COMM_H
#define COMM_H

#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"

/**
 * @brief Indicate a communication mode established by CanSM.
 * @param[in] Channel ComM network handle.
 * @param[in] ComMode Established mode, passed by value.
 * @see SWS_ComM_00675
 */
void ComM_CanSM_ModeIndication(NetworkHandleType Channel,
                               ComM_ModeType ComMode);

#endif /* COMM_H */
