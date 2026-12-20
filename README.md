# halld_recon
Primary reconstruction and analysis software for the GlueX experiment at Jefferson Lab's Hall D.

See the [Offline Software Wiki Page](https://halldweb.jlab.org/wiki/index.php/GlueX_Offline_Software#Software_Packages) for more information.

[![Ask DeepWiki](https://img.shields.io/badge/Ask-DeepWiki-6E56CF)](https://deepwiki.com/JeffersonLab/halld_recon)

## Building with CMake

SCons (`src/SConstruct`) is the standard build. A CMake build in `src/` builds and installs the same
libraries, programs, plugins and Python modules, in the same layout. It needs CMake 3.24 or newer and
the usual GlueX environment (ROOT, JANA2, CCDB, RCDB 2.4 or newer, HDDS, HDDM, Xerces-C, SQLiteCpp).
Packages are found through `CMAKE_PREFIX_PATH` or the environment variables SCons reads (`ROOTSYS`,
`JANA_HOME`, `CCDB_HOME`, `RCDB_HOME`, `HDDS_HOME`, `HDDM_DIR`, `EVIOROOT`, ...).

```bash
cd src
cmake --preset release          # cmake --list-presets shows the presets
cmake --build --preset release -j 8
cmake --install build/release   # installs to ../$BMS_OSNAME, as SCons does
```

Ninja, where installed, builds faster than Make: add `-G Ninja` to the first command.

Optional dependencies are switched with `HALLD_WITH_EVIO`, `HALLD_WITH_ET`, `HALLD_WITH_TENSORFLOWLITE`
(default `AUTO`: used when found) and `HALLD_WITH_HDF5` (default `OFF`); each takes `AUTO`, `ON` or
`OFF`, for example `cmake --preset release -DHALLD_WITH_EVIO=ON`. The configure ends with a summary of
the features in use.

An external plugin can build against an installed halld_recon with `find_package(halld_recon)` and link
`halld_recon::plugin_deps`; `lib/cmake/halld_recon/halld_reconConfig.cmake` lists the targets.
