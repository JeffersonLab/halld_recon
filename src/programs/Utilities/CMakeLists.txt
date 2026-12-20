# Order follows Utilities/SConscript's default subdirs. The script-only
# dirs (analysis, hddm_cull_events, mkplugin, mkfactory_plugin,
# mergeTrees) carry no build target; their files install at the bottom.
# The installs mirror the sbms.script()/Glob installs of the
# SConscripts; the reference install keeps the source modes, so the
# executables go through install(PROGRAMS) and mergeTrees.C through
# install(FILES).

add_subdirectory(root_merge)
add_subdirectory(root2email)
add_subdirectory(hddm_merge_files)
add_subdirectory(hdevio_scan)
add_subdirectory(hdbeam_current)
add_subdirectory(hdevio_sample)
add_subdirectory(hdskims)
add_subdirectory(hddm2root)

install(PROGRAMS
  analysis/MakeAnalysisAction.pl
  analysis/MakeEventWriterROOT.pl
  analysis/MakeReactionPlugin.pl
  hddm_cull_events/hddm_cull_events
  hdskims/hdmk_skims.py
  mkplugin/mkplugin
  mkfactory_plugin/mkfactory_plugin
  DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES mergeTrees/mergeTrees.C
  DESTINATION ${CMAKE_INSTALL_BINDIR})
