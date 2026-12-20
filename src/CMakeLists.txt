# CMake build of halld_recon, the GlueX reconstruction. It builds and installs the same
# libraries, programs, plugins and Python modules as the SCons build next to it, in the
# same install layout (bin, lib, include, plugins, python3).
#
#   cmake --preset release        # configure; `cmake --list-presets` lists the presets
#   cmake --build --preset release
#   cmake --install build/release
#
# Run it from this src/ directory. Dependencies are found through CMAKE_PREFIX_PATH and the
# GlueX environment variables SBMS reads (ROOTSYS, JANA_HOME, CCDB_HOME, RCDB_HOME,
# HDDS_HOME, HDDM_DIR, EVIOROOT, ...); see cmake/halld_dependencies.cmake.

# 3.24 for $<LINK_GROUP:RESCAN,...>, which links the mutually dependent static libraries.
cmake_minimum_required(VERSION 3.24)

# The flags SCons compiles with by default (OPTIMIZATION=2, DEBUG=1). CMake's own
# RelWithDebInfo adds -DNDEBUG, which would compile out the assert() calls SCons keeps.
# Cache defaults set before project(), so -D on the command line still wins.
set(CMAKE_C_FLAGS_RELWITHDEBINFO "-O2 -g" CACHE STRING "C flags for RelWithDebInfo builds")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g" CACHE STRING "C++ flags for RelWithDebInfo builds")

# The repository carries no version metadata; 5.16.0 is the latest release tag.
project(halld_recon VERSION 5.16.0 LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Settings that every target shares. The C++ standard (C++20, the standard ROOT is built
# with) is a usage requirement of halld_compile_settings in cmake/halld_targets.cmake.
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# A configure without a preset or build type would compile with no optimization at all.
get_property(halld_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT halld_multi_config AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

# Install where SCons installs, <repository>/<BMS_OSNAME> (SConstruct falls back to
# "build"), unless the user chose a prefix. The GlueX environment scripts and the SCons
# builds of downstream packages (halld_sim) expect that layout, libraries in lib/ —
# GNUInstallDirs would pick lib64 on Red Hat-family systems such as the JLab farm.
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  if(NOT "$ENV{BMS_OSNAME}" STREQUAL "")
    set(halld_osname "$ENV{BMS_OSNAME}")
  else()
    set(halld_osname "build")
  endif()
  cmake_path(GET PROJECT_SOURCE_DIR PARENT_PATH halld_repository_dir)
  set(CMAKE_INSTALL_PREFIX "${halld_repository_dir}/${halld_osname}" CACHE PATH "Install prefix" FORCE)
endif()
set(CMAKE_INSTALL_LIBDIR lib CACHE PATH "Object code libraries (lib)")
include(GNUInstallDirs)

# Installed binaries find the external shared libraries (CCDB, JANA, ROOT, ...) without
# LD_LIBRARY_PATH, as SCons-built ones do through their RPATH.
if(NOT DEFINED CMAKE_INSTALL_RPATH_USE_LINK_PATH)
  set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)
endif()

include(halld_dependencies)
include(halld_targets)

add_subdirectory(libraries)
add_subdirectory(programs)
add_subdirectory(plugins)

# --- package configuration for find_package(halld_recon) --------------------------------

set(HALLD_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/halld_recon")

install(EXPORT halld_reconTargets
  NAMESPACE halld_recon::
  DESTINATION ${HALLD_INSTALL_CMAKEDIR})

include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/halld_reconConfig.cmake.in
  "${PROJECT_BINARY_DIR}/halld_reconConfig.cmake"
  INSTALL_DESTINATION ${HALLD_INSTALL_CMAKEDIR})
write_basic_package_version_file("${PROJECT_BINARY_DIR}/halld_reconConfigVersion.cmake"
  COMPATIBILITY SameMajorVersion)
install(FILES
  "${PROJECT_BINARY_DIR}/halld_reconConfig.cmake"
  "${PROJECT_BINARY_DIR}/halld_reconConfigVersion.cmake"
  DESTINATION ${HALLD_INSTALL_CMAKEDIR})

# The configuration re-runs the project's find modules for the dependencies that have no
# CMake package of their own, with the same GlueX environment mapping.
install(FILES
  cmake/halld_gluex_environment.cmake
  cmake/FindCCDB.cmake
  cmake/FindET.cmake
  cmake/FindEVIO.cmake
  cmake/FindHDDM.cmake
  cmake/FindHDDS.cmake
  cmake/FindMySQL.cmake
  cmake/FindRCDB.cmake
  cmake/FindTensorFlowLite.cmake
  DESTINATION ${HALLD_INSTALL_CMAKEDIR}/modules)

feature_summary(WHAT ENABLED_FEATURES DISABLED_FEATURES)
