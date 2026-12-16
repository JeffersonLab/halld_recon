#include "BlockCorr.h"

#include <DANA/DEvent.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <type_traits>

using ilreco_ai::BlockCorrTable;
using ilreco_ai::BlockScale;

double BlockScale::At(double E) const {
    if (E_hi <= E_lo || E <= E_lo) return s_lo;
    if (E >= E_hi) return s_hi;
    return s_lo + (s_hi - s_lo) * std::log(E / E_lo) / std::log(E_hi / E_lo);
}

void BlockCorrTable::AddRow(int detector_of_row, int row, int col, const BlockScale& s, int detector, const std::string& where) {
    if (detector_of_row == 0) return;   // padding row
    if (detector_of_row != 1 && detector_of_row != 2) throw JException("BLOCKCORR: " + where + ": detector must be 1 (ECAL) or 2 (FCAL)");
    if (detector_of_row != detector) return;
    const int n = detector == 1 ? 40 : 59;
    if (row < 0 || row >= n || col < 0 || col >= n) throw JException("BLOCKCORR: " + where + ": row or column outside the detector");
    if (!(std::isfinite(s.s_lo) && std::isfinite(s.s_hi) && s.s_lo > 0 && s.s_hi > 0))
        throw JException("BLOCKCORR: " + where + ": scales must be finite and positive");
    if (!(std::isfinite(s.E_lo) && std::isfinite(s.E_hi) && s.E_lo > 0 && s.E_hi > 0))
        throw JException("BLOCKCORR: " + where + ": energies must be finite and positive");
    if (s.E_hi <= s.E_lo && s.s_hi != s.s_lo)
        throw JException("BLOCKCORR: " + where + ": E_hi <= E_lo (a constant scale) needs s_hi = s_lo");
    if (!m_blocks.emplace(Key(row, col), s).second) throw JException("BLOCKCORR: " + where + ": the block appears twice");
}

void BlockCorrTable::FromRows(const std::vector<std::map<std::string, double>>& rows, int detector, const std::string& source) {
    m_blocks.clear();
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        auto get = [&](const char* name) {
            auto it = r.find(name);
            if (it == r.end()) throw JException("BLOCKCORR: " + source + " has no column " + name);
            return it->second;
        };
        BlockScale s{get("s_lo"), get("E_lo"), get("s_hi"), get("E_hi")};
        AddRow((int)std::lround(get("detector")), (int)std::lround(get("row")), (int)std::lround(get("col")), s, detector,
               source + " row " + std::to_string(i));
    }
}

void BlockCorrTable::FromFile(const std::string& path, int detector) {
    std::ifstream in(path);
    if (!in) throw JException("BLOCKCORR: cannot read " + path);
    m_blocks.clear();
    std::string line;
    for (int n = 1; std::getline(in, line); ++n) {
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') continue;
        std::istringstream ss(line);
        int det, row, col; BlockScale s;
        if (!(ss >> det >> row >> col >> s.s_lo >> s.E_lo >> s.s_hi >> s.E_hi))
            throw JException("BLOCKCORR: " + path + " line " + std::to_string(n) + ": expected detector row col s_lo E_lo s_hi E_hi");
        AddRow(det, row, col, s, detector, path + " line " + std::to_string(n));
    }
}

template <class HitT, int Detector>
void BlockCorrHitFactory<HitT, Detector>::Init() {
    auto app = this->GetApplication();
    app->SetDefaultParameter("BLOCKCORR:FILE", m_file, "per-block energy correction as a text file (detector row col s_lo E_lo s_hi E_hi); empty = /ECAL/blockcorr");
    app->SetDefaultParameter("BLOCKCORR:E_REF", m_E_ref, "photon energy at which each block's scale s(E) is evaluated for the hits, GeV");
    if (!(m_E_ref > 0)) throw JException("BLOCKCORR: E_REF must be positive");
}

template <class HitT, int Detector>
void BlockCorrHitFactory<HitT, Detector>::BeginRun(const std::shared_ptr<const JEvent>& event) {
    if (event->GetRunNumber() == m_run) return;
    const char* name = Detector == 1 ? "ECAL" : "FCAL";
    std::string source;
    if (!m_file.empty()) {
        if (!m_file_read) { m_table.FromFile(m_file, Detector); m_file_read = true; }
        source = m_file;
    } else {
        std::vector<std::map<std::string, double>> rows;
        if (DEvent::GetCalib(event, "/ECAL/blockcorr", rows) || rows.empty())
            throw JException("BLOCKCORR: no /ECAL/blockcorr in the calibration database for run " + std::to_string(event->GetRunNumber()) +
                             "; load a table or give -PBLOCKCORR:FILE");
        m_table.FromRows(rows, Detector, "/ECAL/blockcorr");
        source = "/ECAL/blockcorr";
    }
    m_factor.clear();
    double lo = 1, hi = 1;
    for (const auto& [key, s] : m_table.Blocks()) {
        const double f = s.At(m_E_ref);
        m_factor[key] = f;
        lo = std::min(lo, f); hi = std::max(hi, f);
    }
    jout << "BLOCKCORR " << name << ": run " << event->GetRunNumber() << ", " << m_table.Size() << " blocks from " << source
         << ", hit energies divided by s(E_REF = " << m_E_ref << " GeV) in [" << lo << ", " << hi << "]" << jendl;
    m_run = event->GetRunNumber();   // only once the run's setup is complete
}

template <class HitT, int Detector>
void BlockCorrHitFactory<HitT, Detector>::Process(const std::shared_ptr<const JEvent>& event) {
    for (const HitT* h : ilreco_ai::BaseHits<HitT>(event)) {
        auto* copy = new HitT(*h);   // every field and the associated objects (the digitized hit) as the standard hit
        if constexpr (std::is_same_v<HitT, DFCALHit>) copy->id = reinterpret_cast<oid_t>(copy);   // DFCALHit's id is its address
        auto it = m_factor.find(Key(h->row, h->column));
        if (it != m_factor.end()) copy->E = h->E / it->second;
        this->Insert(copy);
    }
}

template class BlockCorrHitFactory<DECALHit, 1>;
template class BlockCorrHitFactory<DFCALHit, 2>;
