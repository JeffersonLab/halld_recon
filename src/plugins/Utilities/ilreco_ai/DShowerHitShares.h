// DShowerHitShares: the energy a shower takes from each calorimeter block.
//
// A block between two photons holds energy of both, so a reconstruction gives every hit a share per shower
// (one hit can feed several showers). The ILRECO and AI factories of this plugin attach one
// DShowerHitShares to every DECALShower and DFCALShower they make (AddAssociatedObject); the dump reads it.
// The collaboration's showers carry no such object: the dump takes their links from the clusters instead.
#ifndef _DShowerHitShares_h_
#define _DShowerHitShares_h_

#include <JANA/JObject.h>

#include <vector>

namespace ilreco_ai {

struct DShowerHitShares : public JObject {
    JOBJECT_PUBLIC(DShowerHitShares);

    // One entry per block the shower takes energy from. detector: 1 = ECAL (PbWO4), 2 = FCAL (lead glass).
    struct Entry {
        int detector;
        int row;
        int column;
        float energy;   // GeV taken by this shower from the block (share times the block energy)
    };
    std::vector<Entry> entries;
    float confidence = -1;   // method's own confidence in the shower, -1 when it gives none

    void Summarize(JObjectSummary& summary) const override {
        summary.add((int)entries.size(), "blocks", "%d");
        summary.add(confidence, "confidence", "%f");
    }
};

}  // namespace ilreco_ai

#endif
