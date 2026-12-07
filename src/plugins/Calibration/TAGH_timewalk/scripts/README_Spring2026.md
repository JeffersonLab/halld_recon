# TAGH TDC timewalk scripts

## Purpose
To determine TDC timewalk corrections for the tagger hodoscope.

## Example
To produce the timewalk histograms for run 140901:

`hd_root -PPLUGINS=TAGH_timewalk hd_rawdata_0140901_*.evio`

To run the ROOT scripts for Spring 2026 (for more information see gluex-doc-7545):

`bash run_Spring2026.sh 140901 hd_root.root`

To publish the timewalks of run 11367 to the ccdb for run 11367:

`bash publish.sh 140901 140901 140901`
