#include "NetBlocks.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ilreco_ai {
namespace blocks {

namespace {
constexpr double kInf = std::numeric_limits<double>::infinity();
}

Linear ReadLinear(const SafeTensors& f, const std::string& name, int d_in, int d_out, bool bias, const std::string& what) {
    Linear l;
    l.d_in = d_in; l.d_out = d_out;
    l.w = f.Get(name + ".weight", {d_out, d_in}).values;
    if (bias) l.b = f.Get(name + ".bias", {d_out}).values;
    else if (f.Has(name + ".bias")) throw std::runtime_error(what + ": " + name + " has a bias this code does not apply");
    return l;
}

LayerNorm ReadLayerNorm(const SafeTensors& f, const std::string& name, int d) {
    return LayerNorm{f.Get(name + ".weight", {d}).values, f.Get(name + ".bias", {d}).values};
}

EncoderLayer ReadEncoderLayer(const SafeTensors& f, const std::string& p, int D, int d_ff, const std::string& what) {
    EncoderLayer e;
    e.in_proj.d_in = D; e.in_proj.d_out = 3 * D;
    e.in_proj.w = f.Get(p + ".self_attn.in_proj_weight", {3 * D, D}).values;
    e.in_proj.b = f.Get(p + ".self_attn.in_proj_bias", {3 * D}).values;
    e.out_proj = ReadLinear(f, p + ".self_attn.out_proj", D, D, true, what);
    e.linear1 = ReadLinear(f, p + ".linear1", D, d_ff, true, what);
    e.linear2 = ReadLinear(f, p + ".linear2", d_ff, D, true, what);
    e.norm1 = ReadLayerNorm(f, p + ".norm1", D);
    e.norm2 = ReadLayerNorm(f, p + ".norm2", D);
    return e;
}

void Apply(const Linear& l, const std::vector<double>& x, int n, std::vector<double>& y) {
    y.assign((size_t)n * l.d_out, 0.0);
    for (int i = 0; i < n; ++i) {
        const double* xi = &x[(size_t)i * l.d_in];
        for (int o = 0; o < l.d_out; ++o) {
            const double* wo = &l.w[(size_t)o * l.d_in];
            double s = l.b.empty() ? 0.0 : l.b[o];
            for (int k = 0; k < l.d_in; ++k) s += wo[k] * xi[k];
            y[(size_t)i * l.d_out + o] = s;
        }
    }
}

void ApplyRow(const Linear& l, const double* x, double* y, bool relu) {
    for (int o = 0; o < l.d_out; ++o) {
        const double* wo = &l.w[(size_t)o * l.d_in];
        double s = l.b.empty() ? 0.0 : l.b[o];
        for (int k = 0; k < l.d_in; ++k) s += wo[k] * x[k];
        y[o] = relu ? std::max(0.0, s) : s;
    }
}

void Normalize(const LayerNorm& ln, std::vector<double>& x, int n, int d) {
    for (int i = 0; i < n; ++i) {
        double* xi = &x[(size_t)i * d];
        double mean = 0, var = 0;
        for (int k = 0; k < d; ++k) mean += xi[k];
        mean /= d;
        for (int k = 0; k < d; ++k) { const double z = xi[k] - mean; var += z * z; }
        var /= d;
        const double inv = 1.0 / std::sqrt(var + 1e-5);
        for (int k = 0; k < d; ++k) xi[k] = (xi[k] - mean) * inv * ln.w[k] + ln.b[k];
    }
}

void Encode(const EncoderLayer& e, std::vector<double>& h, int n, int D, int H, const std::vector<double>& attn_bias) {
    const int dh = D / H;
    const bool with_bias = !attn_bias.empty();
    if (with_bias && attn_bias.size() != (size_t)H * n * n) throw std::runtime_error("Encode: attention bias of the wrong size");
    std::vector<double> y = h;
    Normalize(e.norm1, y, n, D);
    std::vector<double> qkv;
    Apply(e.in_proj, y, n, qkv);
    std::vector<double> att((size_t)n * D, 0.0), score(n);
    const double scale = 1.0 / std::sqrt((double)dh);
    for (int hd = 0; hd < H; ++hd)
        for (int i = 0; i < n; ++i) {
            const double* q = &qkv[(size_t)i * 3 * D + hd * dh];
            const double* bias = with_bias ? &attn_bias[((size_t)hd * n + i) * n] : nullptr;
            double mx = -kInf;
            for (int j = 0; j < n; ++j) {
                const double* kj = &qkv[(size_t)j * 3 * D + D + hd * dh];
                double s = 0;
                for (int k = 0; k < dh; ++k) s += q[k] * kj[k];
                score[j] = s * scale;
                if (bias) score[j] += bias[j];
                mx = std::max(mx, score[j]);
            }
            double z = 0;
            for (int j = 0; j < n; ++j) { score[j] = std::exp(score[j] - mx); z += score[j]; }
            for (int k = 0; k < dh; ++k) {
                double s = 0;
                for (int j = 0; j < n; ++j) s += score[j] * qkv[(size_t)j * 3 * D + 2 * D + hd * dh + k];
                att[(size_t)i * D + hd * dh + k] = s / z;
            }
        }
    std::vector<double> proj;
    Apply(e.out_proj, att, n, proj);
    for (size_t k = 0; k < h.size(); ++k) h[k] += proj[k];
    y = h;
    Normalize(e.norm2, y, n, D);
    std::vector<double> f1, f2;
    Apply(e.linear1, y, n, f1);
    for (auto& v : f1) v = std::max(0.0, v);
    Apply(e.linear2, f1, n, f2);
    for (size_t k = 0; k < h.size(); ++k) h[k] += f2[k];
}

}  // namespace blocks
}  // namespace ilreco_ai
