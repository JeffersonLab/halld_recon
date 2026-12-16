#include "OneDetNet.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace ilreco_ai {

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();

void Require(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error("OneDetNet: " + what);
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// share network

OneDetNet::OneDetNet(const SafeTensors& f, const std::string& type) {
    Require(f.Meta("type") == type, f.Path() + " is no " + (type == "onedet" ? std::string("one-detector") : type) +
                                        " network file (type " + f.Meta("type") + ")");
    Require(f.Meta("format_version") == "1", f.Path() + ": unknown format_version " + f.Meta("format_version"));
    m_d_model = (int)f.MetaInt("d_model");
    m_n_layers = (int)f.MetaInt("n_layers");
    m_n_heads = (int)f.MetaInt("n_heads");
    m_d_ff = (int)f.MetaInt("d_ff");
    m_passes = (int)f.MetaInt("passes");
    m_radius_cm = f.MetaDouble("radius_cm");
    m_geo_scale_cm = f.MetaDouble("geo_scale_cm");
    m_feedback_scale_gev = f.MetaDouble("feedback_scale_gev");
    Require(m_passes == 1 || m_passes == 2, "passes = " + std::to_string(m_passes) + " is not supported (1 or 2)");
    Require(f.MetaInt("other_class") == 0, "a network with the other-event column is not supported");
    Require(m_d_model > 0 && m_n_heads > 0 && m_d_model % m_n_heads == 0 && m_n_layers > 0 && m_d_ff > 0, "bad sizes in " + f.Path());
    const int D = m_d_model;

    const std::string what = "OneDetNet";
    m_embed = blocks::ReadLinear(f, "embed", 6, D, true, what);
    for (int l = 0; l < m_n_layers; ++l) m_layers.push_back(blocks::ReadEncoderLayer(f, "encoder.layers." + std::to_string(l), D, m_d_ff, what));
    m_norm = blocks::ReadLayerNorm(f, "norm", D);
    m_from_hit = blocks::ReadLinear(f, "from_hit", D, D, true, what);
    m_from_centre = blocks::ReadLinear(f, "from_centre", D, D, false, what);
    m_from_geo = blocks::ReadLinear(f, "from_geo", 3, D, false, what);
    m_pair_out = blocks::ReadLinear(f, "pair_out.1", D, 1, true, what);
    m_none_head = blocks::ReadLinear(f, "none_head", D, 1, true, what);
    if (m_passes == 2) {
        m_feedback = blocks::ReadLinear(f, "feedback", 2, D, true, what);
        m_refine = blocks::ReadEncoderLayer(f, "refine", D, m_d_ff, what);
        m_norm2 = blocks::ReadLayerNorm(f, "norm2", D);
    }
}

// Pointer head. Score of the pair (hit i, centre j) = pair_out(ReLU(from_hit(h_i) + from_centre(h_j) + from_geo(g_ij))),
// g_ij = (dx, dy, distance) of the vector from hit i to hit j in units of the geometry scale; pairs beyond the pointer
// radius get no score (share 0). One more score per hit for "no shower"; a log-softmax over the row.
void OneDetNet::Answer(const std::vector<double>& hn, const std::vector<OneDetHit>& hits, std::vector<double>& out) const {
    const int n = (int)hits.size(), D = m_d_model, cols = n + 1;
    std::vector<double> a, c, none;
    blocks::Apply(m_from_hit, hn, n, a);
    blocks::Apply(m_from_centre, hn, n, c);
    blocks::Apply(m_none_head, hn, n, none);
    const double* wg = m_from_geo.w.data();       // D x 3
    const double* wo = m_pair_out.w.data();       // 1 x D
    const double bo = m_pair_out.b[0];
    out.assign((size_t)n * cols, -kInf);
    for (int i = 0; i < n; ++i) {
        double* row = &out[(size_t)i * cols];
        const double* ai = &a[(size_t)i * D];
        for (int j = 0; j < n; ++j) {
            const double dx = (hits[j].x - hits[i].x) / m_geo_scale_cm, dy = (hits[j].y - hits[i].y) / m_geo_scale_cm;
            const double dist = std::sqrt(dx * dx + dy * dy);
            if (!(dist * m_geo_scale_cm <= m_radius_cm)) continue;
            const double* cj = &c[(size_t)j * D];
            double s = bo;
            for (int k = 0; k < D; ++k) {
                const double g = wg[3 * k] * dx + wg[3 * k + 1] * dy + wg[3 * k + 2] * dist;
                s += wo[k] * std::max(0.0, ai[k] + cj[k] + g);
            }
            row[j] = s;
        }
        row[n] = none[i];
        double mx = -kInf;
        for (int k = 0; k < cols; ++k) mx = std::max(mx, row[k]);
        double z = 0;
        for (int k = 0; k < cols; ++k) if (row[k] != -kInf) z += std::exp(row[k] - mx);
        const double log_z = mx + std::log(z);
        for (int k = 0; k < cols; ++k) if (row[k] != -kInf) row[k] -= log_z;
    }
}

std::vector<double> OneDetNet::Forward(const std::vector<OneDetHit>& hits) const {
    return Forward(hits, {}, {});
}

std::vector<double> OneDetNet::Forward(const std::vector<OneDetHit>& hits, const std::vector<double>& embed_add,
                                       const std::vector<std::vector<double>>& attn_bias) const {
    const int n = (int)hits.size(), D = m_d_model;
    std::vector<double> out;
    if (n == 0) return out;
    Require(embed_add.empty() || embed_add.size() == (size_t)n * D, "embedding addition of the wrong size");
    Require(attn_bias.empty() || (int)attn_bias.size() == AttentionLayers(), "attention bias for the wrong number of layers");
    static const std::vector<double> kNoBias;
    auto bias = [&](int l) -> const std::vector<double>& { return attn_bias.empty() ? kNoBias : attn_bias[l]; };
    std::vector<double> x((size_t)n * 6);
    for (int i = 0; i < n; ++i) for (int k = 0; k < 6; ++k) x[(size_t)i * 6 + k] = hits[i].features[k];
    std::vector<double> h;
    blocks::Apply(m_embed, x, n, h);
    if (!embed_add.empty()) for (size_t k = 0; k < h.size(); ++k) h[k] += embed_add[k];
    for (int l = 0; l < m_n_layers; ++l) blocks::Encode(m_layers[l], h, n, D, m_n_heads, bias(l));
    std::vector<double> hn = h;
    blocks::Normalize(m_norm, hn, n, D);
    Answer(hn, hits, out);
    if (m_passes == 1) return out;

    // Second pass: centre j is told S_j, the energy the first answer gave it (energies from the ln E feature), as
    // (ln(1 + S_j / scale), S_j / (S_j + E_j + 1e-6)); this goes through a linear map onto the encoder output (before
    // its final norm), one more encoder layer runs, and the pointer head answers again.
    const int cols = n + 1;
    std::vector<double> energy(n), told((size_t)n * 2);
    for (int i = 0; i < n; ++i) energy[i] = std::exp(hits[i].features[2]);
    for (int j = 0; j < n; ++j) {
        double S = 0;
        for (int i = 0; i < n; ++i) S += std::exp(out[(size_t)i * cols + j]) * energy[i];
        told[(size_t)j * 2] = std::log1p(S / m_feedback_scale_gev);
        told[(size_t)j * 2 + 1] = S / (S + energy[j] + 1e-6);
    }
    std::vector<double> fb;
    blocks::Apply(m_feedback, told, n, fb);
    for (size_t k = 0; k < h.size(); ++k) h[k] += fb[k];
    blocks::Encode(m_refine, h, n, D, m_n_heads, bias(m_n_layers));
    blocks::Normalize(m_norm2, h, n, D);
    Answer(h, hits, out);
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// shower head

OneDetShowerHead::OneDetShowerHead(const SafeTensors& f, const std::string& p) {
    m_d = (int)f.MetaInt("head_d");
    Require(m_d > 0, "bad shower head size in " + f.Path());
    m_hit0 = Read(f, p + "per_hit.0", kTokenSize, m_d);
    m_hit2 = Read(f, p + "per_hit.2", m_d, m_d);
    m_out0 = Read(f, p + "out.0", 2 * m_d + kGlobalSize, m_d);
    m_out2 = Read(f, p + "out.2", m_d, m_d);
    m_out4 = Read(f, p + "out.4", m_d, 6);
}

OneDetShowerHead::Linear OneDetShowerHead::Read(const SafeTensors& f, const std::string& name, int d_in, int d_out) {
    return Linear{d_in, d_out, f.Get(name + ".weight", {d_out, d_in}).values, f.Get(name + ".bias", {d_out}).values};
}

void OneDetShowerHead::Apply(const Linear& l, const double* x, double* y, bool relu) {
    for (int o = 0; o < l.d_out; ++o) {
        const double* wo = &l.w[(size_t)o * l.d_in];
        double s = l.b[o];
        for (int k = 0; k < l.d_in; ++k) s += wo[k] * x[k];
        y[o] = relu ? std::max(0.0, s) : s;
    }
}

// Per-token MLP, pooled by the tokens' share of the shower energy (weighted mean) and by the maximum, then an MLP
// with the globals.
std::array<double, 6> OneDetShowerHead::Forward(const std::vector<double>& tokens, int m, const std::array<double, kGlobalSize>& globals) const {
    const int d = m_d;
    std::vector<double> pooled(2 * d + kGlobalSize, 0.0), a(d), f(d);
    double* mean = pooled.data();
    double* mx = pooled.data() + d;
    std::fill(mx, mx + d, -kInf);
    double wsum = 0;
    for (int t = 0; t < m; ++t) {
        const double* tok = &tokens[(size_t)t * kTokenSize];
        Apply(m_hit0, tok, a.data(), true);
        Apply(m_hit2, a.data(), f.data(), true);
        const double w = tok[3];
        wsum += w;
        for (int k = 0; k < d; ++k) { mean[k] += f[k] * w; mx[k] = std::max(mx[k], f[k]); }
    }
    const double norm = std::max(wsum, 1e-9);
    for (int k = 0; k < d; ++k) mean[k] /= norm;
    for (int k = 0; k < kGlobalSize; ++k) pooled[2 * d + k] = globals[k];
    std::vector<double> h1(d), h2(d);
    std::array<double, 6> out{};
    Apply(m_out0, pooled.data(), h1.data(), true);
    Apply(m_out2, h1.data(), h2.data(), true);
    Apply(m_out4, h2.data(), out.data(), false);
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// the whole method

OneDetReco::OneDetReco(const std::string& weights_file) : OneDetReco(SafeTensors(weights_file)) {}

OneDetShowerSteps::OneDetShowerSteps(const SafeTensors& f) : m_head(f, "head.") {
    m_shower_min_gev = f.MetaDouble("shower_min_gev");
    m_log_weight_w0 = f.MetaDouble("log_weight_w0");
    m_head_min_part = f.MetaDouble("head_min_part");
    m_max_shower_hits = (int)f.MetaInt("max_shower_hits");
}

OneDetReco::OneDetReco(const SafeTensors& f) : m_net(f), m_steps(f) {}

std::vector<OneDetShower> OneDetShowerSteps::Assemble(const std::vector<double>& log_shares, const std::vector<OneDetHit>& hits) const {
    const int n = (int)hits.size(), cols = n + 1;
    Require(log_shares.size() == (size_t)n * cols, "log-shares of the wrong size for the hits");
    std::vector<OneDetShower> showers;
    for (int j = 0; j < n; ++j) {
        OneDetShower sh;
        sh.centre = j;
        double S = 0;
        for (int i = 0; i < n; ++i) {
            const double taken = std::exp(log_shares[(size_t)i * cols + j]) * hits[i].E;
            // A hit belongs to the shower when it gives it energy. The training code stores taken energies in single
            // precision, where amounts below about 1e-45 GeV become 0; the same rule here keeps the hit lists equal.
            if (!(static_cast<float>(taken) > 0.0f)) continue;
            sh.hits.push_back(i);
            sh.taken.push_back(taken);
            S += taken;
        }
        if (sh.hits.empty() || S < m_shower_min_gev) continue;
        sh.S = S;
        sh.detector = hits[j].detector;
        showers.push_back(std::move(sh));
    }
    return showers;
}

void OneDetShowerSteps::Photon(OneDetShower& sh, const std::vector<OneDetHit>& hits) const {
    const int nh = (int)sh.hits.size();
    const std::vector<double>& e = sh.taken;
    double sum = 0;
    for (double v : e) sum += v;

    // taken-energy means and the log-weighted centroid, weights max(0, W0 + ln(e_i / S)) (all taken energies when no
    // weight is positive)
    std::vector<double> w(nh);
    double wsum = 0;
    for (int k = 0; k < nh; ++k) { w[k] = std::max(0.0, m_log_weight_w0 + std::log(std::max(e[k], 1e-12) / sum)); wsum += w[k]; }
    if (wsum <= 0) { w = e; wsum = sum; }
    double xl = 0, yl = 0, xw = 0, yw = 0, z = 0, t = 0;
    for (int k = 0; k < nh; ++k) {
        const OneDetHit& hit = hits[sh.hits[k]];
        xl += e[k] * hit.x; yl += e[k] * hit.y; z += e[k] * hit.z; t += e[k] * hit.t;
        xw += w[k] * hit.x; yw += w[k] * hit.y;
    }
    sh.x_lin = xl / sum; sh.y_lin = yl / sum; sh.z = z / sum; sh.t = t / sum;
    sh.x_log = xw / wsum; sh.y_log = yw / wsum;

    // tokens: the largest hits up to the maximum number (ties: lower hit index first), and of these only the hits
    // that give the shower at least the minimum fraction of its energy
    std::vector<int> order(nh);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&e](int p, int q) { return e[p] > e[q]; });
    if ((int)order.size() > m_max_shower_hits) order.resize(m_max_shower_hits);
    std::vector<double> tokens;
    int m = 0;
    for (int k : order) {
        if (!(e[k] >= m_head_min_part * sh.S)) continue;
        const OneDetHit& hit = hits[sh.hits[k]];
        const double tok[OneDetShowerHead::kTokenSize] = {(hit.x - sh.x_log) / 4.0, (hit.y - sh.y_log) / 4.0, std::log(std::max(e[k], 1e-6)),
                                                          e[k] / sh.S, hit.features[3], hit.features[4], hit.features[5]};
        tokens.insert(tokens.end(), tok, tok + OneDetShowerHead::kTokenSize);
        ++m;
    }
    const std::array<double, OneDetShowerHead::kGlobalSize> globals = {std::log(std::max(sh.S, 1e-3)), sh.x_log / 100.0, sh.y_log / 100.0,
                                                                       std::log((double)std::max(m, 1))};
    const std::array<double, 6> o = m_head.Forward(tokens, m, globals);
    auto width = [](double v) { return std::exp(std::min(3.0, std::max(-7.0, v))); };
    sh.E = sh.S * std::exp(o[0]);
    sh.x = sh.x_log + o[1];
    sh.y = sh.y_log + o[2];
    sh.sigma_E = sh.E * width(o[3]);
    sh.sigma_x = width(o[4]);
    sh.sigma_y = width(o[5]);
}

std::vector<OneDetShower> OneDetReco::Showers(const std::vector<OneDetHit>& hits) const {
    if (hits.empty()) return {};
    std::vector<OneDetShower> showers = m_steps.Assemble(m_net.Forward(hits), hits);
    for (auto& sh : showers) m_steps.Photon(sh, hits);
    return showers;
}

}  // namespace ilreco_ai
