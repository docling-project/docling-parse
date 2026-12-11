
message(STATUS "entering in extlib_utf8proc.cmake")

# NFKC for password preparation (L110); only libdocling_pdf links it.
set(ext_name "utf8proc")

if(DOCLING_PDF_SYSTEM_UTF8PROC)
    # RHEL 10 AppStream ships utf8proc 2.7.0 (utf8proc-devel in CRB).
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(libutf8proc REQUIRED IMPORTED_TARGET libutf8proc>=2.7.0)

    add_library(${ext_name} ALIAS PkgConfig::libutf8proc)

else()
    include(ExternalProject)
    include(CMakeParseArguments)

    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH}/include)
    file(MAKE_DIRECTORY ${EXTERNALS_PREFIX_PATH}/lib)

    set(UTF8PROC_URL https://github.com/JuliaStrings/utf8proc.git)
    # v2.11.3: Unicode 17.0, the Unicode version of the Python 3.15 NFKC that the
    # port replaces (B47); v2.12.0 moves to Unicode 18.
    set(UTF8PROC_TAG v2.11.3)
    # GCC/Clang/MinGW -> libutf8proc.a, MSVC -> utf8proc_static.lib (upstream's name for a static build).
    if(MSVC)
        set(UTF8PROC_IMPORTED_LIB ${EXTERNALS_PREFIX_PATH}/lib/utf8proc_static.lib)
    else()
        set(UTF8PROC_IMPORTED_LIB ${EXTERNALS_PREFIX_PATH}/lib/libutf8proc.a)
    endif()

    ExternalProject_Add(extlib_utf8proc

        PREFIX extlib_utf8proc

        UPDATE_COMMAND ""
        GIT_REPOSITORY ${UTF8PROC_URL}
        GIT_TAG ${UTF8PROC_TAG}

        BUILD_ALWAYS OFF

        INSTALL_DIR ${EXTERNALS_PREFIX_PATH}

        CMAKE_ARGS \\
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \\
        -DCMAKE_BUILD_TYPE=Release \\
        -DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES} \\
        -DCMAKE_C_FLAGS=${ENV_ARCHFLAGS} \\
        -DBUILD_SHARED_LIBS=OFF \\
        -DUTF8PROC_ENABLE_TESTING=OFF \\
        -DCMAKE_INSTALL_LIBDIR=${EXTERNALS_PREFIX_PATH}/lib \\
        -DCMAKE_INSTALL_PREFIX=${EXTERNALS_PREFIX_PATH}

        LOG_DOWNLOAD ON
    )

    add_library(${ext_name} STATIC IMPORTED)
    add_dependencies(${ext_name} extlib_utf8proc)
    set_target_properties(${ext_name} PROPERTIES
        IMPORTED_LOCATION ${UTF8PROC_IMPORTED_LIB}
        INTERFACE_INCLUDE_DIRECTORIES ${EXTERNALS_PREFIX_PATH}/include
        INTERFACE_COMPILE_DEFINITIONS "UTF8PROC_STATIC"
    )

endif()
