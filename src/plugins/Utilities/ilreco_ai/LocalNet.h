// LocalNet: the one-detector network with two local inputs ("picture + distance bias"), in plain C++.
//
// The network is OneDetNet (OneDetNet.h: encoder over all hits, pointer head, second pass) with two additions, both
// the same for every hit of the calorimeter:
//   distance bias  every attention layer (the encoder's and the second pass's) gets an additive term per head and per
//                  pair of hits (i, j) in its attention logits: a small MLP of the vector from hit i to hit j,
//                  (dx/4, dy/4, d/4, ln(d + 0.5)) in cm, 4 -> 16 -> ReLU -> (layers x heads), one output per layer
//                  and head, no constant.
//   picture        every hit gets a 7 x 7 picture of fixed 2 cm bins centred on its block centre, three numbers per
//                  bin: the energy of the event's hits under the bin by overlap area (ln(1 + E / 10 MeV) / 4), the
//                  fraction of the bin covered by blocks of the calorimeter and the overlap-weighted block size / 4 cm
//                  (both a table per block, kept in the weights file). Optionally minus a fixed mean per input (kept
//                  in the file). 147 numbers -> MLP (147 -> 128 -> ReLU -> d) -> added to the hit embedding.
// The shares then go through the plain assembly and the shower head as in OneDetReco. Everything is in double
// precision in one thread.
//
// The two local inputs are separate classes, so that the peeling network (PeelReco.h) uses them too: its picture has
// one more energy channel (the energy still left in every hit).
#ifndef _LocalNet_h_
#define _LocalNet_h_

#include <string>
#include <vector>

#include "NetBlocks.h"
#include "OneDetNet.h"
#include "SafeTensors.h"

namespace ilreco_ai {

// The distance bias: per attention layer, heads x n x n (head, query hit i, key hit j).
class AttentionBias {
public:
    AttentionBias() = default;
    // Reads attn_bias.0 (16 x 4 with bias) and attn_bias.2 ((layers x heads) x 16, no bias).
    AttentionBias(const SafeTensors& f, int n_heads, int n_layers);
    std::vector<std::vector<double>> Compute(const std::vector<OneDetHit>& hits) const;

private:
    int m_heads = 0, m_layers = 0;
    blocks::Linear m_in, m_out;
};

// The picture of every hit.
class HitPatch {
public:
    static constexpr int kBins = 7;   // bins per side

    // The geometry of one event's pictures, computed once per event: per hit the block it sits in, and the overlap
    // lengths of its bins with the blocks of the other hits (only blocks that overlap at least one bin in x and y).
    struct Event {
        int n = 0;
        std::vector<int> block;                 // per hit: index of its block in the file's block table
        std::vector<double> area;               // per hit: max(block size, 1e-3 cm)^2
        struct Pair { int j; double ox[kBins], oy[kBins]; };
        std::vector<std::vector<Pair>> pairs;   // per hit i: the hits j whose blocks overlap its picture
    };

    HitPatch() = default;
    // energy_channels: energies per hit given to Inputs (1: the hit energy; the peeling network: 2, the hit energy and
    // the energy left). Reads block_xy, block_patch, patch_net.0, patch_net.2 and, when present, patch_centre.mean.
    HitPatch(const SafeTensors& f, int d_model, int energy_channels);

    Event Prepare(const std::vector<OneDetHit>& hits) const;
    // The picture inputs, n x (49 x (energy_channels + 2)): per bin (y bin major, x bin minor) the energy channels,
    // then cover and size; minus the fixed means when the file has them. energies: energy_channels vectors of n GeV.
    std::vector<double> Inputs(const Event& ev, const std::vector<const std::vector<double>*>& energies) const;
    // The MLP on the inputs: the addition to the hit embeddings, n x d_model.
    std::vector<double> Embed(const std::vector<double>& inputs, int n) const;
    int InputSize() const { return kBins * kBins * (m_channels + 2); }

private:
    int m_channels = 0;
    double m_bin_cm = 0, m_energy_unit_gev = 0;
    std::vector<double> m_block_xy, m_block_static, m_mean;   // block_xy: blocks x 2; static: blocks x 49 x 2 (cover, size/4)
    blocks::Linear m_net0, m_net2;
};

// The share network.
class LocalNet {
public:
    explicit LocalNet(const SafeTensors& file);

    // Log-shares of one event, n x (n + 1), as OneDetNet::Forward.
    std::vector<double> Forward(const std::vector<OneDetHit>& hits) const;
    // The picture inputs of one event (n x 147), for checks; empty without the picture.
    std::vector<double> PatchInputs(const std::vector<OneDetHit>& hits) const;

private:
    OneDetNet m_core;
    bool m_with_bias = false, m_with_patch = false;
    AttentionBias m_bias;
    HitPatch m_patch;
};

// The whole method: network, plain assembly and shower head, from one exported file (metadata type "local").
class LocalReco {
public:
    explicit LocalReco(const std::string& weights_file);

    // Showers of one event, ordered by the index of their centre hit. An event without hits has no showers.
    std::vector<OneDetShower> Showers(const std::vector<OneDetHit>& hits) const;

    const LocalNet& Net() const { return m_net; }
    const OneDetShowerSteps& Steps() const { return m_steps; }

private:
    explicit LocalReco(const SafeTensors& file);
    LocalNet m_net;
    OneDetShowerSteps m_steps;
};

}  // namespace ilreco_ai

#endif
