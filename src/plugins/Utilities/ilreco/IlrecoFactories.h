// The ILRECO shower reconstruction as JANA factories.
//
//   DIlrecoShower_factory          per event: the pulses of each grid cut into time slices, ilreco on every slice of the
//                                  crystal grid and of the glass grid, energies and errors from the energy calibration
//                                  table, shares of every hit, stitching of the two grids. No beam-bunch time is used:
//                                  every shower keeps its own time, and the photon timing cut of the analysis keeps the
//                                  showers in time with the event's RF bunch, as for the default showers
//   DECALShower_factory_ILRECO     the crystal showers of that list as DECALShower:ILRECO
//   DFCALShower_factory_ILRECO     the glass showers as DFCALShower:ILRECO; a joined shower is in the list of the grid that
//                                  holds most of its energy
// Every shower carries an ilreco::DShowerHitShares and a cluster with its hits (DParticleID reads the cluster of a matched
// shower).
//
// Parameters (-PILRECO:<NAME>=<value>):
//   CALIB              energy calibration table file (.txt); "none" = raw ilreco energies and the error parametrisation
//                      below; empty (the default) = the resource named in the calibration table /ECAL/ilreco/config
//   PROFILE_DIR        folder of prof_pwo.dat and prof_lg.dat; empty (the default) = the two resources named in
//                      /ECAL/ilreco/config (keys profile_pwo, profile_lg)
//   MIN_HIT_E          hit threshold, GeV (0.010)
//   TIME_WINDOW        a time slice takes, per block, the pulse nearest its seed within this, ns (10)
//   SLICE_SEED_E       a pulse above this starts a time slice, GeV (0.030)
//   STITCH_DT          stitching 1 and 2: a crystal and a glass shower merge only if their times differ by at most this, ns (10)
//   STITCH_CALIB       stitching 2: merged energy 0 = hit sum times the scale of the grid holding most energy; 1 = each grid's
//                      hit energy times its own grid's scale, both read at the summed energy (1)
//   MIN_BLOCKS         showers with fewer blocks, after stitching, are dropped (2, as the default showers)
//   MIN_SHOWER_E       showers below this energy, after stitching and calibration, are dropped, GeV (0)
//   TIME_CORRECTION    1: shower times corrected as the default showers' are (light path from the shower depth to the
//                      back of the block, ECAL/ecal_parms and FCAL/fcal_parms; FCAL energy correction
//                      FCAL/shower_timing_correction); 0: energy-weighted hit time (1)
//   STITCHING          0 = separate grids, 1 = separate and merge, 2 = merge with the merged energy from the taken hit
//                      energies, calibrated as STITCH_CALIB says (the recommended setting); default: the table's stitching, else 1
//   MERGE_RADIUS       stitching 1 and 2: crystal and glass showers closer than this on the glass face merge, cm;
//                      default: the table's merge_radius, else 8.94
//   STITCH_MATCH       stitching 1 and 2: 0 = each crystal shower takes the nearest glass shower not yet taken;
//                      1 = each glass shower joins its nearest crystal shower; 2 = showers linked by qualifying
//                      pairs, directly or through other showers, join (2)
//   FLAG_JOINED        1 = joined showers carry isNearBorder, so DNeutralShower may join them again (0)
//   FLAG_POSITION      isNearBorder by position, with the default factories' rules: 0 = never, 1 = without stitching (1),
//                      2 = also on the showers stitching left alone
//   JOIN_SPLIT         stitching 1 and 2: 1 = a crystal-glass pair joins only when the smaller piece's share of the energy
//                      is at most JOIN_TOL * 0.5 * exp(-(d - JOIN_D0) / JOIN_LAMBDA), d the distance on the glass face
//                      (what one shower leaks across the line at that distance); 0 = distance and time only (1)
//   JOIN_D0, JOIN_LAMBDA, JOIN_TOL   the constants of that test (cm, cm, factor; 3.625, 1.8, 2)
//   SPLIT_CRYSTAL, SPLIT_GLASS   the library's second-order two-gamma split of each cluster peak, per grid: accepted when
//                      chi2/ndof improves by more than this and the pair passes the invariant-mass cut; < 0 = off
//   ZCAL               target-to-calorimeter distance of that mass cut (default 573; d of the cut is in blocks; no effect with the split off)
//
// Calibration table /ECAL/ilreco/config (one row, run-ranged like every constant): profile_pwo, profile_lg, calib
// (resource names, read through the resource manager; calib may be "none"), stitching, merge_radius. A parameter given
// on the command line replaces the table's value.
#ifndef _IlrecoFactories_h_
#define _IlrecoFactories_h_

#include <JANA/JFactoryT.h>

#include <ECAL/DECALShower.h>
#include <FCAL/DFCALShower.h>

#include <memory>
#include <string>
#include <vector>

#include "DIlrecoShower.h"
#include "IlrecoGrid.h"

class DIlrecoShower_factory : public JFactoryT<ilreco::DIlrecoShower> {
public:
    DIlrecoShower_factory() { SetFactoryFlag(REGENERATE); }
    void Init() override;
    void BeginRun(const std::shared_ptr<const JEvent>& event) override;
    void Process(const std::shared_ptr<const JEvent>& event) override;

    struct CalibBin { double logE, scale, sigma_E_rel, sigma_x_cm; };
    struct Grid {
        int detector;                              // 1 crystals, 2 glass
        int n_cols, n_rows;
        std::unique_ptr<ilreco::IlrecoGrid> ilreco;
        std::string profile;                       // profile file the grid was built with
        std::vector<double> centre_x, centre_y;    // block centre per (row, col), cm
        double pitch_x = 0, pitch_y = 0;           // cm per cell
        std::vector<unsigned char> exists;         // cell mask of the run
        std::vector<unsigned char> built_exists;   // cell mask the grid was built with
        std::vector<unsigned char> bad;            // CCDB bad blocks of the run
        double face_z, depth_a, depth_b;           // z = face + a + b ln(E/GeV)
        double front_z = 0;                        // the detector's front face from the geometry of the run, cm
        double length = 0;                         // block length, cm: crystals 20, glass 45 (as the default shower factories)
        double c_eff = 0;                          // light speed in the block, cm/ns, from ECAL/ecal_parms or FCAL/fcal_parms
        double tpoly[5] = {0, 0, 0, 0, 0};         // glass: time correction polynomial in E, FCAL/shower_timing_correction
        double stoch, constant, noise, pos_p0, pos_p1, time_ns;   // errors without calibration
        std::vector<CalibBin> calib;
    };

    // time slices per grid: the strongest unused pulse above SLICE_SEED_E is a seed; the slice takes, in every block with
    // an unused pulse within TIME_WINDOW of the seed, the pulse nearest the seed; repeat. Pulses above MIN_HIT_E in good,
    // existing blocks. Each slice holds at most one pulse per block, as ilreco needs.
    struct BlockHit { int row, col; double E, t; const JObject* source; };
    void SelectSlices(const std::shared_ptr<const JEvent>& event, std::vector<std::vector<BlockHit>> slices[2]) const;

private:
    std::string CALIB, PROFILE_DIR;
    double MIN_HIT_E = 0.010, TIME_WINDOW = 10.0, MERGE_RADIUS = -1;   // MERGE_RADIUS < 0: from the table, else 8.94
    double SLICE_SEED_E = 0.030;
    // border pairs of one photon: 98.5% of the crystal-glass pairs merged by the one-window rule lie within 10 ns
    // (crystal time 1.2 ns earlier at the median; run 132404); beyond that the pair comes from two time slices
    double STITCH_DT = 10.0;
    int STITCH_CALIB = 1;   // stitching 2: 0 one scale (grid holding most energy); 1 each grid part with its own scale
    int STITCHING = -1;                     // < 0: from the table, else 1
    // which crystal and glass showers join (see Init): a photon at the border can leave several pieces in either grid, and
    // 2 (linked groups) leaves the fewest pieces beside joined showers. README.md, Joined showers, has the comparison
    int STITCH_MATCH = 2;
    // in reconstruction isNearBorder is used only by DNeutralShower, which joins a flagged crystal shower into a flagged glass shower
    // within 8.94 cm (no time cut); stitched showers are already joined
    int FLAG_JOINED = 0;
    int FLAG_POSITION = 1;
    // energy-split test of a crystal-glass pair (stitching 1 and 2): a single photon at the line leaks less into the
    // other detector the farther its pieces lie apart; the smaller piece's share of the pair energy must not exceed
    // JOIN_TOL * 0.5 * exp(-(d - JOIN_D0) / JOIN_LAMBDA) at distance d (cm on the glass face). 0 = distance only.
    // Defaults tuned on 14 775 simulated crystal-glass pairs (one photon or two): D0 3.625 cm, LAMBDA 1.8 cm; TOL 2 is the
    // value that keeps single photons at the line unchanged (at 1, 1.3-1.6% of them get a second shower; at 2, 0.2% as without the test)
    int JOIN_SPLIT = 1;
    // the library's two-gamma split of each cluster peak per grid (chi2/ndof improvement threshold; negative = off)
    // and the target-to-calorimeter distance in its invariant-mass cut (572.6 cm crystal face, 560.3 cm glass face +
    // shower depth)
    double SPLIT_CRYSTAL = -1, SPLIT_GLASS = -1, ZCAL = 573;
    double JOIN_D0 = 3.625, JOIN_LAMBDA = 1.8, JOIN_TOL = 2.0;
    // same time convention as the default showers, so tracking, matching and the RF bunch read the same times under
    // DEFTAG (without it ILRECO times were 1.4 ns / 2.2 ns later; run 132404)
    bool TIME_CORRECTION = true;
    // as the default showers (ECAL cluster candidates of 2 or more hits, FCAL:MIN_CLUSTER_BLOCK_COUNT 2): single-block
    // showers, mostly pile-up, otherwise win the neutral-shower vote of DEventRFBunch under DEFTAG (run 132404)
    int MIN_BLOCKS = 2;
    double MIN_SHOWER_E = 0.0;              // GeV; the default showers drop showers below 50 MeV (ECAL/FCAL:SHOWER_ENERGY_THRESHOLD)
    Grid m_grid[2];
    int m_run = -1;
    int m_stitching = 1;                    // of the current run: STITCHING and MERGE_RADIUS, else the table
    double m_merge_radius = 8.94;
    std::string m_profile_file[2];          // crystals, glass
    // the settings of a run, read at every new run: parameters, else /ECAL/ilreco/config through the resource manager
    void Configure(const std::shared_ptr<const JEvent>& event);
    static void ReadCalibFile(const std::string& path, Grid grids[2]);
};

// DECALShower:ILRECO and DFCALShower:ILRECO from the DIlrecoShower list
class DECALShower_factory_ILRECO : public JFactoryT<DECALShower> {
public:
    DECALShower_factory_ILRECO() { SetTag("ILRECO"); SetFactoryFlag(REGENERATE); }
    void Process(const std::shared_ptr<const JEvent>& event) override;
};
class DFCALShower_factory_ILRECO : public JFactoryT<DFCALShower> {
public:
    DFCALShower_factory_ILRECO() { SetTag("ILRECO"); SetFactoryFlag(REGENERATE); }
    void Process(const std::shared_ptr<const JEvent>& event) override;
};

#endif
