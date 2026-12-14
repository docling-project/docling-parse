
message(STATUS "entering in extlib_json.cmake")

set(ext_name "json")

if(DOCLING_PDF_SYSTEM_JSON)
    find_package(nlohmann_json 3.11.3 CONFIG REQUIRED)
    add_library(${ext_name} ALIAS nlohmann_json::nlohmann_json)

else()

    include(ExternalProject)
    include(CMakeParseArguments)

    dpdf_source(json JSON_SOURCE)
    ExternalProject_Add(extlib_json
        
        PREFIX extlib_json

        ${JSON_SOURCE}

        UPDATE_COMMAND ""
        CONFIGURE_COMMAND ""

        BUILD_COMMAND ""
        BUILD_ALWAYS OFF

        INSTALL_DIR     ${EXTERNALS_PREFIX_PATH}
        INSTALL_COMMAND ${CMAKE_COMMAND} -E copy_directory <SOURCE_DIR>/include/ ${EXTERNALS_PREFIX_PATH}/include/
    )

    add_library(${ext_name} INTERFACE IMPORTED)
    add_dependencies(${ext_name} extlib_json)
    set_target_properties(${ext_name} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES ${EXTERNALS_PREFIX_PATH}/include)

endif()


