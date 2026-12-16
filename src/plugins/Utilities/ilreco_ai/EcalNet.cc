#include "EcalNet.h"

#include <JANA/JException.h>

#include "SafeTensors.h"

#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>

namespace ilreco_ai {

EcalNet::EcalNet(const std::string& weights_file) {
    const std::string ext = ".safetensors";
    if (weights_file.size() >= ext.size() && weights_file.compare(weights_file.size() - ext.size(), ext.size(), ext) == 0)
        ReadSafeTensors(weights_file);
    else
        ReadEcalnet(weights_file);
}

void EcalNet::ReadSafeTensors(const std::string& weights_file) {
    try {
        const SafeTensors f(weights_file);
        if (f.Meta("type") != "ecalnet") throw JException("EcalNet: " + weights_file + " is no stitched network file (type " + f.Meta("type") + ")");
        if (f.Meta("format_version") != "1") throw JException("EcalNet: " + weights_file + ": unknown format_version " + f.Meta("format_version"));
        m_d_model = (int)f.MetaInt("d_model");
        m_layers = (int)f.MetaInt("n_layers");
        m_heads = (int)f.MetaInt("n_heads");
        m_d_ff = (int)f.MetaInt("d_ff");
        m_looped = f.MetaInt("looped") == 1;
        if (m_d_model <= 0 || m_heads <= 0 || m_d_model % m_heads != 0 || m_layers <= 0 || m_d_ff <= 0)
            throw JException("EcalNet: bad sizes in " + weights_file);
        // the values are float32 in the file; SafeTensors widens them to double exactly, so narrowing back is exact
        for (const auto& t : f.Tensors()) m_weights[t.first] = std::vector<float>(t.second.values.begin(), t.second.values.end());
    } catch (const JException&) {
        throw;
    } catch (const std::exception& e) {
        throw JException(std::string("EcalNet: ") + e.what());
    }
}

void EcalNet::ReadEcalnet(const std::string& weights_file) {
    std::ifstream in(weights_file, std::ios::binary);
    if (!in) throw JException("EcalNet: cannot read " + weights_file);
    std::string header;
    std::getline(in, header);
    std::istringstream hs(header);
    std::string magic, version; int n_tensors = 0;
    int looped = 0;
    hs >> magic >> version >> m_d_model >> m_layers >> m_heads >> m_d_ff >> n_tensors >> looped;   // older files lack the last field
    m_looped = looped == 1;
    if (magic != "ECALNET" || version != "v1") throw JException("EcalNet: not an ECALNET v1 file: " + weights_file);
    for (int i = 0; i < n_tensors; ++i) {
        std::string line;
        std::getline(in, line);
        std::istringstream ls(line);
        std::string name; int ndim; size_t count = 1;
        ls >> name >> ndim;
        for (int k = 0; k < ndim; ++k) { size_t dim; ls >> dim; count *= dim; }
        std::vector<float> values(count);
        in.read(reinterpret_cast<char*>(values.data()), count * sizeof(float));   // little endian, as written on x86
        if (!in) throw JException("EcalNet: truncated " + weights_file + " at " + name);
        m_weights[name] = std::move(values);
    }
}

const std::vector<float>& EcalNet::W(const std::string& name) const {
    auto it = m_weights.find(name);
    if (it == m_weights.end()) throw JException("EcalNet: no tensor " + name);
    return it->second;
}

// y (n x d_out) = x (n x d_in) W^T + b, with torch's Linear layout (W is d_out x d_in)
void EcalNet::Linear(const std::string& prefix, const Matrix& x, int n, int d_in, int d_out, Matrix& y) const {
    const auto& w = W(prefix + ".weight");
    const auto& b = W(prefix + ".bias");
    y.assign((size_t)n * d_out, 0.0);
    for (int i = 0; i < n; ++i)
        for (int o = 0; o < d_out; ++o) {
            double s = b[o];
            for (int k = 0; k < d_in; ++k) s += w[(size_t)o * d_in + k] * x[(size_t)i * d_in + k];
            y[(size_t)i * d_out + o] = s;
        }
}

void EcalNet::LayerNorm(const std::string& prefix, Matrix& x, int n, int d) const {
    const auto& w = W(prefix + ".weight");
    const auto& b = W(prefix + ".bias");
    for (int i = 0; i < n; ++i) {
        double mean = 0, var = 0;
        for (int k = 0; k < d; ++k) mean += x[(size_t)i * d + k];
        mean /= d;
        for (int k = 0; k < d; ++k) { const double z = x[(size_t)i * d + k] - mean; var += z * z; }
        var /= d;   // biased, as torch.nn.LayerNorm
        const double inv = 1.0 / std::sqrt(var + 1e-5);
        for (int k = 0; k < d; ++k) x[(size_t)i * d + k] = (x[(size_t)i * d + k] - mean) * inv * w[k] + b[k];
    }
}

std::vector<std::vector<double>> EcalNet::Shares(const Input& in) const {
    const int n = (int)in.features.size(), D = m_d_model, H = m_heads, dh = D / H;
    std::vector<std::vector<double>> out(n, std::vector<double>(kColumns, 0.0));
    if (n == 0) return out;
    Matrix x((size_t)n * 6);
    for (int i = 0; i < n; ++i) for (int k = 0; k < 6; ++k) x[(size_t)i * 6 + k] = in.features[i][k];
    Matrix h;
    Linear("embed", x, n, 6, D, h);

    // pre-norm encoder layers: h += attention(norm1(h)); h += feed-forward(norm2(h))
    for (int l = 0; l < m_layers; ++l) {
        const std::string p = "encoder.layers." + std::to_string(m_looped ? 0 : l);
        Matrix y = h;
        LayerNorm(p + ".norm1", y, n, D);
        const auto& wi = W(p + ".self_attn.in_proj_weight");   // (3D x D): rows of q, then k, then v
        const auto& bi = W(p + ".self_attn.in_proj_bias");
        Matrix qkv((size_t)n * 3 * D);
        for (int i = 0; i < n; ++i)
            for (int o = 0; o < 3 * D; ++o) {
                double s = bi[o];
                for (int k = 0; k < D; ++k) s += wi[(size_t)o * D + k] * y[(size_t)i * D + k];
                qkv[(size_t)i * 3 * D + o] = s;
            }
        Matrix att((size_t)n * D, 0.0);
        std::vector<double> score(n);
        const double scale = 1.0 / std::sqrt((double)dh);
        for (int hd = 0; hd < H; ++hd)
            for (int i = 0; i < n; ++i) {
                double mx = -std::numeric_limits<double>::infinity();
                for (int j = 0; j < n; ++j) {
                    double s = 0;
                    for (int k = 0; k < dh; ++k) s += qkv[(size_t)i * 3 * D + hd * dh + k] * qkv[(size_t)j * 3 * D + D + hd * dh + k];
                    score[j] = s * scale; mx = std::max(mx, score[j]);
                }
                double z = 0;
                for (int j = 0; j < n; ++j) { score[j] = std::exp(score[j] - mx); z += score[j]; }
                for (int k = 0; k < dh; ++k) {
                    double s = 0;
                    for (int j = 0; j < n; ++j) s += score[j] * qkv[(size_t)j * 3 * D + 2 * D + hd * dh + k];
                    att[(size_t)i * D + hd * dh + k] = s / z;
                }
            }
        Matrix proj;
        Linear(p + ".self_attn.out_proj", att, n, D, D, proj);
        for (size_t k = 0; k < h.size(); ++k) h[k] += proj[k];
        y = h;
        LayerNorm(p + ".norm2", y, n, D);
        Matrix f1, f2;
        Linear(p + ".linear1", y, n, D, m_d_ff, f1);
        for (auto& v : f1) v = std::max(0.0, v);
        Linear(p + ".linear2", f1, n, m_d_ff, D, f2);
        for (size_t k = 0; k < h.size(); ++k) h[k] += f2[k];
    }
    LayerNorm("norm", h, n, D);

    // share head: score of candidate j of hit i = MLP(h_i, h of the hit in that cell or 0, offset/3, occupied)
    const auto& w0 = W("cand_head.0.weight"); const auto& b0 = W("cand_head.0.bias");
    const auto& w2 = W("cand_head.2.weight"); const auto& b2 = W("cand_head.2.bias");
    const auto& we = W("extra_head.weight");  const auto& be = W("extra_head.bias");
    const int d_in = 2 * D + 3;
    std::vector<double> feat(d_in), hidden(D);
    for (int i = 0; i < n; ++i) {
        std::vector<double> s(kColumns, -std::numeric_limits<double>::infinity());
        for (int j = 0; j < kCandidates; ++j) {
            if (!in.exists[i][j]) continue;
            const int occ = in.occupant[i][j];
            for (int k = 0; k < D; ++k) { feat[k] = h[(size_t)i * D + k]; feat[D + k] = occ >= 0 ? h[(size_t)occ * D + k] : 0.0; }
            feat[2 * D] = (j / 7 - 3) / 3.0; feat[2 * D + 1] = (j % 7 - 3) / 3.0; feat[2 * D + 2] = occ >= 0 ? 1.0 : 0.0;
            for (int o = 0; o < D; ++o) {
                double a = b0[o];
                for (int k = 0; k < d_in; ++k) a += w0[(size_t)o * d_in + k] * feat[k];
                hidden[o] = std::max(0.0, a);
            }
            double sc = b2[0];
            for (int o = 0; o < D; ++o) sc += w2[o] * hidden[o];
            s[j] = sc;
        }
        for (int e = 0; e < 2; ++e) {
            double sc = be[e];
            for (int k = 0; k < D; ++k) sc += we[(size_t)e * D + k] * h[(size_t)i * D + k];
            s[kCandidates + e] = sc;
        }
        double mx = -std::numeric_limits<double>::infinity();
        for (double v : s) mx = std::max(mx, v);
        double z = 0;
        for (int c = 0; c < kColumns; ++c) { out[i][c] = std::isinf(s[c]) ? 0.0 : std::exp(s[c] - mx); z += out[i][c]; }
        for (int c = 0; c < kColumns; ++c) out[i][c] /= z;
    }
    return out;
}

}  // namespace ilreco_ai
