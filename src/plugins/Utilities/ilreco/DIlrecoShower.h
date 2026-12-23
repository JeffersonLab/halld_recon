// DIlrecoShower: one shower of the ILRECO method, before it becomes a DECALShower or DFCALShower.
//
// DIlrecoShower_factory makes the list per event (both grids, joined by the stitching); DECALShower_factory_ILRECO and
// DFCALShower_factory_ILRECO convert it, so the two shower types come from one reconstruction of the event.
#ifndef _DIlrecoShower_h_
#define _DIlrecoShower_h_

#include <JANA/JObject.h>

#include <vector>

namespace ilreco {

struct DIlrecoShower : public JObject {
    JOBJECT_PUBLIC(DIlrecoShower);

    int detector = 0;          // 1 = ECAL (crystals), 2 = FCAL (glass): the grid holding most of the energy
    double E = 0, x = 0, y = 0, z = 0, t = 0;   // GeV, cm (z = face + depth), ns
    double sigma_E = 0, sigma_x = 0, sigma_t = 0;
    int nBlocks = 0;
    bool merged = false;       // made of crystal and glass showers joined at the border (stitching 1 or 2)
    // isNearBorder of the DECALShower / DFCALShower made from it. DNeutralShower joins a crystal and a glass shower
    // that both carry it. With stitching 1 or 2 ILRECO decides the border pairs itself: false on every shower by default.
    // With stitching 0: set by position, as the default shower factories set it, so DNeutralShower joins as for them.
    bool near_border = false;
    struct Hit { int detector, row, column; double energy; const JObject* source; };
    std::vector<Hit> hits;     // energy taken from each block; source = the DECALHit or DFCALHit

    void Summarize(JObjectSummary& summary) const override {
        summary.add(detector, "det", "%d");
        summary.add(E, "E(GeV)", "%f");
        summary.add(x, "x(cm)", "%f");
        summary.add(y, "y(cm)", "%f");
        summary.add(z, "z(cm)", "%f");
        summary.add(t, "t(ns)", "%f");
        summary.add((int)hits.size(), "hits", "%d");
        summary.add((int)merged, "merged", "%d");
    }
};

}  // namespace ilreco

#endif
