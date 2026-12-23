#include "IlrecoFactories.h"

#include <JANA/JEvent.h>
#include <DANA/DEvent.h>

#include <ECAL/DECALCluster.h>
#include <ECAL/DECALGeometry.h>
#include <ECAL/DECALHit.h>
#include <FCAL/DFCALCluster.h>
#include <FCAL/DFCALGeometry.h>
#include <FCAL/DFCALHit.h>
#include <JANA/Calibrations/JCalibrationManager.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <sstream>

#include "DShowerHitShares.h"

using ilreco::DIlrecoShower;

namespace {
constexpr double kTargetZ = 64.95;      // target centre, cm: the line along which stitching carries positions
constexpr double kSigmaZ = 2.0;         // z error of an ilreco shower, cm (no measurement; placeholder for the fit)

double Interp(const std::vector<DIlrecoShower_factory::CalibBin>& tab, double logE, double DIlrecoShower_factory::CalibBin::*field) {
    // linear interpolation between the bins; outside the table, the value of the nearest end bin
    if (logE <= tab.front().logE) return tab.front().*field;
    if (logE >= tab.back().logE) return tab.back().*field;
    for (size_t i = 1; i < tab.size(); ++i)
        if (logE < tab[i].logE) {
            const double w = (logE - tab[i - 1].logE) / (tab[i].logE - tab[i - 1].logE);
            return tab[i - 1].*field * (1 - w) + tab[i].*field * w;
        }
    return tab.back().*field;
}
}  // namespace

//------------------------------------------------------------------------------------------------------------------
// DIlrecoShower: the reconstruction
//------------------------------------------------------------------------------------------------------------------
void DIlrecoShower_factory::Init() {
    auto app = GetApplication();
    app->SetDefaultParameter("ILRECO:CALIB", CALIB, "calibration table file (.txt: grid, log E, scale, sigma E/E, sigma x); none = raw energies; empty = from /ECAL/ilreco/config");
    app->SetDefaultParameter("ILRECO:PROFILE_DIR", PROFILE_DIR, "folder of ilreco's prof_pwo.dat and prof_lg.dat; empty = from /ECAL/ilreco/config");
    app->SetDefaultParameter("ILRECO:MIN_HIT_E", MIN_HIT_E, "hit threshold, GeV");
    app->SetDefaultParameter("ILRECO:TIME_WINDOW", TIME_WINDOW, "a time slice takes, per block, the pulse nearest its seed within this, ns");
    app->SetDefaultParameter("ILRECO:SLICE_SEED_E", SLICE_SEED_E, "a pulse above this starts a time slice, GeV");
    app->SetDefaultParameter("ILRECO:STITCH_CALIB", STITCH_CALIB, "stitching 2: merged energy 0 = hit sum times the scale of the grid holding most energy; 1 = each grid part times its own scale, read at the summed energy");
    app->SetDefaultParameter("ILRECO:STITCH_DT", STITCH_DT, "stitching 1 and 2: a crystal and a glass shower merge only if their times differ by at most this, ns");
    app->SetDefaultParameter("ILRECO:MIN_BLOCKS", MIN_BLOCKS, "showers with fewer blocks (after stitching) are dropped");
    app->SetDefaultParameter("ILRECO:MIN_SHOWER_E", MIN_SHOWER_E, "showers below this energy (after stitching and calibration) are dropped, GeV");
    app->SetDefaultParameter("ILRECO:TIME_CORRECTION", TIME_CORRECTION, "1: shower times corrected as the default showers' are (depth to the back of the block; FCAL energy polynomial); 0: energy-weighted hit time");
    app->SetDefaultParameter("ILRECO:STITCHING", STITCHING, "0 separate grids, 1 separate and merge, 2 merge with the energy from the taken hit energies");
    app->SetDefaultParameter("ILRECO:MERGE_RADIUS", MERGE_RADIUS, "stitching 1 and 2: merge distance on the glass face, cm");
    app->SetDefaultParameter("ILRECO:STITCH_MATCH", STITCH_MATCH, "stitching 1 and 2: 0 each crystal shower takes the nearest glass shower not yet taken; 1 each glass shower joins its nearest crystal shower; 2 showers linked by qualifying pairs, directly or through others, join");
    app->SetDefaultParameter("ILRECO:FLAG_JOINED", FLAG_JOINED, "1: joined showers carry isNearBorder (DNeutralShower may join them again); 0: they do not");
    app->SetDefaultParameter("ILRECO:SPLIT_CRYSTAL", SPLIT_CRYSTAL, "crystals: the library's two-gamma split of each cluster peak, accepted when chi2/ndof improves by more than this; negative = off");
    app->SetDefaultParameter("ILRECO:SPLIT_GLASS", SPLIT_GLASS, "lead glass: the same split; negative = off");
    app->SetDefaultParameter("ILRECO:ZCAL", ZCAL, "target-to-calorimeter distance in the split's invariant-mass cut: sqrt(E1*E2)*d > 1.7e-3*ZCAL, d in blocks (no effect with the split off)");
    app->SetDefaultParameter("ILRECO:JOIN_SPLIT", JOIN_SPLIT, "stitching 1 and 2: 1 = a crystal-glass pair joins only if the smaller piece's energy share is at most JOIN_TOL*0.5*exp(-(d-JOIN_D0)/JOIN_LAMBDA); 0 = distance and time only");
    app->SetDefaultParameter("ILRECO:JOIN_D0", JOIN_D0, "energy-split test: distance at which one shower leaks half, cm");
    app->SetDefaultParameter("ILRECO:JOIN_LAMBDA", JOIN_LAMBDA, "energy-split test: fall of the leaked share with distance, cm");
    app->SetDefaultParameter("ILRECO:JOIN_TOL", JOIN_TOL, "energy-split test: allowed factor over the leaked share");
    app->SetDefaultParameter("ILRECO:FLAG_POSITION", FLAG_POSITION, "isNearBorder by position, as the default factories: 0 never; 1 without stitching; 2 also on showers stitching left alone");
    auto check = [](const char* name, int value, int low, int high) {
        if (value < low || value > high)
            throw JException(std::string("ILRECO:") + name + " must be " + std::to_string(low) + " to " + std::to_string(high) +
                             ", not " + std::to_string(value));
    };
    if (STITCHING >= 0) check("STITCHING", STITCHING, 0, 2);   // below 0: from the table
    check("STITCH_MATCH", STITCH_MATCH, 0, 2);
    check("STITCH_CALIB", STITCH_CALIB, 0, 1);
    check("JOIN_SPLIT", JOIN_SPLIT, 0, 1);
    check("FLAG_JOINED", FLAG_JOINED, 0, 1);
    check("FLAG_POSITION", FLAG_POSITION, 0, 2);
    // constants of the method (crystal and glass grids)
    m_grid[0].detector = 1; m_grid[0].n_cols = m_grid[0].n_rows = 40; m_grid[0].face_z = 637.54; m_grid[0].depth_a = 4.0; m_grid[0].depth_b = 0.9;
    m_grid[0].stoch = 0.025; m_grid[0].constant = 0.010; m_grid[0].noise = 0.010; m_grid[0].pos_p0 = 0.15; m_grid[0].pos_p1 = 0.03; m_grid[0].time_ns = 0.3;
    m_grid[1].detector = 2; m_grid[1].n_cols = m_grid[1].n_rows = 59; m_grid[1].face_z = 625.25; m_grid[1].depth_a = 12.0; m_grid[1].depth_b = 3.0;
    m_grid[1].stoch = 0.060; m_grid[1].constant = 0.020; m_grid[1].noise = 0.020; m_grid[1].pos_p0 = 0.20; m_grid[1].pos_p1 = 0.04; m_grid[1].time_ns = 0.5;
}

void DIlrecoShower_factory::ReadCalibFile(const std::string& path, Grid grids[2]) {
    std::ifstream in(path);
    if (!in) throw JException("ILRECO: cannot read calibration " + path);
    for (int d = 0; d < 2; ++d) grids[d].calib.clear();
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string grid; CalibBin b;
        if (!(ss >> grid >> b.logE >> b.scale >> b.sigma_E_rel >> b.sigma_x_cm))
            throw JException("ILRECO: bad line in calibration " + path + ": " + line);
        grids[grid == "glass" ? 1 : 0].calib.push_back(b);
    }
    if (grids[0].calib.empty() || grids[1].calib.empty()) throw JException("ILRECO: calibration lacks a grid: " + path);
}

void DIlrecoShower_factory::Configure(const std::shared_ptr<const JEvent>& event) {
    std::map<std::string, std::string> cfg;
    const bool need_table = PROFILE_DIR.empty() || CALIB.empty() || STITCHING < 0 || MERGE_RADIUS < 0;
    if (need_table && DEvent::GetCalib(event, "/ECAL/ilreco/config", cfg) && (PROFILE_DIR.empty() || CALIB.empty()))
        throw JException("ILRECO: no /ECAL/ilreco/config in the calibration database for run " + std::to_string(event->GetRunNumber()) +
                         "; give -PILRECO:PROFILE_DIR and -PILRECO:CALIB");
    auto resource = [&](const std::string& key) {
        auto it = cfg.find(key);
        if (it == cfg.end() || it->second.empty()) throw JException("ILRECO: /ECAL/ilreco/config has no " + key);
        return it->second == "none" ? std::string("none") : DEvent::GetJResource(event)->GetResource(it->second);
    };
    if (PROFILE_DIR.empty()) { m_profile_file[0] = resource("profile_pwo"); m_profile_file[1] = resource("profile_lg"); }
    else { m_profile_file[0] = PROFILE_DIR + "/prof_pwo.dat"; m_profile_file[1] = PROFILE_DIR + "/prof_lg.dat"; }
    const std::string calib = CALIB.empty() ? resource("calib") : CALIB;
    if (calib != "none") ReadCalibFile(calib, m_grid);
    else for (Grid& g : m_grid) g.calib.clear();
    auto number = [&](const std::string& key, double fallback, double low, double high) {
        auto it = cfg.find(key);
        if (it == cfg.end()) return fallback;
        std::istringstream ss(it->second);
        double v;
        if (!(ss >> v) || !(v >= low && v <= high))
            throw JException("ILRECO: /ECAL/ilreco/config has " + key + " = \"" + it->second + "\" for run " +
                             std::to_string(event->GetRunNumber()));
        return v;
    };
    m_stitching = STITCHING >= 0 ? STITCHING : (int)number("stitching", 1, 0, 2);
    m_merge_radius = MERGE_RADIUS >= 0 ? MERGE_RADIUS : number("merge_radius", 8.94, 0, 1e6);
    jout << "ILRECO: run " << event->GetRunNumber() << ": stitching " << m_stitching << ", merge radius " << m_merge_radius
         << " cm, profiles " << m_profile_file[0] << " " << m_profile_file[1] << ", calibration " << calib << jendl;
}

void DIlrecoShower_factory::BeginRun(const std::shared_ptr<const JEvent>& event) {
    if (event->GetRunNumber() == m_run) return;
    Configure(event);   // every run: the table may name another calibration or profile for it
    const DECALGeometry* egeom = nullptr;
    const DFCALGeometry* fgeom = nullptr;
    { std::vector<const DECALGeometry*> g; event->Get(g); if (!g.empty()) egeom = g[0]; }
    { std::vector<const DFCALGeometry*> g; event->Get(g); if (!g.empty()) fgeom = g[0]; }
    if (!egeom || !fgeom) throw JException("ILRECO: no calorimeter geometry");
    for (Grid& g : m_grid) {
        g.front_z = g.detector == 1 ? egeom->insertFrontZ() : fgeom->fcalFrontZ();
        const int n = g.n_cols * g.n_rows;
        g.centre_x.assign(n, 0); g.centre_y.assign(n, 0); g.exists.assign(n, 0); g.bad.assign(n, 0);
        for (int row = 0; row < g.n_rows; ++row)
            for (int col = 0; col < g.n_cols; ++col) {
                DVector2 p = g.detector == 1 ? egeom->positionOnFace(row, col) : fgeom->positionOnFace(row, col);
                g.centre_x[row * g.n_cols + col] = p.X(); g.centre_y[row * g.n_cols + col] = p.Y();
                // crystals: the 2 x 2 beam hole (rows and columns 19-20) is missing; glass: the geometry's active blocks
                g.exists[row * g.n_cols + col] = g.detector == 1 ? !(row >= 19 && row <= 20 && col >= 19 && col <= 20) : fgeom->isBlockActive(row, col);
            }
        const int mid = g.n_rows / 2;
        g.pitch_x = (g.centre_x[mid * g.n_cols + g.n_cols - 1] - g.centre_x[mid * g.n_cols]) / (g.n_cols - 1);
        g.pitch_y = (g.centre_y[(g.n_rows - 1) * g.n_cols + mid] - g.centre_y[mid]) / (g.n_rows - 1);
        const std::string& profile = m_profile_file[g.detector - 1];
        if (!g.ilreco || g.profile != profile || g.built_exists != g.exists) {   // the library copies the cell mask
            const double split = g.detector == 1 ? SPLIT_CRYSTAL : SPLIT_GLASS;
            g.ilreco = std::make_unique<ilreco::IlrecoGrid>(g.detector == 2, g.n_cols, g.n_rows, profile, g.exists, 0.010, split, ZCAL);
            g.profile = profile; g.built_exists = g.exists;
        }
    }
    // bad blocks of the run, as the event record flags them
    std::vector<double> ecal_bad, fcal_quality;
    if (!DEvent::GetCalib(event, "/ECAL/bad_block", ecal_bad) && ecal_bad.size() == 1600)
        for (size_t ch = 0; ch < ecal_bad.size(); ++ch) m_grid[0].bad[ch] = ecal_bad[ch] > 0.5;   // ch = row*40 + column
    if (!DEvent::GetCalib(event, "/FCAL/block_quality", fcal_quality))
        for (size_t ch = 0; ch < fcal_quality.size() && ch < (size_t)DFCALGeometry::kMaxChannels; ++ch) {
            if (!fgeom->isBlockActive((int)ch)) continue;
            int q = (int)std::lround(fcal_quality[ch]);
            if (q == 1 || q == 2) m_grid[1].bad[fgeom->row((int)ch) * 59 + fgeom->column((int)ch)] = 1;
        }
    // time corrections of the default shower factories (DECALShower_factory, DFCALShower_factory)
    {
        auto jcalib = event->GetJApplication()->GetService<JCalibrationManager>()->GetJCalibration(event->GetRunNumber());
        std::map<std::string, double> ep, fp, tc;
        jcalib->Get("ECAL/ecal_parms", ep);
        jcalib->Get("FCAL/fcal_parms", fp);
        jcalib->Get("FCAL/shower_timing_correction", tc);
        if (TIME_CORRECTION && (!ep.count("ECAL_C_EFFECTIVE") || !fp.count("FCAL_C_EFFECTIVE")))
            throw JException("ILRECO: no ECAL_C_EFFECTIVE or FCAL_C_EFFECTIVE for run " + std::to_string(event->GetRunNumber()));
        m_grid[0].length = 20.0; m_grid[0].c_eff = ep["ECAL_C_EFFECTIVE"];
        m_grid[1].length = 45.0; m_grid[1].c_eff = fp["FCAL_C_EFFECTIVE"];
        for (int i = 0; i < 5; ++i) { m_grid[0].tpoly[i] = 0; m_grid[1].tpoly[i] = tc["P" + std::to_string(i)]; }
    }
    m_run = event->GetRunNumber();   // only once the run's setup is complete: a throw above leaves it to be done again
}

void DIlrecoShower_factory::SelectSlices(const std::shared_ptr<const JEvent>& event, std::vector<std::vector<BlockHit>> slices[2]) const {
    // Every pulse above MIN_HIT_E in a good, existing block; no beam-bunch time is used. ILRECO's fit needs one energy
    // per block, so the pulses of a detector are cut into time slices, each clustered on its own: the photon timing cut
    // of the analysis later keeps the showers in time with the event's RF bunch, as for the default (island) showers.
    std::vector<const DECALHit*> eh; std::vector<const DFCALHit*> fh;
    event->Get(eh); event->Get(fh);
    auto good = [&](int d, int row, int col) {
        const Grid& g = m_grid[d];
        if (row < 0 || row >= g.n_rows || col < 0 || col >= g.n_cols) return false;
        const int cell = row * g.n_cols + col;
        return !g.bad[cell] && g.exists[cell];
    };
    std::vector<BlockHit> pulses[2];
    for (auto h : eh) if (h->E >= MIN_HIT_E && good(0, h->row, h->column)) pulses[0].push_back({h->row, h->column, h->E, h->t, h});
    for (auto h : fh) if (h->E >= MIN_HIT_E && good(1, h->row, h->column)) pulses[1].push_back({h->row, h->column, h->E, h->t, h});
    for (int d = 0; d < 2; ++d) {
        std::vector<BlockHit>& P = pulses[d];
        // a fixed order, so that equal energies or equal distances in time are resolved the same way in every job
        std::sort(P.begin(), P.end(), [](const BlockHit& a, const BlockHit& b) {
            return a.row != b.row ? a.row < b.row : a.col != b.col ? a.col < b.col : a.t != b.t ? a.t < b.t : a.E > b.E;
        });
        std::vector<char> used(P.size(), 0);
        while (true) {
            // 1. the seed: the strongest unused pulse above SLICE_SEED_E
            int seed = -1;
            for (size_t i = 0; i < P.size(); ++i)
                if (!used[i] && P[i].E > SLICE_SEED_E && (seed < 0 || P[i].E > P[seed].E)) seed = (int)i;
            if (seed < 0) break;   // pulses below SLICE_SEED_E that joined no slice are left out
            // 2. per block, the unused pulse nearest the seed in time, within TIME_WINDOW (equal distance: the higher energy)
            const double ts = P[seed].t;
            std::map<std::pair<int, int>, int> pick;   // ordered by (row, col): ilreco gets the hits in this order
            for (size_t i = 0; i < P.size(); ++i) {
                if (used[i] || std::fabs(P[i].t - ts) > TIME_WINDOW) continue;
                auto it = pick.find({P[i].row, P[i].col});
                if (it == pick.end()) { pick[{P[i].row, P[i].col}] = (int)i; continue; }
                const double dt = std::fabs(P[i].t - ts), dt_old = std::fabs(P[it->second].t - ts);
                if (dt < dt_old || (dt == dt_old && P[i].E > P[it->second].E)) it->second = (int)i;
            }
            // 3. the slice; its pulses are used, the other pulses of its blocks stay for later slices
            std::vector<BlockHit> slice;
            for (auto& [key, i] : pick) { used[i] = 1; slice.push_back(P[i]); }
            slices[d].push_back(std::move(slice));
        }
    }
}

void DIlrecoShower_factory::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<std::vector<BlockHit>> slices[2];
    SelectSlices(event, slices);

    // ---- ilreco per grid and time slice, shares, calibration ------------------------------------------------------
    std::vector<DIlrecoShower*> showers[2];
    for (int d = 0; d < 2; ++d)
    for (const std::vector<BlockHit>& hits : slices[d]) {
        Grid& g = m_grid[d];
        if (hits.empty()) continue;
        std::vector<ilreco::IlrecoGrid::Hit> in;
        for (auto& h : hits) in.push_back({h.col, h.row, h.E});
        auto clusters = g.ilreco->Reconstruct(in);
        // shares: E_k f(offset) normalised over the clusters of the grid
        std::vector<std::vector<double>> weight(hits.size(), std::vector<double>(clusters.size(), 0.0));
        for (size_t i = 0; i < hits.size(); ++i) {
            double norm = 0;
            for (size_t k = 0; k < clusters.size(); ++k) {
                weight[i][k] = clusters[k].energy * g.ilreco->ProfileFraction(hits[i].col - clusters[k].x, hits[i].row - clusters[k].y);
                norm += weight[i][k];
            }
            for (size_t k = 0; k < clusters.size(); ++k) weight[i][k] = norm > 0 ? weight[i][k] / norm : 0.0;
        }
        for (size_t k = 0; k < clusters.size(); ++k) {
            auto* s = new DIlrecoShower();
            s->detector = g.detector;
            double E = clusters[k].energy;
            // cell units to cm: centre of the nearest cell plus the offset times the pitch
            const int c = std::clamp((int)std::lround(clusters[k].x), 0, g.n_cols - 1), r = std::clamp((int)std::lround(clusters[k].y), 0, g.n_rows - 1);
            s->x = g.centre_x[r * g.n_cols + c] + (clusters[k].x - c) * g.pitch_x;
            s->y = g.centre_y[r * g.n_cols + c] + (clusters[k].y - r) * g.pitch_y;
            const double pitch = 0.5 * (std::fabs(g.pitch_x) + std::fabs(g.pitch_y));
            const double le = std::log(std::max(E, 1e-3));
            if (!g.calib.empty()) {
                E *= Interp(g.calib, le, &CalibBin::scale);
                s->sigma_E = E * Interp(g.calib, le, &CalibBin::sigma_E_rel);
                s->sigma_x = Interp(g.calib, le, &CalibBin::sigma_x_cm);
            } else {
                const double e = std::max(E, 1e-3);
                s->sigma_E = e * std::sqrt(std::pow(g.stoch / std::sqrt(e), 2) + g.constant * g.constant + std::pow(g.noise / e, 2));
                s->sigma_x = pitch * (g.pos_p0 / std::sqrt(e) + g.pos_p1);
            }
            s->E = E;
            s->z = g.face_z + g.depth_a + g.depth_b * std::log(std::max(clusters[k].energy, 1e-3));
            s->sigma_t = g.time_ns / std::sqrt(std::max(clusters[k].energy, 0.05));
            s->nBlocks = clusters[k].size;
            double wsum = 0, tsum = 0;
            for (size_t i = 0; i < hits.size(); ++i) {
                const double taken = weight[i][k] * hits[i].E;
                if (taken <= 0) continue;
                s->hits.push_back({g.detector, hits[i].row, hits[i].col, taken, hits[i].source});
                wsum += taken; tsum += taken * hits[i].t;
            }
            s->t = wsum > 0 ? tsum / wsum : NAN;
            if (TIME_CORRECTION && !std::isnan(s->t)) {
                // as the default showers: the hit times are times at the back of the block; subtract the light path from
                // the shower depth to the back, then (glass) add the energy-dependent offset
                const double depth = s->z - g.face_z;
                s->t -= (g.length - depth) / g.c_eff;
                double p = 1;
                for (int i = 0; i < 5; ++i) { s->t += g.tpoly[i] * p; p *= E; }
            }
            showers[d].push_back(s);
        }
    }

    // ---- stitching 1 and 2: crystal and glass showers of one photon at the border become one shower -----------------
    if (m_stitching == 1 || m_stitching == 2) {
        // a crystal-glass pair qualifies when closer than MERGE_RADIUS on the glass face (positions projected along the
        // line from the target), within STITCH_DT and, with JOIN_SPLIT 1, sharing their energy as one shower does
        constexpr double no_pair = std::numeric_limits<double>::infinity();
        const double z_face = m_grid[1].face_z;
        const size_t nE = showers[0].size(), nG = showers[1].size();
        auto dist = [&](const DIlrecoShower* e, const DIlrecoShower* g) {
            if (!(std::fabs(e->t - g->t) <= STITCH_DT)) return no_pair;   // other time slices (or a shower without a time)
            const double se = (z_face - kTargetZ) / (e->z - kTargetZ), sg = (z_face - kTargetZ) / (g->z - kTargetZ);
            const double d = std::hypot(e->x * se - g->x * sg, e->y * se - g->y * sg);
            if (JOIN_SPLIT == 1 && e->E + g->E > 0) {
                // a single shower leaks this share across the line at distance d; a larger share means two photons
                const double share = std::min(e->E, g->E) / (e->E + g->E);
                if (share > JOIN_TOL * 0.5 * std::exp(-(d - JOIN_D0) / JOIN_LAMBDA)) return no_pair;
            }
            return d;
        };
        // group[k]: index of the group of crystal shower k (k < nE) or glass shower k - nE; -1 = alone
        std::vector<int> group(nE + nG, -1);
        if (STITCH_MATCH == 0) {
            // each crystal shower in turn takes the nearest glass shower not yet taken
            for (size_t ei = 0; ei < nE; ++ei) {
                int best = -1; double best_d = m_merge_radius;
                for (size_t gi = 0; gi < nG; ++gi) {
                    if (group[nE + gi] >= 0) continue;
                    const double d = dist(showers[0][ei], showers[1][gi]);
                    if (d < best_d) { best = (int)gi; best_d = d; }
                }
                if (best >= 0) group[ei] = group[nE + best] = (int)ei;
            }
        } else if (STITCH_MATCH == 1) {
            // each glass shower goes to its nearest crystal shower; a crystal shower takes all that go to it
            for (size_t gi = 0; gi < nG; ++gi) {
                int best = -1; double best_d = m_merge_radius;
                for (size_t ei = 0; ei < nE; ++ei) {
                    const double d = dist(showers[0][ei], showers[1][gi]);
                    if (d < best_d) { best = (int)ei; best_d = d; }
                }
                if (best >= 0) group[best] = group[nE + gi] = best;
            }
        } else {
            // linked groups: every qualifying pair links its two showers; showers linked directly or through others join
            // (the pair tests hold per link: two pieces can join through a third although their own pair fails a test)
            std::vector<int> up(nE + nG);
            for (size_t k = 0; k < up.size(); ++k) up[k] = (int)k;
            std::function<int(int)> root = [&](int k) { return up[k] == k ? k : up[k] = root(up[k]); };
            std::vector<bool> linked(nE + nG, false);
            for (size_t ei = 0; ei < nE; ++ei)
                for (size_t gi = 0; gi < nG; ++gi)
                    if (dist(showers[0][ei], showers[1][gi]) < m_merge_radius) {
                        up[root((int)ei)] = root((int)(nE + gi)); linked[ei] = linked[nE + gi] = true;
                    }
            for (size_t k = 0; k < up.size(); ++k) if (linked[k]) group[k] = root((int)k);
        }
        std::map<int, std::vector<DIlrecoShower*>> parts;   // crystal pieces first, then glass, in list order
        for (size_t k = 0; k < nE + nG; ++k)
            if (group[k] >= 0) parts[group[k]].push_back(k < nE ? showers[0][k] : showers[1][k - nE]);
        std::vector<DIlrecoShower*> kept[2];
        for (size_t k = 0; k < nE + nG; ++k) if (group[k] < 0) kept[k < nE ? 0 : 1].push_back(k < nE ? showers[0][k] : showers[1][k - nE]);
        for (auto& [id, P] : parts) {
            double E = 0, glass_E = 0;
            for (auto* p : P) { E += p->E; if (p->detector == 2) glass_E += p->E; }
            auto* m = new DIlrecoShower();
            m->detector = E - glass_E >= glass_E ? 1 : 2;   // the grid holding most of the energy
            m->merged = true; m->E = E; m->near_border = FLAG_JOINED;
            double var_E = 0, var_x = 0;
            m->sigma_t = P[0]->sigma_t;
            for (auto* p : P) {
                const double w = p->E / E;
                m->x += w * p->x; m->y += w * p->y; m->z += w * p->z; m->t += w * p->t;   // every linked shower has a time
                var_E += p->sigma_E * p->sigma_E; var_x += std::pow(w * p->sigma_x, 2);
                m->sigma_t = std::min(m->sigma_t, p->sigma_t);
                m->nBlocks += p->nBlocks;
                m->hits.insert(m->hits.end(), p->hits.begin(), p->hits.end());
            }
            m->sigma_E = std::sqrt(var_E); m->sigma_x = std::sqrt(var_x);
            if (m_stitching == 2) {
                // stitching 2: each grid's containment correction counts the other detector as a hole, so the merged
                // energy is built from the hit energies the showers take: STITCH_CALIB 1 (default) scales each grid's part with
                // its own scale read at the summed energy; 0 scales the sum once with the grid holding most energy
                double raw = 0, raw_det[2] = {0, 0};
                for (auto& h : m->hits) { raw += h.energy; raw_det[h.detector == 2 ? 1 : 0] += h.energy; }
                const double lraw = std::log(std::max(raw, 1e-3));
                const Grid& mg = m_grid[m->detector - 1];
                if (STITCH_CALIB == 1 && !m_grid[0].calib.empty() && !m_grid[1].calib.empty())
                    // each grid's scale holds for showers inside that grid: a scale fitted on crystal showers applied to glass
                    // hits (or the reverse) moves the energy by the ratio of the two scales, ~15% near 9 GeV
                    m->E = raw_det[0] * Interp(m_grid[0].calib, lraw, &CalibBin::scale) + raw_det[1] * Interp(m_grid[1].calib, lraw, &CalibBin::scale);
                else
                    m->E = mg.calib.empty() ? raw : raw * Interp(mg.calib, lraw, &CalibBin::scale);
            }
            for (auto* p : P) delete p;
            kept[m->detector - 1].push_back(m);
        }
        showers[0] = kept[0]; showers[1] = kept[1];
    }
    // ---- isNearBorder by position, with the rules of the default factories (DECALCluster_factory: a crystal cluster
    // touching rows or columns 0 or 39; DFCALShower_factory: a glass shower whose blocks span rows and columns reaching
    // 18-40, the insert region): FLAG_POSITION 1 without stitching, 2 also on the showers stitching left alone
    if (FLAG_POSITION == 2 || (FLAG_POSITION == 1 && m_stitching != 1 && m_stitching != 2)) {
        for (int d = 0; d < 2; ++d)
            for (auto* s : showers[d]) {
                if (s->merged) continue;
                int r0 = 1000, r1 = -1, c0 = 1000, c1 = -1;
                for (auto& h : s->hits) {
                    if (h.detector != s->detector) continue;
                    r0 = std::min(r0, h.row); r1 = std::max(r1, h.row); c0 = std::min(c0, h.column); c1 = std::max(c1, h.column);
                }
                if (r1 < 0) continue;
                s->near_border = s->detector == 1 ? !(r0 > 0 && r1 < 39 && c0 > 0 && c1 < 39)
                                                  : (r1 >= 18 && r0 <= 40 && c1 >= 18 && c0 <= 40);
            }
    }
    for (int d = 0; d < 2; ++d)
        for (auto* s : showers[d]) {
            // after stitching, on the calibrated energy and the block count of the (joined) shower
            if (s->E < MIN_SHOWER_E || s->nBlocks < MIN_BLOCKS) { delete s; continue; }
            Insert(s);
        }
}

//------------------------------------------------------------------------------------------------------------------
// DECALShower:ILRECO and DFCALShower:ILRECO
//------------------------------------------------------------------------------------------------------------------
namespace {
TMatrixFSym Covariance(const DIlrecoShower* s) {
    TMatrixFSym cov(5);
    cov(0, 0) = s->sigma_E * s->sigma_E; cov(1, 1) = cov(2, 2) = s->sigma_x * s->sigma_x;
    cov(3, 3) = kSigmaZ * kSigmaZ; cov(4, 4) = s->sigma_t * s->sigma_t;
    return cov;
}

// E1/E9 and E9/E25 from the energies the shower takes, around its largest block (cells of the major grid)
void ShapeRatios(const DIlrecoShower* s, double& e1e9, double& e9e25) {
    const DIlrecoShower::Hit* top = nullptr;
    for (auto& h : s->hits) if (h.detector == s->detector && (!top || h.energy > top->energy)) top = &h;
    double e9 = 0, e25 = 0;
    if (top)
        for (auto& h : s->hits) {
            if (h.detector != s->detector) continue;
            const int dr = std::abs(h.row - top->row), dc = std::abs(h.column - top->column);
            if (dr <= 1 && dc <= 1) e9 += h.energy;
            if (dr <= 2 && dc <= 2) e25 += h.energy;
        }
    e1e9 = (top && e9 > 0) ? top->energy / e9 : 0;
    e9e25 = e25 > 0 ? e9 / e25 : 0;
}

ilreco::DShowerHitShares* Shares(const DIlrecoShower* s) {
    auto* shares = new ilreco::DShowerHitShares();
    for (auto& h : s->hits) shares->entries.push_back({h.detector, h.row, h.column, (float)h.energy});
    return shares;
}

// Showers that free their auto-delete associations (the cluster and the DShowerHitShares made below). JANA 2.4's
// ~JObject is the default destructor: only ClearAssociatedObjects() deletes the auto-delete list, and nothing in JANA
// calls it, so each shower the factory deletes at the end of the event leaked both objects
// (measured as memory growth per event). ClearAssociatedObjects() empties the list, so a JANA whose destructor does delete it frees nothing twice.
struct OwningDECALShower : public DECALShower {
    ~OwningDECALShower() override { ClearAssociatedObjects(); }
};
struct OwningDFCALShower : public DFCALShower {
    ~OwningDFCALShower() override { ClearAssociatedObjects(); }
};
}  // namespace

void DECALShower_factory_ILRECO::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<const DIlrecoShower*> list;
    event->Get(list);
    for (auto s : list) {
        if (s->detector != 1) continue;
        auto* shower = new OwningDECALShower();   // DECALShower's constructor initialises nothing: set every member
        shower->E = s->E; shower->t = s->t;
        shower->pos.SetXYZ(s->x, s->y, s->z);
        shower->ExyztCovariance.ResizeTo(5, 5); shower->ExyztCovariance = Covariance(s);
        shower->nBlocks = s->nBlocks;
        shower->isNearBorder = s->near_border;
        ShapeRatios(s, shower->E1E9, shower->E9E25);
        // DParticleID reads the cluster of a matched ECAL shower and its DECALHits
        auto* cluster = new DECALCluster();
        cluster->E = cluster->Efit = s->E; cluster->t = s->t; cluster->x = s->x; cluster->y = s->y;
        cluster->E1E9 = shower->E1E9; cluster->E9E25 = shower->E9E25; cluster->status = DECALCluster::SHOWER_FOUND;
        cluster->channel_Emax = -1; cluster->ndf = 0; cluster->chisq = 0; cluster->isNearBorder = s->near_border; cluster->nBlocks = s->nBlocks;
        for (auto& h : s->hits) if (h.detector == 1 && h.source) cluster->AddAssociatedObject(h.source);
        shower->AddAssociatedObjectAutoDelete(cluster);
        shower->AddAssociatedObjectAutoDelete(Shares(s));
        Insert(shower);
    }
}

void DFCALShower_factory_ILRECO::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<const DIlrecoShower*> list;
    event->Get(list);
    const DFCALGeometry* fgeom = nullptr;
    { std::vector<const DFCALGeometry*> g; event->Get(g); if (!g.empty()) fgeom = g[0]; }
    for (auto s : list) {
        if (s->detector != 2) continue;
        auto* shower = new OwningDFCALShower();
        const DVector3 position(s->x, s->y, s->z);
        shower->setEnergy(s->E);
        shower->setPosition(position);
        shower->setPosition_log(position);
        shower->setTime(s->t);
        shower->ExyztCovariance.ResizeTo(5, 5); shower->ExyztCovariance = Covariance(s);
        shower->setNumBlocks(s->nBlocks);
        shower->setIsNearBorder(s->near_border);
        double e1e9, e9e25; ShapeRatios(s, e1e9, e9e25);
        shower->setE1E9(e1e9); shower->setE9E25(e9e25);
        shower->setSumU(0); shower->setSumV(0);
        shower->setTimeTrack(0); shower->setDocaTrack(999);
        // track matching takes the distance of closest approach from the cluster's hits
        auto* cluster = new DFCALCluster(0);
        double cluster_E = 0;
        for (auto& h : s->hits) {
            if (h.detector != 2 || !fgeom) continue;
            const DVector2 p = fgeom->positionOnFace(h.row, h.column);
            const auto* fhit = dynamic_cast<const DFCALHit*>(h.source);   // the stock clusters pass the hit id
            cluster->addHit(fhit ? fhit->id : 0, fgeom->channel(h.row, h.column), h.energy, p.X(), p.Y(), s->t);
            cluster_E += h.energy;
        }
        cluster->setEnergy(cluster_E);
        shower->AddAssociatedObjectAutoDelete(cluster);
        shower->AddAssociatedObjectAutoDelete(Shares(s));
        Insert(shower);
    }
}
