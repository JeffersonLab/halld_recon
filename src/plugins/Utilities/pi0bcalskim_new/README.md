# pi0bcalskim_new

A new BCAL π⁰ skim for the BCAL energy calibration, described in GlueX-doc-7531. It is meant to
replace `pi0bcalskim` (in the directory next to this one).

The skim keeps events with a BCAL photon pair in the π⁰ mass window, with the softer photon down to
50 MeV. Below `EFULL` an energy- and layer-dependent prescale flattens the π⁰ yield in energy, and a
separate rule keeps photons that deposit energy in layer 4. All energies are the calibrated
`DNeutralShower::dEnergy`. The prescale uses a hash of (run, event), so the same events are kept
whatever thread or job processes them. The full selection is in the comment at the top of
`JEventProcessor_pi0bcalskim_new.cc`.

## Running

```
hd_root -Pplugins=evio_writer,pi0bcalskim_new -PPI0BCALSKIM_NEW:PARAM_SET=nominal hd_rawdata_RRRRRR_FFF.evio
```

- `evio_writer` must come **before** `pi0bcalskim_new` in the plugin list, as for the other EVIO skims.
- Output: `<input>.pi0bcalskim_new.evio`. For each kept event it holds only the hits of the selected
  showers, the RF bunch and the vertex, as `pi0bcalskim` does. It also holds the BOR event and the first
  5 EPICS events.
- At the end the plugin prints how many events it kept.
- Events with any L1 front-panel trigger bit are skipped (`PI0BCALSKIM_NEW:REJECT_FP=1`, the default),
  as `BCAL_gainmatrix` does. These are LED pulser and random triggers. A BCAL LED event (bits 0x100
  upstream, 0x200 downstream) reconstructs as about 20 showers of up to ~100 GeV at the ends of the BCAL,
  and is useless for the calibration. Set `REJECT_FP=0` to keep them.

## Parameter sets

`PI0BCALSKIM_NEW:PARAM_SET` selects one of two sets (GlueX-doc-7531, Table 1):

| set | use | EFULL | NPHOT_MAX | built-in table made from |
|---|---|---|---|---|
| `nominal` (default) | standard beam energy | 0.6 GeV | 4 | run 132404 (RunPeriod-2025-01) |
| `LE` | low beam energy | 0.4 GeV | 6 | run 140529 |

Every other parameter (`PI0BCALSKIM_NEW:*`) can be set on its own and overrides the set's default.
They are listed with their descriptions in `Init()` and in `JEventProcessor_pi0bcalskim_new.h`.

## Keep-probability tables

The tables of both sets are compiled into the plugin (`pi0bcalskim_new_tables.h`), so it needs no
external file at run time. The Init line of the log says which table is used:

```
pi0bcalskim_new: PARAM_SET=nominal EFULL=0.6 NPHOT_MAX=4 table built-in nominal (111 rows)
```

To try a different table without rebuilding, pass a text file:
`-PPI0BCALSKIM_NEW:TABLE=/path/to/table.txt`. Its format is `#` comment lines and rows of
`E p_L1 p_L2 p_L3 p_all p_L4` with E in GeV, ascending. If the file cannot be read, the plugin stops
in Init before it reads any event.

`pi0bcalskim_new_tables.h` is generated from such text files; do not edit it by hand.

## Test options

- `PI0BCALSKIM_NEW:DECISION_FILE=<file>` writes `run event keep keep_main keep_l4` for every
  physics event.
- `PI0BCALSKIM_NEW:WRITE_EVIO=0` turns off the EVIO output.
