#include "AiFactory.h"

#include <JANA/JEvent.h>
#include <DANA/DEvent.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <tuple>

using ilreco_ai::DIlrecoShower;

namespace {
// cell pitch of the network's features, as the training files carry them (span of the block centres)
constexpr double kPitch[2] = {2.0905, 4.0052};
}

void DIlrecoShower_factory_AI::Init() {
    DIlrecoShower_factory::Init();   // hit selection parameters and grid constants, shared with ILRECO
    auto app = GetApplication();
    const std::string p = m_prefix + ":";
    app->SetDefaultParameter(p + "NETWORK", NETWORK, "code name of the network (a row of /ECAL/ai/networks); empty = the table's default_network");
    app->SetDefaultParameter(p + "WEIGHTS", WEIGHTS, "network file (.safetensors) for development; replaces the table");
    app->SetDefaultParameter(p + "CALIB", AI_CALIB, "calibration table file of the network's showers (.txt); none = S uncorrected; empty = from the table");
    app->SetDefaultParameter(p + "TYPE", TYPE, "network type of a WEIGHTS file: ecalnet, onedet, local or peel_local; empty = from the table, else ecalnet");
    app->SetDefaultParameter(p + "TIME_RULE", TIME_RULE, "hits in time with: detector, event or bunch; empty = the table's time_rule, else the network's training rule");
    app->SetDefaultParameter(p + "ASSEMBLY", ASSEMBLY, "threshold, localmax, localmax2, relmax or cohere, optionally +out; empty = from the table");
    app->SetDefaultParameter(p + "SHOWER_MIN", SHOWER_MIN, "cell energy that makes a shower, GeV; < 0 = from the table, else 0.05");
    app->SetDefaultParameter(p + "LOG_W0", LOG_W0, "log-weight offset of the shower centroid; < 0 = from the table, else 4");
    app->SetDefaultParameter(p + "RELMAX_FRACTION", RELMAX_FRACTION, "relmax: a maximum below this fraction of a larger one within two cells joins it");
    app->SetDefaultParameter(p + "OUTSIDE_RADIUS", OUTSIDE_RADIUS, "+out: reach of a hit's centre-outside energy to a shower, cm");
    app->SetDefaultParameter(p + "COHERE_OVERLAP", COHERE_OVERLAP, "cohere: overlap of the hits feeding two neighbouring cells above which they are one shower");
    app->SetDefaultParameter(p + "XJOIN_CM", XJOIN_CM, "boundary join: a crystal and a glass shower closer than this on the face become one, cm; 0 = off; < 0 = from the table");
}

void DIlrecoShower_factory_AI::Configure(const std::shared_ptr<const JEvent>& event) {
    const std::string who = m_prefix;
    std::map<std::string, std::string> row;
    if (WEIGHTS.empty()) {
        if (NETWORK.empty()) {
            std::map<std::string, std::string> cfg;
            if (DEvent::GetCalib(event, "/ECAL/ai/config", cfg) || !cfg.count("default_network"))
                throw JException(who + ": no network: give -P" + who + ":NETWORK or -P" + who + ":WEIGHTS, or a default_network in /ECAL/ai/config");
            NETWORK = cfg["default_network"];
        }
        std::vector<std::map<std::string, std::string>> rows;
        if (DEvent::GetCalib(event, "/ECAL/ai/networks", rows))
            throw JException(who + ": no /ECAL/ai/networks in the calibration database for run " + std::to_string(event->GetRunNumber()));
        for (auto& r : rows) if (r["name"] == NETWORK) row = r;
        if (row.empty()) throw JException(who + ": network " + NETWORK + " is not in /ECAL/ai/networks");
        WEIGHTS = DEvent::GetJResource(event)->GetResource(row["weights"]);
        if (AI_CALIB.empty()) AI_CALIB = row["calib"] == "none" || row["calib"].empty() ? "none" : DEvent::GetJResource(event)->GetResource(row["calib"]);
    }
    if (TYPE.empty()) TYPE = row.count("type") && !row["type"].empty() ? row["type"] : "ecalnet";
    if (TIME_RULE.empty()) TIME_RULE = row.count("time_rule") && !row["time_rule"].empty() ? row["time_rule"] : (TYPE == "ecalnet" ? "detector" : "event");
    if (TIME_RULE != "detector" && TIME_RULE != "event" && TIME_RULE != "bunch") throw JException(who + ": unknown time rule " + TIME_RULE);
    m_time_rule = TIME_RULE;
    auto num = [&](double& v, const char* key, double fallback) { if (v < 0) v = row.count(key) && !row[key].empty() ? std::stod(row[key]) : fallback; };
    num(SHOWER_MIN, "shower_min", 0.05); num(LOG_W0, "log_w0", 4.0); num(XJOIN_CM, "xjoin_cm", 0.0);
    if (ASSEMBLY.empty()) ASSEMBLY = row.count("assembly") && !row["assembly"].empty() ? row["assembly"] : "threshold";
    if (ASSEMBLY.find("+xjoin") != std::string::npos) throw JException(who + ": the boundary join is set by XJOIN_CM, not by the assembly name");
    if (TYPE == "ecalnet") m_net = std::make_unique<ilreco_ai::EcalNet>(WEIGHTS);
    else if (TYPE == "onedet") m_onedet = std::make_unique<ilreco_ai::OneDetReco>(WEIGHTS);
    else if (TYPE == "local") m_local = std::make_unique<ilreco_ai::LocalReco>(WEIGHTS);
    else if (TYPE == "peel_local") m_peel = std::make_unique<ilreco_ai::PeelReco>(WEIGHTS);
    else throw JException(who + ": unknown network type " + TYPE);
    for (Grid& g : m_grid) g.calib.clear();   // the ILRECO table does not apply to this method
    if (!AI_CALIB.empty() && AI_CALIB != "none") ReadCalibFile(AI_CALIB, m_grid, who);
    jout << who << ": network " << (NETWORK.empty() ? std::string("(file)") : NETWORK) << " (" << TYPE << ", hits in time with " << TIME_RULE << "), weights " << WEIGHTS << ", calibration "
         << (AI_CALIB.empty() ? std::string("none") : AI_CALIB) << ", assembly " << ASSEMBLY << ", join " << XJOIN_CM << " cm" << jendl;
}

void DIlrecoShower_factory_AI::Process(const std::shared_ptr<const JEvent>& event) {
    std::vector<BlockHit> blocks[2];
    SelectHits(event, blocks);
    if (!m_net) { ProcessOneDetector(blocks); return; }

    // network input: crystals then glass, each by (row, col), as the training files hold them
    struct Hit { int det, row, col; double E, t, x, y; const JObject* source; };
    std::vector<Hit> hits;
    std::map<std::tuple<int, int, int>, int> index;
    for (int d = 0; d < 2; ++d)
        for (auto& b : blocks[d]) {
            const Grid& g = m_grid[d];
            index[{d + 1, b.row, b.col}] = (int)hits.size();
            hits.push_back({d + 1, b.row, b.col, b.E, b.t, g.centre_x[b.row * g.n_cols + b.col], g.centre_y[b.row * g.n_cols + b.col], b.source});
        }
    ilreco_ai::EcalNet::Input in;
    for (auto& h : hits) {
        const Grid& g = m_grid[h.det - 1];
        in.features.push_back({(float)(h.x / 100.0), (float)(h.y / 100.0), (float)std::log(h.E), h.det == 1 ? 1.f : 0.f, h.det == 2 ? 1.f : 0.f, (float)(kPitch[h.det - 1] / 4.0)});
        std::vector<unsigned char> ex(ilreco_ai::EcalNet::kCandidates, 0);
        std::vector<int> occ(ilreco_ai::EcalNet::kCandidates, -1);
        for (int j = 0; j < ilreco_ai::EcalNet::kCandidates; ++j) {
            const int r = h.row + j / 7 - 3, c = h.col + j % 7 - 3;
            if (r < 0 || r >= g.n_rows || c < 0 || c >= g.n_cols || !g.exists[r * g.n_cols + c]) continue;
            ex[j] = 1;
            auto it = index.find({h.det, r, c});
            if (it != index.end()) occ[j] = it->second;
        }
        in.exists.push_back(ex); in.occupant.push_back(occ);
    }
    const auto shares = m_net->Shares(in);

    // assembly: energy per candidate cell, then showers (the assembly of the training code; the same modes)
    using Key = std::tuple<int, int, int>;
    using Parts = std::vector<std::pair<int, double>>;
    std::map<Key, Parts> cells;
    for (size_t i = 0; i < hits.size(); ++i)
        for (int j = 0; j < ilreco_ai::EcalNet::kCandidates; ++j)
            if (shares[i][j] > 0) cells[{hits[i].det, hits[i].row + j / 7 - 3, hits[i].col + j % 7 - 3}].push_back({(int)i, shares[i][j] * hits[i].E});
    const std::string mode = ASSEMBLY.substr(0, ASSEMBLY.find('+'));
    const bool outside = ASSEMBLY.find("+out") != std::string::npos;
    if (mode == "localmax" || mode == "localmax2" || mode == "relmax") {
        std::map<Key, double> S_of;
        for (auto& [k, v] : cells) { double S = 0; for (auto& p : v) S += p.second; S_of[k] = S; }
        auto S_at = [&](const Key& q) { auto it = S_of.find(q); return it == S_of.end() ? 0.0 : it->second; };
        const int reach = mode == "localmax2" ? 2 : 1;
        auto climb = [&](Key k) {
            while (true) {
                const auto [d, r, c] = k;
                Key best{}; double bestS = -1; bool bestSelf = false; bool first = true;
                for (int dr = -reach; dr <= reach; ++dr)
                    for (int dc = -reach; dc <= reach; ++dc) {   // Python max(): the first of the largest (S, is k)
                        const Key q{d, r + dr, c + dc};
                        const double Sq = S_at(q); const bool self = (q == k);
                        if (first || Sq > bestS || (Sq == bestS && self && !bestSelf)) { best = q; bestS = Sq; bestSelf = self; first = false; }
                    }
                if (best == k || bestS <= S_of[k]) return k;
                k = best;
            }
        };
        std::map<Key, Parts> merged;
        for (auto& [k, v] : cells) { auto& dst = merged[climb(k)]; dst.insert(dst.end(), v.begin(), v.end()); }
        cells.swap(merged);
        if (mode == "relmax") {
            std::map<Key, double> S_max;
            for (auto& [k, v] : cells) { double S = 0; for (auto& p : v) S += p.second; S_max[k] = S; }
            std::vector<Key> order;
            for (auto& [k, S] : S_max) order.push_back(k);
            std::stable_sort(order.begin(), order.end(), [&](const Key& x, const Key& y) { return S_max[x] != S_max[y] ? S_max[x] < S_max[y] : x < y; });
            for (const Key& k : order) {
                const auto [d, r, c] = k;
                const Key* big = nullptr;
                for (auto& [m, Sm] : S_max) {
                    if (m == k || std::get<0>(m) != d || std::max(std::abs(std::get<1>(m) - r), std::abs(std::get<2>(m) - c)) > 2) continue;
                    if (!(Sm > S_max[k]) || !cells.count(m)) continue;
                    if (!big || Sm > S_max[*big] || (Sm == S_max[*big] && m > *big)) big = &m;
                }
                if (big && S_max[k] < RELMAX_FRACTION * S_max[*big]) {
                    auto& dst = cells[*big]; auto& src = cells[k];
                    dst.insert(dst.end(), src.begin(), src.end());
                    cells.erase(k);
                }
            }
        }
    }
    if (mode == "cohere") {
        // a cell joins its 8-neighbour of larger S when the same hits feed both (310_ecal_net.py, assemble, "cohere")
        auto taken_by = [](const Parts& parts) { std::map<int, double> out; for (auto& [i, e] : parts) out[i] += e; return out; };
        auto sum_of = [](const std::map<int, double>& m) { double S = 0; for (auto& [i, e] : m) S += e; return S; };
        std::vector<std::pair<double, Key>> order;
        for (auto& [k, v] : cells) { double S = 0; for (auto& p : v) S += p.second; order.push_back({S, k}); }
        std::sort(order.begin(), order.end());   // smallest cells first, ties by key
        for (auto& [S0, k] : order) {
            auto it = cells.find(k);
            if (it == cells.end()) continue;
            const auto [d, r, c] = k;
            const auto tk = taken_by(it->second);
            const double Sk = sum_of(tk);
            const Key* best = nullptr; Key best_key{}; double best_o = 0.0;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc) {
                    const Key q{d, r + dr, c + dc};
                    if (q == k) continue;
                    auto iq = cells.find(q);
                    if (iq == cells.end()) continue;
                    const auto tq = taken_by(iq->second);
                    if (sum_of(tq) <= Sk) continue;
                    double o = 0;
                    for (auto& [i, e] : tk) { auto f = tq.find(i); o += std::min(e, f == tq.end() ? 0.0 : f->second); }
                    o /= std::max(Sk, 1e-12);
                    if (o > best_o) { best_o = o; best_key = q; best = &best_key; }
                }
            if (best && best_o > COHERE_OVERLAP) {
                auto& dst = cells[best_key]; auto& src = it->second;
                dst.insert(dst.end(), src.begin(), src.end());
                cells.erase(it);
            }
        }
    }
    struct Sh { int det; double S, x, y, t; Parts parts; double E = 0; bool joined = false; };
    std::vector<Sh> found;
    for (auto& [key, parts] : cells) {
        double S = 0;
        for (auto& p : parts) S += p.second;
        if (S < SHOWER_MIN) continue;
        double wsum = 0, x = 0, y = 0, t = 0;
        for (auto& [i, taken] : parts) {
            const double w = std::max(0.0, LOG_W0 + std::log(std::max(taken, 1e-12) / S));
            wsum += w; x += w * hits[i].x; y += w * hits[i].y; t += taken * hits[i].t;
        }
        if (wsum <= 0) { wsum = 0; x = y = 0; for (auto& [i, taken] : parts) { wsum += taken; x += taken * hits[i].x; y += taken * hits[i].y; } }
        found.push_back({std::get<0>(key), S, x / wsum, y / wsum, t / S, parts});
    }
    if (outside && !found.empty()) {   // "+out": a hit's centre-outside energy to the nearest shower within OUTSIDE_RADIUS
        constexpr int kOutside = ilreco_ai::EcalNet::kColumns - 1;
        for (size_t i = 0; i < hits.size(); ++i) {
            if (!(shares[i][kOutside] > 0)) continue;
            size_t k = 0; double dmin = 1e300;
            for (size_t q = 0; q < found.size(); ++q) {
                const double d = std::hypot(found[q].x - hits[i].x, found[q].y - hits[i].y);
                if (d < dmin) { dmin = d; k = q; }
            }
            if (dmin < OUTSIDE_RADIUS) { const double e = shares[i][kOutside] * hits[i].E; found[k].S += e; found[k].parts.push_back({(int)i, e}); }
        }
    }
    // calibration table of a detector at ln S (numpy interp: constant beyond the ends)
    auto calib_at = [&](int det, double S, double CalibBin::*field, double fallback) {
        const Grid& g = m_grid[det - 1];
        const double le = std::log(std::max(S, 1e-3));
        if (g.calib.empty()) return fallback;
        if (le <= g.calib.front().logE) return g.calib.front().*field;
        if (le >= g.calib.back().logE) return g.calib.back().*field;
        for (size_t k = 1; k < g.calib.size(); ++k)
            if (le < g.calib[k].logE) { const double w = (le - g.calib[k - 1].logE) / (g.calib[k].logE - g.calib[k - 1].logE); return g.calib[k - 1].*field * (1 - w) + g.calib[k].*field * w; }
        return g.calib.back().*field;
    };
    if (XJOIN_CM > 0 && found.size() > 1) {
        // boundary join ("+xjoin"): the closest crystal-glass pair closer than XJOIN_CM
        // becomes one shower, repeated until none is left; energies (each calibrated in its own detector) add, the
        // position is their energy-weighted mean, the time the S-weighted mean, the centre cell that of the larger one
        for (auto& f : found) f.E = f.S * calib_at(f.det, f.S, &CalibBin::scale, 1.0);
        while (true) {
            double dbest = 0; size_t ia = 0, ib = 0; bool any = false;
            for (size_t a = 0; a < found.size(); ++a)
                for (size_t b = a + 1; b < found.size(); ++b) {
                    if (found[a].det == found[b].det) continue;
                    const double d = std::hypot(found[a].x - found[b].x, found[a].y - found[b].y);
                    if (d < XJOIN_CM && (!any || d < dbest)) { dbest = d; ia = a; ib = b; any = true; }
                }
            if (!any) break;
            const size_t big = found[ia].E >= found[ib].E ? ia : ib, small = big == ia ? ib : ia;
            Sh& P = found[big]; const Sh& Q = found[small];
            const double E = P.E + Q.E;
            P.x = (P.x * P.E + Q.x * Q.E) / std::max(E, 1e-12);
            P.y = (P.y * P.E + Q.y * Q.E) / std::max(E, 1e-12);
            P.t = (P.t * P.S + Q.t * Q.S) / std::max(P.S + Q.S, 1e-12);
            P.E = E; P.S += Q.S; P.parts.insert(P.parts.end(), Q.parts.begin(), Q.parts.end()); P.joined = true;
            found.erase(found.begin() + small);
        }
    }
    for (auto& f : found) {
        const int det = f.det;
        const Grid& g = m_grid[det - 1];
        auto* s = new DIlrecoShower();
        s->detector = det;
        const double le = std::log(std::max(f.S, 1e-3));
        auto interp = [&](double CalibBin::*field, double fallback) { return calib_at(det, f.S, field, fallback); };
        // a joined shower keeps the sum of its parts' calibrated energies; its errors and depth follow the summed S
        s->E = f.joined ? f.E : f.S * interp(&CalibBin::scale, 1.0);
        s->sigma_E = s->E * interp(&CalibBin::sigma_E_rel, det == 1 ? 0.05 : 0.08);
        s->sigma_x = interp(&CalibBin::sigma_x_cm, det == 1 ? 0.5 : 1.0);
        s->x = f.x; s->y = f.y; s->t = f.t;
        s->z = g.face_z + g.depth_a + g.depth_b * le;
        s->sigma_t = 0.3 / std::sqrt(std::max(f.S, 0.05));
        s->nBlocks = (int)f.parts.size();
        for (auto& [i, taken] : f.parts) s->hits.push_back({hits[i].det, hits[i].row, hits[i].col, taken, hits[i].source});
        Insert(s);
    }
}

// The one-detector family (one-detector network, picture + distance bias network, peeling): all selected hits of both
// detectors in one list, the inputs rounded to single precision as the training files hold them, times relative to the
// event's highest hit; the network, the assembly and the shower head give the photons, with energies already calibrated.
void DIlrecoShower_factory_AI::ProcessOneDetector(const std::vector<BlockHit> blocks[2]) {
    struct Src { int det, row, col; const JObject* source; };
    std::vector<ilreco_ai::OneDetHit> hits;
    std::vector<Src> src;
    double ref_t = 0, ref_E = -1;
    for (int d = 0; d < 2; ++d)
        for (auto& b : blocks[d]) if (b.E > ref_E) { ref_E = b.E; ref_t = b.t; }
    for (int d = 0; d < 2; ++d) {
        const Grid& g = m_grid[d];
        for (auto& b : blocks[d]) {
            ilreco_ai::OneDetHit h;
            const float fx = (float)(g.centre_x[b.row * g.n_cols + b.col] / 100.0), fy = (float)(g.centre_y[b.row * g.n_cols + b.col] / 100.0);
            const float fE = (float)b.E;
            h.features = {fx, fy, (float)std::log(fE), d == 0 ? 1.f : 0.f, d == 1 ? 1.f : 0.f, (float)(kPitch[d] / 4.0)};
            h.x = (float)(fx * 100.0f); h.y = (float)(fy * 100.0f);
            h.z = (float)g.front_z; h.t = (float)(b.t - ref_t); h.E = fE; h.detector = d + 1;
            hits.push_back(h);
            src.push_back({d + 1, b.row, b.col, b.source});
        }
    }
    if (hits.empty()) return;
    const auto showers = m_onedet ? m_onedet->Showers(hits) : m_local ? m_local->Showers(hits) : m_peel->Showers(hits);
    for (auto& f : showers) {
        auto* s = new DIlrecoShower();
        s->detector = f.detector;
        s->E = f.E; s->x = f.x; s->y = f.y; s->z = f.z; s->t = f.t + ref_t;
        s->sigma_E = f.sigma_E; s->sigma_x = 0.5 * (f.sigma_x + f.sigma_y);
        s->sigma_t = 0.3 / std::sqrt(std::max(f.S, 0.05));
        s->nBlocks = (int)f.hits.size();
        for (size_t k = 0; k < f.hits.size(); ++k) {
            const Src& h = src[f.hits[k]];
            s->hits.push_back({h.det, h.row, h.col, f.taken[k], h.source});
        }
        // not flagged near the border: the network already gives a shower its hits on both sides, and the flag would
        // let DNeutralShower join two of its showers across the border
        s->merged = false;
        Insert(s);
    }
}
