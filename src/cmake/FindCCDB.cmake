# FindCCDB
# --------
# Locate the CCDB condition database client.
#
# CCDB ships no CMake support. The image install lays out as
# <prefix>/include/CCDB and <prefix>/lib/libccdb.so; CCDB_HOME points at
# <prefix> when it is set.
#
# Resulting targets:
#  CCDB::ccdb — shared library with its include directory

find_path(CCDB_INCLUDE_DIR
  NAMES CCDB/Globals.h
  HINTS ENV CCDB_HOME
  PATHS /usr/local /usr
  PATH_SUFFIXES include)

find_library(CCDB_LIBRARY
  NAMES ccdb
  HINTS ENV CCDB_HOME "${CCDB_INCLUDE_DIR}/.."
  PATH_SUFFIXES lib lib64)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CCDB
  REQUIRED_VARS CCDB_INCLUDE_DIR CCDB_LIBRARY)

if(CCDB_FOUND AND NOT TARGET CCDB::ccdb)
  add_library(CCDB::ccdb SHARED IMPORTED)
  set_target_properties(CCDB::ccdb PROPERTIES
    IMPORTED_LOCATION "${CCDB_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${CCDB_INCLUDE_DIR}")
endif()

mark_as_advanced(CCDB_INCLUDE_DIR CCDB_LIBRARY)
