halld_add_plugin(evio_writer)
# The SConscript puts the parent directory on the include path.
target_include_directories(evio_writer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
