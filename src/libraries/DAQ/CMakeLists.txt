# DAQ links a smaller set than the other libraries (libraries/DAQ/SConscript): ROOT, JANA
# and the optional EVIO and ET, without CCDB, RCDB or the external HDDM pieces.
halld_add_library(DAQ NO_DEFAULT_LINKS
  LINKS halld_root_deps halld_evio halld_evio_libs halld_et halld_et_libs JANA::jana2_shared_lib)
