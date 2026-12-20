halld_add_plugin(npp_skim)

# Includes its sibling header as evio_writer/DEventWriterEVIO.h; the
# SCons build resolves that through the install include directory, so
# point at the source sibling instead — same header, no install-order
# dependency.
target_include_directories(npp_skim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
