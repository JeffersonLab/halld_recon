# The Analysis plugins SCons builds by default, in the order of Analysis/SConscript.
# The directories that SConscript appends to subdirs after its SConscript() call are
# not built by SCons either.

add_subdirectory(ReactionFilter)
add_subdirectory(b1pi_hists)
add_subdirectory(ReactionEfficiency)
add_subdirectory(DAQTree)
add_subdirectory(DAQTreeBCAL)
add_subdirectory(monitoring_hists)
add_subdirectory(trackeff_hists)
add_subdirectory(p2pi_hists)
add_subdirectory(p3pi_hists)
add_subdirectory(ppi0gamma_hists)
add_subdirectory(fcal_charged)
add_subdirectory(TPOL_tree)
add_subdirectory(mcthrown_tree)
add_subdirectory(imaging)
add_subdirectory(dirc_hists)
add_subdirectory(TRD_hists)
add_subdirectory(compton)
