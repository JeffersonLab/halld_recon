#include "IlrecoGrid.h"

#include <JANA/JException.h>

#include <cmath>
#include <cstdio>

#include "ilreco.h"

// The lead-glass build of ilreco (ilreco_lg.c renames its public functions)
extern "C" {
ilreco_config* ilreco_lg_config_create(int32_t n_cols, int32_t n_rows, const char* profile_path, char* errbuf, size_t errbuf_len);
void ilreco_lg_config_destroy(ilreco_config* cfg);
int32_t ilreco_lg_config_set_cell_mask(ilreco_config* cfg, const unsigned char* mask);
void ilreco_lg_config_set_seed_threshold(ilreco_config* cfg, double min_seed_gev);
void ilreco_lg_config_set_split(ilreco_config* cfg, int32_t enabled);
void ilreco_lg_config_set_split_threshold(ilreco_config* cfg, double delta);
void ilreco_lg_config_set_zcal(ilreco_config* cfg, double zcal);
ilreco_workspace* ilreco_lg_workspace_create(const ilreco_config* cfg);
void ilreco_lg_workspace_destroy(ilreco_workspace* ws);
int32_t ilreco_lg_reconstruct(ilreco_workspace* ws, const ilreco_hit* hits, int32_t n_hits, ilreco_cluster* out, int32_t max_out);
}

namespace {
constexpr int kNodes = 500;        // NPROF of ilreco.c: profile nodes 0..500 per axis, 0.01 cell apart
constexpr int kMaxClusters = 256;
}

namespace ilreco {

IlrecoGrid::IlrecoGrid(bool lead_glass, int n_cols, int n_rows, const std::string& profile_file,
                       const std::vector<unsigned char>& mask, double seed_gev, double split_threshold, double zcal)
    : m_lead_glass(lead_glass) {
    const std::string& path = profile_file;
    char err[256] = {0};
    ilreco_config* cfg = lead_glass ? ilreco_lg_config_create(n_cols, n_rows, path.c_str(), err, sizeof err)
                                    : ilreco_config_create(n_cols, n_rows, path.c_str(), err, sizeof err);
    if (!cfg) throw JException(std::string("IlrecoGrid: ") + err);
    if ((lead_glass ? ilreco_lg_config_set_cell_mask(cfg, mask.data()) : ilreco_config_set_cell_mask(cfg, mask.data())) != 0)
        throw JException("IlrecoGrid: invalid cell mask");
    if (lead_glass) ilreco_lg_config_set_seed_threshold(cfg, seed_gev);
    else ilreco_config_set_seed_threshold(cfg, seed_gev);
    // the library's second-order two-gamma split of each cluster peak (off unless split_threshold >= 0): accepted when
    // the profile-fit chi2 per degree of freedom improves by more than split_threshold and the pair passes the library's
    // invariant-mass cut sqrt(E1*E2)*d > 1.7e-3*zcal, d in cells
    const bool split = split_threshold >= 0;
    if (lead_glass) {
        ilreco_lg_config_set_zcal(cfg, zcal);
        ilreco_lg_config_set_split(cfg, split);
        if (split) ilreco_lg_config_set_split_threshold(cfg, split_threshold);
    } else {
        ilreco_config_set_zcal(cfg, zcal);
        ilreco_config_set_split(cfg, split);
        if (split) ilreco_config_set_split_threshold(cfg, split_threshold);
    }
    m_config = cfg;
    m_workspace = lead_glass ? (void*)ilreco_lg_workspace_create(cfg) : (void*)ilreco_workspace_create(cfg);

    // the share profile: the same table, read the way ilreco.c load_profile reads it
    m_profile.assign((kNodes + 2) * (kNodes + 2), 0.0);
    FILE* fp = fopen(path.c_str(), "r");
    if (!fp) throw JException("IlrecoGrid: cannot read " + path);
    for (int i = 0; i <= kNodes; ++i)
        for (int j = 0; j <= i; ++j) {
            int i1, j1; double mean, d2c;
            if (fscanf(fp, "%d %d %lf %lf", &i1, &j1, &mean, &d2c) != 4 || i1 != i || j1 != j) { fclose(fp); throw JException("IlrecoGrid: corrupt " + path); }
            m_profile[i * (kNodes + 2) + j] = mean;
            m_profile[j * (kNodes + 2) + i] = mean;
        }
    fclose(fp);
}

IlrecoGrid::~IlrecoGrid() {
    if (m_lead_glass) { ilreco_lg_workspace_destroy((ilreco_workspace*)m_workspace); ilreco_lg_config_destroy((ilreco_config*)m_config); }
    else { ilreco_workspace_destroy((ilreco_workspace*)m_workspace); ilreco_config_destroy((ilreco_config*)m_config); }
}

std::vector<IlrecoGrid::Cluster> IlrecoGrid::Reconstruct(const std::vector<Hit>& hits) {
    std::vector<ilreco_hit> in(hits.size());
    for (size_t i = 0; i < hits.size(); ++i) in[i] = {hits[i].col, hits[i].row, hits[i].energy};
    ilreco_cluster out[kMaxClusters];
    auto* ws = (ilreco_workspace*)m_workspace;
    int n = m_lead_glass ? ilreco_lg_reconstruct(ws, in.data(), (int32_t)in.size(), out, kMaxClusters)
                         : ilreco_reconstruct(ws, in.data(), (int32_t)in.size(), out, kMaxClusters);
    if (n < 0) throw JException("IlrecoGrid: ilreco_reconstruct rejected the input");
    std::vector<Cluster> clusters;
    for (int k = 0; k < n && k < kMaxClusters; ++k) clusters.push_back({out[k].e, out[k].x, out[k].y, out[k].size});
    return clusters;
}

double IlrecoGrid::ProfileFraction(double dx, double dy) const {
    // bilinear interpolation between the nodes, as profile_mean of ilreco.c
    const double ax = std::fabs(dx * 100.0), ay = std::fabs(dy * 100.0);
    const int i = (int)ax, j = (int)ay;
    if (i >= kNodes || j >= kNodes) return 0.0;
    const double wx = ax - i, wy = ay - j;
    auto node = [&](int a, int b) { return m_profile[a * (kNodes + 2) + b]; };
    return node(i, j) * (1 - wx) * (1 - wy) + node(i + 1, j) * wx * (1 - wy) + node(i, j + 1) * (1 - wx) * wy + node(i + 1, j + 1) * wx * wy;
}

}  // namespace ilreco
