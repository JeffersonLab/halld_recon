# FindHDDM
# --------
# Locate the HDDM package: the code generators that turn the XML schemas in
# libraries/HDDM into C, C++ and Python (de)serializers, and the xstream library
# the generated C++ code builds against.
#
# HDDM ships no CMake support. The GlueX environment points at the install with
# HDDM_DIR (<prefix>/bin, <prefix>/include, <prefix>/lib); HDDM_ROOT works as for
# any CMake package, and the tools on PATH are found too.
#
# Resulting targets:
#  HDDM::hddm-c, HDDM::hddm-cpp, HDDM::hddm-py — code generators
#  HDDM::xstream — libxstream.a with its include directories, BZip2 and ZLIB
#
# Result variable:
#  HDDM_PREFIX — install prefix; the generated Python setup scripts read it as HDDM_DIR

find_program(HDDM_CPP_EXECUTABLE
  NAMES hddm-cpp
  HINTS ENV HDDM_DIR
  PATH_SUFFIXES bin)

# Tools, headers and library come from one install: anchor every other search at the
# prefix that holds hddm-cpp. Trap: a halld_recon install prefix on CMAKE_PREFIX_PATH
# carries a copy of particleType.h, and an unanchored header search finds it first.
if(HDDM_CPP_EXECUTABLE)
  cmake_path(GET HDDM_CPP_EXECUTABLE PARENT_PATH _hddm_bin_dir)
  cmake_path(GET _hddm_bin_dir PARENT_PATH HDDM_PREFIX)

  find_program(HDDM_C_EXECUTABLE NAMES hddm-c PATHS "${HDDM_PREFIX}/bin" NO_DEFAULT_PATH)
  find_program(HDDM_PY_EXECUTABLE NAMES hddm-py PATHS "${HDDM_PREFIX}/bin" NO_DEFAULT_PATH)
  find_path(HDDM_INCLUDE_DIR NAMES xstream.h PATHS "${HDDM_PREFIX}/include" NO_DEFAULT_PATH)
  find_library(HDDM_XSTREAM_LIBRARY NAMES xstream PATHS "${HDDM_PREFIX}/lib" NO_DEFAULT_PATH)
endif()

# The generated code reaches XDR through <rpc/xdr.h>, which modern glibc moved to libtirpc
# (the SCons Add_xstream adds /usr/include/tirpc the same way).
find_path(HDDM_TIRPC_INCLUDE_DIR NAMES rpc/xdr.h PATH_SUFFIXES tirpc)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(HDDM
  REQUIRED_VARS
    HDDM_CPP_EXECUTABLE HDDM_C_EXECUTABLE HDDM_PY_EXECUTABLE
    HDDM_INCLUDE_DIR HDDM_XSTREAM_LIBRARY HDDM_TIRPC_INCLUDE_DIR)

if(HDDM_FOUND AND NOT TARGET HDDM::xstream)
  find_package(BZip2 REQUIRED)
  find_package(ZLIB REQUIRED)

  foreach(_tool IN ITEMS c cpp py)
    string(TOUPPER "${_tool}" _tool_upper)
    add_executable(HDDM::hddm-${_tool} IMPORTED)
    set_target_properties(HDDM::hddm-${_tool} PROPERTIES
      IMPORTED_LOCATION "${HDDM_${_tool_upper}_EXECUTABLE}")
  endforeach()

  add_library(HDDM::xstream STATIC IMPORTED)
  set_target_properties(HDDM::xstream PROPERTIES
    IMPORTED_LOCATION "${HDDM_XSTREAM_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${HDDM_INCLUDE_DIR};${HDDM_TIRPC_INCLUDE_DIR}")
  target_link_libraries(HDDM::xstream INTERFACE BZip2::BZip2 ZLIB::ZLIB)
endif()

mark_as_advanced(HDDM_CPP_EXECUTABLE HDDM_C_EXECUTABLE HDDM_PY_EXECUTABLE
  HDDM_INCLUDE_DIR HDDM_XSTREAM_LIBRARY HDDM_TIRPC_INCLUDE_DIR)
