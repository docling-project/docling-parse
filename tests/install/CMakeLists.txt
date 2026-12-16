# Consumers of an installed prefix (check_install.cmake builds this with CMAKE_PREFIX_PATH and PKG_CONFIG_PATH set,
# and EXPECTED_VERSION, the build's <x.y>: the package accepts only its own minor).
cmake_minimum_required(VERSION 3.12)
project(docling_pdf_install_consumers C CXX)

find_package(DoclingPdf ${EXPECTED_VERSION} CONFIG REQUIRED)
add_executable(cpp_consumer consumer.cpp)
target_link_libraries(cpp_consumer PRIVATE DoclingPdf::sdk)

find_package(PkgConfig)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(docling_pdf REQUIRED IMPORTED_TARGET docling-pdf)
    add_executable(c_consumer consumer.c)
    set_target_properties(c_consumer PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
    target_link_libraries(c_consumer PRIVATE PkgConfig::docling_pdf)
endif()
