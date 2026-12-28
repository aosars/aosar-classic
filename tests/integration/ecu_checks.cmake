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

# Only the Generic compiler sees the replacement. Rebuild the unchanged
# native configuration and prove recovery after each backdated edit.
function(change_target path before after)
    string(CONCAT conditional "#ifdef TEST_COM_TARGET\n${after}\n"
        "#else\n${before}\n#endif /* defined(TEST_COM_TARGET) */")
    change("${path}" "${before}" "${conditional}")
endfunction()

function(reject_target path before after reason)
    file(READ "${path}" saved)
    change_target("${path}" "${before}" "${after}")
    execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)
    reject(cross aosar_host_config "${reason}")
    if(ARGV4 STREQUAL "repeat")
        reject(cross aosar_host_config "${reason}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" --build cross
        --target aosar_validate_ecu COMMAND_ERROR_IS_FATAL ANY)
    write_input("${path}" "${saved}")
    accept_config()
endfunction()

# Generic uses the host ABI. Read the standalone native, nested native
# and Generic tables with expectations independent of Com_Cfg.c.
function(read_com_objects path)
    if(NOT cross)
        return()
    endif()
    get_filename_component(name "${path}" NAME)
    foreach(file IN ITEMS native/o cross/o cross/obj)
        get_filename_component(dir "${file}" DIRECTORY)
        get_filename_component(ext "${file}" NAME)
        file(GLOB_RECURSE object "${dir}/Com_Cfg.c.${ext}")
        list(FILTER object INCLUDE REGEX "/aosar_host_config[.]dir/")
        list(FILTER object INCLUDE REGEX "/${name}/src/Com_Cfg[.]c[.]")
        execute_process(COMMAND "${compiler}" -std=c11 -Wall -Wextra -Werror
            "-I${root}/bsw/include" "-I${path}/include"
            "-I${root}/bsw/communication/Com/include"
            "-I${root}/bsw/communication/Com/config"
            ${ARGN} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_com.c"
            "${object}" -o check_com
            COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND ./check_com COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endfunction()
