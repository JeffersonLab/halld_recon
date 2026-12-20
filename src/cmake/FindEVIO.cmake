# FindEVIO
# --------
# Locate EVIO 4, the CODA raw-data format library: libevio (C) and libevioxx (C++).
#
# EVIO ships no CMake support. The GlueX environment points at the install with
# EVIOROOT (<prefix>/include, <prefix>/lib); EVIO_ROOT works as for any CMake package.
# EVIO 6 renamed the C++ library to libeviocc and is not a drop-in replacement.
#
# Resulting target:
#  EVIO::evio — libevioxx and libevio with their include directory and expat

find_path(EVIO_INCLUDE_DIR
  NAMES evio.h
  HINTS ENV EVIOROOT
  PATH_SUFFIXES include)

find_library(EVIO_LIBRARY
  NAMES evio
  HINTS ENV EVIOROOT
  PATH_SUFFIXES lib)

find_library(EVIO_CXX_LIBRARY
  NAMES evioxx
  HINTS ENV EVIOROOT
  PATH_SUFFIXES lib)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(EVIO
  REQUIRED_VARS EVIO_INCLUDE_DIR EVIO_LIBRARY EVIO_CXX_LIBRARY)

if(EVIO_FOUND AND NOT TARGET EVIO::evio)
  find_package(EXPAT REQUIRED)
  add_library(EVIO::evio_c UNKNOWN IMPORTED)
  set_target_properties(EVIO::evio_c PROPERTIES
    IMPORTED_LOCATION "${EVIO_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${EVIO_INCLUDE_DIR}")
  add_library(EVIO::evio UNKNOWN IMPORTED)
  set_target_properties(EVIO::evio PROPERTIES
    IMPORTED_LOCATION "${EVIO_CXX_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${EVIO_INCLUDE_DIR}")
  target_link_libraries(EVIO::evio INTERFACE EVIO::evio_c EXPAT::EXPAT)
endif()

mark_as_advanced(EVIO_INCLUDE_DIR EVIO_LIBRARY EVIO_CXX_LIBRARY)
