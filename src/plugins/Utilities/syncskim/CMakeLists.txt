halld_add_plugin(syncskim)
# The SConscript puts the parent directory on the include path.
target_include_directories(syncskim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
