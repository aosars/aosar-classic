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
 * @file Nm_Config.h
 * @brief Describe pre-compile network bindings and timers in scheduler ticks.
 */

#ifndef NM_CONFIG_H
#define NM_CONFIG_H

#include "NmStack_Types.h"
#include "Nm_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief One channel with independent protocol timing and CAN addressing. */
typedef struct
{
    NetworkHandleType Network; /**< Public handle, not a table index. */
    Nm_BusNmType Bus;          /**< Protocol selected for this channel. */
    uint8 NodeId;              /**< Local source node identifier. */
    struct
    {
        struct
        {
            uint16 Cycle;     /**< Ticks between NM transmissions. */
            uint16 Repeat;    /**< Duration of Repeat Message in ticks. */
            uint16 Timeout;   /**< Network timeout in ticks. */
            uint16 WaitSleep; /**< Ticks to wait before Bus Sleep. */
        } Can;                /**< CanNm timer settings. */
        struct
        {
            uint8 PeerId;     /**< Source selected by the receive CAN filter. */
            uint16 Typical;   /**< Ticks before passing the token. */
            uint16 Maximum;   /**< Ticks to wait for ring traffic. */
            uint16 Error;     /**< Retry delay in ticks after a ring error. */
            uint16 WaitSleep; /**< Ticks to wait before Bus Sleep. */
            uint8 RetryLimit; /**< Misses that trigger ring recovery. */
        } Osek;               /**< Direct OSEK NM parameters. */
    } Timing;                 /**< Configuration selected by Bus. */
} Nm_ChannelConfigType;

/** @brief Dense PDU handles index the channels in both directions. */
extern const Nm_ChannelConfigType Nm_Channels[NM_CHANNEL_COUNT];

/* Verify that C and the preprocessor select the same BusNm bindings. */
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
_Static_assert((NM_BUSNM_CANNM_ENABLED) == STD_ON,
               "Invalid NM_BUSNM_CANNM_ENABLED");

/**
 * @brief Check CanNm timers after selecting the channel protocol.
 * @param[in] cfg Non-null borrowed channel with Bus set to NM_BUSNM_CANNM.
 * @retval TRUE All timers satisfy the CanNm constraints.
 * @retval FALSE A timer is zero or the cycle relationships are invalid.
 */
static inline boolean Nm_ValidCanNmTiming(const Nm_ChannelConfigType *cfg)
{
    /* Repeat covers complete message cycles (ECUC_CanNm_00022). */
    return (cfg->Timing.Can.Cycle > 0u) && (cfg->Timing.Can.Repeat > 0u) &&
           ((cfg->Timing.Can.Repeat % cfg->Timing.Can.Cycle) == 0u) &&
           (cfg->Timing.Can.Timeout > cfg->Timing.Can.Cycle) &&
           (cfg->Timing.Can.WaitSleep > 0u);
}
#elif (NM_BUSNM_CANNM_ENABLED) == STD_OFF
_Static_assert((NM_BUSNM_CANNM_ENABLED) == STD_OFF,
               "Invalid NM_BUSNM_CANNM_ENABLED");
#else
#error "Invalid NM_BUSNM_CANNM_ENABLED"
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */

#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
_Static_assert((NM_BUSNM_OSEKNM_ENABLED) == STD_ON,
               "Invalid NM_BUSNM_OSEKNM_ENABLED");

/**
 * @brief Check direct OSEK NM parameters after selecting the channel protocol.
 * @param[in] cfg Non-null borrowed channel with Bus set to NM_BUSNM_GENERICNM.
 * @retval TRUE The peer, timers and retry limit are valid.
 * @retval FALSE The peer matches the local node or a timer or limit is invalid.
 */
static inline boolean Nm_ValidOsekNmParameters(const Nm_ChannelConfigType *cfg)
{
    return (cfg->NodeId != cfg->Timing.Osek.PeerId) &&
           (cfg->Timing.Osek.Typical > 0u) &&
           (cfg->Timing.Osek.Maximum > cfg->Timing.Osek.Typical) &&
           (cfg->Timing.Osek.Error > 0u) && (cfg->Timing.Osek.WaitSleep > 0u) &&
           (cfg->Timing.Osek.RetryLimit > 0u);
}
#elif (NM_BUSNM_OSEKNM_ENABLED) == STD_OFF
_Static_assert((NM_BUSNM_OSEKNM_ENABLED) == STD_OFF,
               "Invalid NM_BUSNM_OSEKNM_ENABLED");
#else
#error "Invalid NM_BUSNM_OSEKNM_ENABLED"
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */

/**
 * @brief Check a channel against the enabled BusNm implementations.
 * @param[in] cfg Non-null borrowed channel with timing selected by Bus.
 * @retval TRUE The selected protocol and its channel parameters are valid.
 * @retval FALSE The protocol is disabled or unknown, or a parameter is invalid.
 */
static inline boolean Nm_ValidChannel(const Nm_ChannelConfigType *cfg)
{
    boolean valid = FALSE;
#if (NM_BUSNM_CANNM_ENABLED) == STD_ON
    if (cfg->Bus == NM_BUSNM_CANNM) {
        valid = Nm_ValidCanNmTiming(cfg);
    }
#endif /* (NM_BUSNM_CANNM_ENABLED) == STD_ON */
#if (NM_BUSNM_OSEKNM_ENABLED) == STD_ON
    if (cfg->Bus == NM_BUSNM_GENERICNM) {
        valid = Nm_ValidOsekNmParameters(cfg);
    }
#elif (NM_BUSNM_CANNM_ENABLED) == STD_OFF
    (void)cfg;
#endif /* (NM_BUSNM_OSEKNM_ENABLED) == STD_ON */
    return valid;
}

/** @brief Resolve a public handle. NM_CHANNEL_COUNT signals a miss. */
static inline PduIdType Nm_FindChannel(NetworkHandleType network)
{
    const PduIdType channelCount = NM_CHANNEL_COUNT;
    for (PduIdType id = 0u; id < channelCount; ++id) {
        if (Nm_Channels[id].Network == network) {
            return id;
        }
    }
    return channelCount;
}

/** @brief Map an initialized BusNm state to its public operating mode. */
static inline Nm_ModeType Nm_ModeForState(Nm_StateType state)
{
    if (state == NM_STATE_BUS_SLEEP) {
        return NM_MODE_BUS_SLEEP;
    }
    if (state == NM_STATE_PREPARE_BUS_SLEEP) {
        return NM_MODE_PREPARE_BUS_SLEEP;
    }
    return NM_MODE_NETWORK;
}

#endif /* NM_CONFIG_H */
