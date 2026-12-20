# The halld_recon target graph and the functions that create its targets.
#
# Dependency sets — interface targets that mirror the SBMS Add* functions, so a library,
# program or plugin links one set instead of repeating the list:
#   halld_root_deps    AddROOT: the ROOT libraries
#   halld_plugin_deps  what a plugin links: AddDANA minus the libraries the SCons plugin()
#                      strips from its link line (OPTIONAL_PLUGIN_LIBS). Plugins still
#                      compile against those headers; the executable that loads a plugin
#                      provides the symbols (halld static libraries, JANA, HDDM, xstream,
#                      EVIO, ET).
#   halld_dana_deps    AddDANA: the full external set of libraries and programs
#   halld_libraries    every halld static library (libraries/CMakeLists.txt)
#
# Creation functions — one per kind of directory in the source tree:
#   halld_add_library(<NAME>)  libraries/<NAME>
#   halld_add_program(<NAME>)  programs/*/<NAME>
#   halld_add_plugin(<NAME>)   plugins/*/<NAME>
# Each compiles every C/C++ source of the directory it is called from, the way the
# SConscripts glob their directories.
#
# Every target and dependency set is called halld_<name> in the tree and exported as
# halld_recon::<name> (library halld_DANA → halld_recon::DANA, file libDANA.a).

# --- common settings --------------------------------------------------------------------

# Warnings the project compiles with (SConstruct: -Wall -Wno-deprecated). They are applied
# PRIVATE to each target, so projects that link halld_recon do not inherit them.
set(HALLD_WARNING_FLAGS -Wall -Wno-deprecated)

# Install locations outside GNUInstallDirs, named once for packagers. The defaults are the
# SCons layout: JANA_PLUGIN_PATH and PYTHONPATH in the GlueX environment scripts point there.
set(HALLD_INSTALL_PLUGINDIR "plugins" CACHE STRING "Plugin install directory, relative to the prefix")
set(HALLD_INSTALL_PYTHONDIR "python3" CACHE STRING "Python module install directory, relative to the prefix")

# Cross-library includes are written "NAME/Header.h" and the shared headers in
# libraries/include are included by bare name, so both directories go on every target's
# include path (SConstruct puts #libraries and #libraries/include on CPPPATH).
add_library(halld_compile_settings INTERFACE)
target_compile_features(halld_compile_settings INTERFACE cxx_std_20)
target_include_directories(halld_compile_settings INTERFACE
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/libraries>
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/libraries/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# --- dependency sets --------------------------------------------------------------------

# AddROOT links what `root-config --glibs` reports, plus Geom, and TMVA when ROOT has it.
add_library(halld_root_deps INTERFACE)
target_link_libraries(halld_root_deps INTERFACE
  halld_compile_settings
  ROOT::Core ROOT::Gui ROOT::Imt ROOT::RIO ROOT::Net ROOT::Hist ROOT::Graf ROOT::Graf3d
  ROOT::Gpad ROOT::ROOTVecOps ROOT::Tree ROOT::TreePlayer ROOT::Rint ROOT::Postscript
  ROOT::Matrix ROOT::Physics ROOT::MathCore ROOT::Thread ROOT::ROOTNTuple
  ROOT::ROOTNTupleUtil ROOT::MultiProc ROOT::ROOTDataFrame ROOT::Geom)
if(TARGET ROOT::TMVA)
  target_compile_definitions(halld_root_deps INTERFACE HAVE_TMVA=1)
  target_link_libraries(halld_root_deps INTERFACE ROOT::TMVA)
endif()

# Headers of a library without linking it: the plugin set needs JANA's and xstream's
# headers, while the executable provides their symbols. The generator expression keeps a
# reference to the imported target, so the exported set stays relocatable.
add_library(halld_jana_headers INTERFACE)
target_include_directories(halld_jana_headers INTERFACE
  $<TARGET_PROPERTY:JANA::jana2_shared_lib,INTERFACE_INCLUDE_DIRECTORIES>)
add_library(halld_xstream_headers INTERFACE)
target_include_directories(halld_xstream_headers INTERFACE
  $<TARGET_PROPERTY:HDDM::xstream,INTERFACE_INCLUDE_DIRECTORIES>)

# halld_hddm_headers (libraries/HDDM) carries the generated HDDM headers.
add_library(halld_plugin_deps INTERFACE)
target_compile_definitions(halld_plugin_deps INTERFACE HAVE_CCDB HAVE_RCDB)
target_link_libraries(halld_plugin_deps INTERFACE
  halld_root_deps
  halld_hddm_headers
  halld_jana_headers
  halld_xstream_headers
  halld_evio
  halld_et
  halld_hdf5
  halld_tensorflowlite
  CCDB::ccdb
  RCDB::rcdb
  HDDS::hdds
  XercesC::XercesC
  MySQL::MySQL
  SQLiteCpp)

# AddDANA also links JANA, expat (TTAB needs it), xstream and the optional features' libraries.
add_library(halld_dana_deps INTERFACE)
target_link_libraries(halld_dana_deps INTERFACE
  halld_plugin_deps
  halld_evio_libs
  halld_et_libs
  halld_hdf5_libs
  JANA::jana2_shared_lib
  EXPAT::EXPAT
  HDDM::xstream)

# --- helpers ----------------------------------------------------------------------------

# Install an interface or library target into the export set under its exported name,
# the target name without the halld_ prefix, and give it the same halld_recon:: name in
# the build tree, so in-tree and installed consumers spell it alike.
function(halld_export target)
  string(REGEX REPLACE "^halld_" "" export_name "${target}")
  set_target_properties(${target} PROPERTIES EXPORT_NAME ${export_name})
  add_library(halld_recon::${export_name} ALIAS ${target})
  install(TARGETS ${target} EXPORT halld_reconTargets ${ARGN})
endfunction()

foreach(_set IN ITEMS halld_compile_settings halld_root_deps halld_jana_headers
                      halld_xstream_headers halld_plugin_deps halld_dana_deps
                      halld_evio halld_et halld_hdf5 halld_tensorflowlite
                      halld_evio_libs halld_et_libs halld_hdf5_libs halld_tensorflowlite_libs)
  halld_export(${_set})
endforeach()

# Fail on unknown keywords: a misspelt option would otherwise be dropped without a word.
macro(_halld_parse_arguments function_name options multi_value_keywords)
  cmake_parse_arguments(ARG "${options}" "" "${multi_value_keywords}" ${ARGN})
  if(ARG_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "${function_name}(${NAME}): unknown arguments: ${ARG_UNPARSED_ARGUMENTS}")
  endif()
endmacro()

# The C and C++ sources of the current directory. CONFIGURE_DEPENDS re-runs the configure
# when a file is added or removed, so the list follows the tree the way the SConscript globs
# do. (SCons also globs *.F; the tree has no Fortran sources.) Trap: on case-insensitive file
# systems (macOS) "*.c" also matches the *.C ROOT macros, which are not sources.
function(_halld_directory_sources out_var)
  file(GLOB sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
  list(FILTER sources EXCLUDE REGEX "\\.C$")
  set(${out_var} ${sources} PARENT_SCOPE)
endfunction()

function(_halld_directory_headers out_var)
  file(GLOB headers CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hh"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp")
  set(${out_var} ${headers} PARENT_SCOPE)
endfunction()

# Settings every halld target shares. Every target sees the generated HDDM headers, as
# every SCons target sees them in the install include directory; linking
# halld_hddm_headers also orders the HDDM code generation before the compile. Libraries
# link it PUBLIC: their headers include the generated ones.
function(_halld_common_setup target hddm_scope)
  target_compile_options(${target} PRIVATE ${HALLD_WARNING_FLAGS})
  target_link_libraries(${target} ${hddm_scope} halld_hddm_headers)
endfunction()

# halld_root_dictionary(<target> <install destination> <header>...)
#
# Give <target> a ROOT dictionary for the classes that the given headers (those of the
# current directory) declare with ClassDef, the way the SCons AddROOT does; do nothing when no
# header has one. rootcling gets an explicit LinkDef: ROOT 6.40 does not derive one
# from the headers.
#
# The class scan runs at configure time; in a directory with a dictionary the configure
# re-runs when any of its headers changes. Trap: adding the first ClassDef to a directory
# that had none needs a manual re-run of cmake.
function(halld_root_dictionary target destination)
  set(headers ${ARGN})
  set(classes "")
  set(class_headers "")
  foreach(header IN LISTS headers)
    file(STRINGS "${header}" class_def_lines REGEX "ClassDef[ \t]*\\(")
    foreach(line IN LISTS class_def_lines)
      # The macro call only: a plain substring test also matches names such as DClassDef.
      if(line MATCHES "(^|[^A-Za-z0-9_])ClassDef[ \t]*\\([ \t]*([A-Za-z_][A-Za-z0-9_]*)")
        list(APPEND classes "${CMAKE_MATCH_2}")
        list(APPEND class_headers "${header}")
      endif()
    endforeach()
  endforeach()
  if(NOT classes)
    return()
  endif()
  list(REMOVE_DUPLICATES classes)
  list(REMOVE_DUPLICATES class_headers)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${headers})

  set(linkdef "${CMAKE_CURRENT_BINARY_DIR}/${target}_LinkDef.h")
  # Trap: a ";" inside a CMake list operation splits the element, so the pragma lines are
  # built as one string.
  set(link_lines "")
  foreach(class IN LISTS classes)
    string(APPEND link_lines "#pragma link C++ class ${class}+;\n")
  endforeach()
  file(CONFIGURE OUTPUT "${linkdef}" CONTENT [[
#ifdef __CLING__
#pragma link off all globals;
#pragma link off all classes;
#pragma link off all functions;
@link_lines@#endif
]] @ONLY)

  # rootcling parses only the headers that declare the classes, with the include paths and
  # definitions the compiler sees. Trap: other headers of the directory can pull in include
  # chains cling cannot parse (DANA/cint.h declares pthread types as classes).
  set(dictionary "${CMAKE_CURRENT_BINARY_DIR}/${target}_Dict.cc")
  set(pcm "${CMAKE_CURRENT_BINARY_DIR}/${target}_Dict_rdict.pcm")
  set(include_dirs "$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>>")
  set(definitions "$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>>")
  add_custom_command(
    OUTPUT "${dictionary}" "${pcm}"
    COMMAND ROOT::rootcling -f "${dictionary}"
      "$<$<BOOL:${include_dirs}>:-I$<JOIN:${include_dirs},;-I>>"
      "$<$<BOOL:${definitions}>:-D$<JOIN:${definitions},;-D>>"
      ${class_headers} "${linkdef}"
    DEPENDS ${class_headers} "${linkdef}"
    COMMENT "ROOT dictionary for ${target}: ${classes}"
    COMMAND_EXPAND_LISTS
    VERBATIM)
  target_sources(${target} PRIVATE "${dictionary}")

  # ROOT loads the dictionary's pcm file from the directory of the binary that registers
  # the dictionary, so it goes next to the target in the build tree and in the install.
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${pcm}" "$<TARGET_FILE_DIR:${target}>"
    VERBATIM)
  install(FILES "${pcm}" DESTINATION "${destination}")
endfunction()

# --- creation functions -----------------------------------------------------------------

# The creation functions share two link keywords: LINKS adds targets to the default
# dependency set (as env.Append(LIBS=...) adds to an SCons environment), and
# NO_DEFAULT_LINKS drops the default set, leaving only what LINKS names.
macro(_halld_resolve_links)
  if(NOT ARG_NO_DEFAULT_LINKS)
    list(PREPEND ARG_LINKS ${ARGN})
  endif()
endmacro()

# halld_add_library(<NAME> [SOURCES <file>...] [LINKS <target>...] [NO_DEFAULT_LINKS])
#
# Static library libNAME.a from the sources of the current directory; its headers install
# under include/<NAME>/. SOURCES adds generated sources. The default dependency set is
# halld_dana_deps.
function(halld_add_library NAME)
  _halld_parse_arguments(halld_add_library "NO_DEFAULT_LINKS" "SOURCES;LINKS" ${ARGN})
  _halld_resolve_links(halld_dana_deps)

  _halld_directory_sources(sources)
  set(target halld_${NAME})
  add_library(${target} STATIC ${sources} ${ARG_SOURCES})
  set_target_properties(${target} PROPERTIES OUTPUT_NAME ${NAME})
  _halld_common_setup(${target} PUBLIC)
  target_link_libraries(${target} PUBLIC ${ARG_LINKS})

  _halld_directory_headers(headers)
  install(FILES ${headers} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${NAME})
  halld_export(${target} ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endfunction()

# halld_add_program(<NAME> [SOURCES <file>...] [LINKS <target>...] [NO_DEFAULT_LINKS])
#
# Executable from the sources of the current directory, linked by default with every halld
# library and the full dependency set. ENABLE_EXPORTS exports the
# executable's symbols (-rdynamic): plugins loaded at run time resolve the halld, JANA
# and HDDM symbols from it.
function(halld_add_program NAME)
  _halld_parse_arguments(halld_add_program "NO_DEFAULT_LINKS" "SOURCES;LINKS" ${ARGN})
  _halld_resolve_links(halld_libraries halld_dana_deps)

  _halld_directory_sources(sources)
  add_executable(${NAME} ${sources} ${ARG_SOURCES})
  set_target_properties(${NAME} PROPERTIES ENABLE_EXPORTS ON)
  _halld_common_setup(${NAME} PRIVATE)
  target_link_libraries(${NAME} PRIVATE ${ARG_LINKS})
  # SCons puts the program's directory on the include path; hdskims includes its own
  # header with angle brackets.
  target_include_directories(${NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  _halld_directory_headers(headers)
  halld_root_dictionary(${NAME} ${CMAKE_INSTALL_BINDIR} ${headers})

  install(TARGETS ${NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endfunction()

# halld_add_plugin(<NAME> [ROOTSPY] [SOURCES <file>...] [LINKS <target>...] [NO_DEFAULT_LINKS])
#
# JANA plugin NAME.so (no lib prefix) from the sources of the current directory. All
# plugins are built into one directory, <build>/plugins, so one JANA_PLUGIN_PATH entry
# finds them in the build tree as in the install. The default dependency set is
# halld_plugin_deps.
#
# ROOTSPY embeds every *.C macro of the directory in the plugin and registers it with
# RootSpy when RootSpy is loaded (the SCons AddROOTSpyMacros).
function(halld_add_plugin NAME)
  _halld_parse_arguments(halld_add_plugin "ROOTSPY;NO_DEFAULT_LINKS" "SOURCES;LINKS" ${ARGN})
  _halld_resolve_links(halld_plugin_deps)

  _halld_directory_sources(sources)
  if(ARG_ROOTSPY)
    file(GLOB macros CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.C")
    foreach(macro IN LISTS macros)
      cmake_path(GET macro STEM LAST_ONLY stem)
      set(generated "${CMAKE_CURRENT_BINARY_DIR}/${stem}_rootspy_macro.cc")
      add_custom_command(
        OUTPUT "${generated}"
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/cmake/rootspy_macro_codegen.py"
          "${macro}" "${generated}"
        DEPENDS "${macro}" "${PROJECT_SOURCE_DIR}/cmake/rootspy_macro_codegen.py"
        COMMENT "RootSpy macro ${stem}.C"
        VERBATIM)
      list(APPEND sources "${generated}")
    endforeach()
  endif()

  add_library(${NAME} MODULE ${sources} ${ARG_SOURCES})
  set_target_properties(${NAME} PROPERTIES
    PREFIX ""
    SUFFIX ".so"
    LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/plugins")
  _halld_common_setup(${NAME} PRIVATE)
  target_link_libraries(${NAME} PRIVATE ${ARG_LINKS})
  if(ARG_ROOTSPY)
    target_link_libraries(${NAME} PRIVATE ${CMAKE_DL_LIBS})  # the macros register through dlsym
  endif()
  # On macOS a module may not leave symbols undefined unless told so; the executable that
  # loads the plugin provides them, as on Linux.
  if(APPLE)
    target_link_options(${NAME} PRIVATE "LINKER:-undefined,dynamic_lookup")
  endif()
  target_include_directories(${NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  _halld_directory_headers(headers)
  halld_root_dictionary(${NAME} ${HALLD_INSTALL_PLUGINDIR} ${headers})

  if(headers)
    install(FILES ${headers} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${NAME})
  endif()
  install(TARGETS ${NAME} LIBRARY DESTINATION ${HALLD_INSTALL_PLUGINDIR})
endfunction()
