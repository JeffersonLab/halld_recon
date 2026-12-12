//
//    File: JEventProcessor_pi0bcalskim_new.cc
// Created: 2026-11-29
//
// New BCAL pi0 skim (GlueX-doc-7531). Selection, per BCAL photon pair:
//   photon      = DNeutralShower in the BCAL (standard track veto); E = dEnergy (calibrated, with the
//                 energy-dependent correction). Never select on uncalibrated energies: the BCAL gains
//                 vary by ~2x between channels.
//   window      MIN_MASS < m < MAX_MASS, both photons |dt| < DT_CUT,
//               dt = t_shower - |shower - vertex|/c - t_RF(at vertex)
//   usable      photon usable in layer L if bf_L > BF_L, bf_L = largest single-cell (DBCALPoint) energy in
//               layer L / sum of the shower's point energies; at least one photon of the pair usable
//   main rule   E_lo >= EFULL: accept.
//               FLOOR <= E_lo < EFULL: nphot <= NPHOT_MAX, both photons trk > TRK_MIN (or no track) and
//               isolation > ISO_MIN; accept if u < p, p = max of p_L(E_lo) over layers 1-3 in which the
//               softer photon is usable, else p_all(E_lo)
//   L4 rule     a photon with bf_4 > BF4, E >= L4_FLOOR and N_cell > L4_NCELL; pair in window, both |dt|
//               < DT_CUT, nphot <= L4_NPHOT_MAX, trk cut, both isolations > L4_ISO; E4 = energy of that
//               photon (the softer if both); accept if u4 < L4_KEEP * (E4 < L4_EREF ? p_4(E4) : 1)
//   event kept if any pair is accepted.
//   trigger     with REJECT_FP=1 (default) events with any L1 front-panel trigger bit are skipped before
//               the selection. These are the BCAL/FCAL LED pulser and random triggers; a BCAL LED event
//               (bits 0x100 upstream, 0x200 downstream) reconstructs as ~20 "showers" of up to ~100 GeV at
//               the ends of the BCAL. Events without a DTrigger (simulation) are kept.
//   u, u4: uniform numbers from a splitmix64 hash of (run, event, stream 1 or 2, SEED), so the selection
//   is reproducible whatever thread or job processes the event.
//
// Keep-probability table: rows "E p_L1 p_L2 p_L3 p_all p_L4" (E in GeV, ascending), linear
// interpolation, clamped below the first row, p = 1 above the last row. The tables of both parameter
// sets are compiled in (pi0bcalskim_new_tables.h) and PARAM_SET picks one, so no file is needed at run
// time. TABLE=<text file> ('#' comments, same columns) replaces the built-in table.
//
// Parameters (prefix PI0BCALSKIM_NEW:): PARAM_SET (nominal | LE) sets the defaults; each can be overridden.
// Output: <input>.pi0bcalskim_new.evio with, for each kept event, only the hits of the selected showers
// (both photons of every accepted pair), the RF bunch and the vertex, as pi0bcalskim does; plus the BOR
// and the first 5 EPICS events. Needs plugin evio_writer. No REST output.
//

#include <cmath>
#include <vector>
#include <algorithm>
#include <sstream>

#include "JEventProcessor_pi0bcalskim_new.h"
#include "pi0bcalskim_new_tables.h"

#include <DANA/DEvent.h>
#include "BCAL/DBCALShower.h"
#include "BCAL/DBCALCluster.h"
#include "BCAL/DBCALPoint.h"
#include "PID/DNeutralShower.h"
#include "PID/DVertex.h"
#include "PID/DEventRFBunch.h"
#include "PID/DDetectorMatches.h"
#include "evio_writer/DEventWriterEVIO.h"
#include "HDGEOMETRY/DGeometry.h"
#include "TRIGGER/DTrigger.h"
#include <TVector3.h>

static const double C_CM_NS = 29.9792458;

extern "C" {
void InitPlugin(JApplication* app) {
  InitJANAPlugin(app);
  app->Add(new JEventProcessor_pi0bcalskim_new());
}
}

JEventProcessor_pi0bcalskim_new::JEventProcessor_pi0bcalskim_new() { SetTypeName("JEventProcessor_pi0bcalskim_new"); }

void JEventProcessor_pi0bcalskim_new::Init() {
  auto app = GetApplication();
  PARAM_SET = "nominal";
  app->SetDefaultParameter("PI0BCALSKIM_NEW:PARAM_SET", PARAM_SET, "nominal or LE: sets the defaults of the other parameters");
  bool le = (PARAM_SET == "LE" || PARAM_SET == "le");
  if (!le && PARAM_SET != "nominal") throw JException("PI0BCALSKIM_NEW:PARAM_SET must be nominal or LE");

  // defaults (GlueX-doc-7531, Table 1)
  TABLE = "";
  MIN_MASS = 0.05; MAX_MASS = 0.25;
  EFULL = le ? 0.40 : 0.60;
  FLOOR = 0.05;
  DT_CUT = 10.0;
  BF1 = 0.5; BF2 = 0.5; BF3 = 0.3; BF4 = 0.1;
  NPHOT_MAX = le ? 6 : 4;
  TRK_MIN = 50.0;
  ISO_MIN = 50.0;
  L4_RULE = 1; L4_FLOOR = 0.05; L4_NCELL = 3; L4_ISO = 75.0; L4_NPHOT_MAX = le ? 6 : 4;
  L4_EREF = 0.40; L4_KEEP = 1.0;
  int seed = 0;
  WRITE_EVIO = 1;
  DECISION_FILE = "";

  app->SetDefaultParameter("PI0BCALSKIM_NEW:TABLE", TABLE, "keep-probability table file; empty: built-in table of PARAM_SET");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:MIN_MASS", MIN_MASS, "min 2-photon mass (GeV)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:MAX_MASS", MAX_MASS, "max 2-photon mass (GeV)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:EFULL", EFULL, "pairs with E_lo >= EFULL always kept (GeV)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:FLOOR", FLOOR, "min E_lo (GeV)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:DT_CUT", DT_CUT, "max |dt| of both photons (ns)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:BF1", BF1, "block fraction threshold, layer 1");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:BF2", BF2, "block fraction threshold, layer 2");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:BF3", BF3, "block fraction threshold, layer 3");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:BF4", BF4, "block fraction threshold, layer 4");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:NPHOT_MAX", NPHOT_MAX, "max BCAL photons in event (prescaled pairs)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:TRK_MIN", TRK_MIN, "min photon-track distance (cm)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:ISO_MIN", ISO_MIN, "min distance to other photons (cm)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_RULE", L4_RULE, "1: enable the layer-4 rule");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_FLOOR", L4_FLOOR, "min energy of the L4 photon (GeV)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_NCELL", L4_NCELL, "L4 photon needs more than this many cells");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_ISO", L4_ISO, "isolation for the L4 rule (cm)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_NPHOT_MAX", L4_NPHOT_MAX, "max BCAL photons for the L4 rule");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_EREF", L4_EREF, "L4 prescale applies below this energy (GeV)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:L4_KEEP", L4_KEEP, "multiplier of the L4 keep probability");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:SEED", seed, "mixed into the per-event hash");
  REJECT_FP = 1;
  app->SetDefaultParameter("PI0BCALSKIM_NEW:REJECT_FP", REJECT_FP,
                           "1: skip events with any L1 front-panel trigger bit (BCAL/FCAL LED, random)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:WRITE_EVIO", WRITE_EVIO, "write kept events to EVIO (hits of the selected showers, RF bunch, vertex)");
  app->SetDefaultParameter("PI0BCALSKIM_NEW:DECISION_FILE", DECISION_FILE,
                           "if set, write 'run event keep keep_main keep_l4' for every physics event");
  SEED = (uint64_t)seed;

  if (TABLE.empty()) {
    using namespace pi0bcalskim_new_tables;
    if (le) LoadBuiltinTable(kLE, kLE_N);
    else LoadBuiltinTable(kNominal, kNominal_N);
  } else if (!LoadTable(TABLE)) {
    throw JException("pi0bcalskim_new: cannot read keep-probability table PI0BCALSKIM_NEW:TABLE=" + TABLE);
  }
  if (!DECISION_FILE.empty()) m_decisions.open(DECISION_FILE);

  jout << "pi0bcalskim_new: PARAM_SET=" << PARAM_SET << " EFULL=" << EFULL << " NPHOT_MAX=" << NPHOT_MAX
       << " table " << (TABLE.empty() ? string("built-in ") + PARAM_SET : TABLE) << " (" << m_tE.size() << " rows)" << jendl;
}

bool JEventProcessor_pi0bcalskim_new::LoadTable(const string& path) {
  std::ifstream in(path);
  if (!in) return false;
  string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ss(line);
    double E;
    vector<double> p(5);
    if (!(ss >> E >> p[0] >> p[1] >> p[2] >> p[3] >> p[4])) continue;
    m_tE.push_back(E);
    m_tP.push_back(p);
  }
  return m_tE.size() >= 2;
}

void JEventProcessor_pi0bcalskim_new::LoadBuiltinTable(const double (*rows)[6], int n) {
  for (int i = 0; i < n; i++) {
    m_tE.push_back(rows[i][0]);
    m_tP.push_back(vector<double>(rows[i] + 1, rows[i] + 6));
  }
}

double JEventProcessor_pi0bcalskim_new::TableP(int col, double E) const {
  if (E <= m_tE.front()) return m_tP.front()[col];
  if (E >= m_tE.back()) return 1.0;
  size_t i = std::upper_bound(m_tE.begin(), m_tE.end(), E) - m_tE.begin();
  double f = (E - m_tE[i - 1]) / (m_tE[i] - m_tE[i - 1]);
  return m_tP[i - 1][col] + f * (m_tP[i][col] - m_tP[i - 1][col]);
}

// splitmix64 of (run << 32) ^ event ^ stream * golden ^ seed, as scheme_study.event_uniform
double JEventProcessor_pi0bcalskim_new::EventUniform(uint64_t run, uint64_t event, uint64_t stream, uint64_t seed) {
  uint64_t x = (run << 32) ^ event;
  x ^= stream * 0x9E3779B97F4A7C15ULL;
  x ^= seed;
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  x = x ^ (x >> 31);
  return (double)(x >> 11) * (1.0 / 9007199254740992.0);
}

void JEventProcessor_pi0bcalskim_new::BeginRun(const std::shared_ptr<const JEvent>& event) {
  DGeometry* dgeom = DEvent::GetDGeometry(event);
  if (dgeom) dgeom->GetTargetZ(m_targetZ);
  JCalibration* jcalib = DEvent::GetJCalibration(event);
  std::map<string, float> beam_spot;
  if (jcalib && !jcalib->Get("PHOTON_BEAM/beam_spot", beam_spot)) {
    m_beamSpotX = beam_spot.at("x");
    m_beamSpotY = beam_spot.at("y");
  }
}

namespace {
struct Phot {
  const DBCALShower* bs;
  double E, dt, trk, iso;
  int ncell;
  double bf[4];
  TVector3 pos, dir;
};
}  // namespace

void JEventProcessor_pi0bcalskim_new::Process(const std::shared_ptr<const JEvent>& event) {
  const DEventWriterEVIO* locEventWriterEVIO = nullptr;
  if (WRITE_EVIO) event->GetSingle(locEventWriterEVIO);

  if (DEvent::GetStatusBit(event, kSTATUS_BOR_EVENT)) {
    if (locEventWriterEVIO) locEventWriterEVIO->Write_EVIOEvent(event, "pi0bcalskim_new");
    return;
  }
  if (DEvent::GetStatusBit(event, kSTATUS_EPICS_EVENT)) {
    if (locEventWriterEVIO && num_epics_events++ < 5) locEventWriterEVIO->Write_EVIOEvent(event, "pi0bcalskim_new");
    return;
  }
  if (REJECT_FP) {
    const DTrigger* locTrigger = nullptr;
    try { event->GetSingle(locTrigger); } catch (...) { locTrigger = nullptr; }
    if (locTrigger && locTrigger->Get_L1FrontPanelTriggerBits() != 0) {
      num_fp_rejected++;
      return;
    }
  }
  num_processed++;

  vector<const DNeutralShower*> locNeutralShowers;
  event->Get(locNeutralShowers);

  // vertex and RF time (as bcal2gammatree)
  double vx = m_beamSpotX, vy = m_beamSpotY, vz = m_targetZ;
  vector<const DVertex*> locVertex;
  event->Get(locVertex);
  if (!locVertex.empty()) {
    vx = locVertex[0]->dSpacetimeVertex.X();
    vy = locVertex[0]->dSpacetimeVertex.Y();
    vz = locVertex[0]->dSpacetimeVertex.Z();
  }
  double trf = -999.;
  vector<const DEventRFBunch*> locRFBunches;
  event->Get(locRFBunches);
  if (!locRFBunches.empty()) trf = locRFBunches[0]->dTime + (vz - m_targetZ) / C_CM_NS;

  const DDetectorMatches* locDetectorMatches = nullptr;
  try { event->GetSingle(locDetectorMatches); } catch (...) { locDetectorMatches = nullptr; }

  vector<Phot> ph;
  for (auto ns : locNeutralShowers) {
    if (ns->dDetectorSystem != SYS_BCAL) continue;
    auto bs = dynamic_cast<const DBCALShower*>(ns->dBCALFCALShower);
    if (!bs) continue;
    Phot p;
    p.bs = bs;
    p.E = ns->dEnergy;
    p.pos.SetXYZ(bs->x, bs->y, bs->z);
    TVector3 d(bs->x - vx, bs->y - vy, bs->z - vz);
    p.dir = d.Unit();
    p.dt = (trf > -998.) ? bs->t - d.Mag() / C_CM_NS - trf : -999.;
    p.ncell = bs->N_cell;
    p.trk = -1.;
    if (locDetectorMatches) {
      double dphi = 999., dz = 999.;
      if (locDetectorMatches->Get_DistanceToNearestTrack(bs, dphi, dz) && dphi < 998. && dz < 998.) {
        double R = sqrt(bs->x * bs->x + bs->y * bs->y);
        p.trk = sqrt(dz * dz + R * dphi * R * dphi);
      }
    }
    // block fractions from the shower's DBCALPoints
    for (int k = 0; k < 4; k++) p.bf[k] = 0.;
    vector<const DBCALCluster*> clusters;
    bs->Get(clusters);
    double Epts = 0.;
    vector<const DBCALPoint*> pts;
    for (auto cl : clusters) {
      auto v = cl->points();
      pts.insert(pts.end(), v.begin(), v.end());
    }
    for (auto pt : pts) Epts += pt->E();
    if (Epts > 0)
      for (auto pt : pts) {
        int L = pt->layer();
        if (L >= 1 && L <= 4) p.bf[L - 1] = std::max(p.bf[L - 1], pt->E() / Epts);
      }
    ph.push_back(p);
  }
  const int nphot = ph.size();

  bool keep_main = false, keep_l4 = false, high = false;
  vector<const JObject*> locObjectsToSave;  // showers of the accepted pairs (EVIO output)
  auto save = [&](const JObject* o) {
    if (std::find(locObjectsToSave.begin(), locObjectsToSave.end(), o) == locObjectsToSave.end())
      locObjectsToSave.push_back(o);
  };
  if (nphot >= 2) {
    // isolation: nearest other photon (the partner is excluded per pair below via the two nearest)
    vector<double> d1(nphot, 999.), d2(nphot, 999.);
    vector<int> i1(nphot, -1);
    for (int i = 0; i < nphot; i++)
      for (int j = 0; j < nphot; j++) {
        if (i == j) continue;
        double r = (ph[i].pos - ph[j].pos).Mag();
        if (r < d1[i]) { d2[i] = d1[i]; d1[i] = r; i1[i] = j; }
        else if (r < d2[i]) d2[i] = r;
      }
    const double BF[4] = {BF1, BF2, BF3, BF4};
    auto usable13 = [&](const Phot& p, int L) { return p.bf[L] > BF[L]; };
    auto usable = [&](const Phot& p) { for (int L = 0; L < 4; L++) if (p.bf[L] > BF[L]) return true; return false; };
    auto trkok = [&](const Phot& p) { return p.trk < 0 || p.trk > TRK_MIN; };
    const uint64_t run = event->GetRunNumber(), evt = event->GetEventNumber();
    const double u = EventUniform(run, evt, 1, SEED), u4 = EventUniform(run, evt, 2, SEED);

    // all pairs are tested (no early exit) so that every accepted pair's showers are saved
    for (int i = 0; i < nphot; i++)
      for (int j = i + 1; j < nphot; j++) {
        const Phot& a = ph[i];
        const Phot& b = ph[j];
        double cosang = a.dir.Dot(b.dir);
        double m2 = 2. * a.E * b.E * (1. - cosang);
        double m = m2 > 0 ? sqrt(m2) : 0.;
        if (m <= MIN_MASS || m >= MAX_MASS) continue;
        if (!(fabs(a.dt) < DT_CUT && fabs(b.dt) < DT_CUT)) continue;
        bool aLo = a.E < b.E;
        const Phot& lo = aLo ? a : b;
        const Phot& hi = aLo ? b : a;
        int ilo = aLo ? i : j, ihi = aLo ? j : i;
        double isoLo = (i1[ilo] == ihi) ? d2[ilo] : d1[ilo];
        double isoHi = (i1[ihi] == ilo) ? d2[ihi] : d1[ihi];
        bool trkpair = trkok(lo) && trkok(hi);

        // main rule
        bool pair_main = false, pair_l4 = false;
        if (usable(lo) || usable(hi)) {
          if (lo.E >= EFULL) {
            pair_main = high = true;
          } else if (lo.E >= FLOOR && nphot <= NPHOT_MAX && trkpair && isoLo > ISO_MIN && isoHi > ISO_MIN) {
            double p = 0.;
            bool any = false;
            for (int L = 0; L < 3; L++)
              if (usable13(lo, L)) { p = std::max(p, TableP(L, lo.E)); any = true; }
            if (!any) p = TableP(3, lo.E);
            if (u < p) pair_main = true;
          }
        }
        // layer-4 rule
        if (L4_RULE && nphot <= L4_NPHOT_MAX && trkpair && isoLo > L4_ISO && isoHi > L4_ISO) {
          bool q4lo = lo.bf[3] > BF4 && lo.E >= L4_FLOOR && lo.ncell > L4_NCELL;
          bool q4hi = hi.bf[3] > BF4 && hi.E >= L4_FLOOR && hi.ncell > L4_NCELL;
          if (q4lo || q4hi) {
            double E4 = q4lo ? lo.E : hi.E;
            double p4 = L4_KEEP * (E4 < L4_EREF ? TableP(4, E4) : 1.0);
            if (u4 < p4) pair_l4 = true;
          }
        }
        if (pair_main || pair_l4) {
          keep_main |= pair_main;
          keep_l4 |= pair_l4;
          save(lo.bs);
          save(hi.bs);
        }
      }
  }
  bool keep = keep_main || keep_l4;

  if (m_decisions.is_open()) {
    std::lock_guard<std::mutex> lk(m_fileMutex);
    m_decisions << event->GetRunNumber() << " " << event->GetEventNumber() << " " << keep << " " << keep_main
                << " " << keep_l4 << "\n";
  }
  if (!keep) return;
  num_kept++;
  if (keep_main) num_main++;
  if (keep_l4 && !keep_main) num_l4only++;
  if (high) num_high++;

  if (locEventWriterEVIO) {
    // as pi0bcalskim: RF bunch and vertex, then the selected showers (evio_writer follows each shower
    // down to its BCAL digi hits); the list is never empty here, so a full event is never written
    if (!locRFBunches.empty()) locObjectsToSave.insert(locObjectsToSave.begin(), locRFBunches[0]);
    if (!locVertex.empty()) locObjectsToSave.insert(locObjectsToSave.begin(), locVertex[0]);
    locEventWriterEVIO->Write_EVIOEvent(event, "pi0bcalskim_new", locObjectsToSave);
  }
}

void JEventProcessor_pi0bcalskim_new::Finish() {
  if (m_decisions.is_open()) m_decisions.close();
  jout << "pi0bcalskim_new: skipped " << num_fp_rejected << " front-panel trigger events" << jendl;
  jout << "pi0bcalskim_new: kept " << num_kept << " of " << num_processed << " physics events (main rule "
       << num_main << ", of which a pair above EFULL " << num_high << "; added by the L4 rule " << num_l4only
       << ")" << jendl;
}
