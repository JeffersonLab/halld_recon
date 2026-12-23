# ilreco

The ILRECO shower reconstruction for the forward calorimeters (ECAL PbWO4 crystals and FCAL lead glass), beside the
default one. ILRECO is the island method of Ilya Larin's ilreco library (https://github.com/emcal/ilreco, MIT licence
in `ILRECO_LICENSE`; `ilreco.c` of release v1.0.0 copied as `ilreco_c.inc`). It runs on the crystal grid (40 x 40) and
on the glass grid (59 x 59), shares the energy of overlapping showers with measured shower profiles, and joins a
crystal shower and a glass shower closer than a merge radius at the crystal–glass boundary into one shower. It uses no
beam-bunch time: the pulses are clustered in time slices and every shower keeps its own time (see Hit selection and
timing).

The plugin provides `DECALShower:ILRECO` and `DFCALShower:ILRECO`. Every shower carries an `ilreco::DShowerHitShares`
(the energy it takes from each block) and a cluster with its hits, which track matching (`DParticleID`) reads as it reads
the clusters of the default showers.

## Use

```
hd_root -PPLUGINS=ilreco ...
```

and in analysis code read the lists by tag: `event->Get(ecal_showers, "ILRECO")` for `DECALShower` and `DFCALShower`.
The default showers, tracking and the RF bunch are unchanged; the ILRECO lists are made only when a job asks for the tag.

With `-PDEFTAG:DECALShower=ILRECO -PDEFTAG:DFCALShower=ILRECO` every consumer of showers, `DNeutralShower`, tracking and
the bunch finder included, reads the ILRECO lists. The RF bunch then differs from the default reconstruction in 2.3% of
the events, mostly those without a track matched to any detector (see Hit selection and timing); reading by tag stays the
recommended use.

Build: an optional plugin in SCons, as its neighbours in the `optdirs` list of `Utilities/SConscript`: run
`scons -u install` in this folder after the tree is built. In CMake it is one more entry of the Utilities plugin list.

## Hit selection and timing

The measurements in this section were made with JOIN_SPLIT 0 and STITCH_CALIB 0, except those under Joined showers, the
RF-bunch and REST counts under Full reconstruction with DEFTAG and the test of the analysis result, which use the defaults.

ILRECO's fit needs one energy per block, but a block often records several pulses in one event: one from the event's
beam bunch and others from photons of other bunches (pile-up; bunches are 4.008 ns apart). The plugin cuts the pulses
of each detector into time slices and clusters every slice on its own (`DIlrecoShower_factory::SelectSlices` in
`IlrecoFactories.cc`):

1. pulses above MIN_HIT_E in good, existing blocks;
2. the strongest unused pulse above SLICE_SEED_E is the seed of a slice;
3. the slice takes, in every block with an unused pulse within TIME_WINDOW of the seed, the pulse nearest the seed;
4. repeat from 2; pulses below SLICE_SEED_E that join no slice are left out;
5. ilreco clusters each slice; every shower keeps its own time (the energy-weighted time of its hits);
6. stitching: a crystal and a glass shower closer than MERGE_RADIUS on the glass face (positions projected from the
   target) and within STITCH_DT are linked when they share their energy as one shower does (JOIN_SPLIT; see Joined
   showers), and showers linked directly or through other showers become one shower (STITCH_MATCH 2; a photon at the
   border can leave several pieces in either grid);
7. showers of fewer than MIN_BLOCKS blocks (2, as the default showers) are dropped.

No beam-bunch time is used. As for the default (island) showers, the choice of bunch is left to the analysis: its photon
timing cut (`DSourceComboTimeHandler`, ECAL and FCAL photons within 2.5 ns of the RF bunch) keeps the showers of the
event's bunch. The lists therefore also hold showers of other bunches, as the island lists do.

**The border flag.** `isNearBorder` of a `DECALShower` or `DFCALShower` is used in reconstruction only by
`DNeutralShower` (REST stores it): it joins a flagged crystal shower into the first flagged glass shower within 8.94 cm
in x and y (`NeutralShower:ECAL_FCAL_CUT`), with no time cut. With STITCHING 1 or 2 ILRECO has decided the border pairs
itself, so by default no ILRECO shower carries the flag and `DNeutralShower` joins none (FLAG_JOINED 0, FLAG_POSITION
1). With STITCHING 0 the flag is set by position, as the default factories set it (a crystal cluster touching row or
column 0 or 39; a glass shower reaching rows and columns 18 to 40), and `DNeutralShower` joins as for the default
showers. FLAG_JOINED 1 or FLAG_POSITION 2 let `DNeutralShower` also join pairs that the energy-sharing test kept apart.

**Joined showers.** One photon at the crystal-glass line leaves a piece in each detector, and the farther apart the two
pieces lie, the smaller the lesser one is. Two photons side by side share more evenly. With JOIN_SPLIT 1 a pair at face
distance d is linked only if the smaller piece's share of the pair energy is at most JOIN_TOL × 0.5 × exp(−(d −
JOIN_D0)/JOIN_LAMBDA); pairs with a larger share stay two showers on purpose, also inside MERGE_RADIUS. The energy of a
joined shower is its crystal hits times the crystal scale plus its glass hits times the glass scale (STITCH_CALIB 1).

The tests hold per link. Two pieces can therefore join through a third one although their own pair fails a test or was
never tested (two crystal pieces). In simulation (4108 joined showers at the line: single photons, photon pairs, π⁰, η
→ 3π⁰) 38 joined showers hold two such pieces of 10% of the energy or more each; the pair mass is above 45 MeV in 3 of
them and never above 100 MeV. In data (run 132404, 20000 events) it is 50 of 1752 joined showers, the largest pair mass
among all joined pieces is 19 MeV, and 18 joined showers have pieces more than STITCH_DT apart. The joined showers of
that run have at most 5 crystal and 3 glass pieces.

**Which showers join, compared by distance and time only** (JOIN_SPLIT 0 and STITCH_CALIB 0; run 132404, two blocks,
37 301 events; `DNeutralShower`'s joining applied to the plugin's showers by a separate script, without track matches):

| setting | joined by ILRECO | joined by `DNeutralShower` | separate crystal-glass pairs within 8.94 cm, in time | second joins | joins more than 10 ns apart | pieces within 8.94 cm of a joined photon: crystal / glass / joined | π⁰ with a joined photon: peak, width (MeV) |
|---|---|---|---|---|---|---|---|
| one crystal and one glass shower: `STITCH_MATCH=0 FLAG_JOINED=1 FLAG_POSITION=0` | 4682 | 65 | 0 | 65 | 0 | 436 / 178 / 41 | 128.9 ± 0.9, 9.2 ± 0.9 |
| one crystal shower per group: `STITCH_MATCH=1` | 4624 | 0 | 0 | 0 | 0 | 534 / 83 / 49 | 129.0 ± 0.9, 8.3 ± 0.9 |
| **linked groups: `STITCH_MATCH=2`** | 4549 | 0 | 0 | 0 | 0 | 303 / 74 / 12 | 129.4 ± 0.9, 8.5 ± 0.9 |
| `STITCH_MATCH=1 FLAG_JOINED=1 FLAG_POSITION=2` | 4624 | 425 | 0 | 373 | 26 | 335 / 57 / 31 | 129.4 ± 1.0, 8.1 ± 1.0 |
| `STITCH_MATCH=2 FLAG_JOINED=1 FLAG_POSITION=2` | 4549 | 195 | 0 | 151 | 20 | 249 / 54 / 8 | 129.4 ± 0.9, 8.2 ± 0.9 |
| no ILRECO stitching: `STITCHING=0` | 0 | 2032 | 35 | 0 | 79 | 94 / 70 / 9 (1801 joined photons) | 135.7 ± 1.1, 7.5 ± 1.1 |

Linked groups join in one place, with a time cut, and leave the fewest pieces beside joined photons; this is why
STITCH_MATCH 2 is the default. The π⁰ peaks of crystal-crystal pairs (137.7 ± 1.2 MeV), glass-glass pairs (124.7 ± 0.8 MeV) and all pairs (130.4 ± 0.4 MeV) are the same in every setting.
Pieces beside a joined photon are mostly the island method's split-offs: in-time crystal-crystal pairs closer than
8.94 cm, none of them joined, number about 8600 (median mass 3 MeV) in every setting.

**Why no bunch time.** halld_recon builds showers before tracks, track-shower matches and the RF bunch: time-based
tracking may take a track's start time from a calorimeter shower, `DDetectorMatches` matches tracks to the calorimeter
showers, and `DEventRFBunch` reads those matches. An earlier form of this plugin, called the bunch-time version below,
took the pulse nearest the RF bunch time from `DEventRFBunch`. With `-PDEFTAG:DFCALShower=ILRECO` that request came
back to ILRECO, JANA threw "Encountered a cycle in the factory dependency graph!", and the plugin silently fell back to
the most energetic pulse. With time slices the ILRECO lists of a job with DEFTAG and of a job without it are identical
(19997 of 19997 events, 76996 showers), and gdb `catch throw` shows no exception through ILRECO.

**Shower times.** Each shower's time is the energy-weighted time of its hits, corrected as the default showers' times
are (`TIME_CORRECTION`, on by default): minus the light path from the shower depth to the back of the block
(`ECAL_C_EFFECTIVE` from `ECAL/ecal_parms`, `FCAL_C_EFFECTIVE` from `FCAL/fcal_parms`), plus, in FCAL, the energy
polynomial of `FCAL/shower_timing_correction`. For the same photon ILRECO and island times then agree within 0.2 ns
(without the correction ILRECO was 1.4 ns later in ECAL and 2.2 ns in FCAL).

**Single-block showers and the RF bunch.** `DEventRFBunch` votes with the times of tracks matched to the start counter,
TOF, BCAL, ECAL or FCAL. In an event with no such match it lets every FCAL, ECAL and BCAL shower vote, with no energy
cut, when there are at least two (`Find_NeutralTimes`). With single-block showers kept, the ILRECO lists hold many
small pile-up showers (6.61 crystal and 4.73 glass showers per event, 88% (crystals) and 79% (glass) of the
single-block ones outside the photon timing cut), and under DEFTAG they out-vote the event's bunch in such events. The
default showers have at least two blocks (ECAL cluster candidates of two or more hits, `FCAL:MIN_CLUSTER_BLOCK_COUNT`
2); ILRECO does the same by default (MIN_BLOCKS 2).

**Full reconstruction with DEFTAG** (3000 events): runs to the end (28 s and 1.9 GB on 8 threads, default 28 s and
1.8 GB) and REST holds exactly the ILRECO lists (2731 of 2731 events). The RF bunch is the default reconstruction's in
2927 of 2997 events (97.7%). It differed in 385 events with uncorrected shower times, and in 271 with the time
correction but single-block showers kept. Of the 70 events that still differ, 62 of the 69 checked have no track matched
to any detector in either job, so at least two calorimeter showers vote on the bunch and a different shower list gives
a different vote. In these events neither bunch is closer to the event's time (most are more than 40 ns from zero in
both jobs).

**The analysis result does not change.** The analysis chooses the bunch of each particle combination from the times of
its particles (`DSourceComboTimeHandler`); the event bunch is its starting point. Test: the same 3000 events in two
DEFTAG jobs that differ only in the event bunch (the second replays the default reconstruction's bunch event by event
through `EVENTRFBUNCH:USE_TAG`), with `ReactionFilter` for γp → π⁰X and γp → π⁰π⁰X (inclusive, no fit) and γp → π⁰p
and γp → pπ⁺π⁻ (kinematic fit, ±1 bunch). Of the 2998 events both jobs read, the bunch differs in 70: 65 keep no
combination in any reaction in either job, and the other 5 keep the same combinations (15) with the same particles,
beam photon and combination bunch, also where the two event bunches are 108 ns apart. The other 2928 events give
identical output (31 135 combinations). Check that the test sees a bunch change: moving the event bunch by 1 or 10 beam
periods on every event leaves the inclusive and pπ⁺π⁻ combinations and their bunches unchanged, and the one γp → π⁰p
event loses its 3 combinations. So DEFTAG can be used for analysis; reading by tag stays the recommended use when the
default reconstruction must stay untouched: `event->Get(list, "ILRECO")`.

**Measured** on run 132404, two blocks of 20000 events (events 1-20000 / 20001-40000), against the bunch-time version
(the pulse nearest the bunch from tracks, one time window around the detector's strongest hit). Every shower list gets
the same stand-in for the analysis's photon timing cut: shower time within 2.5 ns of the RF bunch time plus the
detector's offset (median of shower time minus bunch time above 0.5 GeV: 20.6 ns crystals, 21.2 ns glass for the
bunch-time version; 19.1 ns for time slices, whose times carry the corrections above). Energies are shares of the
good-block energy that arrived with the event's bunch (pulses within 2 ns of bunch + 20.0 ns crystals, 21.3 ns glass).

| rule | in-time energy in photons (crystals / glass) | energy from other bunches in photons (crystals / glass) |
|---|---|---|
| bunch-time version, no photon cut | 94.9% / 98.2% (94.5% / 98.3%) | 54.8% / 24.1% (59.6% / 33.6%) |
| bunch-time version, photon cut | 94.6% / 97.7% (94.2% / 97.9%) | 4.2% / 6.0% (4.0% / 6.0%) |
| time slices with single-block showers (MIN_BLOCKS 1), photon cut | 99.4% / 99.3% (99.4% / 99.4%) | 5.0% / 6.7% (4.7% / 6.8%) |
| time slices, default (MIN_BLOCKS 2), photon cut | 94.5% / 95.0% (94.7% / 95.0%) | 4.3% / 6.1% (4.1% / 6.1%) |

Second block in brackets. The default drops single-block showers in the photon window that carry 930 GeV (crystals) and
811 GeV (glass) in the first block; random pile-up accounts for 8% and 5% of that (77 and 44 GeV, from the time
sidebands), and 21% of these showers lie within 2.5 blocks and 5 ns of a kept shower. These are calibrated shower
energies in the shower-time window; the table counts the pulse energy that arrived with the bunch. For studies that
need this energy, run with `-PILRECO:MIN_BLOCKS=1` and read by tag. The pi0 peak (photons above 0.5 GeV, photon cut) is
the same: 130.9 +- 0.7 MeV, 1054 +- 115 pi0 for the bunch-time version and 130.9 +- 0.7 MeV, 1096 +- 120 for time
slices in the first block; 130.9 +- 0.6 MeV, 1040 +- 98 and 130.7 +- 0.6 MeV, 1016 +- 92 in the second (same events,
errors mostly shared; with MIN_BLOCKS 1: 1096 +- 119 and 1023 +- 92).

Showers per event (first block): crystals 2.34 and glass 1.51 with time slices (0.94 and 1.25 pass the photon cut),
against 2.47 and 2.73 (1.24 and 1.77) for the bunch-time version and 2.42 and 1.68 for the island showers; with
MIN_BLOCKS 1, 6.61 and 4.73 (1.46 and 1.91). 16% of the default time-slice showers are below 0.1 GeV. The island
factories drop showers below 50 MeV (`FCAL:SHOWER_ENERGY_THRESHOLD`, `ECAL:SHOWER_ENERGY_THRESHOLD`); ILRECO's
`MIN_SHOWER_E` is off by default (0.05 would leave 2.32 and 1.47 showers per event). A job of 20000 events on 8 threads
ran 38 s with time slices (ILRECO alone, no tracking).

Settings behind the defaults (measured with MIN_BLOCKS 1): SLICE_SEED_E 30 MeV (with 0.1 GeV, the share of events
losing more than half of their in-time energy doubles, because the event's in-time energy is often spread over pulses
below 0.1 GeV; checked on both blocks); STITCH_DT 10 ns (98.5% of the crystal-glass pairs merged by the bunch-time
version lie within 10 ns; median crystal minus glass time -1.2 ns).

## Configuration

Table `/ECAL/ilreco/config`, one row, all columns string:

| column | meaning | value |
|---|---|---|
| profile_pwo | resource name of the crystal shower profile | `/ECAL/ilreco/profile_pwo_v1.dat` |
| profile_lg | resource name of the glass shower profile | `/ECAL/ilreco/profile_lg_v1.dat` |
| calib | resource name of the energy calibration, or `none` | `/ECAL/ilreco/calib_sim_v1.txt` |
| stitching | 0, 1 or 2 (see below) | `2` |
| merge_radius | merge distance on the glass face, cm | `8.94` |

The three files are read through the resource manager: each name is a table with `URL_base`, `path`, `md5`, and the
file lives at `$JANA_RESOURCE_DIR/<path>`.

- Profile files: the mean fraction of a shower's energy in a cell at a given offset from the shower centre, on a grid
  0.01 cell apart (501 x 501 nodes, lower triangle; columns i, j, mean, variance).
- Energy calibration: per grid (`crystals`, `glass`), bins in log(E_ilreco/GeV) with the scale E_true/E_ilreco, the
  relative energy resolution and the position resolution in cm. `calib_sim_v1` is fitted on simulated single photons. With
  `none` the energies are those of ilreco (containment-corrected) and the errors come from a fixed parametrisation.

**Energy scale on real data.** ILRECO applies only its own calibration file. It reads none of the default showers'
shower-level corrections (`ECAL/E_correction_parms1`, `FCAL/nonlinear_correction*`); it inherits the per-block gains,
which act on the hits. `calib_sim_v1` is fitted on simulated photons and is right for simulation: there ILRECO's π⁰ →
γγ peak sits at 135.3 MeV with both photons in crystals and 134.9 MeV with both in glass (pairs 2-12 GeV, photons above
0.5 GeV, angles from the target centre). Real data need a calibration file of their own, fitted on the block gains in
the database: on run 132404 with the block gains in use before 2026-12-23, `calib_sim_v1` gave 138.0 MeV (crystals, 2%
high) and 123.3 MeV (glass, 8.6% low). The row of `/ECAL/ilreco/config` for the run decides which file is read; `ccdb
dump /ECAL/ilreco/config -r <run>` shows it, and the job log names it. A data run whose row names `calib_sim_v1` has no
data calibration for ILRECO, and its ILRECO energies carry offsets of this kind.

Data file `calib_data_pk1_v1.txt` (md5 `13753346e6c8e3b20607fbfc33b59dac`) belongs to the block gains loaded on
2026-12-23 for runs 132194-132467 and 133526-133606 and is valid with those gains only. It is `calib_sim_v1` with the
scales times a factor per energy bin that puts ILRECO's π⁰ peak on the default reconstruction's, fitted on runs
132284, 132361, 132426 and 133548. The same runs reconstructed again with the file: both-crystal and both-glass π⁰
pairs within 0.09% of the default, η → γγ within 0.03%, every run within 0.11%. Pairs with one photon in each detector
read 0.38% above the default, 1.2-1.6% when the glass photon is within 4 cm of the crystal insert; in simulation with
known photons the default reads 2.2% low there and ILRECO is within 0.4% of the true mass. Below about 0.6 GeV the
glass factor is held constant (the least supported part of the file). New block gains for these runs need a new file.

In the database since 2026-12-23 (assignments 839909-839912): the resource entry `/ECAL/ilreco/calib_data_pk1_v1.txt`;
`/ECAL/ilreco/config` names `calib_data_pk1_v1` for runs 132194-132467 and 133526-133606 in the default variation, and
`calib_sim_v1` for all runs in the variation `mc`. All other runs keep `calib_sim_v1`. For run 132404 a job without ILRECO
parameters reads stitching 2, both profiles and `calib_data_pk1_v1.txt`; with `variation=mc` it reads `calib_sim_v1.txt`.

The settings are read again at every new run of a job, so one job may span runs with different calibration files; the
job log names the files for each run. A run without a row stops the job, also when it is not the first run.

Tables read without change: `/ECAL/bad_block` and `/FCAL/block_quality` (blocks left out), `ECAL/ecal_parms`,
`FCAL/fcal_parms` and `FCAL/shower_timing_correction` (shower times), and the calorimeter geometry.

Parameters (`-PILRECO:<name>=<value>`) replace the table:

| parameter | default | meaning |
|---|---|---|
| CALIB | from the table | energy calibration file; `none` for raw ilreco energies |
| PROFILE_DIR | from the table | folder with `prof_pwo.dat` and `prof_lg.dat`, in place of the two profile resources |
| STITCHING | from the table, else 1 | 0: two separate grids; 1: crystal and glass showers within MERGE_RADIUS on the glass face merge; 2: as 1, with the merged energy from the hit energies the showers take, calibrated as STITCH_CALIB says |
| MERGE_RADIUS | from the table, else 8.94 | cm |
| MIN_HIT_E | 0.010 | hit threshold, GeV |
| TIME_WINDOW | 10 | a time slice takes, per block, the pulse nearest its seed within this, ns (see Hit selection and timing) |
| SLICE_SEED_E | 0.030 | a pulse above this starts a time slice, GeV |
| STITCH_DT | 10 | stitching 1 and 2: a crystal and a glass shower merge only if their times differ by at most this, ns |
| STITCH_CALIB | 1 | stitching 2: energy of a joined crystal-glass shower. 1: crystal hits times the crystal scale plus glass hits times the glass scale, both read at the summed energy; 0: the hit sum times the scale of the grid holding most energy (the two scales differ by about 15% near 9 GeV, so the energy jumped with the label) |
| STITCH_MATCH | 2 | stitching 1 and 2: 0 each crystal shower takes the nearest glass shower not yet taken; 1 each glass shower joins its nearest crystal shower; 2 showers linked by qualifying pairs, directly or through others, join |
| FLAG_JOINED | 0 | 1: joined showers carry `isNearBorder`, so `DNeutralShower` may join them again |
| FLAG_POSITION | 1 | `isNearBorder` by position with the default factories' rules: 0 never; 1 without stitching; 2 also on showers stitching left alone |
| JOIN_SPLIT | 1 | stitching 1 and 2: 1 adds the energy-sharing test: a crystal-glass pair at face distance d is not joined when the smaller shower's share of the pair energy exceeds JOIN_TOL × 0.5 × exp(−(d − JOIN_D0)/JOIN_LAMBDA) (one photon split by the line leaves less on the far side the farther its two pieces lie apart; two photons side by side share more evenly); a pair kept apart can still join through other showers (see Joined showers); 0: distance and time only |
| JOIN_D0 | 3.625 | cm, distance where the one-photon share limit is JOIN_TOL × 0.5 |
| JOIN_LAMBDA | 1.8 | cm, fall-off length of the share limit |
| JOIN_TOL | 2 | scale of the share limit: larger joins more (1 tells more close pairs apart but adds third showers to single photons at the line) |
| SPLIT_CRYSTAL | −1 (off) | crystals: the two-photon split of each cluster peak (see Two-photon split); the value is the improvement of χ²/ndof a split must bring; below 0: off |
| SPLIT_GLASS | −1 (off) | glass: as SPLIT_CRYSTAL, for the glass grid |
| ZCAL | 573 | target-to-calorimeter distance in cm, in the split's minimum-mass test (see Two-photon split; ilreco's own default, 732 cm, is PrimEx's) |
| TIME_CORRECTION | 1 | 1: shower times corrected as the default showers' (depth to the back of the block; FCAL energy polynomial); 0: energy-weighted hit time |
| MIN_BLOCKS | 2 | showers with fewer blocks, after stitching, are dropped (the default showers: 2); 1 keeps single-block showers |
| MIN_SHOWER_E | 0 | showers below this, after stitching and calibration, are dropped, GeV (the default showers: 0.05) |

A job that selects ILRECO with no `/ECAL/ilreco/config` for its run and without `-PILRECO:PROFILE_DIR` and
`-PILRECO:CALIB` stops with an error naming the table.

Load the table into a database: `ccdb mktbl /ECAL/ilreco/config -r 1 profile_pwo=string profile_lg=string
calib=string stitching=string merge_radius=string`, then `ccdb add /ECAL/ilreco/config -r <runs> <file>`; one
`ccdb mktbl /ECAL/ilreco/<file> -r 1 URL_base=string path=string md5=string` and `ccdb add` per resource file.

## Two-photon split

Off by default. ilreco can fit one peak of a cluster as two photons, which separates two photons closer than one
block apart. It is a plugin parameter per grid only (no database column), so a job sets it explicitly:

```
hd_root -PPLUGINS=ilreco -PILRECO:SPLIT_GLASS=5 ...          # glass only
hd_root -PPLUGINS=ilreco -PILRECO:SPLIT_CRYSTAL=0.5 ...      # crystals only
```

What it does, for each peak of a cluster (its share of the hits when the cluster has several) in a grid with the split on:

1. The peak is fitted as one photon with the shower profile. If the fit's χ²/ndof is at most 3.0 (1.7 in the last pass
   over a cluster of several peaks) it stays one photon.
2. Otherwise it is fitted as two photons (energies E1, E2, positions on the face).
3. The two-photon fit is kept when it lowers χ²/ndof by more than the setting (`SPLIT_CRYSTAL` or `SPLIT_GLASS`;
   ilreco's own default is 0.5) and the pair passes a minimum-mass test: √(E1·E2) · d > 1.7 × 10⁻³ · ZCAL, with E in GeV
   and d the distance of the two positions in blocks (2.09 cm in the crystals, 4.02 cm in the glass). With ZCAL = 573 the
   pair's mass √(E1·E2)·d/573 cm must exceed about 3.5 MeV in the crystals and 6.8 MeV in the glass.

A larger setting splits fewer clusters; any value below 0 switches the split off. Split photons are ordinary showers of
the list; nothing marks them as coming from a split. The split acts before stitching, so a split crystal or glass photon
can still be joined across the boundary by the stitching rules above.

How to check what it does in a job: compare the shower count per event, or the two-photon mass spectrum below 30 MeV, with
and without the setting. A split of single photons shows as a peak of pairs at 5-15 MeV (on run 132404 with
`SPLIT_CRYSTAL=0.5`: 34 799 crystal pairs in that region against 29 596 without).

Measured (simulation with 2026-12-20 constants; real data run 132404). Glass split on top of the
defaults, `SPLIT_GLASS=5`:

| quantity | default showers | ILRECO, split off | ILRECO, `SPLIT_GLASS=5` |
|---|---|---|---|
| two photons side by side deep in the glass, distance at which half are told apart | 5.34 cm | 6.85 cm | 5.71 cm |
| photon pairs in the glass, both found right | 48.0% | 45.9% | 49.0% |
| η → 3π⁰ photons found right | 74.7% | 78.4% | 78.6% |
| single photons in the glass core with an extra shower next to them | 5.96% | 1.70% | 4.07% |
| single photons in the glass core, energy width | 8.57% | 8.10% | 8.38% |

The extra showers of single photons rise with energy (glass core, 20 GeV: 3.1% → 11.6%). Crystal split
(`SPLIT_CRYSTAL=0.5` with `SPLIT_GLASS=5`): pairs deep in the crystals are told apart at 2.2 cm against 3.6 cm, but
single photons next to the beam hole get an extra shower in 9.4% of cases at 12 GeV against 0.6%, and on real data more
substantial pieces (≥ 0.3 GeV) appear next to π⁰ photons (0.059 against 0.042 per photon, crystal split alone, with
JOIN_SPLIT 0 and STITCH_CALIB 0). Both are left off by default for these single-photon costs; analyses of close photon
pairs in the glass can set `SPLIT_GLASS`.
