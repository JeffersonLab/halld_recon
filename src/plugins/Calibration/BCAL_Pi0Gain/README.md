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
- Events with total BCAL shower energy above `MAX_BCAL_E`, or with more than
  `MAX_SHOWERS` showers, are skipped.
- Every pair of BCAL showers is combined, with directions taken from the
  `DVertex` position. The mass is computed from both the raw (`E_raw`) and the
  corrected (`E`) shower energies.
- A shower is assigned to the channel (0–767, `16*(module-1)+4*(layer-1)+(sector-1)`)
  of a point that carries more than a set fraction (by layer) of the shower energy.
- Most histograms are filled only for events with exactly two showers.

## Parameters

| Parameter | Default | Meaning |
|---|---|---|
| `BCAL_PI0GAIN:MAX_BCAL_E` | 12.0 | Maximum total BCAL shower energy (GeV) |
| `BCAL_PI0GAIN:MAX_SHOWERS` | 20 | Maximum number of BCAL showers |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L1` | 0.5 | Min fraction of the shower energy in a layer-1 point |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L2` | 0.5 | Same, layer 2 |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L3` | 0.3 | Same, layer 3 |
| `BCAL_PI0GAIN:MIN_POINT_FRAC_L4` | 0.1 | Same, layer 4 |

The same per-layer fraction is used to assign the shower to a channel, to fill
`mass_v_chan`/`mass_corr_v_chan` and the layer histograms, and for
`PassedCorrelations`. (`gainmatrixGluex` used 0.5 for layers 1, 2 and 4 and 0.3
for layer 3 to assign the channel, but 0.3 for layers 3 and 4 to fill.)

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
| `VertexX`, `VertexY`, `VertexZ`, `TotalEvents` | vertex and event count |
