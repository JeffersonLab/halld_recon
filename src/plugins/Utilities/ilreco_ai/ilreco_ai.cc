// ilreco_ai: two calorimeter shower reconstructions for the forward calorimeters (ECAL crystals and FCAL lead glass)
// beside the default one, as tagged shower lists.
//
//   ILRECO  the island method of the ilreco library on the crystal and the glass grids, joined at the boundary
//   AI      a network that gives every hit's energy shares to shower centres, then a fixed assembly into showers
//
// Each method provides DECALShower:<tag> and DFCALShower:<tag>; every shower carries an ilreco_ai::DShowerHitShares.
// The default lists, and DNeutralShower built from them, are unchanged unless a job selects a method:
//   -PDEFTAG:DECALShower=ILRECO -PDEFTAG:DFCALShower=ILRECO
// Parameters: see IlrecoFactories.h (-PILRECO:...) and AiFactory.h (-PAI:...). More networks in one job:
//   -PILRECO_AI:NETWORKS=<code name>,<code name>  adds the tags AI_<code name> (DECALShower:AI_<code name>, ...)
// Per-block energy correction of the hits before any clustering (BlockCorr.h, README.md), for every method at once:
//   -PDEFTAG:DECALHit=BLOCKCORR -PDEFTAG:DFCALHit=BLOCKCORR   (table /ECAL/blockcorr, or -PBLOCKCORR:FILE=<file>)
#include <JANA/JApplication.h>
#include <JANA/JFactoryGenerator.h>
#include <JANA/JFactorySet.h>

#include <sstream>
#include <string>

#include "AiFactory.h"
#include "BlockCorr.h"
#include "IlrecoFactories.h"

namespace {
// the three factories of one named network: the engine (DIlrecoShower:AI_<name>) and the two lists it feeds
class NamedNetworkGenerator : public JFactoryGenerator {
public:
    explicit NamedNetworkGenerator(std::string name) : m_name(std::move(name)) {}
    void GenerateFactories(JFactorySet* factory_set) override {
        const std::string tag = "AI_" + m_name;
        factory_set->Add(new DIlrecoShower_factory_AI(tag, m_name));
        factory_set->Add(new DECALShower_factory_FromMethod(tag.c_str(), tag.c_str()));
        factory_set->Add(new DFCALShower_factory_FromMethod(tag.c_str(), tag.c_str()));
    }
private:
    std::string m_name;
};
}  // namespace

extern "C" {
void InitPlugin(JApplication* app) {
    InitJANAPlugin(app);
    app->Add(new JFactoryGeneratorT<DIlrecoShower_factory>());
    app->Add(new JFactoryGeneratorT<DECALShower_factory_ILRECO>());
    app->Add(new JFactoryGeneratorT<DFCALShower_factory_ILRECO>());
    app->Add(new JFactoryGeneratorT<DIlrecoShower_factory_AI>());
    app->Add(new JFactoryGeneratorT<DECALShower_factory_AI>());
    app->Add(new JFactoryGeneratorT<DFCALShower_factory_AI>());
    app->Add(new JFactoryGeneratorT<DECALHit_factory_BLOCKCORR>());
    app->Add(new JFactoryGeneratorT<DFCALHit_factory_BLOCKCORR>());
    std::string networks;
    app->SetDefaultParameter("ILRECO_AI:NETWORKS", networks, "comma-separated code names of more networks, each run as tag AI_<code name>");
    std::stringstream list(networks);
    for (std::string name; std::getline(list, name, ',');)
        if (!name.empty()) app->Add(new NamedNetworkGenerator(name));
}
}
