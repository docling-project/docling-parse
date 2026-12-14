# SPDX-License-Identifier: MIT
#
# Plan §3 rule 4: libdocling_pdf exports dpdf_* and nothing else.
# cmake -DNM=<nm> -DAPPLE=<1 on macOS> -DMSVC=<1 under MSVC> -DLINKER=<link.exe> -DLIBRARY=<path> -P check_exports.cmake

cmake_minimum_required(VERSION 3.12)

set(prefix "dpdf_")
set(allowed "")
set(name_regex "([^ \t]+)$")    # nm: the name is the last field
if(MSVC)
    # dumpbin /exports is a front end for this; CMAKE_NM is empty under MSVC.
    set(command "${LINKER}" /dump /exports "${LIBRARY}")
    # A row is "ordinal hint RVA name"; any other row (forwarded, [NONAME], C++) counts as foreign.
    set(name_regex "^ *[0-9]+ +[0-9A-F]+ +[0-9A-F]+ +([^ ]+)")
elseif(APPLE)
    set(command "${NM}" -gU "${LIBRARY}")   # external, defined
    set(prefix "_dpdf_")                    # Mach-O prepends an underscore
else()
    set(command "${NM}" -D --defined-only --extern-only "${LIBRARY}")  # local dynamic entries are no exports
    # Linker-defined symbols some toolchains leave in the dynamic table.
    set(allowed _init _fini _edata _end __bss_start)
endif()

execute_process(COMMAND ${command} OUTPUT_VARIABLE listing RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${command} failed")
endif()
string(REPLACE "\r" "" listing "${listing}")
if(MSVC)
    # Keep only the export table; a DLL without exports has none.
    if(listing MATCHES "\n *ordinal +hint +RVA +name\n(.*)\n *Summary\n")
        set(listing "${CMAKE_MATCH_1}")
    else()
        set(listing "")
    endif()
endif()

string(REPLACE "\n" ";" lines "${listing}")
set(exported 0)
set(foreign_count 0)
set(foreign "")             # the first 20 only: appending every name is quadratic (23k names under MSVC export-all)
foreach(line IN LISTS lines)
    if(line MATCHES "^[ \t]*$")
        continue()
    endif()
    if(line MATCHES "${name_regex}")
        set(name "${CMAKE_MATCH_1}")
    else()
        set(name "${line}")
    endif()
    string(FIND "${name}" "${prefix}" at)
    if(at EQUAL 0)
        math(EXPR exported "${exported} + 1")
    elseif(NOT name IN_LIST allowed)
        math(EXPR foreign_count "${foreign_count} + 1")
        if(foreign_count LESS_EQUAL 20)
            list(APPEND foreign "${name}")
        endif()
    endif()
endforeach()

message(STATUS "${exported} ${prefix}* symbols exported, ${foreign_count} other")
if(foreign_count GREATER 0)
    string(REPLACE ";" "\n  " foreign_lines "${foreign}")
    message(FATAL_ERROR "exported symbols outside ${prefix}* (first 20):\n  ${foreign_lines}")
endif()
if(exported EQUAL 0)
    message(FATAL_ERROR "no ${prefix}* symbol exported by ${LIBRARY}")
endif()
