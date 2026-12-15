# BCAL_Pi0Gain

Fills BCAL two-shower invariant-mass histograms for the per-channel BCAL gain
calibration from π⁰ → γγ. The per-channel π⁰ peak is fitted afterwards by
ROOT macros, and the fitted gains are iterated.

This is the standalone plugin `gainmatrixGluex` (T. Beattie), which grew out of
`BCAL_gainmatrix` (W. McGinley, 2014). Unlike `BCAL_gainmatrix`, it does not
build the gain matrix itself; it only fills histograms.

## Running

    hd_root -PPLUGINS=BCAL_Pi0Gain file.evio     # or REST, or a pi0bcalskim file

## Selection

- Events with any front-panel trigger bit set (BCAL/FCAL LED pulser) are skipped.
- Events with more than `MAX_SHOWERS` BCAL showers are skipped. Every pair of showers of the remaining
  events fills the histograms. The default, 4, is the photon limit `NPHOT_MAX` of
  `pi0bcalskim_new` with its nominal parameters; use 6 for data skimmed with
  `PARAM_SET=LE`. (The skim counts BCAL `DNeutralShower`s, i.e. after the track
  veto, and keeps pairs with both photons above `EFULL` whatever the count.)
- Both showers of a pair must have a corrected energy of at least `MIN_SHOWER_E`
  (the softer-photon floor `FLOOR` of `pi0bcalskim_new`).
- Both showers of a pair must have `MIN_Z` ≤ z ≤ `MAX_Z`. On the `pi0bcalskim_new`
  skims of runs 132404 and 140529, the π⁰ peak is 11–24% low for showers above
  395 cm (energy leaking out of the downstream end) and about 6% high below 40 cm.
  The cut removes 7% (nominal) and 9% (LE) of the channel-histogram entries,
  and 3% and 9% of the fitted π⁰ signal. (The peak is also 2–3% high between
  40 and 90 cm, but that region holds up to 20% of the LE signal and is left in.)
- Events without an RF bunch (`DEventRFBunch`) are skipped. Both showers of a pair
  must be in time: |Δt| < `DT_CUT`, Δt = t_shower − |shower − vertex|/c − t_RF,
  with t_RF taken at the vertex z.
- Every pair of BCAL showers is combined, with directions taken from the
  `DVertex` position. The mass is computed from both the raw (`E_raw`) and the
  corrected (`E`) shower energies.
- Each shower is assigned to one channel (0–767, `16*(module-1)+4*(layer-1)+(sector-1)`):
  of the points whose fraction of the shower's summed point energy exceeds
  `MIN_POINT_FRAC_L<layer>`, the one with the largest fraction. Showers with no
  such point fill no channel histogram. The same channel is used for the raw and
  the corrected mass.

## Parameters

| Parameter | Default | Meaning |
|---|---|---|
| `BCAL_PI0GAIN:MAX_SHOWERS` | 4 | Maximum number of BCAL showers (6 for LE) |
| `BCAL_PI0GAIN:MIN_SHOWER_E` | 0.05 | Min corrected energy of both showers of a pair (GeV) |
| `BCAL_PI0GAIN:MIN_Z` | 40 | Min shower z, both showers of a pair (cm) |
| `BCAL_PI0GAIN:MAX_Z` | 395 | Max shower z, both showers of a pair (cm) |
| `BCAL_PI0GAIN:DT_CUT` | 2.0 | Max \|Δt\| of both showers of a pair (ns) |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L1` | 0.5 | Min fraction of the shower energy in a layer-1 point |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L2` | 0.5 | Same, layer 2 |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L3` | 0.3 | Same, layer 3 |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L4` | 0.1 | Same, layer 4 |

The fraction is taken relative to the sum of the shower's point energies (as in
`pi0bcalskim_new`). `gainmatrixGluex` compared the point energy with `E_raw` for
the raw histograms and with the corrected `E` for `mass_corr_v_chan`, used
different thresholds to assign the channel and to fill, and filled
`mass_v_chan` once for every point above threshold, so one shower could be
counted more than once.

## Histograms

| Name | Contents |
|---|---|
| `mass_v_chan` | raw-energy γγ mass vs channel (gain fits) |
| `mass_corr_v_chan` | corrected-energy γγ mass vs channel |
| `mass_v_shE1`, `mass_v_shE2` | raw mass vs raw shower energy |
| `mass_corr_v_shE1`, `mass_corr_v_shE2` | corrected mass vs corrected shower energy |
| `shE1_shE2_mass`, `shE1_shE2_mass_corr` | E1 vs E2 vs mass (raw, corrected) |
| `Energy_v_chan` | point energy vs channel |
| `LayerN_Energy`, `LayerN_EnergyFraction`, `Layer_Probability`, `PassedCorrelations` | layer diagnostics |
| `Shower_dt` | Δt of every shower, before the timing cut |
| `VertexX`, `VertexY`, `VertexZ`, `TotalEvents` | vertex and event count |
