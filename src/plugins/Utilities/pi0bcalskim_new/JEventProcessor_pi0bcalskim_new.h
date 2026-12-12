//
//    File: JEventProcessor_pi0bcalskim_new.h
// Created: 2026-11-29
//
// New BCAL pi0 skim for the BCAL energy calibration (GlueX-doc-7531).
// Keeps events with a BCAL photon pair in the pi0 mass window, down to 50 MeV, with an energy- and
// layer-dependent prescale that flattens the pi0 yield in energy, and a separate rule for layer 4.
// See JEventProcessor_pi0bcalskim_new.cc for the selection and the parameters.
//

#ifndef _JEventProcessor_pi0bcalskim_new_
#define _JEventProcessor_pi0bcalskim_new_

#include <atomic>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include <JANA/JEventProcessor.h>
#include <JANA/JApplication.h>

using namespace std;

class JEventProcessor_pi0bcalskim_new : public JEventProcessor {
 public:
  JEventProcessor_pi0bcalskim_new();
  ~JEventProcessor_pi0bcalskim_new() override = default;

 private:
  void Init() override;
  void BeginRun(const std::shared_ptr<const JEvent>& event) override;
  void Process(const std::shared_ptr<const JEvent>& event) override;
  void EndRun() override {}
  void Finish() override;

  // keep-probability table: p(E) for layers 1-3 (columns 0-2), all layers (3) and the L4 rule (4),
  // linearly interpolated in E (GeV); p = 1 above the last row
  bool LoadTable(const string& path);
  void LoadBuiltinTable(const double (*rows)[6], int n);
  double TableP(int col, double E) const;
  static double EventUniform(uint64_t run, uint64_t event, uint64_t stream, uint64_t seed);

  // parameters (prefix PI0BCALSKIM_NEW:)
  string PARAM_SET;      // "nominal" or "LE": sets the defaults below
  string TABLE;          // keep-probability table file; empty: built-in table of PARAM_SET
  double MIN_MASS, MAX_MASS;
  double EFULL;          // pairs with E_lo >= EFULL are always kept (no extra cuts, no prescale)
  double FLOOR;          // minimum E_lo
  double DT_CUT;         // |dt| of both photons (ns)
  double BF1, BF2, BF3, BF4;  // block-energy-fraction thresholds per layer
  int NPHOT_MAX;         // max BCAL photons in the event (prescaled pairs)
  double TRK_MIN;        // min distance of both photons to the nearest track (cm); no track passes
  double ISO_MIN;        // min distance of both photons to any other BCAL photon (cm)
  int L4_RULE;           // 1: enable the layer-4 rule
  double L4_FLOOR;       // min energy of the L4 photon
  int L4_NCELL;          // L4 photon must have more than L4_NCELL cells
  double L4_ISO;         // isolation for the L4 rule (cm)
  int L4_NPHOT_MAX;
  double L4_EREF;        // L4 prescale applies below this L4-photon energy
  double L4_KEEP;        // overall multiplier of the L4 keep probability
  uint64_t SEED;         // mixed into the event hash; change to get an independent selection
  int REJECT_FP;          // 1: skip events with L1 front-panel trigger bits (LED pulsers, random)
  int WRITE_EVIO;         // 1: write kept events to EVIO (selected showers' hits only)
  string DECISION_FILE;  // if set, one line per physics event: run event keep keep_main keep_l4 (for tests)

  vector<double> m_tE;
  vector<vector<double>> m_tP;

  double m_beamSpotX = 0., m_beamSpotY = 0., m_targetZ = 65.;

  std::mutex m_fileMutex;
  std::ofstream m_decisions;

  std::atomic<int> num_epics_events{0};
  std::atomic<long> num_processed{0};
  std::atomic<long> num_fp_rejected{0};
  std::atomic<long> num_kept{0};
  std::atomic<long> num_main{0};
  std::atomic<long> num_l4only{0};
  std::atomic<long> num_high{0};
};

#endif  // _JEventProcessor_pi0bcalskim_new_
