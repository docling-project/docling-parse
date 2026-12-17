# cmake_minimum_required(VERSION 3.12..3.26)
cmake_minimum_required(VERSION 3.12)

project(docling_pdf VERSION 0.1.0 LANGUAGES CXX C)
#set(CMAKE_VERBOSE_MAKEFILE off)

message(STATUS "cmake osx-deployment: " ${CMAKE_OSX_DEPLOYMENT_TARGET})

# minimum macosx, ignored on other platforms
if(APPLE)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        message(STATUS "cmake is not set")            
    elseif(CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS 10.15)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version" FORCE)
    endif()
endif()

message(STATUS "cmake system-version: " ${CMAKE_SYSTEM_VERSION})
message(STATUS "cmake osx-deployment: " ${CMAKE_OSX_DEPLOYMENT_TARGET})

# ************************
# ***     paths        ***
# ************************

if(NOT DEFINED TOPLEVEL_PREFIX_PATH)
    set(TOPLEVEL_PREFIX_PATH ${CMAKE_CURRENT_SOURCE_DIR})
endif()

if(NOT DEFINED CMAKE_INSTALL_PREFIX)
    set(CMAKE_INSTALL_PREFIX ${TOPLEVEL_PREFIX_PATH}/install_dir)
endif()

if(NOT DEFINED EXTERNALS_PREFIX_PATH)
    set(EXTERNALS_PREFIX_PATH "${TOPLEVEL_PREFIX_PATH}/externals" CACHE INTERNAL "")
endif()

if(NOT DEFINED RESOURCES_PREFIX_PATH)
    set(RESOURCES_PREFIX_PATH "${TOPLEVEL_PREFIX_PATH}/resources" CACHE INTERNAL "")
endif()

if(NOT "${TOPLEVEL_PREFIX_PATH}/cmake" IN_LIST CMAKE_MODULE_PATH)
    set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${TOPLEVEL_PREFIX_PATH}/cmake")
endif()

if(NOT DEFINED CMAKE_PDF_DATA_DIR)
    set(CMAKE_PDF_DATA_DIR "${TOPLEVEL_PREFIX_PATH}/docling_pdf/pdf_resources")
endif()

set(ENV_ARCH $ENV{CIBW_ARCHS})
message(STATUS "cibw arch: " ${ENV_ARCH})

set(CMAKE_OSX_ARCHITECTURES $ENV{CIBW_ARCHS})
#message(STATUS "cibw arch: " ${ENV_ARCH})

set(ENV_ARCHFLAGS $ENV{ARCHFLAGS})
message(STATUS "arch flags: " ${ENV_ARCHFLAGS})

message(STATUS "      top path: " ${TOPLEVEL_PREFIX_PATH})
message(STATUS "      lib path: " ${EXTERNALS_PREFIX_PATH})
message(STATUS "  install path: " ${CMAKE_INSTALL_PREFIX})
message(STATUS "    cmake path: " ${CMAKE_MODULE_PATH})
message(STATUS "  cmake system: " ${CMAKE_SYSTEM_PROCESSOR})
message(STATUS "cmake osx arch: " ${CMAKE_OSX_ARCHITECTURES})

# ************************
# ***  cxx-flags       ***
# ************************

set(CMAKE_CXX_STANDARD          20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (WIN32)
    if(MSVC)
        # cl rejects GCC/Clang-style flags: -Wall / -Wno-sign-compare / -O3 are
        # parsed as invalid /W... and /O... arguments (error D8021), and these
        # flags are inherited by the in-tree subprojects (loguru, blend2d,
        # pdfium_jbig2). Optimization comes from a Release build instead: MSVC
        # Release uses /O2 (the -O3 equivalent) and links the redistributable
        # release CRT (/MD). Restrict the multi-config Visual Studio generator to
        # Release so no Debug build, which would depend on the non-redistributable
        # debug CRT, can be made. A config-less `cmake --build` still asks for
        # Debug and then fails: pass --config Release (see local_build.py).
        set(CMAKE_CONFIGURATION_TYPES "Release" CACHE STRING "MSVC build configurations" FORCE)

        # Source files are UTF-8. Without /utf-8, MSVC reads multi-byte characters
        # (e.g. the curly quotes and en/em dashes in src/parse/utils/string.h) as
        # multi-character constants -> error C2015. GCC/Clang assume UTF-8, so this
        # only bites the MSVC build.
        add_compile_options(/utf-8 /bigobj)
        # MSVC's <cmath> only exposes M_PI (used in src/parse/utils/values.h) when
        # _USE_MATH_DEFINES is defined before the include -> without it, C2065.
        # NOMINMAX stops <windows.h> from defining min()/max() function-like
        # macros, which otherwise collide with std::numeric_limits<T>::max() in
        # qpdf's QIntC.hh (and std::min/std::max in general) -> error C2589.
        add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)
    else()
        # MinGW/GCC (not used by the wheels: both Windows wheels build with MSVC /MD)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wno-sign-compare -O3 ${ENV_ARCHFLAGS}")
    endif()
else()
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wno-sign-compare -O3 ${ENV_ARCHFLAGS}")
endif()

message(STATUS "cxx-compiler: " ${CMAKE_CXX_COMPILER})
message(STATUS "cxx-flags   : " ${CMAKE_CXX_FLAGS})
message(STATUS "cxx-standard: " ${CMAKE_CXX_STANDARD})

# ************************
# *** dependencies     ***
# ************************

# Each dependency is bundled (built from a pinned source) unless its system
# switch is on (L12 D1). USE_SYSTEM_DEPS=ON only flips the default of every
# switch, on the first configure of a build directory.
# Blend2D/asmjit and pdfium_jbig2 are always bundled; zlib always comes from the system.
option(USE_SYSTEM_DEPS "Default for every DOCLING_PDF_SYSTEM_* switch" OFF)
option(DOCLING_PDF_SYSTEM_QPDF "Link the system qpdf (>= 11.8.0) instead of the bundled one" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_JPEG "Link the system libjpeg-turbo (>= 3.0.2)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_OPENJPEG "Link the system openjpeg2 (>= 2.5.2)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_LCMS2 "Link the system lcms2 (>= 2.16)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_FREETYPE "Link the system FreeType (>= 2.13.2)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_JSON "Use the system nlohmann_json (>= 3.11.3)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_UTF8CPP "Use the system utf8cpp (>= 4.0.4)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_CXXOPTS "Use the system cxxopts (>= 3.3.1)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_LOGURU "Link the system loguru (>= 2.1.0)" ${USE_SYSTEM_DEPS})
option(DOCLING_PDF_SYSTEM_UTF8PROC "Link the system utf8proc (>= 2.7.0)" ${USE_SYSTEM_DEPS})

# prepare setup for building external packages
if(NOT EXISTS ${EXTERNALS_PREFIX_PATH})
    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH})
    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH}/bin)
    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH}/lib)
    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH}/include)
    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH}/resources)
endif()

# The in-tree static libraries (Blend2D, pdfium_jbig2, loguru) end up in shared modules.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# include dependencies
include(cmake/vendor.cmake)  # the pins, and the offline source release's archives
include(cmake/extlib_cxxopts.cmake)
include(cmake/extlib_loguru.cmake)
include(cmake/extlib_json.cmake)
include(cmake/extlib_utf8.git.cmake)
include(cmake/extlib_jpeg.cmake)
include(cmake/extlib_openjpeg.cmake)
include(cmake/extlib_lcms2.cmake)
include(cmake/extlib_qpdf_v12.cmake)
include(cmake/extlib_blend2d.cmake)
include(cmake/extlib_freetype.cmake)
include(cmake/extlib_pdfium_jbig2.cmake)
include(cmake/extlib_utf8proc.cmake) # libdocling_pdf only, not in DEPENDENCIES

# aggregate the targets created by the dependencies
set(DEPENDENCIES qpdf jpeg openjpeg lcms2 utf8 json loguru cxxopts blend2d freetype pdfium_jbig2)

# ************************
# *** libraries        ***
# ************************

# define LIB_LINK and OS_DEPENDENCIES
include(cmake/os_opts.cmake)
list(APPEND DEPENDENCIES ${OS_DEPENDENCIES})

# ***********************
# ***  includes       ***
# ***********************

# define subdirlist utility
include(cmake/subdirlist.cmake)

include_directories(${TOPLEVEL_PREFIX_PATH}/src)

subdirlist(SUBDIRS ${TOPLEVEL_PREFIX_PATH}/src)
message(STATUS "subdirs: " ${SUBDIRS})
include_directories(${SUBDIRS})

# **********************
# ***  Executables   ***
# **********************

string(REPLACE ";" ";" SUBDIRS_SEMICOLON "${SUBDIRS}")
message(STATUS "subdirs: ${SUBDIRS_SEMICOLON}")

string(REPLACE ";" ";" DEPENDENCIES_SEMICOLON "${DEPENDENCIES}")
message(STATUS "cmake dependencies: ${DEPENDENCIES_SEMICOLON}")

string(REPLACE ";" ";" LIBLINK_SEMICOLON "${LIB_LINK}")
message(STATUS "cmake lib-link: ${LIBLINK_SEMICOLON}")

# **********************
# ***  Libraries     ***
# **********************

add_library(docling_pdf_core INTERFACE)

add_dependencies(docling_pdf_core ${DEPENDENCIES})

target_include_directories(docling_pdf_core INTERFACE ${DEPENDENCIES})

target_link_libraries(docling_pdf_core INTERFACE ${DEPENDENCIES} ${LIB_LINK})

option(DOCLING_PDF_BUILD_STRUCTURE_TESTS "Build the native structure concurrency harness" OFF)
if(DOCLING_PDF_BUILD_STRUCTURE_TESTS)
    add_executable(structure_concurrency tests/cpp/test_structure_concurrency.cpp)
    set_property(TARGET structure_concurrency PROPERTY CXX_STANDARD 20)
    add_dependencies(structure_concurrency ${DEPENDENCIES})
    target_link_libraries(structure_concurrency PRIVATE ${DEPENDENCIES} ${LIB_LINK})
endif()

option(DOCLING_PDF_BUILD_MEMORY_PROBE "Build the native line-memory probe and regression tests" OFF)
if(DOCLING_PDF_BUILD_MEMORY_PROBE)
    add_executable(test_memory_on_lines tests/cpp/test_memory_on_lines.cpp)
    add_dependencies(test_memory_on_lines ${DEPENDENCIES})
    target_link_libraries(test_memory_on_lines PRIVATE ${DEPENDENCIES} ${LIB_LINK})

    # Retained heap per kept page result (step 3a.1); a manual probe, no test.
    add_executable(probe_retained_memory tests/cpp/probe_retained_memory.cpp)
    target_link_libraries(probe_retained_memory PRIVATE docling_pdf_core)

    add_executable(stream_callback_regression tests/cpp/test_stream_callbacks.cpp)
    add_dependencies(stream_callback_regression ${DEPENDENCIES})
    target_link_libraries(stream_callback_regression PRIVATE ${DEPENDENCIES} ${LIB_LINK})
    enable_testing()
    add_test(NAME stream_callback_regression COMMAND stream_callback_regression)
    set_tests_properties(stream_callback_regression PROPERTIES TIMEOUT 30)

    add_executable(clip_history_regression tests/cpp/test_clip_history.cpp)
    add_dependencies(clip_history_regression ${DEPENDENCIES})
    target_link_libraries(clip_history_regression PRIVATE ${DEPENDENCIES} ${LIB_LINK})
    add_test(NAME clip_history_regression COMMAND clip_history_regression)
    set_tests_properties(clip_history_regression PROPERTIES TIMEOUT 30)
endif()

# Test the native library directly: the renderer's curve-flattening workaround
# (#407) otherwise bypasses the stroker routines patched for #396/#400/#401.
option(DOCLING_PDF_BUILD_BLEND2D_TESTS "Build native Blend2D patch regression tests" OFF)
if(DOCLING_PDF_BUILD_BLEND2D_TESTS)
    enable_testing()
    add_executable(blend2d_patch_regression tests/cpp/test_blend2d_patches.cpp)
    target_link_libraries(blend2d_patch_regression PRIVATE blend2d)
    foreach(case affine stall spike flat-return flat-overshoot)
        add_test(NAME blend2d_${case} COMMAND blend2d_patch_regression ${case})
        set_tests_properties(blend2d_${case} PROPERTIES TIMEOUT 60)
    endforeach()
endif()

option(DOCLING_PDF_BUILD_THREADED_TESTS "Build native threaded parser tests" OFF)
if(DOCLING_PDF_BUILD_THREADED_TESTS)
    add_executable(threaded_cancellation tests/cpp/test_threaded_cancellation.cpp)
    target_link_libraries(threaded_cancellation PRIVATE docling_pdf_core)
    enable_testing()
    add_test(NAME threaded_cancellation COMMAND threaded_cancellation)
    set_tests_properties(threaded_cancellation PROPERTIES
        TIMEOUT 30 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")

    add_executable(worker_containment tests/cpp/test_worker_containment.cpp)
    target_link_libraries(worker_containment PRIVATE docling_pdf_core)
    add_test(NAME worker_containment COMMAND worker_containment)
    set_tests_properties(worker_containment PROPERTIES
        TIMEOUT 30 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")

    add_executable(locale_numeric tests/cpp/test_locale.cpp)
    target_link_libraries(locale_numeric PRIVATE docling_pdf_core)
    add_test(NAME locale_numeric COMMAND locale_numeric)
    set_tests_properties(locale_numeric PROPERTIES
        TIMEOUT 60 SKIP_RETURN_CODE 77 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")

    # A JPEG decode error after the pixel buffer exists: an empty result, and no leak under the leak check.
    add_executable(jpeg_decode_error tests/cpp/test_jpeg_decode_error.cpp)
    target_link_libraries(jpeg_decode_error PRIVATE docling_pdf_core)
    add_test(NAME jpeg_decode_error COMMAND jpeg_decode_error)
    set_tests_properties(jpeg_decode_error PROPERTIES TIMEOUT 30)

    # Plan §8 item 5 on the corpus slice pages; skips without tests/data.
    add_executable(page_finalization tests/cpp/test_page_finalization.cpp)
    target_link_libraries(page_finalization PRIVATE docling_pdf_core)
    add_test(NAME page_finalization COMMAND page_finalization "${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    set_tests_properties(page_finalization PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 77 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")

    # One process per case: the asset folder is looked up once per process.
    add_executable(resource_lookup tests/cpp/test_resource_lookup.cpp)
    target_link_libraries(resource_lookup PRIVATE docling_pdf_core)
    # Its own folder with pdf_resources/glyphs beside it, for the "library" case to find. Not named
    # "resource_lookup": older build trees hold the executable at that path, and a folder cannot replace it.
    set_target_properties(resource_lookup PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/resource_lookup_test")
    add_custom_command(TARGET resource_lookup POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_PDF_DATA_DIR}/glyphs"
                "$<TARGET_FILE_DIR:resource_lookup>/pdf_resources/glyphs")
    add_test(NAME resource_lookup_env COMMAND resource_lookup env "${CMAKE_PDF_DATA_DIR}")
    set_tests_properties(resource_lookup_env PROPERTIES
        TIMEOUT 30 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")
    add_test(NAME resource_lookup_library COMMAND resource_lookup library "$<TARGET_FILE_DIR:resource_lookup>")
    set_tests_properties(resource_lookup_library PROPERTIES
        TIMEOUT 30 ENVIRONMENT "DOCLING_PDF_RESOURCES=")
endif()

# ***************************
# ***  C ABI              ***
# ***************************

# OFF (the default) is the native build and install, without looking for Python; local_build.py (the wheel and the
# editable install) passes ON. Declared before the C ABI section, whose install rules read it.
option(DOCLING_PDF_BUILD_PYTHON "Build the Python module docling_pdf._native (needs Python and nanobind)" OFF)

# libdocling_pdf: the C ABI (include/docling_pdf.h). ON since 3c: the Python
# module docling_pdf._native links it. Its tests build with the threaded tests.
option(DOCLING_PDF_BUILD_C_API "Build libdocling_pdf (the C ABI) and the C++ SDK target" ON)
if(DOCLING_PDF_BUILD_C_API)
    include(GNUInstallDirs)
    # One translation unit: the header-only core defines symbols out of line.
    add_library(docling_pdf SHARED src/capi/docling_pdf.cpp)
    target_link_libraries(docling_pdf PRIVATE docling_pdf_core utf8proc)
    target_include_directories(docling_pdf PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_compile_definitions(docling_pdf PRIVATE DPDF_BUILDING DPDF_VERSION="${PROJECT_VERSION}")
    set_target_properties(docling_pdf PROPERTIES
        C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    # Hidden visibility does not cover the bundled static libraries: only dpdf_* is exported.
    if(APPLE)
        target_link_options(docling_pdf PRIVATE
            "LINKER:-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/src/capi/docling_pdf.exp")
        set_property(TARGET docling_pdf APPEND PROPERTY LINK_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/src/capi/docling_pdf.exp")
    elseif(UNIX)
        target_link_options(docling_pdf PRIVATE
            "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/capi/docling_pdf.map")
        set_property(TARGET docling_pdf APPEND PROPERTY LINK_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/src/capi/docling_pdf.map")
    endif()
    # The Python build installs the library into the package instead (below);
    # its `install` target must not write to CMAKE_INSTALL_PREFIX (/usr/local by default).
    if(NOT DOCLING_PDF_BUILD_PYTHON)
        # One file name per 0.x minor, the guard against a library of another minor (L290 (b), L312); the major
        # alone from 1.0.0. Native install only: a wheel cannot hold the symlinks.
        set(dpdf_soversion ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
        set_target_properties(docling_pdf PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION ${dpdf_soversion})
        if(WIN32)  # docling_pdf-0.1.dll; the import library stays docling_pdf.lib
            set_target_properties(docling_pdf PROPERTIES RUNTIME_OUTPUT_NAME docling_pdf-${dpdf_soversion})
        endif()
        install(FILES include/docling_pdf.h include/docling_pdf.hpp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
        # pdf_resources in <datadir>/docling-pdf (Q164), which src/resources.h finds as ../share/docling-pdf from
        # the library's folder (bin/ for the DLL); any other layout (lib/<triplet>, another DATADIR) keeps it
        # beside the library, the lookup before that.
        if(WIN32)
            set(dpdf_library_dir BINDIR)
        else()
            set(dpdf_library_dir LIBDIR)
        endif()
        file(RELATIVE_PATH dpdf_resources_path "${CMAKE_INSTALL_FULL_${dpdf_library_dir}}"
             "${CMAKE_INSTALL_FULL_DATADIR}/docling-pdf")
        if(dpdf_resources_path STREQUAL "../share/docling-pdf")
            set(dpdf_resources_destination ${CMAKE_INSTALL_DATADIR}/docling-pdf)
        else()
            message(STATUS "pdf_resources installs beside the library (not one level below the prefix)")
            set(dpdf_resources_destination ${CMAKE_INSTALL_${dpdf_library_dir}})
        endif()
        install(DIRECTORY "${CMAKE_PDF_DATA_DIR}" DESTINATION ${dpdf_resources_destination})
    endif()

    # The header-only C++ SDK (include/docling_pdf.hpp), written only against the C ABI.
    add_library(docling_pdf_sdk INTERFACE)
    target_link_libraries(docling_pdf_sdk INTERFACE docling_pdf)
    target_compile_features(docling_pdf_sdk INTERFACE cxx_std_20)

    # The native install's consumer files: find_package(DoclingPdf) gives DoclingPdf::docling_pdf (C) and
    # DoclingPdf::sdk (C++20), and pkg-config docling-pdf; both follow the prefix when it is moved.
    if(NOT DOCLING_PDF_BUILD_PYTHON)
        set_target_properties(docling_pdf_sdk PROPERTIES EXPORT_NAME sdk)
        install(TARGETS docling_pdf docling_pdf_sdk EXPORT DoclingPdfTargets
                LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
                RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        set(dpdf_cmake_dir ${CMAKE_INSTALL_LIBDIR}/cmake/DoclingPdf)
        install(EXPORT DoclingPdfTargets NAMESPACE DoclingPdf:: DESTINATION ${dpdf_cmake_dir})
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/DoclingPdfConfig.cmake"
             "include(\"\${CMAKE_CURRENT_LIST_DIR}/DoclingPdfTargets.cmake\")\n")
        include(CMakePackageConfigHelpers)
        # Under 0.x a minor may break the ABI (L290 (b')).
        write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/DoclingPdfConfigVersion.cmake"
                                         VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
        install(FILES "${CMAKE_CURRENT_BINARY_DIR}/DoclingPdfConfig.cmake"
                      "${CMAKE_CURRENT_BINARY_DIR}/DoclingPdfConfigVersion.cmake" DESTINATION ${dpdf_cmake_dir})
        file(RELATIVE_PATH dpdf_pc_prefix "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_PREFIX}")
        string(REGEX REPLACE "/$" "" dpdf_pc_prefix "${dpdf_pc_prefix}")  # ../../ to ../..
        configure_file(cmake/docling-pdf.pc.in docling-pdf.pc @ONLY)
        install(FILES "${CMAKE_CURRENT_BINARY_DIR}/docling-pdf.pc" DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
    endif()

    # The licences: ours, docs/licenses.md, and each bundled library's files from its source tree. The native
    # install: <datadir>/doc/docling-pdf, the libraries' in its licenses/<library>; the wheel: the package's
    # licenses/, the libraries' in licenses/<library> (pyproject.toml's package-data).
    if(DOCLING_PDF_BUILD_PYTHON)
        set(dpdf_doc_dir "${TOPLEVEL_PREFIX_PATH}/docling_pdf/licenses")
        set(dpdf_licenses_dir "${dpdf_doc_dir}")
    else()
        set(dpdf_doc_dir ${CMAKE_INSTALL_DATADIR}/doc/docling-pdf)
        set(dpdf_licenses_dir ${dpdf_doc_dir}/licenses)
    endif()
    install(FILES LICENSE docs/licenses.md DESTINATION "${dpdf_doc_dir}")
    # source: an ExternalProject target, or a FetchContent source folder; none when the system copy is linked.
    function(dpdf_install_license name source)
        if(source MATCHES "^extlib_")
            if(NOT TARGET ${source})
                return()
            endif()
            ExternalProject_Get_Property(${source} SOURCE_DIR)
            set(source "${SOURCE_DIR}")
        elseif(NOT source)
            return()
        endif()
        list(TRANSFORM ARGN PREPEND "${source}/")
        install(FILES ${ARGN} DESTINATION "${dpdf_licenses_dir}/${name}")
    endfunction()
    dpdf_install_license(qpdf extlib_qpdf LICENSE.txt NOTICE.md)
    dpdf_install_license(blend2d "${blend2d_SOURCE_DIR}" LICENSE.md)
    dpdf_install_license(asmjit "${asmjit_SOURCE_DIR}" LICENSE.md)
    dpdf_install_license(freetype extlib_freetype LICENSE.TXT docs/FTL.TXT docs/GPLv2.TXT)
    dpdf_install_license(libjpeg-turbo extlib_jpeg LICENSE.md README.ijg)
    dpdf_install_license(openjpeg extlib_openjpeg LICENSE)
    dpdf_install_license(lcms2 extlib_lcms2 LICENSE)
    dpdf_install_license(utf8proc extlib_utf8proc LICENSE.md)
    dpdf_install_license(utfcpp extlib_utf8 LICENSE)
    dpdf_install_license(nlohmann-json extlib_json LICENSE.MIT)
    dpdf_install_license(loguru "${logurugitrepo_SOURCE_DIR}" LICENSE)
    dpdf_install_license(cxxopts extlib_cxxopts LICENSE)
    dpdf_install_license(pdfium-jbig2 "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/pdfium_jbig2" LICENSE)

    # The thread-scaling benchmark on the C++ SDK: include/, cxxopts and nlohmann/json, and the one
    # internal timing header it includes by path (its key filter and tree printout; loguru for timer.h).
    add_executable(run_scaling.exe app/run_scaling.cpp)
    set_target_properties(run_scaling.exe PROPERTIES INCLUDE_DIRECTORIES "")
    # glibc before 2.34 (manylinux_2_28) keeps dl (loguru's dladdr) and pthread (Threads) in their own libraries.
    target_link_libraries(run_scaling.exe PRIVATE docling_pdf_sdk cxxopts json loguru ${CMAKE_DL_LIBS})
    find_package(Threads REQUIRED)

    # The command-line tool (docs/reference/cli.md), experimental: the C++ SDK, cxxopts, and zlib for
    # its PNG files (libdocling_pdf links zlib privately, so the tool links it itself).
    add_executable(docling-pdf app/docling_pdf_cli.cpp)
    set_target_properties(docling-pdf PROPERTIES INCLUDE_DIRECTORIES "")
    target_link_libraries(docling-pdf PRIVATE docling_pdf_sdk cxxopts ZLIB::ZLIB Threads::Threads)
    # Windows: the DLL is delay-loaded, so the tool can add the wheel's docling_pdf.libs (delvewheel's renamed C++
    # runtime) to the DLL search first (wmain).
    if(MSVC)
        target_link_options(docling-pdf PRIVATE "/DELAYLOAD:$<TARGET_FILE_NAME:docling_pdf>")
        target_link_libraries(docling-pdf PRIVATE delayimp)
    endif()
    # The wheel: beside the library in the package (started by the console script docling_pdf._cli). The native
    # install: BINDIR, with the library in LIBDIR (Windows: both in BINDIR).
    if(DOCLING_PDF_BUILD_PYTHON)
        set(cli_rpath "")
        install(TARGETS docling-pdf RUNTIME DESTINATION "${TOPLEVEL_PREFIX_PATH}/docling_pdf")
    else()
        file(RELATIVE_PATH cli_rpath "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_FULL_LIBDIR}")
        set(cli_rpath "/${cli_rpath}")
        install(TARGETS docling-pdf RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        if(MSVC)
            # The Visual C++ runtime DLLs beside the CLI and the DLL, so an unpacked release archive runs anywhere.
            set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
            include(InstallRequiredSystemLibraries)
        endif()
    endif()
    if(APPLE)
        set_target_properties(docling-pdf PROPERTIES INSTALL_RPATH "@loader_path${cli_rpath}")
    elseif(UNIX)
        set_target_properties(docling-pdf PROPERTIES INSTALL_RPATH "$ORIGIN${cli_rpath}")
    endif()
endif()

# The C ABI's tests; not in a wheel build (MSVC would compile c_consumer as C there too).
if(DOCLING_PDF_BUILD_C_API AND DOCLING_PDF_BUILD_THREADED_TESTS)
    # Their inputs, tests/conformance/, from the regression dataset at the pin (a new pin configures and fetches
    # again). The offline source release carries the files and has no .git; any other tree without them fetches.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git" OR NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance/slice.tsv")
        include(cmake/conformance_fixtures.cmake)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS tests/constants.py)
    endif()
    # The plain-C consumer (plan §9.1): C99, include/ only, the shared library only.
    add_executable(c_consumer tests/c/c_consumer.c)
    set_target_properties(c_consumer PROPERTIES
        C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
        INCLUDE_DIRECTORIES "")  # drop the directory-wide src/ include paths
    if(NOT MSVC)
        target_compile_options(c_consumer PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    target_link_libraries(c_consumer PRIVATE docling_pdf)
    # The version row compares with the build's own version, not the fixture's.
    target_compile_definitions(c_consumer PRIVATE DPDF_TEST_VERSION="${PROJECT_VERSION}")
    if(UNIX AND NOT APPLE)
        target_link_libraries(c_consumer PRIVATE m)  # fmin, fmax: glibc keeps them in libm
    endif()
    enable_testing()
    # The assets come only through dpdf_set_resources_dir.
    add_test(NAME c_consumer
        COMMAND c_consumer "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance" "${CMAKE_PDF_DATA_DIR}")
    set_tests_properties(c_consumer PROPERTIES TIMEOUT 120 ENVIRONMENT "DOCLING_PDF_RESOURCES=")
    # The same rows under a comma-decimal locale; the C ABI must not change the locale.
    add_test(NAME c_consumer_comma_locale
        COMMAND c_consumer "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance" "${CMAKE_PDF_DATA_DIR}" locale)
    set_tests_properties(c_consumer_comma_locale PROPERTIES
        TIMEOUT 120 SKIP_RETURN_CODE 77 ENVIRONMENT "DOCLING_PDF_RESOURCES=;LC_ALL=de_DE.UTF-8")
    # 4f.2: the JSON dictionary converter against today's Python (_pdf_syntax).
    add_executable(pdf_syntax tests/cpp/test_pdf_syntax.cpp)
    target_link_libraries(pdf_syntax PRIVATE docling_pdf_core)
    add_test(NAME pdf_syntax COMMAND pdf_syntax)
    add_test(NAME check_exports
        COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DAPPLE=${APPLE} -DMSVC=${MSVC} "-DLINKER=${CMAKE_LINKER}"
                -DLIBRARY=$<TARGET_FILE:docling_pdf>
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/check_exports.cmake")
    set_tests_properties(check_exports PROPERTIES TIMEOUT 60)

    # The same rows through the C++ SDK; include/ only, like the C consumer.
    add_executable(sdk_conformance tests/cpp/test_sdk_conformance.cpp)
    set_target_properties(sdk_conformance PROPERTIES INCLUDE_DIRECTORIES "")
    target_link_libraries(sdk_conformance PRIVATE docling_pdf_sdk)
    target_compile_definitions(sdk_conformance PRIVATE DPDF_TEST_VERSION="${PROJECT_VERSION}")
    add_test(NAME sdk_conformance
        COMMAND sdk_conformance "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance" "${CMAKE_PDF_DATA_DIR}")
    set_tests_properties(sdk_conformance PROPERTIES TIMEOUT 120 ENVIRONMENT "DOCLING_PDF_RESOURCES=")
    # All three write dpdf-write-row.pdf in the build folder (the write_path rows), so never at once (B124).
    set_tests_properties(c_consumer c_consumer_comma_locale sdk_conformance PROPERTIES RESOURCE_LOCK dpdf-write-row)

    # Two translation units that include the SDK header, linked into one program: a function the header defines
    # outside its class without `inline` is a duplicate symbol at link time.
    add_executable(sdk_two_units tests/cpp/test_sdk_two_units.cpp tests/cpp/test_sdk_two_units_other.cpp)
    set_target_properties(sdk_two_units PROPERTIES INCLUDE_DIRECTORIES "")
    target_link_libraries(sdk_two_units PRIVATE docling_pdf_sdk)
    add_test(NAME sdk_two_units COMMAND sdk_two_units)

    # 4f.3: writing to a path, src/capi/write_path.h with its test-only fault hook (the library has none), and
    # PdfEditor::write_to_path through the SDK.
    add_executable(write_path tests/cpp/test_write_path.cpp)
    set_target_properties(write_path PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(write_path PRIVATE DPDF_WRITE_PATH_FAULTS)
    target_link_libraries(write_path PRIVATE docling_pdf_sdk)
    add_test(NAME write_path COMMAND write_path "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance")
    set_tests_properties(write_path PROPERTIES TIMEOUT 60 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")

    # Run cancel and destroy from other threads through the SDK (step 4a.2; the TSan proof builds this file).
    add_executable(run_lifecycle tests/cpp/test_run_lifecycle.cpp)
    set_target_properties(run_lifecycle PROPERTIES INCLUDE_DIRECTORIES "")
    target_link_libraries(run_lifecycle PRIVATE docling_pdf_sdk)
    add_test(NAME run_lifecycle
        COMMAND run_lifecycle "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance" "${CMAKE_PDF_DATA_DIR}")
    set_tests_properties(run_lifecycle PROPERTIES TIMEOUT 300 ENVIRONMENT "DOCLING_PDF_RESOURCES=")

    # L29: concurrent first parsers through dpdf_parser_create (the TSan proof builds this file).
    add_executable(font_init_concurrency tests/cpp/test_font_init_concurrency.cpp)
    set_target_properties(font_init_concurrency PROPERTIES INCLUDE_DIRECTORIES "")
    target_link_libraries(font_init_concurrency PRIVATE docling_pdf)
    add_test(NAME font_init_concurrency COMMAND font_init_concurrency)
    set_tests_properties(font_init_concurrency PROPERTIES
        TIMEOUT 60 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")

    # The CLI: a smoke run of --version and text (tests/test_unit_cli.py compares it with the Python API), and its
    # per-file writer with synthetic pages, no engine.
    add_test(NAME cli_version COMMAND docling-pdf --version)
    set_tests_properties(cli_version PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "^docling-pdf [0-9]")
    add_test(NAME cli_text COMMAND docling-pdf text "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance/pages.pdf")
    set_tests_properties(cli_text PROPERTIES TIMEOUT 60 ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}")
    # The native install: the installed tool finds the library and pdf_resources by itself.
    if(NOT DOCLING_PDF_BUILD_PYTHON)
        add_test(NAME cli_install COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}" --config $<CONFIG>
                 --prefix "${CMAKE_BINARY_DIR}/cli_install")
        set_tests_properties(cli_install PROPERTIES TIMEOUT 120 FIXTURES_SETUP cli_install)
        add_test(NAME cli_installed_text
                 COMMAND "${CMAKE_BINARY_DIR}/cli_install/bin/docling-pdf${CMAKE_EXECUTABLE_SUFFIX}"
                         text "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance/pages.pdf")
        set_tests_properties(cli_installed_text PROPERTIES
            TIMEOUT 60 FIXTURES_REQUIRED cli_install ENVIRONMENT "DOCLING_PDF_RESOURCES=")
        # DOCLING_PDF_RESOURCES still comes before the installed assets.
        add_test(NAME cli_installed_override
                 COMMAND "${CMAKE_BINARY_DIR}/cli_install/bin/docling-pdf${CMAKE_EXECUTABLE_SUFFIX}"
                         text "${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance/pages.pdf")
        set_tests_properties(cli_installed_override PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED cli_install
            ENVIRONMENT "DOCLING_PDF_RESOURCES=${CMAKE_BINARY_DIR}/no-such-folder"
            PASS_REGULAR_EXPRESSION "asset folder not found: .*no-such-folder")
        # A C++ consumer through find_package(DoclingPdf) and a C one through pkg-config, built against the
        # installed prefix; the library's soname or install name; the licence files.
        add_test(NAME install_consumers
                 COMMAND ${CMAKE_COMMAND} "-DPREFIX=${CMAKE_BINARY_DIR}/cli_install" "-DLIBDIR=${CMAKE_INSTALL_LIBDIR}"
                         "-DDATADIR=${CMAKE_INSTALL_DATADIR}" "-DRESOURCESDIR=${dpdf_resources_destination}"
                         -DVERSION=${PROJECT_VERSION} -DSOVERSION=${dpdf_soversion}
                         "-DGENERATOR=${CMAKE_GENERATOR}" "-DPLATFORM=${CMAKE_GENERATOR_PLATFORM}"
                         "-DC_COMPILER=${CMAKE_C_COMPILER}" "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}" -DCONFIG=$<CONFIG>
                         "-DBINARY_DIR=${CMAKE_BINARY_DIR}/install_consumers"
                         "-DPDF=${CMAKE_CURRENT_SOURCE_DIR}/tests/conformance/pages.pdf"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/install/check_install.cmake")
        set_tests_properties(install_consumers PROPERTIES
            TIMEOUT 300 FIXTURES_REQUIRED cli_install ENVIRONMENT "DOCLING_PDF_RESOURCES=")
    endif()
    add_executable(cli_writer tests/cpp/test_cli_writer.cpp)
    set_target_properties(cli_writer PROPERTIES INCLUDE_DIRECTORIES "")
    target_include_directories(cli_writer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app")
    target_link_libraries(cli_writer PRIVATE docling_pdf_sdk Threads::Threads)
    add_test(NAME cli_writer COMMAND cli_writer)
    set_tests_properties(cli_writer PROPERTIES TIMEOUT 60)
endif()

# The libFuzzer target on the C ABI (4.6, Q175); clang only. The recipe is in docs/development/testing.md.
option(DOCLING_PDF_BUILD_FUZZERS "Build the libFuzzer target tests/fuzz/fuzz_c_api.c (clang)" OFF)
if(DOCLING_PDF_BUILD_C_API AND DOCLING_PDF_BUILD_FUZZERS)
    add_executable(fuzz_c_api tests/fuzz/fuzz_c_api.c)
    set_target_properties(fuzz_c_api PROPERTIES INCLUDE_DIRECTORIES "")
    target_compile_options(fuzz_c_api PRIVATE -fsanitize=fuzzer)
    target_link_options(fuzz_c_api PRIVATE -fsanitize=fuzzer)
    target_link_libraries(fuzz_c_api PRIVATE docling_pdf)
endif()

# ***************************
# ***  Python-binding     ***
# ***************************

if(DOCLING_PDF_BUILD_PYTHON)
    find_package(Python 3.11 COMPONENTS Interpreter Development.Module REQUIRED)

    # docling_pdf._native (plan §9.3): nanobind over the C++ SDK, linked to libdocling_pdf.
    if(DOCLING_PDF_BUILD_C_API)
        find_package(nanobind CONFIG REQUIRED)
        # Probe only (L56 A2): split mode (abi3, 3.11 floor) needs nanobind-backend at run time; not shipped.
        option(DOCLING_PDF_NANOBIND_SPLIT "Build _native in nanobind split mode (probe only)" OFF)
        if(DOCLING_PDF_NANOBIND_SPLIT)
            if(WIN32)  # the abi3 module links python3.lib
                find_package(Python 3.11 COMPONENTS Interpreter Development.Module Development.SABIModule REQUIRED)
            endif()
            nanobind_add_module(_native BACKEND_MODULE nanobind_backend STABLE_ABI_VERSION 3.11
                                "${TOPLEVEL_PREFIX_PATH}/src/python/native.cpp")
            # Split mode puts the Python and nanobind headers on the module itself.
            set(native_include_dirs ${Python_INCLUDE_DIRS} ${NB_DIR}/include)
        else()
            # Q160: one stable-ABI module (_native.abi3) for CPython 3.12 and newer, setup.py tags the wheel
            # cp312-abi3; 3.11 (and free-threaded builds, where nanobind drops STABLE_ABI) stay per version.
            set(native_abi "")
            if(Python_VERSION VERSION_GREATER_EQUAL 3.12)
                find_package(Python 3.12 COMPONENTS Interpreter Development.Module Development.SABIModule REQUIRED)
                set(native_abi STABLE_ABI)
            endif()
            nanobind_add_module(_native ${native_abi} "${TOPLEVEL_PREFIX_PATH}/src/python/native.cpp")
            set(native_include_dirs "")
        endif()
        # include/ and the library only (L7): drop the directory-wide core include paths.
        set_target_properties(_native PROPERTIES INCLUDE_DIRECTORIES "${native_include_dirs}")
        target_link_libraries(_native PRIVATE docling_pdf_sdk)
        # libdocling_pdf sits beside the module, and pdf_resources beside the library
        # (the asset lookup, src/resources.h); repair tools must not move it.
        if(APPLE)
            set_target_properties(_native PROPERTIES INSTALL_RPATH "@loader_path")
        elseif(UNIX)
            set_target_properties(_native PROPERTIES INSTALL_RPATH "$ORIGIN")
        endif()
        install(TARGETS _native DESTINATION "${TOPLEVEL_PREFIX_PATH}/docling_pdf")
        # The licences of what the module compiles in: nanobind's from its pip package, and robin_map's MIT
        # notice, which nanobind keeps only in the first comment of robin_map's headers.
        file(GLOB nanobind_license "${NB_DIR}/../nanobind-*.dist-info/licenses/LICENSE")
        if(NOT nanobind_license)
            message(FATAL_ERROR "nanobind's LICENSE not found beside ${NB_DIR}")
        endif()
        install(FILES ${nanobind_license} DESTINATION "${dpdf_licenses_dir}/nanobind")
        file(READ "${NB_DIR}/ext/robin_map/include/tsl/robin_map.h" robin_map_license)
        string(FIND "${robin_map_license}" "*/" robin_map_end)
        string(SUBSTRING "${robin_map_license}" 0 ${robin_map_end} robin_map_license)
        string(REGEX REPLACE "^/\\*\\*|\n \\* ?" "\n" robin_map_license "${robin_map_license}")
        string(STRIP "${robin_map_license}" robin_map_license)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/robin_map/LICENSE" "${robin_map_license}\n")
        install(FILES "${CMAKE_CURRENT_BINARY_DIR}/robin_map/LICENSE" DESTINATION "${dpdf_licenses_dir}/robin_map")
        # The DLL on Windows (not its import library), the .so/.dylib elsewhere.
        install(PROGRAMS $<TARGET_FILE:docling_pdf> DESTINATION "${TOPLEVEL_PREFIX_PATH}/docling_pdf")
    endif()
endif()
