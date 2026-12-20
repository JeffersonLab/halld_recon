# The HDDM library: the hand-written DEventSource/DEventWriter classes plus the
# (de)serializers the HDDM tools generate from the XML schemas of this directory.
#
# Each schema has a class tag that names its generated files:
#   event.xml → hddm_s     mc.xml → hddm_mc_s     rest.xml → hddm_r
# hddm-c writes <tag>.h/.c, hddm-cpp writes <tag>.hpp/<tag>++.cpp, and hddm-py writes a
# setup script that builds the Python module <tag>.

set(hddm_schemas event.xml mc.xml rest.xml)
set(hddm_tags hddm_s hddm_mc_s hddm_r)

# The Python module file name carries the interpreter's ABI suffix (.cpython-312-x86_64-linux-gnu.so).
execute_process(
  COMMAND ${Python3_EXECUTABLE} -c "import sysconfig; print(sysconfig.get_config_var('EXT_SUFFIX'))"
  OUTPUT_VARIABLE python_ext_suffix
  OUTPUT_STRIP_TRAILING_WHITESPACE)

set(generated_sources "")
set(generated_headers "")
set(python_modules "")

foreach(schema tag IN ZIP_LISTS hddm_schemas hddm_tags)
  set(xml "${CMAKE_CURRENT_SOURCE_DIR}/${schema}")
  set(out "${CMAKE_CURRENT_BINARY_DIR}/${tag}")

  add_custom_command(
    OUTPUT "${out}.h" "${out}.c"
    COMMAND HDDM::hddm-c -o "${out}" "${xml}"
    DEPENDS "${xml}"
    COMMENT "hddm-c ${schema}"
    VERBATIM)

  add_custom_command(
    OUTPUT "${out}.hpp" "${out}++.cpp"
    COMMAND HDDM::hddm-cpp -o "${out}" "${xml}"
    DEPENDS "${xml}"
    COMMENT "hddm-cpp ${schema}"
    VERBATIM)

  # hddm-py writes into the working directory and strips a leading "py" from the -o name:
  # "-o py<tag>" gives setup_<tag>.py and py<tag>.cpy.
  add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/setup_${tag}.py" "${CMAKE_CURRENT_BINARY_DIR}/py${tag}.cpy"
    COMMAND HDDM::hddm-py -o "py${tag}" "${xml}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS "${xml}"
    COMMENT "hddm-py ${schema}"
    VERBATIM)

  # The setup script compiles the module and copies it into the working directory; it
  # finds the HDDM headers and xstream through the HDDM_DIR environment variable.
  set(module "${CMAKE_CURRENT_BINARY_DIR}/${tag}${python_ext_suffix}")
  add_custom_command(
    OUTPUT "${module}"
    COMMAND ${CMAKE_COMMAND} -E env "HDDM_DIR=${HDDM_PREFIX}"
      ${Python3_EXECUTABLE} setup_${tag}.py build -b build_${tag}
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/setup_${tag}.py" "${CMAKE_CURRENT_BINARY_DIR}/py${tag}.cpy"
            "${out}.hpp" "${out}++.cpp"
    COMMENT "Python module ${tag}"
    VERBATIM)

  list(APPEND generated_sources "${out}.c" "${out}++.cpp")
  list(APPEND generated_headers "${out}.h" "${out}.hpp")
  list(APPEND python_modules "${module}")
endforeach()

# Every halld target compiles against the generated headers. Sources include them by bare
# name (hddm_s.hpp) and as <HDDM/hddm_s.hpp>, so both this directory and its parent go on
# the include path. The dependency on hddm_codegen carries over to every target that links
# halld_hddm_headers: none starts compiling before the headers exist. HDF5_SUPPORT changes
# the generated classes, so it travels with the headers (halld_hdf5).
add_library(halld_hddm_headers INTERFACE)
target_include_directories(halld_hddm_headers INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/..>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/HDDM>)
target_link_libraries(halld_hddm_headers INTERFACE halld_hdf5)
add_custom_target(hddm_codegen DEPENDS ${generated_headers})
add_dependencies(halld_hddm_headers hddm_codegen)
halld_export(halld_hddm_headers)

halld_add_library(HDDM SOURCES ${generated_sources})
install(FILES ${generated_headers} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HDDM)

# Trap: with Makefile generators, two targets that depend on the outputs of the same custom
# command can run it twice at once; ordering the module build after hddm_codegen prevents that.
add_custom_target(hddm_python_modules ALL DEPENDS ${python_modules})
add_dependencies(hddm_python_modules hddm_codegen)
install(FILES ${python_modules} DESTINATION ${HALLD_INSTALL_PYTHONDIR})
