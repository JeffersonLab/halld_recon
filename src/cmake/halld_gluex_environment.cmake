# Map the GlueX environment variables that SBMS reads onto CMake's <Package>_ROOT search
# hints, so a shell set up by the GlueX scripts configures without CMAKE_PREFIX_PATH.
# A <Package>_ROOT already set by the user wins. The find modules in this directory read
# their own variables (CCDB_HOME, RCDB_HOME, HDDS_HOME, HDDM_DIR, EVIOROOT, ETROOT,
# TENSORFLOW_LITE) directly. Needs policy CMP0074 NEW (CMake 3.12).
foreach(_halld_mapping IN ITEMS
    ROOT=ROOTSYS
    JANA=JANA_HOME
    SQLiteCpp=SQLITECPP_HOME
    SQLite3=SQLITE_HOME
    XercesC=XERCESCROOT
    HDF5=HDF5ROOT)
  string(REPLACE "=" ";" _halld_mapping "${_halld_mapping}")
  list(GET _halld_mapping 0 _halld_package)
  list(GET _halld_mapping 1 _halld_variable)
  if(NOT DEFINED ${_halld_package}_ROOT AND NOT "$ENV{${_halld_variable}}" STREQUAL "")
    set(${_halld_package}_ROOT "$ENV{${_halld_variable}}")
  endif()
endforeach()
unset(_halld_mapping)

# Trap: the GlueX JANA builds install into their own build directory, so <JANA_HOME>/cmake
# holds a build-tree JANAConfig.cmake without the targets, and find_package searches
# <prefix>/cmake before <prefix>/lib/JANA/cmake. Point JANA_DIR at the installed one.
if(NOT DEFINED JANA_DIR AND EXISTS "$ENV{JANA_HOME}/lib/JANA/cmake/JANAConfig.cmake")
  set(JANA_DIR "$ENV{JANA_HOME}/lib/JANA/cmake")
endif()
unset(_halld_package)
unset(_halld_variable)
