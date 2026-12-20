halld_add_plugin(exclusivepi0skim)

# Includes its sibling header as evio_writer/DEventWriterEVIO.h; the
# SCons build resolves that through the install include directory, so
# point at the source sibling instead — same header, no install-order
# dependency.
target_include_directories(exclusivepi0skim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
