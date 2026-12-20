/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file route_table.h
 * @brief Count handwritten routes and verify their source handles.
 */

#ifndef AOSAR_ROUTE_TABLE_H
#define AOSAR_ROUTE_TABLE_H

#include "ComStack_Types.h"

#include <stdint.h>

/* Each handwritten host map has 1 to 64 dense source handles. Check both
 * the row count and the set of sources. A duplicate can hide a gap even
 * when zero is a valid destination and the compiler permits overrides. */
#define AOSAR_ROUTE_ENTRY(source, destination)    [(source)] = (destination),
#define AOSAR_TX_ENTRY(source, destination, pull) [(source)] = (destination),
#define AOSAR_TX_PULL(source, destination, pull)  [(source)] = (pull),
#define AOSAR_ROUTE_SOURCE(source, ...)           (source),
#define AOSAR_ROUTE_BIT(source, ...)              | (UINT64_C(1) << (source))
#define AOSAR_ROUTES_COMPLETE(rows, count) \
    ((sizeof((const PduIdType[]){ rows(AOSAR_ROUTE_SOURCE) }) == \
      (count) * sizeof(PduIdType)) && \
     ((UINT64_C(0) rows(AOSAR_ROUTE_BIT)) == (UINT64_MAX >> (64u - (count)))))

#endif /* AOSAR_ROUTE_TABLE_H */
