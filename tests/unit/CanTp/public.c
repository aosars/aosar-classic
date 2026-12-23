/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file public.c
 * @brief Probe the caller's view of an ECU with CanTp tables.
 * @see SWS_CanTp_00285, SWS_CanTp_00296, SWS_CanTp_00340
 */
#include "CanTp.h"
/* Test header discovery directly. A leaked internal header can still
 * fail to compile if its private dependencies are missing. */
#if __has_include("CanTp_Config.h") || __has_include("CanTp_Internal.h")
#error "Private CanTp header on the public include path"
#endif /* Private header visible */

/* Compile only. The public initialization path must work, and each
 * attempt to inspect a private type or object must fail independently. */
int main(void)
{
    const CanTp_ConfigType *const selected = &CanTp_Config;
    CanTp_Init(selected);
#if defined(TEST_CANTP_LAYOUT)
    (void)sizeof(CanTp_ConfigType);
#elif defined(TEST_CANTP_CHANNEL)
    (void)sizeof(CanTp_ChannelType *);
#elif defined(TEST_CANTP_RUNTIME)
    (void)&CanTp_Runtime;
#endif /* TEST_CANTP_LAYOUT */
    CanTp_Shutdown();
    return 0;
}
