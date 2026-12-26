/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file config_table.h
 * @brief Check dense ECU tables before zero filling can hide missing rows.
 */

#ifndef AOSAR_CONFIG_TABLE_H
#define AOSAR_CONFIG_TABLE_H

/* The count pass has no prior array bound, designators or external linkage.
 * The linked pass uses the configured capacities and handles. */
#ifdef AOSAR_COUNT_ROWS
/* MISRA C:2025 D1.2 deviation for the unlinked Clang check only. Retain
 * private arrays referenced solely by sizeof without disabling diagnostics. */
#ifdef __clang__
#define AOSAR_TABLE_CONST static const __attribute__((used))
#else
#define AOSAR_TABLE_CONST static const
#endif /* __clang__ */
#define AOSAR_TABLE(name, count) name[]
#define AOSAR_AT(handle)

/* Compare actual rows with the declared bound before linking the table. */
#define AOSAR_CHECK_TABLE(name, count) \
    _Static_assert((sizeof(name) / sizeof((name)[0])) == (count), \
                   "Unexpected ECU table length")
#else
#define AOSAR_TABLE_CONST        const
#define AOSAR_TABLE(name, count) name[(count)]
#define AOSAR_AT(handle)         [(handle)] =
#endif /* AOSAR_COUNT_ROWS */

#endif /* AOSAR_CONFIG_TABLE_H */
