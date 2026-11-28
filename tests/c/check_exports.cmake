# SPDX-License-Identifier: MIT
#
# Plan §3 rule 4: libdocling_pdf exports dpdf_* and nothing else.
# cmake -DNM=<nm> -DAPPLE=<1 on macOS> -DLIBRARY=<path> -P check_exports.cmake

cmake_minimum_required(VERSION 3.12)

if(APPLE)
    set(nm_args -gU)            # external, defined
    set(prefix "_dpdf_")        # Mach-O prepends an underscore
    set(allowed "")
else()
    set(nm_args -D --defined-only)
    set(prefix "dpdf_")
    # Linker-defined symbols some toolchains leave in the dynamic table.
    set(allowed _init _fini _edata _end __bss_start)
endif()

execute_process(COMMAND "${NM}" ${nm_args} "${LIBRARY}"
    OUTPUT_VARIABLE listing RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NM} failed on ${LIBRARY}")
endif()

string(REPLACE "\n" ";" lines "${listing}")
set(exported 0)
set(foreign "")
foreach(line IN LISTS lines)
    if(line STREQUAL "")
        continue()
    endif()
    string(REGEX MATCH "[^ \t]+$" name "${line}")
    string(FIND "${name}" "${prefix}" at)
    if(at EQUAL 0)
        math(EXPR exported "${exported} + 1")
    elseif(NOT name IN_LIST allowed)
        list(APPEND foreign "${name}")
    endif()
endforeach()

list(LENGTH foreign foreign_count)
message(STATUS "${exported} ${prefix}* symbols exported, ${foreign_count} other")
if(foreign_count GREATER 0)
    string(REPLACE ";" "\n  " foreign_lines "${foreign}")
    message(FATAL_ERROR "exported symbols outside ${prefix}*:\n  ${foreign_lines}")
endif()
if(exported EQUAL 0)
    message(FATAL_ERROR "no ${prefix}* symbol exported by ${LIBRARY}")
endif()
