/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Det_Platform.h
 * @brief Bind Det recursion tracking and termination to the host process.
 */

#ifndef DET_PLATFORM_H
#define DET_PLATFORM_H

/**
 * @brief Per-thread storage for the host recursion guard.
 * @note MCU ports must account for interrupt nesting separately.
 */
#if defined(_MSC_VER) && !defined(__clang__)
#define DET_CONTEXT_LOCAL __declspec(thread)
#else
#define DET_CONTEXT_LOCAL _Thread_local
#endif /* defined(_MSC_VER) && !defined(__clang__) */

/**
 * @brief Stop the host process immediately with exit status 70.
 *
 * Bypass exit handlers so tests can distinguish a Det stop from a crash
 * without running application cleanup after a development error.
 */
_Noreturn void Aosar_DetStop(void);

#endif /* DET_PLATFORM_H */
