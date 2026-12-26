/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_type.h
 * @brief Compile-time C11 checks for host types and declarations.
 */

#ifndef AOSAR_TEST_CHECK_TYPE_H
#define AOSAR_TEST_CHECK_TYPE_H

#include "../../config/check_type.h"

/* The controlling expression is never evaluated or linked. */
#define CHECK_TYPE(expr, expected) \
    _Static_assert(AOSAR_TYPE_IS(expr, expected), \
                   #expr " must match " #expected)

#endif /* AOSAR_TEST_CHECK_TYPE_H */
