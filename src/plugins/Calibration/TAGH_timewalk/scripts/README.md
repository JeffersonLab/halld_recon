# TAGH TDC timewalk scripts

## Purpose
To determine TDC timewalk corrections for the tagger hodoscope.

## Example
To produce the timewalk histograms for run 11367:

`hd_root -PPLUGINS=TAGH_timewalk hd_rawdata_011367_*.evio`

The reference is the TOF RF signal, which the reconstruction also uses. Without a
TOF RF signal in the data the histograms stay empty; choose another one with
`-PTAGH_timewalk:RF_TAG=TAGH`. The histogram `Offsets/TAGHRF_TOFRF` (TAGH RF - TOF RF) should
peak at zero. If it does not, the TAGH value in /PHOTON_BEAM/RF/time_offset is wrong.

To run the ROOT scripts:

`bash run.sh 11367 hd_root.root`

To publish the timewalks of run 11367 to the ccdb for run 11367:

`bash publish.sh 11367 11367 11367`
