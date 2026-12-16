// The network method as a JANA factory.
//
// DIlrecoShower:AI is made from the hits the ILRECO method sees (the same selection, inherited), the network's shares
// (EcalNet, weights exported from the PyTorch model) and the assembly of the training code: a cell
// whose summed taken energy S exceeds SHOWER_MIN is a shower, at the log-weighted centroid of its taken energies,
// with energy S times the calibration of its detector. DECALShower:AI and DFCALShower:AI convert the list.
//
// Which network: a code name, looked up in the calibration table /ECAL/ai/networks (one row per code name:
// name, type, weights, calib, assembly, shower_min, log_w0, xjoin_cm; weights and calib are resource names under
// /ECAL/ai/, read through the resource manager; calib may be "none"). The factory of tag AI runs -PAI:NETWORK, or the table
// /ECAL/ai/config's default_network when none is given. More networks in one job: -PILRECO_AI:NETWORKS=a,b
// adds the tags AI_a and AI_b (DECALShower:AI_a, ...), each configured by its own -PAI_a:<NAME> parameters.
//
// Parameters (-PAI:<NAME>=<value>, or -PAI_<code name>:<NAME>); each replaces the table's value:
//   NETWORK      code name of the network
//   TYPE         network type of a WEIGHTS file: ecalnet (the stitched network), onedet, local, peel_local
//   TIME_RULE    which hits are in time: detector, event or bunch (IlrecoFactories.h); default: the table's
//                time_rule, else the rule the network was trained with (ecalnet: detector; the others: event)
//   WEIGHTS      network file (.safetensors), for development; with it no table is read
//   CALIB        calibration table file (.txt: grid, log E, scale, sigma E/E, sigma x); "none" = S uncorrected
//   ASSEMBLY     threshold, localmax, localmax2, relmax or cohere, optionally +out
//   SHOWER_MIN   cell energy that makes a shower, GeV (0.05)
//   LOG_W0       log-weight offset of the centroid (4.0)
//   XJOIN_CM     boundary join: after the assembly (and "+out"), a crystal
//                shower and a glass shower closer than this on the face are joined into one, closest pairs first; 0 (the
//                default) = off. The value chosen in the simulation studies is 4.
#ifndef _AiFactory_h_
#define _AiFactory_h_

#include <memory>

#include "EcalNet.h"
#include "IlrecoFactories.h"
#include "LocalNet.h"
#include "OneDetNet.h"
#include "PeelReco.h"

class DIlrecoShower_factory_AI : public DIlrecoShower_factory {
public:
    explicit DIlrecoShower_factory_AI(const std::string& tag = "AI", const std::string& network = "") : m_prefix(tag) {
        SetTag(tag); NETWORK = network;
    }
    void Init() override;
    void Process(const std::shared_ptr<const JEvent>& event) override;

private:
    void Configure(const std::shared_ptr<const JEvent>& event) override;
    bool NeedsIlreco() const override { return false; }
    std::string m_prefix;
    std::string NETWORK, WEIGHTS, AI_CALIB, ASSEMBLY;   // empty: from the table
    double SHOWER_MIN = -1, LOG_W0 = -1, XJOIN_CM = -1;  // < 0: from the table, else 0.05, 4.0, 0
    double RELMAX_FRACTION = 0.3, OUTSIDE_RADIUS = 8.0, COHERE_OVERLAP = 0.5;
    std::string TYPE, TIME_RULE;   // network type (ecalnet, onedet, local, peel_local) and hit time rule; empty = from the table
    std::unique_ptr<ilreco_ai::EcalNet> m_net;
    std::unique_ptr<ilreco_ai::OneDetReco> m_onedet;
    std::unique_ptr<ilreco_ai::LocalReco> m_local;
    std::unique_ptr<ilreco_ai::PeelReco> m_peel;
    void ProcessOneDetector(const std::vector<BlockHit> blocks[2]);   // the one-detector family: network, assembly, head
};

#endif
