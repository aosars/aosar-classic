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
 * @file Platform_Types.h
 * @brief Map Classic scalar types and CPU properties to the x86-64 host.
 */

#ifndef PLATFORM_TYPES_H
#define PLATFORM_TYPES_H

#include <float.h>
#include <limits.h>
#include <stdint.h>

/** @name CPU register widths in bits
 * @{ */
#define CPU_TYPE_8  8u
#define CPU_TYPE_16 16u
#define CPU_TYPE_32 32u
#define CPU_TYPE_64 64u
/** @} */

/** @name Register bit numbering, independent of memory byte order
 * @{ */
#define MSB_FIRST 0u
#define LSB_FIRST 1u
/** @} */

/** @name Byte order of multi-byte objects in memory
 * @{ */
#define HIGH_BYTE_FIRST 0u
#define LOW_BYTE_FIRST  1u
/** @} */

/* Select register width, bit order and byte order independently
 * (SWS_Platform_00045, SWS_Platform_00049, SWS_Platform_00051).
 * Pointer size alone cannot establish the target ABI. */
#if (defined(__x86_64__) || defined(_M_X64)) && !defined(_M_ARM64EC)
#define CPU_TYPE       CPU_TYPE_64    /**< Register width in bits. */
#define CPU_BIT_ORDER  LSB_FIRST      /**< Bit zero is least significant. */
#define CPU_BYTE_ORDER LOW_BYTE_FIRST /**< Least significant byte first. */
#else
#error "No AOSAR platform type mapping for this target"
#endif /* (defined(__x86_64__) || defined(_M_X64)) && !defined(_M_ARM64EC) */

#if CHAR_BIT != 8
#error "AOSAR requires 8-bit bytes"
#endif /* CHAR_BIT != 8 */
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
    (__BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__)
#error "Compiler byte order conflicts with the x86-64 mapping"
#endif /* __BYTE_ORDER__ differs from __ORDER_LITTLE_ENDIAN__ */

/** @name Exact-width integers for interfaces, tables and frame fields
 * @{ */
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef int8_t sint8;
typedef int16_t sint16;
typedef int32_t sint32;
typedef int64_t sint64;
/** @} */

/* MISRA C:2025 R2.3. Keep the six minimum-width types and both generic
 * pointer aliases available to platform users in every ECU profile. */
/** @name Minimum-width integers for internal use
 * Storage may be wider than the named width.
 * @{ */
typedef uint_least8_t uint8_least;
typedef uint_least16_t uint16_least;
typedef uint_least32_t uint32_least;
typedef int_least8_t sint8_least;
typedef int_least16_t sint16_least;
typedef int_least32_t sint32_least;
/** @} */

/**
 * @brief C99 logical value without a wire encoding.
 * @see SWS_Platform_00027
 */
#ifdef __cplusplus
typedef bool boolean;
#else
typedef _Bool boolean;
#endif /* defined(__cplusplus) */

/** @name Logical constants usable in preprocessor conditions
 * Preserve existing definitions.
 * @see SWS_Platform_00054
 * @{ */
#ifndef TRUE
#define TRUE (1 == 1)
#endif /* !defined(TRUE) */
#ifndef FALSE
#define FALSE (1 == 0)
#endif /* !defined(FALSE) */
/** @} */

#if (FLT_RADIX != 2) || (FLT_MANT_DIG != 24) || (FLT_MIN_EXP != -125) || \
    (FLT_MAX_EXP != 128) || (DBL_MANT_DIG != 53) || (DBL_MIN_EXP != -1021) || \
    (DBL_MAX_EXP != 1024)
#error "AOSAR requires binary32 float and binary64 double"
#endif /* FLT_* and DBL_* format checks */

/** @name Host floating-point types with binary32 and binary64 precision
 * @see SWS_Platform_00041, SWS_Platform_00042
 * @{ */
typedef float float32;
typedef double float64;
/** @} */

/** @name Generic buffer pointers for untyped payloads
 * @see SWS_Platform_91001, SWS_Platform_91002
 * @{ */
typedef void *VoidPtr;            /**< Writable storage. */
typedef const void *ConstVoidPtr; /**< Read-only access. */
/** @} */

#endif /* PLATFORM_TYPES_H */
