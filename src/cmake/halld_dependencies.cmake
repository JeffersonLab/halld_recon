# External dependencies of halld_recon.
#
# Every package ends up as an imported target. Packages with CMake support are found
# through their config files or CMake's own modules; the rest (CCDB, RCDB, HDDS, HDDM,
# MySQL, EVIO, ET, TensorFlow Lite) through the find modules in cmake/.
# halld_targets.cmake composes these targets into the dependency sets the build uses.

include(FeatureSummary)
include(halld_gluex_environment)

# --- required packages ------------------------------------------------------------------

find_package(ROOT CONFIG REQUIRED)
find_package(JANA CONFIG REQUIRED)
find_package(SQLiteCpp CONFIG REQUIRED)
find_package(XercesC REQUIRED)
find_package(EXPAT REQUIRED)
find_package(ZLIB REQUIRED)
find_package(BZip2 REQUIRED)
# Development.Module: the HDDM Python modules compile against Python.h.
find_package(Python3 COMPONENTS Interpreter Development.Module REQUIRED)

find_package(MySQL REQUIRED)
find_package(CCDB REQUIRED)
find_package(RCDB REQUIRED)
find_package(HDDS REQUIRED)
find_package(HDDM REQUIRED)

# --- optional packages ------------------------------------------------------------------
#
# Each optional feature has a HALLD_WITH_<FEATURE> cache variable:
#   AUTO           — use the package when it is found, the way SCons enables a feature
#                    when its environment variable is set;
#   ON             — the package is required, configure fails without it;
#   OFF            — never use it.
# The outcome is HALLD_HAVE_<FEATURE> (ON/OFF), printed in the feature summary at the end
# of the configure and recorded in the installed package configuration.
#
# Each feature gives two interface targets, which stay empty while the feature is off, so
# targets link them without conditionals:
#   halld_<feature>       compile requirements: the HAVE_<FEATURE> definition and the include
#                         directories. Every target gets them, plugins included — SCons strips
#                         a feature's libraries from a plugin's link line but keeps its flags.
#   halld_<feature>_libs  the libraries, linked by halld libraries and programs. Plugins
#                         resolve these symbols from the executable that loads them.
# (feature = evio, et, hdf5, tensorflowlite)

# halld_find_feature(<FEATURE> <PACKAGE> <default> <description> [find_package arguments...])
macro(halld_find_feature feature package default description)
  set(HALLD_WITH_${feature} ${default} CACHE STRING "${description}: AUTO, ON or OFF")
  set_property(CACHE HALLD_WITH_${feature} PROPERTY STRINGS AUTO ON OFF)
  string(TOUPPER "${HALLD_WITH_${feature}}" _halld_with)
  if(_halld_with STREQUAL "ON")
    find_package(${package} ${ARGN} REQUIRED)
  elseif(_halld_with STREQUAL "AUTO")
    find_package(${package} ${ARGN})
  elseif(NOT _halld_with STREQUAL "OFF")
    message(FATAL_ERROR "HALLD_WITH_${feature} is '${HALLD_WITH_${feature}}'; use AUTO, ON or OFF")
  endif()
  if(${package}_FOUND AND NOT _halld_with STREQUAL "OFF")
    set(HALLD_HAVE_${feature} ON)
  else()
    set(HALLD_HAVE_${feature} OFF)
  endif()
  add_feature_info(${feature} HALLD_HAVE_${feature} "${description} (HALLD_WITH_${feature}=${HALLD_WITH_${feature}})")
  string(TOLOWER "${feature}" _halld_feature_lower)
  add_library(halld_${_halld_feature_lower} INTERFACE)
  add_library(halld_${_halld_feature_lower}_libs INTERFACE)
endmacro()

# halld_feature_targets(<feature> <definition> <imported target>...): fill the two targets.
# The compile side reads the include directories of the imported targets through a generator
# expression, which uses their headers without linking them.
function(halld_feature_targets feature definition)
  target_compile_definitions(halld_${feature} INTERFACE ${definition})
  foreach(imported IN LISTS ARGN)
    target_include_directories(halld_${feature} INTERFACE
      $<TARGET_PROPERTY:${imported},INTERFACE_INCLUDE_DIRECTORIES>)
  endforeach()
  target_link_libraries(halld_${feature}_libs INTERFACE ${ARGN})
endfunction()

halld_find_feature(EVIO EVIO AUTO "EVIO library support in DAQ, HDGEOMETRY, evio_writer and hdskims")
if(HALLD_HAVE_EVIO)
  halld_feature_targets(evio HAVE_EVIO EVIO::evio)
endif()

halld_find_feature(ET ET AUTO "Event Transfer (ET) online event source")
if(HALLD_HAVE_ET)
  halld_feature_targets(et HAVE_ET ET::et)
endif()

# HDF5_SUPPORT switches on the HDF5 paths of the generated HDDM I/O, so halld_hddm_headers
# carries halld_hdf5 to every target that includes the generated headers. HDF5 is opt-in
# (default OFF): SCons enables it only when HDF5ROOT is set (here: -DHALLD_WITH_HDF5=ON;
# HDF5ROOT, when set, is the search hint), and many systems carry an HDF5 that nobody
# asked halld_recon to use.
halld_find_feature(HDF5 HDF5 OFF "HDF5 output in the generated HDDM I/O" COMPONENTS C HL)
if(HALLD_HAVE_HDF5)
  # HDF5's own CMake config exports hdf5::hdf5_hl; CMake's FindHDF5 puts the HL library
  # into HDF5::HDF5 and defines no separate target.
  set(_halld_hdf5_targets HDF5::HDF5)
  if(TARGET hdf5::hdf5_hl)
    list(APPEND _halld_hdf5_targets hdf5::hdf5_hl)
  endif()
  halld_feature_targets(hdf5 HDF5_SUPPORT ${_halld_hdf5_targets})
endif()

# SCons links libtflite into plugins too, so its library belongs to the compile side.
halld_find_feature(TENSORFLOWLITE TensorFlowLite AUTO "TensorFlow Lite pi/mu classification in FMWPC")
if(HALLD_HAVE_TENSORFLOWLITE)
  halld_feature_targets(tensorflowlite HAVE_TENSORFLOWLITE TensorFlowLite::tflite)
  target_link_libraries(halld_tensorflowlite INTERFACE TensorFlowLite::tflite)
endif()
