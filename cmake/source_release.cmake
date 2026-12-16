# The offline source release: cmake [-DOUT_DIR=<dir>] -P cmake/source_release.cmake
#
# Needs network and git (run it in a checkout). Downloads GitHub's archive of every pin of cmake/vendor.cmake,
# checks its SHA-256, and packs the build's files of this repository plus vendor/ (the archives, unmodified) into
# <OUT_DIR>/docling-pdf-<version>.tar.xz (default OUT_DIR: ./dist), with the conformance fixtures of the regression
# dataset (cmake/conformance_fixtures.cmake). That tarball builds with only a C/C++ compiler, make, CMake and zlib:
# no network, no Python.
cmake_minimum_required(VERSION 3.18)

get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
include("${repo}/cmake/vendor.cmake")
if(NOT OUT_DIR)
    set(OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/dist")
endif()
get_filename_component(OUT_DIR "${OUT_DIR}" ABSOLUTE)

file(STRINGS "${repo}/CMakeLists.txt" project_line REGEX "^project\\(docling_pdf VERSION ")
string(REGEX REPLACE ".* VERSION ([0-9.]+).*" "\\1" version "${project_line}")
set(name "docling-pdf-${version}")

# The repository files a build, its ctests and its install need; not the Python package, the benchmarks, the plans.
set(picked CMakeLists.txt LICENSE README.md CHANGELOG.md pyproject.toml docs/licenses.md
    cmake include src app tests docling_pdf/pdf_resources)

# 1. The archives, checked against the recorded SHA-256 (downloads are kept in <OUT_DIR>/vendor-cache).
set(cache "${OUT_DIR}/vendor-cache")
set(mismatches "")
foreach(pin IN LISTS DPDF_PINS)
    list(GET DPDF_PIN_${pin} 0 repository)
    list(GET DPDF_PIN_${pin} 1 ref)
    list(GET DPDF_PIN_${pin} 2 recorded)
    set(archive "${cache}/${pin}-${ref}.tar.gz")
    if(NOT EXISTS "${archive}")
        message(STATUS "downloading ${repository} ${ref}")
        file(DOWNLOAD "https://github.com/${repository}/archive/${ref}.tar.gz" "${archive}.part"
             STATUS status TLS_VERIFY ON)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            file(REMOVE "${archive}.part")
            message(FATAL_ERROR "download of ${repository} ${ref} failed: ${status}")
        endif()
        file(RENAME "${archive}.part" "${archive}")
    endif()
    file(SHA256 "${archive}" sha256)
    if(NOT sha256 STREQUAL recorded)
        string(APPEND mismatches "\n  ${pin} ${ref}: recorded '${recorded}', archive ${sha256}")
    endif()
endforeach()
if(mismatches)
    message(FATAL_ERROR "SHA-256 of these archives differ from cmake/vendor.cmake; after a pin change, record "
                        "the new value there (after checking the download):${mismatches}")
endif()

# 2. The picked files git tracks (no build folders or local files), and the conformance fixtures, which live in
# the regression dataset (fetched here, so the release's ctests run offline), staged under <name>/ with vendor/.
include("${repo}/cmake/conformance_fixtures.cmake")
execute_process(COMMAND git ls-files -- ${picked} WORKING_DIRECTORY "${repo}"
                OUTPUT_FILE "${OUT_DIR}/files.txt" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "git ls-files failed in ${repo}")
endif()
foreach(fixture IN LISTS dpdf_fixtures_names)
    file(APPEND "${OUT_DIR}/files.txt" "tests/conformance/${fixture}\n")
endforeach()
set(stage "${OUT_DIR}/stage")
file(REMOVE_RECURSE "${stage}")
file(MAKE_DIRECTORY "${stage}/${name}/vendor")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${stage}/files.tar" --files-from=${OUT_DIR}/files.txt
                WORKING_DIRECTORY "${repo}" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "packing the repository files failed")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar xf "${stage}/files.tar" WORKING_DIRECTORY "${stage}/${name}"
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "unpacking the repository files failed")
endif()
foreach(pin IN LISTS DPDF_PINS)
    list(GET DPDF_PIN_${pin} 1 ref)
    file(COPY "${cache}/${pin}-${ref}.tar.gz" DESTINATION "${stage}/${name}/vendor")
endforeach()

# 3. The tarball.
set(tarball "${OUT_DIR}/${name}.tar.xz")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cJf "${tarball}" --format=gnutar "${name}"
                WORKING_DIRECTORY "${stage}" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "packing ${tarball} failed")
endif()
file(REMOVE_RECURSE "${stage}")
file(REMOVE "${OUT_DIR}/files.txt")
file(SHA256 "${tarball}" sha256)
message(STATUS "${tarball}\n   SHA-256 ${sha256}")
