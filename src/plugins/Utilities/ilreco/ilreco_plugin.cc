// ilreco: the ILRECO shower reconstruction for the forward calorimeters (ECAL crystals and FCAL lead glass) beside the
// default one, as tagged shower lists DECALShower:ILRECO and DFCALShower:ILRECO.
//
// ILRECO is the island method of the ilreco library (ilreco.h, ilreco_c.inc; MIT licence in ILRECO_LICENSE), run on
// the crystal grid and on the glass grid and joined at their boundary. Every shower carries an ilreco::DShowerHitShares.
// The default lists, and DNeutralShower built from them, are unchanged unless a job selects ILRECO:
//   hd_root -PPLUGINS=ilreco -PDEFTAG:DECALShower=ILRECO -PDEFTAG:DFCALShower=ILRECO ...
// Parameters (-PILRECO:...) and the calibration table /ECAL/ilreco/config: IlrecoFactories.h and README.md.
#include <JANA/JApplication.h>
#include <JANA/JFactoryGenerator.h>

#include "IlrecoFactories.h"

extern "C" {
void InitPlugin(JApplication* app) {
    InitJANAPlugin(app);
    app->Add(new JFactoryGeneratorT<DIlrecoShower_factory>());
    app->Add(new JFactoryGeneratorT<DECALShower_factory_ILRECO>());
    app->Add(new JFactoryGeneratorT<DFCALShower_factory_ILRECO>());
}
}
