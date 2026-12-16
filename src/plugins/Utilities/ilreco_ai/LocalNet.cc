#include "LocalNet.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ilreco_ai {

namespace {

void Require(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error("LocalNet: " + what);
}

constexpr int kBiasHidden = 16;

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// distance bias

AttentionBias::AttentionBias(const SafeTensors& f, int n_heads, int n_layers) : m_heads(n_heads), m_layers(n_layers) {
    m_in = blocks::ReadLinear(f, "attn_bias.0", 4, kBiasHidden, true, "AttentionBias");
    m_out = blocks::ReadLinear(f, "attn_bias.2", kBiasHidden, n_layers * n_heads, false, "AttentionBias");
}

std::vector<std::vector<double>> AttentionBias::Compute(const std::vector<OneDetHit>& hits) const {
    const int n = (int)hits.size(), H = m_heads, L = m_layers;
    std::vector<std::vector<double>> out(L, std::vector<double>((size_t)H * n * n));
    double in[4], hidden[kBiasHidden];
    std::vector<double> o(L * H);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            const double dx = hits[j].x - hits[i].x, dy = hits[j].y - hits[i].y, d = std::sqrt(dx * dx + dy * dy);
            in[0] = dx / 4.0; in[1] = dy / 4.0; in[2] = d / 4.0; in[3] = std::log(d + 0.5);
            blocks::ApplyRow(m_in, in, hidden, true);
            blocks::ApplyRow(m_out, hidden, o.data(), false);
            for (int l = 0; l < L; ++l)
                for (int h = 0; h < H; ++h) out[l][((size_t)h * n + i) * n + j] = o[l * H + h];   // output l x heads + h
        }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// picture

HitPatch::HitPatch(const SafeTensors& f, int d_model, int energy_channels) : m_channels(energy_channels) {
    Require(f.MetaInt("patch_bins") == kBins, "patch_bins " + f.Meta("patch_bins") + " is not supported (7)");
    m_bin_cm = f.MetaDouble("patch_bin_cm");
    m_energy_unit_gev = f.MetaDouble("patch_energy_unit_gev");
    const SafeTensors::Tensor& xy = f.Get("block_xy");
    Require(xy.shape.size() == 2 && xy.shape[1] == 2 && xy.shape[0] > 0, "block_xy is no (blocks x 2) table");
    const int64_t n_blocks = xy.shape[0];
    m_block_xy = xy.values;
    m_block_static = f.Get("block_patch", {n_blocks, kBins * kBins, 2}).values;
    m_net0 = blocks::ReadLinear(f, "patch_net.0", InputSize(), 128, true, "HitPatch");
    m_net2 = blocks::ReadLinear(f, "patch_net.2", 128, d_model, true, "HitPatch");
    if (f.Has("patch_centre.mean")) m_mean = f.Get("patch_centre.mean", {InputSize()}).values;
}

HitPatch::Event HitPatch::Prepare(const std::vector<OneDetHit>& hits) const {
    Event ev;
    const int n = (int)hits.size();
    ev.n = n;
    ev.block.resize(n);
    ev.area.resize(n);
    ev.pairs.resize(n);
    std::vector<double> size(n);
    const size_t n_blocks = m_block_xy.size() / 2;
    for (int i = 0; i < n; ++i) {
        size[i] = hits[i].features[5] * 4.0;   // block size, cm
        const double s = std::max(size[i], 1e-3);
        ev.area[i] = s * s;
        // the block the hit sits in: the nearest block centre (first one on a tie)
        double best = 1e300;
        int arg = 0;
        for (size_t b = 0; b < n_blocks; ++b) {
            const double dx = hits[i].x - m_block_xy[2 * b], dy = hits[i].y - m_block_xy[2 * b + 1], d2 = dx * dx + dy * dy;
            if (d2 < best) { best = d2; arg = (int)b; }
        }
        ev.block[i] = arg;
    }
    const double half_bin = m_bin_cm / 2;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            Event::Pair p;
            p.j = j;
            const double half = 0.5 * size[j];
            bool any_x = false, any_y = false;
            for (int k = 0; k < kBins; ++k) {
                const double off = (k - (kBins - 1) / 2) * m_bin_cm;
                const double cx = hits[i].x + off, cy = hits[i].y + off;
                p.ox[k] = std::max(0.0, std::min(cx + half_bin, hits[j].x + half) - std::max(cx - half_bin, hits[j].x - half));
                p.oy[k] = std::max(0.0, std::min(cy + half_bin, hits[j].y + half) - std::max(cy - half_bin, hits[j].y - half));
                any_x |= p.ox[k] > 0; any_y |= p.oy[k] > 0;
            }
            if (any_x && any_y) ev.pairs[i].push_back(p);
        }
    return ev;
}

std::vector<double> HitPatch::Inputs(const Event& ev, const std::vector<const std::vector<double>*>& energies) const {
    Require((int)energies.size() == m_channels, "picture energies for the wrong number of channels");
    const int n = ev.n, C = m_channels + 2, B2 = kBins * kBins;
    std::vector<double> out((size_t)n * B2 * C, 0.0);
    std::vector<double> dens(n);
    for (int c = 0; c < m_channels; ++c) {
        const std::vector<double>& e = *energies[c];
        for (int j = 0; j < n; ++j) dens[j] = e[j] / ev.area[j];   // GeV / cm^2
        for (int i = 0; i < n; ++i) {
            double* row = &out[(size_t)i * B2 * C];
            for (int l = 0; l < kBins; ++l)
                for (int k = 0; k < kBins; ++k) {
                    double s = 0;
                    for (const auto& p : ev.pairs[i]) s += p.ox[k] * p.oy[l] * dens[p.j];
                    row[(l * kBins + k) * C + c] = std::log1p(s / m_energy_unit_gev) / 4.0;
                }
        }
    }
    for (int i = 0; i < n; ++i) {
        double* row = &out[(size_t)i * B2 * C];
        const double* st = &m_block_static[(size_t)ev.block[i] * B2 * 2];
        for (int b = 0; b < B2; ++b) { row[b * C + m_channels] = st[2 * b]; row[b * C + m_channels + 1] = st[2 * b + 1]; }
        if (!m_mean.empty())
            for (int k = 0; k < B2 * C; ++k) row[k] -= m_mean[k];
    }
    return out;
}

std::vector<double> HitPatch::Embed(const std::vector<double>& inputs, int n) const {
    std::vector<double> a, out;
    blocks::Apply(m_net0, inputs, n, a);
    for (auto& v : a) v = std::max(0.0, v);
    blocks::Apply(m_net2, a, n, out);
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// share network

LocalNet::LocalNet(const SafeTensors& f) : m_core(f, "local") {
    Require(f.Meta("format_version") == "1", f.Path() + ": unknown format_version " + f.Meta("format_version"));
    m_with_bias = f.MetaInt("bias") == 1;
    m_with_patch = f.MetaInt("patch") == 1;
    if (m_with_bias) {
        Require(f.MetaInt("bias_per_layer") == 1, "only the distance bias with one output per layer is supported");
        m_bias = AttentionBias(f, m_core.Heads(), m_core.AttentionLayers());
    }
    if (m_with_patch) m_patch = HitPatch(f, m_core.DModel(), 1);
    Require(f.Has("patch_centre.mean") == (m_with_patch && f.MetaInt("patch_centre") == 1), "patch_centre metadata and tensors disagree");
}

std::vector<double> LocalNet::PatchInputs(const std::vector<OneDetHit>& hits) const {
    if (!m_with_patch || hits.empty()) return {};
    std::vector<double> energy(hits.size());
    for (size_t i = 0; i < hits.size(); ++i) energy[i] = std::exp(hits[i].features[2]);   // the network's energy: from ln E
    return m_patch.Inputs(m_patch.Prepare(hits), {&energy});
}

std::vector<double> LocalNet::Forward(const std::vector<OneDetHit>& hits) const {
    if (hits.empty()) return {};
    std::vector<double> add;
    if (m_with_patch) add = m_patch.Embed(PatchInputs(hits), (int)hits.size());
    return m_core.Forward(hits, add, m_with_bias ? m_bias.Compute(hits) : std::vector<std::vector<double>>{});
}

// ---------------------------------------------------------------------------------------------------------------------
// the whole method

LocalReco::LocalReco(const std::string& weights_file) : LocalReco(SafeTensors(weights_file)) {}

LocalReco::LocalReco(const SafeTensors& f) : m_net(f), m_steps(f) {}

std::vector<OneDetShower> LocalReco::Showers(const std::vector<OneDetHit>& hits) const {
    if (hits.empty()) return {};
    std::vector<OneDetShower> showers = m_steps.Assemble(m_net.Forward(hits), hits);
    for (auto& sh : showers) m_steps.Photon(sh, hits);
    return showers;
}

}  // namespace ilreco_ai
