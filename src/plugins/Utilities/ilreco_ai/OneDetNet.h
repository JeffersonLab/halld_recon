// OneDetNet: the one-detector calorimeter network, its shower assembly and its shower head in plain C++.
//
// The calorimeter is treated as one detector: crystal and glass hits of an event go through the network together and
// nothing below branches on the detector. Three steps turn the hits of one event into showers:
//
//   shares     a pre-norm transformer encoder over all hits of the event, then a pointer head: every hit i gives a
//              score to every hit j within the pointer radius (itself included) as the centre of the shower it
//              belongs to, and one score to "no shower". A softmax over a row gives the shares of hit i. With two
//              passes, every hit is then told how much energy the first answer gave it as a centre, one more encoder
//              layer runs, and the same pointer head answers again (the second answer is the result).
//   assembly   ("plain") S_j = sum_i E_i A_ij is the energy the hits give to centre hit j; every centre with S_j of at
//              least the shower threshold is a shower, made of the hits i with their taken energies E_i A_ij.
//   photon     a small deep-sets network (the shower head) reads the hits of one shower and gives the photon energy
//              (S times a learned factor), a shift of the log-weighted centroid, and the three stated errors; z and t
//              are the taken-energy means of the hits' face z and time.
//
// The weights, the sizes and the constants of the method are read from one safetensors file exported by the training
// code. Everything is computed in double precision in one thread, so identical input gives identical output on every
// machine. Checked on simulated events against the training code: run in double precision it gives the same showers
// to about 1e-12. Run in single precision, as in training, it gives the same showers (same count, centres and hits),
// but the network amplifies single-precision rounding: shares differ by up to a few 1e-4 and shower energies by up to
// about 1e-3 relative in rare showers (typically 1e-7 and below). That spread belongs to the single-precision run.
#ifndef _OneDetNet_h_
#define _OneDetNet_h_

#include <array>
#include <string>
#include <vector>

#include "NetBlocks.h"
#include "SafeTensors.h"

namespace ilreco_ai {

// One selected hit of the event, as the training files describe it.
struct OneDetHit {
    // The network's inputs, properties of the block the hit sits in: x/100, y/100 (cm), ln E (GeV), is crystal,
    // is glass, block size/4 (cm). The training files store these in single precision; xy below is that stored x/100
    // and y/100 times 100, again in single precision. Giving the same rounded numbers reproduces the training code's
    // results to the last digits; any other rounding moves them at the level of 1e-7.
    std::array<double, 6> features{};
    double x = 0, y = 0;   // block centre, cm
    double z = 0;          // z of the block's front face, cm
    double t = 0;          // hit time, ns (the shower time is the taken-energy mean of these)
    double E = 0;          // hit energy, GeV (the assembly reads this; the network reads ln E from the features)
    int detector = 0;      // bookkeeping only: copied to the showers whose centre is this hit
};

struct OneDetShower {
    int centre = -1;       // index of the centre hit in the event's hit list
    int detector = 0;      // detector of the centre hit
    double S = 0;          // summed taken energy, GeV
    double E = 0;          // photon energy from the shower head, GeV
    double x = 0, y = 0;   // photon position from the shower head, cm
    double z = 0, t = 0;   // taken-energy mean of the hits' face z (cm) and time (ns)
    double sigma_E = 0, sigma_x = 0, sigma_y = 0;   // stated errors from the shower head
    double x_lin = 0, y_lin = 0;                    // taken-energy centroid, cm
    double x_log = 0, y_log = 0;                    // log-weighted centroid, cm (the head's reference point)
    std::vector<int> hits;                          // hit indices, increasing
    std::vector<double> taken;                      // energy each hit gives this shower, GeV
};

// The share network.
class OneDetNet {
public:
    // `type` is the metadata type the file must carry: "onedet" for this network; the local-contrast network
    // (LocalNet.h) builds its core, this same network, from a file of type "local".
    explicit OneDetNet(const SafeTensors& file, const std::string& type = "onedet");

    // Log-shares of one event, row-major n x (n + 1): entry (i, j < n) is ln A_ij, the share of hit i's energy given
    // to centre hit j (-infinity beyond the pointer radius); entry (i, n) is the share of "no shower".
    std::vector<double> Forward(const std::vector<OneDetHit>& hits) const;
    // The same with two additions from outside (the local-contrast network's inputs): embed_add, empty or n x d_model,
    // is added to the hit embeddings before the encoder; attn_bias, empty or one entry per attention layer (the encoder
    // layers, then the second pass's layer), each empty or heads x n x n, is added to that layer's attention logits.
    std::vector<double> Forward(const std::vector<OneDetHit>& hits, const std::vector<double>& embed_add,
                                const std::vector<std::vector<double>>& attn_bias) const;

    int Passes() const { return m_passes; }
    double RadiusCm() const { return m_radius_cm; }
    int DModel() const { return m_d_model; }
    int Heads() const { return m_n_heads; }
    int AttentionLayers() const { return m_n_layers + (m_passes == 2 ? 1 : 0); }

private:
    using Linear = blocks::Linear;
    using LayerNorm = blocks::LayerNorm;
    using EncoderLayer = blocks::EncoderLayer;

    // The pointer head on normalised embeddings hn (n x d): log-shares n x (n + 1).
    void Answer(const std::vector<double>& hn, const std::vector<OneDetHit>& hits, std::vector<double>& out) const;

    int m_d_model = 0, m_n_layers = 0, m_n_heads = 0, m_d_ff = 0, m_passes = 1;
    double m_radius_cm = 0, m_geo_scale_cm = 0, m_feedback_scale_gev = 0;
    Linear m_embed;
    std::vector<EncoderLayer> m_layers;
    LayerNorm m_norm;
    Linear m_from_hit, m_from_centre, m_from_geo, m_pair_out, m_none_head;
    // second pass
    Linear m_feedback;
    EncoderLayer m_refine;
    LayerNorm m_norm2;
};

// The shower head: per-hit tokens and globals of one shower -> six numbers (ln(E/S), dx, dy, and the logarithms of
// their three widths).
class OneDetShowerHead {
public:
    static constexpr int kTokenSize = 7;    // dx/4, dy/4 from the log-weighted centroid, ln taken, taken/S, is crystal, is glass, block size/4
    static constexpr int kGlobalSize = 4;   // ln S, x_log/100, y_log/100, ln(number of tokens)

    OneDetShowerHead(const SafeTensors& file, const std::string& prefix);
    // tokens: m x kTokenSize row-major
    std::array<double, 6> Forward(const std::vector<double>& tokens, int m, const std::array<double, kGlobalSize>& globals) const;

private:
    struct Linear { int d_in = 0, d_out = 0; std::vector<double> w, b; };
    static Linear Read(const SafeTensors& f, const std::string& name, int d_in, int d_out);
    static void Apply(const Linear& l, const double* x, double* y, bool relu);
    int m_d = 0;
    Linear m_hit0, m_hit2, m_out0, m_out2, m_out4;
};

// The steps after the shares, shared by the methods that end in the shower head: the plain assembly and the photon
// step, with their constants from the exported file (shower_min_gev, log_weight_w0, head_min_part, max_shower_hits,
// and the head's weights under "head.").
class OneDetShowerSteps {
public:
    explicit OneDetShowerSteps(const SafeTensors& file);

    // Plain assembly of log-shares n x (n + 1): showers with centre, detector, S, hits and taken only.
    std::vector<OneDetShower> Assemble(const std::vector<double>& log_shares, const std::vector<OneDetHit>& hits) const;
    // Fills the rest of a shower whose hits, taken energies and S are set: centroids, z, t, and the shower head's
    // energy, position and errors.
    void Photon(OneDetShower& shower, const std::vector<OneDetHit>& hits) const;

    double ShowerMinGev() const { return m_shower_min_gev; }

private:
    OneDetShowerHead m_head;
    double m_shower_min_gev = 0, m_log_weight_w0 = 0, m_head_min_part = 0;
    int m_max_shower_hits = 0;
};

// The whole method: network, plain assembly and shower head, from one exported file.
class OneDetReco {
public:
    explicit OneDetReco(const std::string& weights_file);

    // Showers of one event, ordered by the index of their centre hit. An event without hits has no showers.
    std::vector<OneDetShower> Showers(const std::vector<OneDetHit>& hits) const;

    // The steps one by one, for checks: the plain assembly of log-shares (showers with centre, S, hits, taken only)
    // and the photon step that fills the rest of a shower.
    std::vector<OneDetShower> Assemble(const std::vector<double>& log_shares, const std::vector<OneDetHit>& hits) const {
        return m_steps.Assemble(log_shares, hits);
    }
    void Photon(OneDetShower& shower, const std::vector<OneDetHit>& hits) const { m_steps.Photon(shower, hits); }

    const OneDetNet& Net() const { return m_net; }

private:
    explicit OneDetReco(const SafeTensors& file);
    OneDetNet m_net;
    OneDetShowerSteps m_steps;
};

}  // namespace ilreco_ai

#endif
