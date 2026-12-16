/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file main.c
 * @brief Verify the three-route ECU independently of its mapping tables.
 */

#include "receiver.h"

#include <stdlib.h>

int main(void)
{
    /* A three-byte status frame contains the signal but is too short. */
    if (receiver_start() != 0 ||
        receiver_check(0x123u, 3u, 0x00u, 0x00u, 0x42u) != 0 ||
        receiver_check(0x123u, 4u, 0x5Au, 0x00u, 0x42u) != 0 ||
        receiver_check(0x456u, 2u, 0x5Au, 0x3Cu, 0x42u) != 0 ||
        receiver_check(0x777u, 3u, 0x5Au, 0x3Cu, 0xA5u) != 0 ||
        receiver_send_fd() != 0) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
