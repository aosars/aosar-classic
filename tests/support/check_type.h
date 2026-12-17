/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_type.h
 * @brief Compile-time C11 checks for host types and declarations.
 */

#ifndef AOSAR_TEST_CHECK_TYPE_H
#define AOSAR_TEST_CHECK_TYPE_H

/* A generic association takes a type name, not a parenthesized expression. */
#define TYPE_MATCH(type) \
    type: \
    1, default : 0

/* The controlling expression is never evaluated or linked. */
#define CHECK_TYPE(expr, expected) \
    _Static_assert(_Generic((expr), TYPE_MATCH(expected)), \
                   #expr " must match " #expected)

#endif /* AOSAR_TEST_CHECK_TYPE_H */
