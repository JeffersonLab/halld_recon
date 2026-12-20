# FindHDDS
# --------
# Locate the HDDS geometry package: the generated geometry header hddsroot.h.
#
# HDDS installs per platform, <prefix>/<platform>/src and <prefix>/<platform>/lib, where
# <platform> is the BMS_OSNAME string of the GlueX environment (distribution + compiler).
# HDDS_HOME points at <prefix>; HDDS_ROOT works as for any CMake package.
# A prefix often holds builds for several platforms, so the platform is chosen by name:
# HDDS_PLATFORM, defaulting to BMS_OSNAME.
#
# hddsroot() is defined in the header itself, so nothing links libhdds: the SCons AddHDDS
# adds no -lhdds either.
#
# Resulting target:
#  HDDS::hdds — header-only interface target

if(NOT HDDS_PLATFORM AND NOT "$ENV{BMS_OSNAME}" STREQUAL "")
  set(HDDS_PLATFORM "$ENV{BMS_OSNAME}")
endif()
set(HDDS_PLATFORM "${HDDS_PLATFORM}" CACHE STRING
  "HDDS platform subdirectory (<HDDS_HOME>/<platform>/src); defaults to BMS_OSNAME")

find_path(HDDS_INCLUDE_DIR
  NAMES hddsroot.h
  HINTS ENV HDDS_HOME
  PATH_SUFFIXES "${HDDS_PLATFORM}/src" src)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(HDDS
  REQUIRED_VARS HDDS_INCLUDE_DIR
  REASON_FAILURE_MESSAGE "set HDDS_HOME to the HDDS prefix and HDDS_PLATFORM (or BMS_OSNAME) to its platform directory")

if(HDDS_FOUND AND NOT TARGET HDDS::hdds)
  add_library(HDDS::hdds INTERFACE IMPORTED)
  set_target_properties(HDDS::hdds PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${HDDS_INCLUDE_DIR}")
endif()

mark_as_advanced(HDDS_INCLUDE_DIR HDDS_PLATFORM)
