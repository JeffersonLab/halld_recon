# Standalone CMake build of the ilreco_ai plugin against an installed halld_recon, with the compiler settings of
# halld_recon's SCons plugin build (C++20, the same definitions and include paths):
#
#   cmake -S src/plugins/Utilities/ilreco_ai -B build-ilreco_ai -DCMAKE_INSTALL_PREFIX=$HALLD_MY/$BMS_OSNAME
#   cmake --build build-ilreco_ai -j 4 && cmake --install build-ilreco_ai     # -> plugins/ilreco_ai.so
#
# It reads the usual GlueX environment: HALLD_RECON_HOME, BMS_OSNAME, ROOTSYS, JANA_HOME, CCDB_HOME, RCDB_HOME,
# SQLITECPP_HOME, SQLITE_HOME, HDDS_HOME, XERCESCROOT. Like every plugin, it leaves halld_recon's symbols to hd_root.
# Inside halld_recon's own CMake tree this file is not read: src/plugins/Utilities/CMakeLists.txt builds the plugin.
cmake_minimum_required(VERSION 3.15)
project(ilreco_ai LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

foreach(var HALLD_RECON_HOME BMS_OSNAME ROOTSYS JANA_HOME CCDB_HOME)
    if(NOT DEFINED ENV{${var}})
        message(FATAL_ERROR "ilreco_ai: the environment variable ${var} is not set (source the GlueX environment first)")
    endif()
endforeach()
set(HALLD_RECON $ENV{HALLD_RECON_HOME})
set(OSNAME $ENV{BMS_OSNAME})

set(ROOT_DIR $ENV{ROOTSYS}/cmake)
find_package(ROOT REQUIRED COMPONENTS Core RIO Tree Hist Physics MathCore Matrix)
find_package(Threads REQUIRED)

file(GLOB ILRECO_AI_CXX ${CMAKE_CURRENT_SOURCE_DIR}/*.cc)
add_library(ilreco_ai SHARED ${ILRECO_AI_CXX}
            ${CMAKE_CURRENT_SOURCE_DIR}/ilreco_pwo.c ${CMAKE_CURRENT_SOURCE_DIR}/ilreco_lg.c)
set_target_properties(ilreco_ai PROPERTIES PREFIX "")

target_compile_definitions(ilreco_ai PRIVATE HAVE_CCDB HAVE_RCDB RCDB_MYSQL=1 RCDB_SQLITE=1 HAVE_TMVA=1)
target_compile_options(ilreco_ai PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -fsized-deallocation>)
target_include_directories(ilreco_ai PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${HALLD_RECON}/${OSNAME}/include
    ${HALLD_RECON}/src
    ${HALLD_RECON}/src/libraries
    ${HALLD_RECON}/src/libraries/include
    ${HALLD_RECON}/src/external/xstream/include
    $ENV{JANA_HOME}/include
    $ENV{CCDB_HOME}/include
    $ENV{RCDB_HOME}/cpp/include
    $ENV{SQLITECPP_HOME}/include
    $ENV{SQLITE_HOME}/include
    $ENV{HDDS_HOME}/${OSNAME}/src
    $ENV{XERCESCROOT}/include
    /usr/include/mysql
    /usr/include/tirpc)
target_link_libraries(ilreco_ai PRIVATE ROOT::Core ROOT::RIO ROOT::Tree ROOT::Hist ROOT::Physics ROOT::MathCore ROOT::Matrix
                      Threads::Threads)

install(TARGETS ilreco_ai LIBRARY DESTINATION plugins)
