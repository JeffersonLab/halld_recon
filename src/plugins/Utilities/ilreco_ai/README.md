# ilreco_ai

Two shower reconstructions for the forward calorimeters (ECAL crystals and FCAL lead glass) beside the default one,
and a per-block energy correction of the calorimeter hits. The header comments of `ilreco_ai.cc`,
`IlrecoFactories.h`, `AiFactory.h` and `BlockCorr.h` list every parameter.

## Per-block energy correction of the hits (BLOCKCORR)

The plugin provides `DECALHit:BLOCKCORR` and `DFCALHit:BLOCKCORR`: the standard hits with each hit's energy divided
by its block's energy scale. Selected with the default tags, every consumer of hits reads the corrected ones: the
default clustering and showers, ILRECO, the networks, `DNeutralShower` and the trigger emulation.

Enable:

```
hd_root -PPLUGINS=ilreco_ai -PDEFTAG:DECALHit=BLOCKCORR -PDEFTAG:DFCALHit=BLOCKCORR ...
```

Without the two `DEFTAG` options nothing changes. One detector alone is corrected by giving only its option.

Table `/ECAL/blockcorr` (calibration database, run-ranged like any constant), one row per block, columns:

| column | meaning |
|---|---|
| detector | 1 = ECAL crystals (40 x 40), 2 = FCAL glass (59 x 59), 0 = empty padding row |
| row, col | the block |
| s_lo, E_lo | the block's scale s = E_measured / E_true for photons of energy E_lo (GeV) |
| s_hi, E_hi | the same at E_hi; s is linear in log E between the two points and constant outside; E_hi <= E_lo means the constant s_lo |

A block absent from the table has scale 1 and its hits are copied unchanged. The table type has a fixed 5081 rows (every
grid position of both detectors); a shorter table is padded with rows `0 0 0 1 1 1 1`.

Energy used for s(E): a hit does not know the energy of the shower it will end in, so every hit of a block is divided
by the same factor s(E_REF), with `-PBLOCKCORR:E_REF` (GeV, default 2.0) the same photon energy for the whole job.
The energy-dependent part of the scale is applied at shower level by the analysis.

Load a table (a text file with the columns above, one line per block, padded to 5081 lines):

```
ccdb mktbl /ECAL/blockcorr -r 5081 detector=int row=int col=int s_lo=double E_lo=double s_hi=double E_hi=double "#per-block energy scale"
ccdb add /ECAL/blockcorr -r <first run>-<last run> table.txt
```

`mktbl` is needed once per database. A job sees an entry only if it was added before the job's calibration time
(`JANA_CALIB_CONTEXT calibtime=...`); a test copy of the database may date the entry back for that.

For tests, skip the database and give the table file: `-PBLOCKCORR:FILE=<table.txt>` (the same columns, `#` comments).

A job that selects BLOCKCORR with neither a table for its run nor a file stops with an error naming the table.
