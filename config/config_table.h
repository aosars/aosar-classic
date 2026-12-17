/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file config_table.h
 * @brief Check dense ECU tables before zero filling can hide missing rows.
 */

#ifndef AOSAR_CONFIG_TABLE_H
#define AOSAR_CONFIG_TABLE_H

/* The unlinked check compiles the same rows in source order. Without
 * indices or a bound, sizeof counts exactly the supplied initializers.
 * Only the linked table uses the configured handles and capacity. */
#ifdef AOSAR_COUNT_ROWS
#define AOSAR_TABLE(name, count) name[]
#define AOSAR_AT(handle)
#else
#define AOSAR_TABLE(name, count) name[(count)]
#define AOSAR_AT(handle)         [(handle)] =
#endif /* AOSAR_COUNT_ROWS */

#endif /* AOSAR_CONFIG_TABLE_H */
