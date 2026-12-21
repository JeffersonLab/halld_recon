# ilreco

The ILRECO shower reconstruction for the forward calorimeters (ECAL PbWO4 crystals and FCAL lead glass), beside the
default one. ILRECO is the island method of Ilya Larin's ilreco library (https://github.com/emcal/ilreco, MIT licence
in `ILRECO_LICENSE`; `ilreco.c` of release v1.0.0 copied as `ilreco_c.inc`). It runs on the crystal grid (40 x 40) and on the glass grid
(59 x 59), shares the energy of overlapping showers with measured shower profiles, and joins a crystal shower and a
glass shower closer than a merge radius at the crystal–glass boundary into one shower. It uses no beam-bunch time:
the pulses are clustered in time slices and every shower keeps its own time (see Hit selection and timing).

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

ILRECO's fit needs one energy per block, but a block often records several pulses in one event: one from the event's
beam bunch and others from photons of other bunches (pile-up; bunches are 4.008 ns apart). The plugin cuts the pulses
of each detector into time slices and clusters every slice on its own (`DIlrecoShower_factory::SelectSlices` in
`IlrecoFactories.cc`):

1. pulses above MIN_HIT_E in good, existing blocks;
2. the strongest unused pulse above SLICE_SEED_E is the seed of a slice;
3. the slice takes, in every block with an unused pulse within TIME_WINDOW of the seed, the pulse nearest the seed;
4. repeat from 2; pulses below SLICE_SEED_E that join no slice are left out;
5. ilreco clusters each slice; every shower keeps its own time (the energy-weighted time of its hits);
6. stitching: every glass shower goes to the nearest crystal shower closer than MERGE_RADIUS on the glass face and
   within STITCH_DT, and a crystal shower is joined with all glass showers that go to it (a photon at the border can
   leave two pieces in the glass);
7. showers of fewer than MIN_BLOCKS blocks (2, as the default showers) are dropped.

No beam-bunch time is used. As for the default (island) showers, the choice of bunch is left to the analysis: its photon
timing cut (`DSourceComboTimeHandler`, ECAL and FCAL photons within 2.5 ns of the RF bunch) keeps the showers of the
event's bunch. The lists therefore also hold showers of other bunches, as the island lists do.

**The border flag.** `isNearBorder` of a `DECALShower` or `DFCALShower` has one reader: `DNeutralShower` joins a crystal
and a glass shower that both carry it and lie within 8.94 cm (`NeutralShower:ECAL_FCAL_CUT`). With STITCHING 1 or 2
ILRECO has joined them already, so no ILRECO shower carries the flag and `DNeutralShower` joins none a second time. With
STITCHING 0 the flag is set by position, as the default factories set it (a crystal cluster touching the outer rows or
columns of the insert; a glass shower reaching rows and columns 18 to 40), and `DNeutralShower` joins as for the default
showers. Measured on 18 704 events of run 132404: with STITCHING 2, 27 pairs of already joined showers were joined a
second time when ILRECO flagged its joined showers, none now; with STITCHING 0 the showers are unchanged and 3316 crystal
and 6392 glass showers carry the flag. Joining all glass pieces of a crystal shower changes the showers of 321 events (2298
joined showers, 3.0% of all); every in-time pair of separate crystal and glass showers closer than 8.94 cm is joined (795 such
pairs without stitching), and pairs with a joined shower give the same π⁰ → γγ peak (median 131.0 MeV in 100-170 MeV).
A crystal piece beside a joined shower stays separate (102 pairs closer than 8.94 cm, pair masses 2-9 MeV).

**Why no bunch time.** halld_recon builds showers before tracks, track-shower matches and the RF bunch: time-based
tracking may take a track's start time from a calorimeter shower, `DDetectorMatches` matches tracks to the calorimeter
showers, and `DEventRFBunch` reads those matches. A first version of this plugin (never pushed) took the pulse nearest the RF bunch
time from `DEventRFBunch`. With `-PDEFTAG:DFCALShower=ILRECO` that request came back to ILRECO, JANA threw "Encountered a
cycle in the factory dependency graph!", and the plugin silently fell back to the most energetic pulse. With time slices
the ILRECO lists of a job with DEFTAG and of a job without it are identical (19997 of 19997 events, 76996 showers), and
gdb `catch throw` shows no exception through ILRECO.

**Shower times.** Each shower's time is the energy-weighted time of its hits, corrected as the default showers' times
are (`TIME_CORRECTION`, on by default): minus the light path from the shower depth to the back of the block
(`ECAL_C_EFFECTIVE` from `ECAL/ecal_parms`, `FCAL_C_EFFECTIVE` from `FCAL/fcal_parms`), plus, in FCAL, the energy
polynomial of `FCAL/shower_timing_correction`. For the same photon ILRECO and island times then agree within 0.2 ns
(without the correction ILRECO was 1.4 ns later in ECAL and 2.2 ns in FCAL).

**Single-block showers and the RF bunch.** `DEventRFBunch` votes with the times of tracks matched to the start counter,
TOF, BCAL, ECAL or FCAL. In an event with no such match it lets every FCAL, ECAL and BCAL shower vote, with no energy cut,
when there are at least two (`Find_NeutralTimes`). With single-block showers kept, the ILRECO lists hold many small
pile-up showers (6.61 crystal and 4.73 glass showers per event, 88% (crystals) and 79% (glass) of the single-block ones outside the photon timing
cut), and under DEFTAG they out-vote the event's bunch in such events. The default showers have at least two blocks (ECAL
cluster candidates of two or more hits, `FCAL:MIN_CLUSTER_BLOCK_COUNT` 2); ILRECO does the same by default (MIN_BLOCKS 2).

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
identical output (30 867 combinations). Check that the test sees a bunch change: moving the event bunch by 1 or 10 beam
periods on every event leaves the inclusive and pπ⁺π⁻ combinations and their bunches unchanged, and the one γp → π⁰p
event loses its 3 combinations. So DEFTAG can be used for analysis; reading by tag stays the recommended use when the
default reconstruction must stay untouched: `event->Get(list, "ILRECO")`.

**Measured** on run 132404, two blocks of 20000 events (events 1-20000 / 20001-40000), against the first version
(the pulse nearest the bunch from tracks, one time window around the detector's strongest hit). Every shower list gets
the same stand-in for the analysis's photon timing cut: shower time within 2.5 ns of the RF bunch time plus the detector's offset (median of shower
time minus bunch time above 0.5 GeV: 20.6 ns crystals, 21.2 ns glass for the first version; 19.1 ns for time slices,
whose times carry the corrections above). Energies are shares of the good-block energy that
arrived with the event's bunch (pulses within 2 ns of bunch + 20.0 ns crystals, 21.3 ns glass).

| rule | in-time energy in photons (crystals / glass) | energy from other bunches in photons (crystals / glass) |
|---|---|---|
| first version, no photon cut | 94.9% / 98.2% (94.5% / 98.3%) | 54.8% / 24.1% (59.6% / 33.6%) |
| first version, photon cut | 94.6% / 97.7% (94.2% / 97.9%) | 4.2% / 6.0% (4.0% / 6.0%) |
| time slices with single-block showers (MIN_BLOCKS 1), photon cut | 99.4% / 99.3% (99.4% / 99.4%) | 5.0% / 6.7% (4.7% / 6.8%) |
| time slices, default (MIN_BLOCKS 2), photon cut | 94.5% / 95.0% (94.7% / 95.0%) | 4.3% / 6.1% (4.1% / 6.1%) |

Second block in brackets. The default drops single-block showers in the photon window that carry 930 GeV (crystals)
and 811 GeV (glass) in the first block; random pile-up accounts for 8% and 5% of that (77 and 44 GeV, from the time
sidebands), and 21% of these showers lie within 2.5 blocks and 5 ns of a kept shower. These are calibrated shower
energies in the shower-time window; the table counts the pulse energy that arrived with the bunch. For studies that need this
energy, run with `-PILRECO:MIN_BLOCKS=1` and read by tag. The pi0 peak (photons above 0.5 GeV, photon cut) is the
same: 130.9 +- 0.7 MeV, 1054 +- 115 pi0 for the first version and 130.9 +- 0.7 MeV, 1096 +- 120 for time slices in the
first block; 130.9 +- 0.6 MeV, 1040 +- 98 and 130.7 +- 0.6 MeV, 1016 +- 92 in the second (same events, errors mostly
shared; with MIN_BLOCKS 1: 1096 +- 119 and 1023 +- 92).

Showers per event (first block): crystals 2.34 and glass 1.51 with time slices (0.94 and 1.25 pass the photon cut),
against 2.47 and 2.73 (1.24 and 1.77) for the first version and 2.42 and 1.68 for the island showers; with MIN_BLOCKS 1,
6.61 and 4.73 (1.46 and 1.91). 16% of the default time-slice showers are below 0.1 GeV. The island factories drop
showers below 50 MeV (`FCAL:SHOWER_ENERGY_THRESHOLD`, `ECAL:SHOWER_ENERGY_THRESHOLD`); ILRECO's `MIN_SHOWER_E` is off by
default (0.05 would leave 2.32 and 1.47 showers per event). A job of 20000 events on 8 threads ran 38 s with time slices
(ILRECO alone, no tracking).

Settings behind the defaults (measured with MIN_BLOCKS 1): SLICE_SEED_E 30 MeV (with 0.1 GeV, the share of events losing more than half of their
in-time energy doubles, because the event's in-time energy is often spread over pulses below 0.1 GeV; checked on both
blocks); STITCH_DT 10 ns (98.5% of the crystal-glass pairs merged by the first version lie within 10 ns; median
crystal minus glass time -1.2 ns).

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
  relative energy resolution and the position resolution in cm, from simulated single photons. With `none` the
  energies are those of ilreco (containment-corrected) and the errors come from a fixed parametrisation.

Tables read without change: `/ECAL/bad_block` and `/FCAL/block_quality` (blocks left out), and the calorimeter
geometry.

Parameters (`-PILRECO:<name>=<value>`) replace the table:

| parameter | default | meaning |
|---|---|---|
| CALIB | from the table | energy calibration file; `none` for raw ilreco energies |
| PROFILE_DIR | from the table | folder with `prof_pwo.dat` and `prof_lg.dat`, in place of the two profile resources |
| STITCHING | from the table, else 1 | 0: two separate grids; 1: crystal and glass showers within MERGE_RADIUS on the glass face merge; 2: as 1, with the merged energy from the hit energies the showers take, calibrated once |
| MERGE_RADIUS | from the table, else 8.94 | cm |
| MIN_HIT_E | 0.010 | hit threshold, GeV |
| TIME_WINDOW | 10 | a time slice takes, per block, the pulse nearest its seed within this, ns (see Hit selection and timing) |
| SLICE_SEED_E | 0.030 | a pulse above this starts a time slice, GeV |
| STITCH_DT | 10 | stitching 1 and 2: a crystal and a glass shower merge only if their times differ by at most this, ns |
| TIME_CORRECTION | 1 | 1: shower times corrected as the default showers' (depth to the back of the block; FCAL energy polynomial); 0: energy-weighted hit time |
| MIN_BLOCKS | 2 | showers with fewer blocks, after stitching, are dropped (the default showers: 2); 1 keeps single-block showers |
| MIN_SHOWER_E | 0 | showers below this, after stitching and calibration, are dropped, GeV (the default showers: 0.05) |

A job that selects ILRECO with no `/ECAL/ilreco/config` for its run and without `-PILRECO:PROFILE_DIR` and
`-PILRECO:CALIB` stops with an error naming the table.

Load the table into a database: `ccdb mktbl /ECAL/ilreco/config -r 1 profile_pwo=string profile_lg=string
calib=string stitching=string merge_radius=string`, then `ccdb add /ECAL/ilreco/config -r <runs> <file>`; one
`ccdb mktbl /ECAL/ilreco/<file> -r 1 URL_base=string path=string md5=string` and `ccdb add` per resource file.
