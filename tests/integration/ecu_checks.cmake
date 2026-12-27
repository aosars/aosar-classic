# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Shared by the external ECU tests. The caller selects the
# native check command and, on Linux, the Generic build in the same tree.
function(write_input path content)
    file(WRITE "${path}" "${content}")
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        execute_process(COMMAND touch -t 200001010000 "${path}"
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()

function(change path before after)
    file(READ "${path}" original)
    string(REPLACE "${before}" "${after}" updated "${original}")
    if(updated STREQUAL original)
        message(FATAL_ERROR "Missing '${before}' in ${path}")
    endif()
    write_input("${path}" "${updated}")
endfunction()

# Restore the current fixture exactly, even when other rows already
# contain the replacement text. Keep both writes backdated on Linux.
function(reject_change path before after reason)
    file(READ "${path}" saved)
    change("${path}" "${before}" "${after}")
    reject_config("${reason}")
    write_input("${path}" "${saved}")
endfunction()

# A compilation or link failure unrelated to the test must not pass it.
function(reject build target reason)
    # Preserve quoted type names in localized UTF-8 Ninja diagnostics.
    execute_process(COMMAND "${CMAKE_COMMAND}" --build ${build}
        --target ${target}
        RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE log
        ENCODING UTF-8)
    if(status EQUAL 0 OR NOT log MATCHES "${reason}")
        message(FATAL_ERROR "${build}/${target} expected '${reason}'\n${log}")
    endif()
endfunction()

function(accept_config)
    execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)
    if(cross)
        execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()

function(reject_config reason)
    reject(native aosar_check_config "${reason}")
    if(cross)
        reject(cross aosar_host_config "${reason}")
    endif()
endfunction()
