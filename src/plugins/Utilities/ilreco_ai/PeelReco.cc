#include "PeelReco.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ilreco_ai {

namespace {

void Require(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error("PeelReco: " + what);
}

constexpr int kStateSize = 5;   // ln(left + floor), left / (E + 1e-6), is anchor, ln(anchor's left + floor), ln(event's left + floor)
constexpr int kInputSize = 6 + kStateSize + 3;

double Sigmoid(double x) { return 1.0 / (1.0 + std::exp(-x)); }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// network of one step

PeelNet::PeelNet(const SafeTensors& f) {
    Require(f.Meta("type") == "peel_local", f.Path() + " is no peeling network file (type " + f.Meta("type") + ")");
    Require(f.Meta("format_version") == "1", f.Path() + ": unknown format_version " + f.Meta("format_version"));
    m_d_model = (int)f.MetaInt("d_model");
    m_n_layers = (int)f.MetaInt("n_layers");
    m_n_heads = (int)f.MetaInt("n_heads");
    m_d_ff = (int)f.MetaInt("d_ff");
    m_geo_scale_cm = f.MetaDouble("geo_scale_cm");
    m_left_floor_gev = f.MetaDouble("left_floor_gev");
    Require(f.MetaInt("n_inputs") == kInputSize, "n_inputs " + f.Meta("n_inputs") + " is not supported");
    Require(f.MetaInt("other_class") == 0, "a network with the other-event column is not supported");
    Require(m_d_model > 0 && m_n_heads > 0 && m_d_model % m_n_heads == 0 && m_n_layers > 0 && m_d_ff > 0, "bad sizes in " + f.Path());
    const int D = m_d_model;
    const std::string what = "PeelNet";
    m_embed = blocks::ReadLinear(f, "embed", kInputSize, D, true, what);
    for (int l = 0; l < m_n_layers; ++l) m_layers.push_back(blocks::ReadEncoderLayer(f, "encoder.layers." + std::to_string(l), D, m_d_ff, what));
    m_norm = blocks::ReadLayerNorm(f, "norm", D);
    m_from_hit = blocks::ReadLinear(f, "from_hit", D, D, true, what);
    m_from_anchor = blocks::ReadLinear(f, "from_anchor", D, D, false, what);
    m_from_geo = blocks::ReadLinear(f, "from_geo", 3, D, false, what);
    m_frac_out = blocks::ReadLinear(f, "frac_out.1", D, 1, true, what);
    m_score0 = blocks::ReadLinear(f, "score_out.0", 2 * D, D, true, what);
    m_score2 = blocks::ReadLinear(f, "score_out.2", D, 1, true, what);
    m_with_bias = f.MetaInt("bias") == 1;
    m_with_patch = f.MetaInt("patch") == 1;
    if (m_with_bias) m_bias = AttentionBias(f, m_n_heads, m_n_layers);
    if (m_with_patch) m_patch = HitPatch(f, D, 2);
    Require(f.Has("patch_centre.mean") == (m_with_patch && f.MetaInt("patch_centre") == 1), "patch_centre metadata and tensors disagree");
}

PeelNet::Event PeelNet::Prepare(const std::vector<OneDetHit>& hits) const {
    Event ev;
    if (m_with_bias) ev.attn_bias = m_bias.Compute(hits);
    if (m_with_patch) ev.patch = m_patch.Prepare(hits);
    ev.energy.resize(hits.size());
    for (size_t i = 0; i < hits.size(); ++i) ev.energy[i] = std::exp(hits[i].features[2]);
    return ev;
}

std::vector<double> PeelNet::PatchInputs(const Event& ev, const std::vector<double>& left) const {
    if (!m_with_patch || left.empty()) return {};
    return m_patch.Inputs(ev.patch, {&ev.energy, &left});
}

void PeelNet::Step(const Event& ev, const std::vector<OneDetHit>& hits, const std::vector<double>& left, std::vector<double>& frac,
                   double& score, int& anchor) const {
    const int n = (int)hits.size(), D = m_d_model;
    anchor = 0;
    for (int i = 1; i < n; ++i) if (left[i] > left[anchor]) anchor = i;
    double total = 0;
    for (int i = 0; i < n; ++i) total += left[i];
    const double fl = m_left_floor_gev;
    const double log_anchor = std::log(left[anchor] + fl), log_total = std::log(total + fl);

    // inputs: base features, state, place relative to the anchor
    std::vector<double> x((size_t)n * kInputSize), geo((size_t)n * 3);
    for (int i = 0; i < n; ++i) {
        double* xi = &x[(size_t)i * kInputSize];
        for (int k = 0; k < 6; ++k) xi[k] = hits[i].features[k];
        xi[6] = std::log(left[i] + fl);
        xi[7] = left[i] / (ev.energy[i] + 1e-6);
        xi[8] = i == anchor ? 1.0 : 0.0;
        xi[9] = log_anchor;
        xi[10] = log_total;
        const double dx = (hits[i].x - hits[anchor].x) / m_geo_scale_cm, dy = (hits[i].y - hits[anchor].y) / m_geo_scale_cm;
        double* g = &geo[(size_t)i * 3];
        g[0] = dx; g[1] = dy; g[2] = std::sqrt(dx * dx + dy * dy);
        for (int k = 0; k < 3; ++k) xi[11 + k] = g[k];
    }
    std::vector<double> h;
    blocks::Apply(m_embed, x, n, h);
    if (m_with_patch) {
        const std::vector<double> add = m_patch.Embed(PatchInputs(ev, left), n);
        for (size_t k = 0; k < h.size(); ++k) h[k] += add[k];
    }
    static const std::vector<double> kNoBias;
    for (int l = 0; l < m_n_layers; ++l) blocks::Encode(m_layers[l], h, n, D, m_n_heads, m_with_bias ? ev.attn_bias[l] : kNoBias);
    blocks::Normalize(m_norm, h, n, D);

    // fractions: frac_out(ReLU(from_hit(h_i) + from_anchor(h_anchor) + from_geo(geo_i))), then the sigmoid
    const double* ha = &h[(size_t)anchor * D];
    std::vector<double> a, g, b(D);
    blocks::Apply(m_from_hit, h, n, a);
    blocks::Apply(m_from_geo, geo, n, g);
    blocks::ApplyRow(m_from_anchor, ha, b.data(), false);
    frac.assign(n, 0.0);
    const double* wo = m_frac_out.w.data();
    for (int i = 0; i < n; ++i) {
        double s = m_frac_out.b[0];
        for (int k = 0; k < D; ++k) s += wo[k] * std::max(0.0, a[(size_t)i * D + k] + b[k] + g[(size_t)i * D + k]);
        frac[i] = Sigmoid(s);
    }

    // score: MLP of (h_anchor, the left-weighted mean of h), then the sigmoid
    std::vector<double> in(2 * D, 0.0), hidden(D);
    const double norm = std::max(total, 1e-9);
    for (int k = 0; k < D; ++k) in[k] = ha[k];
    for (int i = 0; i < n; ++i) {
        const double w = left[i] / norm;
        for (int k = 0; k < D; ++k) in[D + k] += h[(size_t)i * D + k] * w;
    }
    blocks::ApplyRow(m_score0, in.data(), hidden.data(), true);
    double s;
    blocks::ApplyRow(m_score2, hidden.data(), &s, false);
    score = Sigmoid(s);
}

// ---------------------------------------------------------------------------------------------------------------------
// the whole method

PeelReco::PeelReco(const std::string& weights_file) : PeelReco(SafeTensors(weights_file)) {}

PeelReco::PeelReco(const SafeTensors& f) : m_net(f), m_steps(f) {
    m_max_steps = (int)f.MetaInt("max_steps");
    m_shower_min_gev = f.MetaDouble("shower_min_gev");
    m_stuck_gev = f.MetaDouble("stuck_gev");
    m_score_min = f.MetaDouble("score_min");
    m_hit_min_part = f.MetaDouble("hit_min_part");
}

std::vector<PeelStep> PeelReco::Peel(const std::vector<OneDetHit>& hits) const {
    const int n = (int)hits.size();
    std::vector<PeelStep> steps;
    if (n == 0) return steps;
    const PeelNet::Event ev = m_net.Prepare(hits);
    std::vector<double> left(n), frac;
    for (int i = 0; i < n; ++i) left[i] = hits[i].E;
    for (int s = 0; s < m_max_steps; ++s) {
        double total = 0;
        for (double v : left) total += v;
        if (!(total >= m_shower_min_gev)) break;
        PeelStep st;
        st.left_before = total;
        m_net.Step(ev, hits, left, frac, st.score, st.anchor);
        st.taken.resize(n);
        double taken_sum = 0;
        for (int i = 0; i < n; ++i) {
            st.taken[i] = left[i] * frac[i];
            left[i] -= st.taken[i];
            taken_sum += st.taken[i];
        }
        if (taken_sum < m_stuck_gev) { left[st.anchor] = 0.0; st.stuck = true; }
        steps.push_back(std::move(st));
    }
    return steps;
}

std::vector<OneDetShower> PeelReco::Build(const std::vector<PeelStep>& steps, const std::vector<OneDetHit>& hits) const {
    std::vector<OneDetShower> showers;
    for (const PeelStep& st : steps) {
        if (!(st.score >= m_score_min)) continue;
        double sum = 0;
        for (double t : st.taken) sum += t;
        OneDetShower sh;
        double S = 0;
        for (int i = 0; i < (int)st.taken.size(); ++i) {
            if (!(st.taken[i] >= m_hit_min_part * sum)) continue;
            sh.hits.push_back(i);
            sh.taken.push_back(st.taken[i]);
            S += st.taken[i];
            if (sh.centre < 0 || st.taken[i] > st.taken[sh.centre]) sh.centre = i;
        }
        if (sh.hits.empty() || S < m_shower_min_gev) continue;
        sh.S = S;
        sh.detector = hits[sh.centre].detector;
        showers.push_back(std::move(sh));
    }
    return showers;
}

std::vector<OneDetShower> PeelReco::Showers(const std::vector<OneDetHit>& hits) const {
    if (hits.empty()) return {};
    std::vector<OneDetShower> showers = Build(Peel(hits), hits);
    for (auto& sh : showers) m_steps.Photon(sh, hits);
    return showers;
}

}  // namespace ilreco_ai
