// DShowerHitShares: the energy a shower takes from each calorimeter block.
//
// A block between two photons holds energy of both, so a reconstruction gives every hit a share per shower
// (one hit can feed several showers). DECALShower_factory_ILRECO and DFCALShower_factory_ILRECO attach one
// DShowerHitShares to every shower they make (AddAssociatedObjectAutoDelete); read it with shower->GetSingle().
// The default showers carry no such object: their hits are those of their clusters.
#ifndef _DShowerHitShares_h_
#define _DShowerHitShares_h_

#include <JANA/JObject.h>

#include <vector>

namespace ilreco {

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

    void Summarize(JObjectSummary& summary) const override {
        summary.add((int)entries.size(), "blocks", "%d");
    }
};

}  // namespace ilreco

#endif
