/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_type.h
 * @brief Compile-time C11 checks for ECU types and declarations.
 */

#ifndef AOSAR_CHECK_TYPE_H
#define AOSAR_CHECK_TYPE_H

/* The controlling expression is not evaluated. A type name must not
 * be wrapped in parentheses in a generic association. */
#define AOSAR_TYPE_MATCH(type) \
    type: \
    1, default : 0
#define AOSAR_TYPE_IS(expr, type) _Generic((expr), AOSAR_TYPE_MATCH(type))

#endif /* AOSAR_CHECK_TYPE_H */
