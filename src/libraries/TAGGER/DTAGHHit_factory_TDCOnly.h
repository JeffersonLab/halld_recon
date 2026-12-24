//
//    File: DTAGHHit_factory_TDCOnly.h
// Created: Thu Dec 24 2026
//
// TAGH hits that have a TDC time but no fADC pulse (tag "TDCONLY"). See the .cc file.

#ifndef _DTAGHHit_factory_TDCOnly_
#define _DTAGHHit_factory_TDCOnly_

#include <JANA/JFactoryT.h>
#include "DTAGHHit.h"

class DTAGHHit_factory_TDCOnly: public JFactoryT<DTAGHHit> {
    public:
        DTAGHHit_factory_TDCOnly() { SetTag("TDCONLY"); }
        ~DTAGHHit_factory_TDCOnly() {}

    private:
        // config. parameters
        int MIN_ID;
        double TIME_SHIFT;
        double DELTA_T_NEIGHBOR_MAX;

        void Init() override;
        void Process(const std::shared_ptr<const JEvent>& event) override;
};

#endif // _DTAGHHit_factory_TDCOnly_
