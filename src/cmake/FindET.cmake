# FindET
# ------
# Locate the CODA Event Transfer (ET) library: libet and libet_remote.
#
# ET ships no CMake support. The GlueX environment points at the install with
# ETROOT (<prefix>/include, <prefix>/lib); ET_ROOT works as for any CMake package.
#
# Resulting target:
#  ET::et — libet_remote and libet with their include directory

find_path(ET_INCLUDE_DIR
  NAMES et.h
  HINTS ENV ETROOT
  PATH_SUFFIXES include)

find_library(ET_LIBRARY
  NAMES et
  HINTS ENV ETROOT
  PATH_SUFFIXES lib)

find_library(ET_REMOTE_LIBRARY
  NAMES et_remote
  HINTS ENV ETROOT
  PATH_SUFFIXES lib)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(ET
  REQUIRED_VARS ET_INCLUDE_DIR ET_LIBRARY ET_REMOTE_LIBRARY)

if(ET_FOUND AND NOT TARGET ET::et)
  add_library(ET::et_local UNKNOWN IMPORTED)
  set_target_properties(ET::et_local PROPERTIES
    IMPORTED_LOCATION "${ET_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${ET_INCLUDE_DIR}")
  add_library(ET::et UNKNOWN IMPORTED)
  set_target_properties(ET::et PROPERTIES
    IMPORTED_LOCATION "${ET_REMOTE_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${ET_INCLUDE_DIR}")
  target_link_libraries(ET::et INTERFACE ET::et_local)
endif()

mark_as_advanced(ET_INCLUDE_DIR ET_LIBRARY ET_REMOTE_LIBRARY)
