// IlrecoGrid: one calorimeter grid reconstructed by the island library ilreco (emcal/ilreco).
//
// The crystals and the glass are two grids with their own cell size, shower profile and seed scaling; the plugin holds
// two builds of ilreco for that (ilreco_pwo.c, ilreco_lg.c). A grid also answers the share question: the fraction of a
// shower's energy expected in a cell at a given offset, from the same profile table ilreco uses (profile_mean in
// ilreco.c), so that a hit's energy is split among the showers of its grid as ilreco's iteration does at convergence.
#ifndef _IlrecoGrid_h_
#define _IlrecoGrid_h_

#include <string>
#include <vector>

namespace ilreco {

class IlrecoGrid {
public:
    struct Hit { int col, row; double energy; };
    struct Cluster { double energy, x, y; int size; };   // x, y in cell units (x == col: centre of that column)

    // lead_glass selects the build (seed scaling); profile_file is the grid's shower profile table (prof_pwo.dat or prof_lg.dat);
    // mask[row * n_cols + col] != 0 where a cell exists
    IlrecoGrid(bool lead_glass, int n_cols, int n_rows, const std::string& profile_file,
               const std::vector<unsigned char>& mask, double seed_gev, double split_threshold = -1, double zcal = 573);
    ~IlrecoGrid();
    IlrecoGrid(const IlrecoGrid&) = delete;
    IlrecoGrid& operator=(const IlrecoGrid&) = delete;

    // clusters of one event, energy-descending (ilreco's order); hits on missing cells must not be passed
    std::vector<Cluster> Reconstruct(const std::vector<Hit>& hits);
    // mean fraction of a shower's energy in a cell at offset (dx, dy) cells; 0 beyond 5 cells
    double ProfileFraction(double dx, double dy) const;

private:
    bool m_lead_glass;
    void* m_config = nullptr;      // ilreco_config of the selected build
    void* m_workspace = nullptr;   // ilreco_workspace, one per factory instance (one thread)
    std::vector<double> m_profile; // (kNodes + 1)^2 table of profile_mean nodes, 0.01 cell apart
};

}  // namespace ilreco

#endif
