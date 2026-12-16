// The ILRECO method as JANA factories.
//
//   DIlrecoShower_factory          per event: ilreco on the crystal grid and on the glass grid, energies and errors
//                                  from the simulation calibration, shares of every hit, stitching of the two grids
//   DECALShower_factory_ILRECO     the crystal showers of that list as DECALShower:ILRECO
//   DFCALShower_factory_ILRECO     the glass and merged showers as DFCALShower:ILRECO
// Every shower carries a ilreco_ai::DShowerHitShares and a cluster with its hits (DParticleID reads the cluster of a matched
// shower).
//
// Parameters (-PILRECO:<NAME>=<value>):
//   CALIB           calibration table file (.txt); "none" = raw ilreco energies and the error parametrisation below;
//                   empty (the default) = the resource named in the calibration table /ECAL/ilreco/config
//   PROFILE_DIR     folder of prof_pwo.dat and prof_lg.dat; empty (the default) = the two resources named in
//                   /ECAL/ilreco/config (keys profile_pwo, profile_lg)
//   MIN_HIT_E       hit threshold, GeV (0.010)
//   TIME_WINDOW     hits within this of the event's highest-energy hit of the same detector, ns (10)
//   STITCHING       0 = separate grids, 1 = separate and merge (s1), 2 = s1 with the merged energy from the taken hit
//                   energies, calibrated once (the recommended setting); default: the table's stitching, else 1
//   MERGE_RADIUS    stitching 1 and 2: crystal and glass showers closer than this on the glass face merge, cm;
//                   default: the table's merge_radius, else 8.94
//
// Calibration table /ECAL/ilreco/config (one row, run-ranged like every constant): profile_pwo, profile_lg, calib
// (resource names under /ECAL/ilreco/, read through the resource manager; calib may be "none"), stitching,
// merge_radius. A parameter given on the command line replaces the table's value. The networks have their own
// tables under /ECAL/ai (AiFactory.h).
#ifndef _IlrecoFactories_h_
#define _IlrecoFactories_h_

#include <JANA/JFactoryT.h>

#include <ECAL/DECALShower.h>
#include <FCAL/DFCALShower.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "DIlrecoShower.h"
#include "IlrecoGrid.h"

namespace ilreco_ai {
inline const char* kIlrecoTag = "ILRECO";
}

class DIlrecoShower_factory : public JFactoryT<ilreco_ai::DIlrecoShower> {
public:
    DIlrecoShower_factory() { SetFactoryFlag(REGENERATE); }
    void Init() override;
    void BeginRun(const std::shared_ptr<const JEvent>& event) override;
    void Process(const std::shared_ptr<const JEvent>& event) override;

    struct CalibBin { double logE, scale, sigma_E_rel, sigma_x_cm; };
    struct Grid {
        int detector;                              // 1 crystals, 2 glass
        int n_cols, n_rows;
        std::unique_ptr<ilreco_ai::IlrecoGrid> ilreco;
        std::vector<double> centre_x, centre_y;    // block centre per (row, col), cm
        double pitch_x = 0, pitch_y = 0;           // cm per cell
        std::vector<unsigned char> exists;         // cell mask
        std::vector<unsigned char> bad;            // CCDB bad blocks of the run
        double face_z, depth_a, depth_b;           // z = face + a + b ln(E/GeV)
        double front_z = 0;                        // the detector's front face from the geometry of the run, cm
        double stoch, constant, noise, pos_p0, pos_p1, time_ns;   // errors without calibration
        std::vector<CalibBin> calib;
    };

    // one hit per block (nearest the RF bunch time plus the detector's HIT_T_OFFSET among those above MIN_HIT_E), good and existing blocks, within
    // TIME_WINDOW of the event's highest hit of the same detector: the hits both new methods see
    struct BlockHit { int row, col; double E, t; const JObject* source; };
    void SelectHits(const std::shared_ptr<const JEvent>& event, std::vector<BlockHit> blocks[2]) const;

protected:
    std::string CALIB, PROFILE_DIR;
    double MIN_HIT_E = 0.010, TIME_WINDOW = 10.0, MERGE_RADIUS = -1;   // MERGE_RADIUS < 0: from the table, else 8.94
    // expected hit time after the RF bunch time per detector (flight from the target, about 6 m; measured median of
    // hits above 0.1 GeV, data and simulation: crystals 19.0 / 20.5 ns, glass 21.5 / 21.1 ns)
    double HIT_T_OFFSET_ECAL = 20.0, HIT_T_OFFSET_FCAL = 21.3;
    int STITCHING = -1;                     // < 0: from the table, else 1
    // which hits of a detector are in time: "detector" (within TIME_WINDOW of the detector's highest hit; ILRECO and the
    // stitched network as trained), "event" (of the event's highest hit, both detectors; the one-detector networks as
    // trained) or "bunch" (of the beam-bunch time plus the detector's flight offset; the rule used on real data)
    std::string m_time_rule = "detector";
    Grid m_grid[2];
    int m_run = -1;
    bool m_configured = false;
    std::string m_profile_file[2];          // crystals, glass
    // the ILRECO settings of the first run: parameters, else /ECAL/ilreco/config through the resource manager
    virtual void Configure(const std::shared_ptr<const JEvent>& event);
    virtual bool NeedsIlreco() const { return true; }
    static std::vector<CalibBin> ReadCalibFile(const std::string& path, Grid grids[2], const std::string& who);
};

// DECALShower and DFCALShower from a method's DIlrecoShower list (the engine factory of tag `source`)
class DECALShower_factory_FromMethod : public JFactoryT<DECALShower> {
public:
    DECALShower_factory_FromMethod(const char* tag, const char* source) : m_source(source) { SetTag(tag); SetFactoryFlag(REGENERATE); }
    void Process(const std::shared_ptr<const JEvent>& event) override;
private:
    std::string m_source;
};
class DFCALShower_factory_FromMethod : public JFactoryT<DFCALShower> {
public:
    DFCALShower_factory_FromMethod(const char* tag, const char* source) : m_source(source) { SetTag(tag); SetFactoryFlag(REGENERATE); }
    void Process(const std::shared_ptr<const JEvent>& event) override;
private:
    std::string m_source;
};
class DECALShower_factory_ILRECO : public DECALShower_factory_FromMethod { public: DECALShower_factory_ILRECO() : DECALShower_factory_FromMethod("ILRECO", "") {} };
class DFCALShower_factory_ILRECO : public DFCALShower_factory_FromMethod { public: DFCALShower_factory_ILRECO() : DFCALShower_factory_FromMethod("ILRECO", "") {} };
class DECALShower_factory_AI : public DECALShower_factory_FromMethod { public: DECALShower_factory_AI() : DECALShower_factory_FromMethod("AI", "AI") {} };
class DFCALShower_factory_AI : public DFCALShower_factory_FromMethod { public: DFCALShower_factory_AI() : DFCALShower_factory_FromMethod("AI", "AI") {} };

#endif
