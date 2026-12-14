
message(STATUS "entering in extlib_qpdf.cmake")

set(ext_name "qpdf")

if(DOCLING_PDF_SYSTEM_QPDF)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(libqpdf REQUIRED IMPORTED_TARGET libqpdf>=11.8.0)

    add_library(${ext_name} ALIAS PkgConfig::libqpdf)

else()

  include(ExternalProject)
  include(CMakeParseArguments)

  set(QPDF_URL https://github.com/qpdf/qpdf.git)
  
  set(QPDF_TAG v12.4.2 )
  # GCC/MinGW and MSVC name the installed static libraries differently
  # (GCC/MinGW -> libqpdf.a / libjpeg.a, MSVC -> qpdf.lib / jpeg-static.lib).
  # The Windows arm64 wheel builds with MSVC, so select the names per-toolchain.
  if(MSVC)
      set(QPDF_LIB ${EXTERNALS_PREFIX_PATH}/lib/qpdf.lib)
      set(JPEG_LIB ${EXTERNALS_PREFIX_PATH}/lib/jpeg-static.lib)
  else()
      set(QPDF_LIB ${EXTERNALS_PREFIX_PATH}/lib/libqpdf.a)
      set(JPEG_LIB ${EXTERNALS_PREFIX_PATH}/lib/libjpeg.a)
  endif()
  set(JPEG_LIBDIR ${EXTERNALS_PREFIX_PATH}/lib)
  set(JPEG_INCLUDEDIR ${EXTERNALS_PREFIX_PATH}/include)
  set(QPDF_DEPENDS DEPENDS extlib_jpeg)
  if(DOCLING_PDF_SYSTEM_JPEG)
      # Bundled qpdf, system libjpeg: build qpdf against the one extlib_jpeg.cmake found.
      set(JPEG_LIB ${libjpeg_LINK_LIBRARIES})
      set(JPEG_LIBDIR ${libjpeg_LIBDIR})
      set(JPEG_INCLUDEDIR ${libjpeg_INCLUDEDIR})
      set(QPDF_DEPENDS)
  endif()

  if(UNIX)
      set(QPDF_EXTRA_CXX_FLAGS "-fPIC ")
      set(QPDF_EXTRA_C_FLAGS "-fPIC ")
      set(BUILD_SHARED_LIBS ON)
  elseif(WIN32)
      # Passing CMAKE_CXX_FLAGS replaces MSVC's default /EHsc: without it qpdf's
      # exceptions skip destructors (C4530).
      set(QPDF_EXTRA_CXX_FLAGS "/EHsc")
      set(QPDF_EXTRA_C_FLAGS "")
      set(BUILD_SHARED_LIBS OFF)
  else()
      set(QPDF_EXTRA_CXX_FLAGS " ")
      set(QPDF_EXTRA_C_FLAGS " ")
      set(BUILD_SHARED_LIBS ON)
  endif()

  # The zlib the top-level configure finds (ZLIB_ROOT / ZLIB_LIBRARY / ZLIB_INCLUDE_DIR) is the one
  # qpdf's own configure uses when it finds no zlib.pc (its find_library misses zlibstatic.lib).
  find_package(ZLIB REQUIRED)

  ExternalProject_Add(extlib_qpdf

      PREFIX extlib_qpdf-${QPDF_TAG}

      ${QPDF_DEPENDS}

      UPDATE_COMMAND ""

      GIT_REPOSITORY ${QPDF_URL}
      GIT_TAG        ${QPDF_TAG}
      
      BUILD_ALWAYS OFF

      INSTALL_DIR ${EXTERNALS_PREFIX_PATH}

      CMAKE_ARGS \\ 
      -DCMAKE_POSITION_INDEPENDENT_CODE=ON \\ 
      -DBUILD_SHARED_LIBS=${BUILD_SHARED_LIBS} \\
      -DCMAKE_BUILD_TYPE=Release \\
      -DUSE_IMPLICIT_CRYPTO=OFF \\ 
      -DREQUIRE_CRYPTO_NATIVE=ON \\ 
      -DCMAKE_CXX_FLAGS=${QPDF_EXTRA_CXX_FLAGS} \\ 
      -DCMAKE_C_FLAGS=${QPDF_EXTRA_C_FLAGS} \\ 
      -DLIBJPEG_LIBRARY=${JPEG_LIB} \\ 
      -DLIBJPEG_LIBRARIES=${JPEG_LIB} \\ 
      -DLIBJPEG_LIB_PATH=${JPEG_LIB} \\ 
      -DLIBJPEG_LIBDIR=${JPEG_LIBDIR} \\ 
      -DLIBJPEG_H_PATH=${JPEG_INCLUDEDIR} \\ 
      -DLIBJPEG_INCLUDEDIR=${JPEG_INCLUDEDIR} \\ 
      -Dpc_libjpeg_LIBRARY=${JPEG_LIB} \\ 
      -Dpc_libjpeg_LIBRARIES=${JPEG_LIB} \\ 
      -Dpc_libjpeg_LIB_PATH=${JPEG_LIB} \\ 
      -Dpc_libjpeg_LIBDIR=${JPEG_LIBDIR} \\ 
      -Dpc_libjpeg_H_PATH=${JPEG_INCLUDEDIR} \\ 
      -Dpc_libjpeg_INCLUDEDIR=${JPEG_INCLUDEDIR} \\ 
      -DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES} \\ 
      -DINSTALL_EXAMPLES=OFF \\ 
      -DBUILD_DOC_DIST=OFF \\ 
      -DCMAKE_INSTALL_LIBDIR=${EXTERNALS_PREFIX_PATH}/lib \\ 
      -DCMAKE_INSTALL_PREFIX=${EXTERNALS_PREFIX_PATH}
      
      # A cache argument, so a debug;optimized list stays one value.
      CMAKE_CACHE_ARGS -DZLIB_H_PATH:PATH=${ZLIB_INCLUDE_DIR} -DZLIB_LIB_PATH:FILEPATH=${ZLIB_LIBRARY}

      LOG_DOWNLOAD ON
      BUILD_BYPRODUCTS ${QPDF_LIB}
  )

  add_library(${ext_name} STATIC IMPORTED)
  add_dependencies(${ext_name} extlib_qpdf)
  set(EXT_INCLUDE_DIRS ${EXTERNALS_PREFIX_PATH}/include/qpdf)
  # This is a workaround for the fact that included directories of an imported
  # target should exist in the filesystem already at the configuration time.
  # ref: https://gitlab.kitware.com/cmake/cmake/-/issues/15052
  file(MAKE_DIRECTORY ${EXT_INCLUDE_DIRS})
  set_target_properties(${ext_name} PROPERTIES
    IMPORTED_LOCATION ${QPDF_LIB}
    INTERFACE_LINK_DIRECTORIES ${EXTERNALS_PREFIX_PATH}/lib
    INTERFACE_INCLUDE_DIRECTORIES ${EXT_INCLUDE_DIRS}
  )

endif()
