#include "IlrecoFactories.h"

#include <JANA/JEvent.h>
#include <DANA/DEvent.h>

#include <ECAL/DECALCluster.h>
#include <ECAL/DECALGeometry.h>
#include <ECAL/DECALHit.h>
#include <FCAL/DFCALCluster.h>
#include <FCAL/DFCALGeometry.h>
#include <FCAL/DFCALHit.h>
#include <PID/DEventRFBunch.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

#include "DShowerHitShares.h"

using ilreco_ai::DIlrecoShower;

namespace {
constexpr double kTargetZ = 64.95;      // target centre, cm: the line along which stitching carries positions
constexpr double kSigmaZ = 2.0;         // z error of an ilreco shower, cm (no measurement; placeholder for the fit)

double Interp(const std::vector<DIlrecoShower_factory::CalibBin>& tab, double logE, double DIlrecoShower_factory::CalibBin::*field) {
    // np.interp: linear inside, the end values outside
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
    app->SetDefaultParameter("ILRECO:TIME_WINDOW", TIME_WINDOW, "hits within this of the detector's highest hit, ns");
    app->SetDefaultParameter("ILRECO:HIT_T_OFFSET_ECAL", HIT_T_OFFSET_ECAL, "crystal hits: the pulse nearest bunch time + this is kept per block, ns");
    app->SetDefaultParameter("ILRECO:HIT_T_OFFSET_FCAL", HIT_T_OFFSET_FCAL, "glass hits: the pulse nearest bunch time + this is kept per block, ns");
    app->SetDefaultParameter("ILRECO:STITCHING", STITCHING, "0 separate grids, 1 separate and merge");
    app->SetDefaultParameter("ILRECO:MERGE_RADIUS", MERGE_RADIUS, "stitching 1 merge distance on the glass face, cm");
    // constants of the method (crystal and glass grids)
    m_grid[0].detector = 1; m_grid[0].n_cols = m_grid[0].n_rows = 40; m_grid[0].face_z = 637.54; m_grid[0].depth_a = 4.0; m_grid[0].depth_b = 0.9;
    m_grid[0].stoch = 0.025; m_grid[0].constant = 0.010; m_grid[0].noise = 0.010; m_grid[0].pos_p0 = 0.15; m_grid[0].pos_p1 = 0.03; m_grid[0].time_ns = 0.3;
    m_grid[1].detector = 2; m_grid[1].n_cols = m_grid[1].n_rows = 59; m_grid[1].face_z = 625.25; m_grid[1].depth_a = 12.0; m_grid[1].depth_b = 3.0;
    m_grid[1].stoch = 0.060; m_grid[1].constant = 0.020; m_grid[1].noise = 0.020; m_grid[1].pos_p0 = 0.20; m_grid[1].pos_p1 = 0.04; m_grid[1].time_ns = 0.5;
}

std::vector<DIlrecoShower_factory::CalibBin> DIlrecoShower_factory::ReadCalibFile(const std::string& path, Grid grids[2], const std::string& who) {
    std::ifstream in(path);
    if (!in) throw JException(who + ": cannot read calibration " + path);
    for (int d = 0; d < 2; ++d) grids[d].calib.clear();
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string grid; CalibBin b;
        ss >> grid >> b.logE >> b.scale >> b.sigma_E_rel >> b.sigma_x_cm;
        grids[grid == "glass" ? 1 : 0].calib.push_back(b);
    }
    if (grids[0].calib.empty() || grids[1].calib.empty()) throw JException(who + ": calibration lacks a grid: " + path);
    return {};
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
    if (calib != "none") ReadCalibFile(calib, m_grid, "ILRECO");
    if (STITCHING < 0) STITCHING = cfg.count("stitching") ? std::stoi(cfg["stitching"]) : 1;
    if (MERGE_RADIUS < 0) MERGE_RADIUS = cfg.count("merge_radius") ? std::stod(cfg["merge_radius"]) : 8.94;
    jout << "ILRECO: stitching " << STITCHING << ", merge radius " << MERGE_RADIUS << " cm, profiles " << m_profile_file[0] << " "
         << m_profile_file[1] << ", calibration " << calib << jendl;
}

void DIlrecoShower_factory::BeginRun(const std::shared_ptr<const JEvent>& event) {
    if (event->GetRunNumber() == m_run) return;
    if (!m_configured) { Configure(event); m_configured = true; }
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
        if (!g.ilreco && NeedsIlreco()) g.ilreco = std::make_unique<ilreco_ai::IlrecoGrid>(g.detector == 2, g.n_cols, g.n_rows, m_profile_file[g.detector - 1], g.exists, 0.010);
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
    m_run = event->GetRunNumber();   // only once the run's setup is complete: a throw above leaves it to be done again
}

void DIlrecoShower_factory::SelectHits(const std::shared_ptr<const JEvent>& event, std::vector<BlockHit> blocks[2]) const {
    double bunch_t = 0; bool bunch_ok = false;
    { std::vector<const DEventRFBunch*> b; try { event->Get(b); } catch (...) {} if (!b.empty() && b[0]->dTimeSource != SYS_NULL) { bunch_t = b[0]->dTime; bunch_ok = true; } }
    // ---- hits: one per block (nearest the RF bunch time + flight offset, above threshold), good blocks, in time --
    {
        std::vector<const DECALHit*> eh; std::vector<const DFCALHit*> fh;
        event->Get(eh); event->Get(fh);
        std::map<std::pair<int, int>, BlockHit> best[2];   // ordered by (row, col): the order the offline route feeds ilreco
        auto offer = [&](int d, int row, int col, double E, double t, const JObject* src) {
            if (E < MIN_HIT_E) return;
            auto key = std::make_pair(row, col);
            auto it = best[d].find(key);
            // hits arrive about 20 ns after the bunch (flight time); nearest the bunch time itself kept an earlier
            // pulse of the block over the in-time one (15% of glass blocks on data have several pulses)
            const double expect = bunch_t + (d == 0 ? HIT_T_OFFSET_ECAL : HIT_T_OFFSET_FCAL);
            const double dt = bunch_ok ? std::fabs(t - expect) : 0.0;
            if (it == best[d].end()) { best[d][key] = {row, col, E, t, src}; return; }
            const double dt_old = bunch_ok ? std::fabs(it->second.t - expect) : 0.0;
            if (dt < dt_old || (dt == dt_old && E > it->second.E)) it->second = {row, col, E, t, src};
        };
        for (auto h : eh) offer(0, h->row, h->column, h->E, h->t, h);
        for (auto h : fh) offer(1, h->row, h->column, h->E, h->t, h);
        auto good = [&](int d, const BlockHit& h) {
            const Grid& g = m_grid[d];
            const int cell = h.row * g.n_cols + h.col;
            return !(h.row < 0 || h.row >= g.n_rows || h.col < 0 || h.col >= g.n_cols || g.bad[cell] || !g.exists[cell]);
        };
        // reference time per detector: its highest good hit ("detector"), the event's highest good hit ("event"), or
        // the bunch time plus the detector's flight offset ("bunch"; the "detector" rule when the event has no bunch)
        double ref_t[2] = {0, 0}, ref_E[2] = {-1, -1};
        for (int d = 0; d < 2; ++d)
            for (auto& [key, h] : best[d]) if (good(d, h) && h.E > ref_E[d]) { ref_E[d] = h.E; ref_t[d] = h.t; }
        if (m_time_rule == "event") {
            const int top = ref_E[1] > ref_E[0] ? 1 : 0;
            ref_t[0] = ref_t[1] = ref_t[top];
        } else if (m_time_rule == "bunch" && bunch_ok) {
            ref_t[0] = bunch_t + HIT_T_OFFSET_ECAL; ref_t[1] = bunch_t + HIT_T_OFFSET_FCAL;
        }
        for (int d = 0; d < 2; ++d)
            for (auto& [key, h] : best[d])
                if (good(d, h) && std::fabs(h.t - ref_t[d]) <= TIME_WINDOW) blocks[d].push_back(h);
    }

}

void DIlrecoShower_factory::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<BlockHit> blocks[2];
    SelectHits(event, blocks);

    // ---- ilreco per grid, shares, calibration ---------------------------------------------------------------------
    std::vector<DIlrecoShower*> showers[2];
    for (int d = 0; d < 2; ++d) {
        Grid& g = m_grid[d];
        if (blocks[d].empty()) continue;
        std::vector<ilreco_ai::IlrecoGrid::Hit> in;
        for (auto& h : blocks[d]) in.push_back({h.col, h.row, h.E});
        auto clusters = g.ilreco->Reconstruct(in);
        // shares: E_k f(offset) normalised over the clusters of the grid
        std::vector<std::vector<double>> weight(blocks[d].size(), std::vector<double>(clusters.size(), 0.0));
        for (size_t i = 0; i < blocks[d].size(); ++i) {
            double norm = 0;
            for (size_t k = 0; k < clusters.size(); ++k) {
                weight[i][k] = clusters[k].energy * g.ilreco->ProfileFraction(blocks[d][i].col - clusters[k].x, blocks[d][i].row - clusters[k].y);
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
            for (size_t i = 0; i < blocks[d].size(); ++i) {
                const double taken = weight[i][k] * blocks[d][i].E;
                if (taken <= 0) continue;
                s->hits.push_back({g.detector, blocks[d][i].row, blocks[d][i].col, taken, blocks[d][i].source});
                wsum += taken; tsum += taken * blocks[d][i].t;
            }
            s->t = wsum > 0 ? tsum / wsum : NAN;
            showers[d].push_back(s);
        }
    }

    // ---- stitching 1: a crystal and a glass shower close on the glass face are one shower --------------------------
    if (STITCHING == 1 || STITCHING == 2) {
        const double z_face = m_grid[1].face_z;
        std::vector<bool> used(showers[1].size(), false);
        std::vector<DIlrecoShower*> kept_ecal;
        for (DIlrecoShower* e : showers[0]) {
            const double se = (z_face - kTargetZ) / (e->z - kTargetZ);
            int best = -1; double best_d = MERGE_RADIUS;
            for (size_t gi = 0; gi < showers[1].size(); ++gi) {
                if (used[gi]) continue;
                const DIlrecoShower* g = showers[1][gi];
                const double sg = (z_face - kTargetZ) / (g->z - kTargetZ);
                const double d = std::hypot(e->x * se - g->x * sg, e->y * se - g->y * sg);
                if (d < best_d) { best = (int)gi; best_d = d; }
            }
            if (best < 0) { kept_ecal.push_back(e); continue; }
            used[best] = true;
            DIlrecoShower* g = showers[1][best];
            const double E = e->E + g->E, we = e->E / E, wg = g->E / E;
            DIlrecoShower* major = e->E >= g->E ? e : g;
            auto* m = new DIlrecoShower();
            m->detector = major->detector; m->merged = true;
            m->E = E; m->x = we * e->x + wg * g->x; m->y = we * e->y + wg * g->y; m->z = we * e->z + wg * g->z;
            if (STITCHING == 2) {
                // stitching 2: each grid's containment correction counts the other detector as a hole, so the merged
                // energy is the sum of the hit energies the two showers take, calibrated once with the major grid
                double raw = 0;
                for (auto& h : e->hits) raw += h.energy;
                for (auto& h : g->hits) raw += h.energy;
                const Grid& mg = m_grid[major->detector - 1];
                m->E = mg.calib.empty() ? raw : raw * Interp(mg.calib, std::log(std::max(raw, 1e-3)), &CalibBin::scale);
            }
            m->t = (std::isnan(e->t) ? 0 : we * e->t) + (std::isnan(g->t) ? 0 : wg * g->t);   // np.nansum
            m->sigma_E = std::hypot(e->sigma_E, g->sigma_E);
            m->sigma_x = std::sqrt(std::pow(we * e->sigma_x, 2) + std::pow(wg * g->sigma_x, 2));
            m->sigma_t = std::min(e->sigma_t, g->sigma_t);
            m->nBlocks = e->nBlocks + g->nBlocks;
            m->hits = e->hits; m->hits.insert(m->hits.end(), g->hits.begin(), g->hits.end());
            kept_ecal.push_back(m);
            delete e;
        }
        std::vector<DIlrecoShower*> kept_glass;
        for (size_t gi = 0; gi < showers[1].size(); ++gi) {
            if (used[gi]) delete showers[1][gi]; else kept_glass.push_back(showers[1][gi]);
        }
        showers[0] = kept_ecal; showers[1] = kept_glass;
    }
    for (int d = 0; d < 2; ++d)
        for (auto* s : showers[d]) Insert(s);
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

ilreco_ai::DShowerHitShares* Shares(const DIlrecoShower* s) {
    auto* shares = new ilreco_ai::DShowerHitShares();
    for (auto& h : s->hits) shares->entries.push_back({h.detector, h.row, h.column, (float)h.energy});
    return shares;
}

// Showers that free their auto-delete associations (the cluster and the DShowerHitShares made below). JANA 2.4's
// ~JObject is the default destructor: only ClearAssociatedObjects() deletes the auto-delete list, and nothing in JANA
// calls it, so each shower the factory deletes at the end of the event leaked both objects (space-ecal/validation/
// ai-memory). ClearAssociatedObjects() empties the list, so a JANA whose destructor does delete it frees nothing twice.
struct OwningDECALShower : public DECALShower {
    ~OwningDECALShower() override { ClearAssociatedObjects(); }
};
struct OwningDFCALShower : public DFCALShower {
    ~OwningDFCALShower() override { ClearAssociatedObjects(); }
};
}  // namespace

void DECALShower_factory_FromMethod::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<const DIlrecoShower*> list;
    event->Get(list, m_source);
    for (auto s : list) {
        if (s->detector != 1) continue;
        auto* shower = new OwningDECALShower();   // DECALShower's constructor initialises nothing: set every member
        shower->E = s->E; shower->t = s->t;
        shower->pos.SetXYZ(s->x, s->y, s->z);
        shower->ExyztCovariance.ResizeTo(5, 5); shower->ExyztCovariance = Covariance(s);
        shower->nBlocks = s->nBlocks;
        shower->isNearBorder = s->merged;
        ShapeRatios(s, shower->E1E9, shower->E9E25);
        // DParticleID reads the cluster of a matched ECAL shower and its DECALHits
        auto* cluster = new DECALCluster();
        cluster->E = cluster->Efit = s->E; cluster->t = s->t; cluster->x = s->x; cluster->y = s->y;
        cluster->E1E9 = shower->E1E9; cluster->E9E25 = shower->E9E25; cluster->status = DECALCluster::SHOWER_FOUND;
        cluster->channel_Emax = -1; cluster->ndf = 0; cluster->chisq = 0; cluster->isNearBorder = s->merged; cluster->nBlocks = s->nBlocks;
        for (auto& h : s->hits) if (h.detector == 1 && h.source) cluster->AddAssociatedObject(h.source);
        shower->AddAssociatedObjectAutoDelete(cluster);
        shower->AddAssociatedObjectAutoDelete(Shares(s));
        Insert(shower);
    }
}

void DFCALShower_factory_FromMethod::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<const DIlrecoShower*> list;
    event->Get(list, m_source);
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
        shower->setIsNearBorder(s->merged);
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
