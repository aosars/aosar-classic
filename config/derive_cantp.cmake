# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

execute_process(COMMAND "${probe}" OUTPUT_VARIABLE count
    OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY
)
if(NOT count MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "Invalid CanTp configuration or TP route. "
        "Check AOSAR_CANTP_CHANNEL_COUNT and N-SDU bindings.")
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/CanTp_Channels.h.in" "${output}"
    @ONLY NEWLINE_STYLE LF
)
