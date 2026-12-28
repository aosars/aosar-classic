# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Check the selected tables separately. An ECU header can affect any
# table or checker, including via a private header next to a source.
foreach(table stamp IN ZIP_LISTS tables stamps)
    file(SHA256 "${table}" digest)
    file(CONFIGURE OUTPUT "${stamp}" CONTENT "${digest}\n")
endforeach()
file(GLOB_RECURSE headers RELATIVE "${ecu}"
    "${pattern}/include/*" "${pattern}/src/*.h")
set(inputs "")
foreach(header IN LISTS headers)
    file(SHA256 "${ecu}/${header}" digest)
    string(APPEND inputs "${header} ${digest}\n")
endforeach()
file(CONFIGURE OUTPUT "${hdr}" CONTENT "${inputs}" @ONLY)
