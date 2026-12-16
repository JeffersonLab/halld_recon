// Per-block energy correction of the forward calorimeter hits (ECAL crystals and FCAL lead glass), before any
// clustering.
//
//   DECALHit:BLOCKCORR   the standard (untagged) DECALHit list, each hit's energy divided by its block's scale
//   DFCALHit:BLOCKCORR   the same for DFCALHit
//
// Selected for every consumer (the default clustering, ILRECO, the networks, DNeutralShower, the trigger emulation) by
//   -PPLUGINS=ilreco_ai -PDEFTAG:DECALHit=BLOCKCORR -PDEFTAG:DFCALHit=BLOCKCORR
// Every untagged request for hits then returns the corrected list. The factories themselves read the standard hits past
// the default-tag mapping (BaseHits below), so the mapping does not point them back at themselves.
//
// The table /ECAL/blockcorr (one row per block; columns read by name):
//   detector  1 = ECAL crystals, 2 = FCAL glass (0 = an empty padding row, ignored)
//   row, col  the block
//   s_lo, E_lo, s_hi, E_hi   the block's scale s = E_measured / E_true at two photon energies (GeV): s(E) is linear in
//             log E between (E_lo, s_lo) and (E_hi, s_hi) and constant outside; E_hi <= E_lo means a constant s_lo
//             (then s_hi must equal s_lo)
// A block absent from the table has scale 1, and its hits are copied unchanged (bit for bit).
// The corrected hit energy is E / s(E_REF): one factor per block at one photon energy for the whole job. A hit does
// not know the energy of the shower it will end in; the energy-dependent scale is applied at shower level by the
// analysis (E_corr = E sum_b w_b / s_b(E), w_b the shower's energy share in block b), which stays the reference.
//
// Parameters (shared by both factories):
//   -PBLOCKCORR:FILE=<file>   the table as a text file (columns detector row col s_lo E_lo s_hi E_hi, '#' comments)
//                             instead of the calibration database; for tests and development
//   -PBLOCKCORR:E_REF=<GeV>   the photon energy at which each block's s(E) is evaluated (2.0)
// With neither a file nor a /ECAL/blockcorr entry for the run, a job that asks for the BLOCKCORR hits stops with an error.
#ifndef _BlockCorr_h_
#define _BlockCorr_h_

#include <JANA/JEvent.h>
#include <JANA/JFactorySet.h>
#include <JANA/JFactoryT.h>

#include <ECAL/DECALHit.h>
#include <FCAL/DFCALHit.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ilreco_ai {

inline const char* kBlockCorrTag = "BLOCKCORR";

struct BlockScale {
    double s_lo = 1, E_lo = 1, s_hi = 1, E_hi = 1;
    double At(double E) const;   // s(E): linear in log E between the two points, constant outside
};

// the table of one detector: (row, col) -> scale; rows of other detectors are skipped
class BlockCorrTable {
public:
    // rows by column name (the database route); throws on a malformed row
    void FromRows(const std::vector<std::map<std::string, double>>& rows, int detector, const std::string& source);
    // a text file with the columns in the order detector row col s_lo E_lo s_hi E_hi
    void FromFile(const std::string& path, int detector);
    const BlockScale* Find(int row, int col) const {
        auto it = m_blocks.find(Key(row, col));
        return it == m_blocks.end() ? nullptr : &it->second;
    }
    size_t Size() const { return m_blocks.size(); }
    const std::map<long, BlockScale>& Blocks() const { return m_blocks; }

private:
    static long Key(int row, int col) { return (long)row * 1000 + col; }
    void AddRow(int detector_of_row, int row, int col, const BlockScale& s, int detector, const std::string& where);
    std::map<long, BlockScale> m_blocks;
};

// The standard hits of type T: the untagged factory, asked directly. JEvent::Get<T>("") would follow
// -PDEFTAG:T=BLOCKCORR back to the BLOCKCORR factory itself (JANA 2.4 throws "Encountered a cycle in the factory
// dependency graph"), so the request goes to the factory set, which does not apply the default tags. JANA 2.4.x API
// (JFactorySet::GetFactory<T>); JANA2 releases after 2.4 replace it by GetDatabundle(std::type_index(typeid(T)), "").
template <class T>
std::vector<const T*> BaseHits(const std::shared_ptr<const JEvent>& event) {
    auto* factory = event->GetFactorySet()->template GetFactory<T>("");
    if (factory == nullptr) throw JException(std::string("BLOCKCORR: no untagged factory for ") + T::static_className());
    auto range = factory->CreateAndGetData(event);
    return std::vector<const T*>(range.first, range.second);
}

}  // namespace ilreco_ai

// one factory per hit type; the detector code (1 crystals, 2 glass) picks the table rows
template <class HitT, int Detector>
class BlockCorrHitFactory : public JFactoryT<HitT> {
public:
    BlockCorrHitFactory() {
        this->SetTag(ilreco_ai::kBlockCorrTag);
        // REGENERATE: always made by Process from the standard hits, never filled by an event source (the REST source
        // ignores the tag it is asked for and would otherwise fill this list with uncorrected hits)
        this->SetFactoryFlag(JFactory::REGENERATE);
    }
    void Init() override;
    void BeginRun(const std::shared_ptr<const JEvent>& event) override;
    void Process(const std::shared_ptr<const JEvent>& event) override;

private:
    std::string m_file;
    double m_E_ref = 2.0;
    int m_run = -1;
    bool m_file_read = false;
    ilreco_ai::BlockCorrTable m_table;
    std::map<long, double> m_factor;   // (row, col) key -> s(E_REF) of the blocks in the table
    static long Key(int row, int col) { return (long)row * 1000 + col; }
};

using DECALHit_factory_BLOCKCORR = BlockCorrHitFactory<DECALHit, 1>;
using DFCALHit_factory_BLOCKCORR = BlockCorrHitFactory<DFCALHit, 2>;

#endif
