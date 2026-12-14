
message(STATUS "entering in extlib_loguru.cmake")

set(ext_name_loguru "loguru")

if(DOCLING_PDF_SYSTEM_LOGURU)
    # EPEL 10's loguru 2.2.0 snapshot (the commit pinned below) reports 2.1.0 in its CMake config.
    find_package(loguru 2.1.0 CONFIG REQUIRED)
    add_library(${ext_name_loguru} ALIAS loguru::loguru)

else()
    message(STATUS "ignoring system-deps extlib_loguru.cmake")

    include(FetchContent)
    dpdf_source(loguru LOGURU_SOURCE)  # the pin and its reason: cmake/vendor.cmake
    FetchContent_Declare(LoguruGitRepo ${LOGURU_SOURCE})

    set(LOGURU_WITH_STREAMS TRUE)
    set(STACKTRACES TRUE)

    if(WIN32)
        # https://digitalmars.com/rtl/constants.html
        # value of _SH_DENYNO is 0x40 = 64 
        add_compile_definitions(_SH_DENYNO=64)
    endif()
    
    FetchContent_MakeAvailable(LoguruGitRepo) # defines target 'loguru::loguru'

endif()
