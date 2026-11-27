
message(STATUS "entering in extlib_utf8.cmake")

set(ext_name "utf8")

if(DOCLING_PDF_SYSTEM_UTF8CPP)
    # EPEL 10's utf8cpp 4.0.5 package reports 4.0.4 in its CMake config.
    find_package(utf8cpp 4.0.4 CONFIG REQUIRED)
    add_library(${ext_name} ALIAS utf8cpp::utf8cpp)

else()
    message(STATUS "ignoring system-deps extlib_utf8.cmake")

    include(ExternalProject)
    include(CMakeParseArguments)

    set(UTF8_URL https://github.com/nemtrif/utfcpp.git)
    # set(UTF8_TAG v4.0.5)
    set(UTF8_TAG v4.0.6)
    ExternalProject_Add(extlib_utf8
        PREFIX extlib_utf8

        GIT_REPOSITORY ${UTF8_URL}
        GIT_TAG ${UTF8_TAG}

        UPDATE_COMMAND ""
        CONFIGURE_COMMAND ""

        BUILD_COMMAND ""
        BUILD_ALWAYS OFF

        INSTALL_DIR     ${EXTERNALS_PREFIX_PATH}
        INSTALL_COMMAND ${CMAKE_COMMAND} -E copy_directory <SOURCE_DIR>/source ${EXTERNALS_PREFIX_PATH}/include

    	LOG_DOWNLOAD ON
    	LOG_BUILD ON
    )

    add_library(${ext_name} INTERFACE IMPORTED)
    add_dependencies(${ext_name} extlib_utf8)
    set_target_properties(${ext_name} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES ${EXTERNALS_PREFIX_PATH}/include)

endif()
