// PeelReco: the peeling network with the local inputs, its loop and its showers, in plain C++.
//
// Peeling takes the photons of an event one by one. The state of the event is the energy still left in every hit (at
// the start the hit energy). One step:
//   anchor     the hit with the most energy left (the first one on a tie);
//   network    a pre-norm transformer encoder over all hits, each with its six base features, five numbers of the
//              state (ln(left + 1 MeV), left / (E + 1e-6), is the anchor, ln(anchor's left + 1 MeV), ln(event's left
//              + 1 MeV)) and its place relative to the anchor ((x, y) - anchor's, in units of the geometry scale, and
//              that distance); the attention has the distance bias of LocalNet.h, the embedding the picture of
//              LocalNet.h with two energy channels (the hit energy and the energy left). Then for every hit the
//              fraction of its LEFT energy that belongs to the anchor's photon (a pointer head with one centre, the
//              anchor), and one score: is this a new shower;
//   subtract   the hits lose what was taken. A step that takes less than the stuck amount removes the anchor hit, so
//              that the loop moves on.
// The loop ends when less than the shower threshold is left in the event, or after the maximum number of steps. A
// step with a score of at least the score threshold gives a shower: its hits that give at least the minimum part of
// what the step took, if they hold at least the shower threshold. The shower head (OneDetShowerSteps) then gives the
// photon. What a hit gives over all steps never exceeds its energy.
//
// Everything is computed in double precision in one thread. The loop has discrete decisions (the anchor, the stop,
// the stuck rule, the thresholds), so a difference in the last digits can change a step near a threshold; checked
// against the training code run in double precision on simulated events.
#ifndef _PeelReco_h_
#define _PeelReco_h_

#include <string>
#include <vector>

#include "LocalNet.h"
#include "NetBlocks.h"
#include "OneDetNet.h"
#include "SafeTensors.h"

namespace ilreco_ai {

// One step of the loop.
struct PeelStep {
    int anchor = -1;
    double score = 0;            // the network's score (after the sigmoid)
    double left_before = 0;      // energy left in the event before the step, GeV
    std::vector<double> taken;   // energy taken from every hit, GeV
    bool stuck = false;          // the anchor hit was removed after this step
};

// The network of one step.
class PeelNet {
public:
    explicit PeelNet(const SafeTensors& file);

    // What does not change from step to step: the distance bias and the picture's geometry.
    struct Event {
        std::vector<std::vector<double>> attn_bias;
        HitPatch::Event patch;
        std::vector<double> energy;   // exp(ln E feature), the network's hit energy
    };
    Event Prepare(const std::vector<OneDetHit>& hits) const;

    // One step on the energies left: the fraction of every hit's left energy taken (after the sigmoid), the score
    // (after the sigmoid) and the anchor.
    void Step(const Event& ev, const std::vector<OneDetHit>& hits, const std::vector<double>& left, std::vector<double>& frac,
              double& score, int& anchor) const;
    // The picture inputs at this state (n x 196), for checks; empty without the picture.
    std::vector<double> PatchInputs(const Event& ev, const std::vector<double>& left) const;

    double GeoScaleCm() const { return m_geo_scale_cm; }

private:
    int m_d_model = 0, m_n_layers = 0, m_n_heads = 0, m_d_ff = 0;
    double m_geo_scale_cm = 0, m_left_floor_gev = 0;
    bool m_with_bias = false, m_with_patch = false;
    blocks::Linear m_embed, m_from_hit, m_from_anchor, m_from_geo, m_frac_out, m_score0, m_score2;
    std::vector<blocks::EncoderLayer> m_layers;
    blocks::LayerNorm m_norm;
    AttentionBias m_bias;
    HitPatch m_patch;
};

// The whole method from one exported file (metadata type "peel_local").
class PeelReco {
public:
    explicit PeelReco(const std::string& weights_file);

    // Showers of one event, in the order the loop found them. An event without hits has no showers.
    std::vector<OneDetShower> Showers(const std::vector<OneDetHit>& hits) const;

    // The steps one by one, for checks: the loop, and the showers of its steps (centre = the hit that gives the
    // shower most; hits, taken and S set; Steps().Photon fills the rest).
    std::vector<PeelStep> Peel(const std::vector<OneDetHit>& hits) const;
    std::vector<OneDetShower> Build(const std::vector<PeelStep>& steps, const std::vector<OneDetHit>& hits) const;

    const PeelNet& Net() const { return m_net; }
    const OneDetShowerSteps& Steps() const { return m_steps; }

private:
    explicit PeelReco(const SafeTensors& file);
    PeelNet m_net;
    OneDetShowerSteps m_steps;
    int m_max_steps = 0;
    double m_shower_min_gev = 0, m_stuck_gev = 0, m_score_min = 0, m_hit_min_part = 0;
};

}  // namespace ilreco_ai

#endif
