# The halld static libraries, in the order of libraries/SConscript. HDDM comes first: it
# defines halld_hddm_headers, which every other target links.

add_subdirectory(HDDM)

add_subdirectory(include)

add_subdirectory(BCAL)
add_subdirectory(FCAL)
add_subdirectory(ECAL)
add_subdirectory(DANA)
add_subdirectory(TAGGER)
add_subdirectory(HDGEOMETRY)
add_subdirectory(TRACKING)
add_subdirectory(CCAL)
add_subdirectory(START_COUNTER)
add_subdirectory(RF)
add_subdirectory(TRIGGER)
add_subdirectory(CDC)
add_subdirectory(FDC)
add_subdirectory(PID)
add_subdirectory(KINFITTER)
add_subdirectory(ANALYSIS)
add_subdirectory(CERE)
add_subdirectory(DIRC)
add_subdirectory(TOF)
add_subdirectory(PAIR_SPECTROMETER)
add_subdirectory(TPOL)
add_subdirectory(FMWPC)
add_subdirectory(TAC)
add_subdirectory(TRD)
add_subdirectory(DAQ)
add_subdirectory(TTAB)
add_subdirectory(EVENTSTORE)

# Programs link every halld library (AddDANA puts DANA_LIBS on each link line). The static
# libraries reference each other in cycles, so they form one link group that the linker
# rescans until no new symbol resolves; the SCons link line repeats DANA and ECAL instead.
set(halld_library_names
  DANA ANALYSIS KINFITTER PID TAGGER TRACKING START_COUNTER CERE DIRC CDC TRIGGER
  PAIR_SPECTROMETER RF TRD FDC TOF BCAL FCAL ECAL CCAL TPOL HDGEOMETRY TTAB FMWPC TAC DAQ
  EVENTSTORE HDDM)
list(TRANSFORM halld_library_names PREPEND "halld_recon::" OUTPUT_VARIABLE halld_library_targets)
add_library(halld_libraries INTERFACE)
if(CMAKE_LINK_GROUP_USING_RESCAN_SUPPORTED OR CMAKE_CXX_LINK_GROUP_USING_RESCAN_SUPPORTED)
  list(JOIN halld_library_targets "," halld_group_members)
  target_link_libraries(halld_libraries INTERFACE "$<LINK_GROUP:RESCAN,${halld_group_members}>")
else()
  # Linkers without the rescan group (the Apple linker) resolve archive cycles on their own.
  target_link_libraries(halld_libraries INTERFACE ${halld_library_targets})
endif()
halld_export(halld_libraries)
