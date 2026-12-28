# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
include("${CMAKE_CURRENT_LIST_DIR}/../integration/ecu_checks.cmake")
foreach(slot IN LISTS slots)
    # MSVC can omit the function name for mismatched parameters or pointers.
    reject(. bad_${slot}_receiver "receiver_${slot}|C4027|C4028")
    reject(. bad_${slot}_bindings "receiver_${slot}|C4113")
    reject(. unbound_${slot} "missing_${slot}")
endforeach()
reject(. unbound_tables "Com_TxAckCallbacks")
