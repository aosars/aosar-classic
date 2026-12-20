/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file TxProvision.h
 * @brief Derive both directions of each route from CanIfTxPduTriggerTransmit.
 * @see ECUC_CanIf_00840, ECUC_PduR_00313
 */

#ifndef AOSAR_TX_PROVISION_H
#define AOSAR_TX_PROVISION_H

#include "CanIf_Cfg.h"
#include "Com_Cfg.h"
#include "Std_Types.h"

/* The explicit-send fixture observes the bytes in the forward descriptor.
 * The pull fixture instead exercises an eight-byte classical Command. */
#ifndef AOSAR_TEST_PULL
#define AOSAR_TEST_PULL STD_OFF
#endif /* !defined(AOSAR_TEST_PULL) */
#if ((AOSAR_TEST_PULL) == STD_ON) && \
    ((CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON)
#define HOST_PULL_COMMAND  TRUE
#define HOST_COMMAND_BYTES 8u
#else
#define HOST_PULL_COMMAND  FALSE
#define HOST_COMMAND_BYTES 3u
#endif /* Command pull fixture with routing enabled */

#if ((CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) && \
    (((AOSAR_HOST_TX_TRIGGER) == STD_OFF) || ((AOSAR_TEST_PULL) == STD_ON))
#define HOST_PULL_FD TRUE
#else
#define HOST_PULL_FD FALSE
#endif /* FD pull routes */

#if ((AOSAR_HOST_TX_MDT) == STD_ON) || ((AOSAR_TEST_PULL) == STD_ON)
#define HOST_PULL_DATA HOST_PULL_FD
#else
#define HOST_PULL_DATA FALSE
#endif /* FdData pull variants */

#endif /* AOSAR_TX_PROVISION_H */
