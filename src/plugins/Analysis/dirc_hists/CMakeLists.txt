# dirc_hists/SConscript empties OPTIONAL_PLUGIN_LIBS, so this plugin links the halld
# libraries itself instead of resolving them from the executable.
halld_add_plugin(dirc_hists LINKS halld_libraries halld_dana_deps)
