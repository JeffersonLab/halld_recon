//
//    File: DBeamPhoton_factory_TDCOnly.h
// Created: Thu Dec 24 2026
//
// Beam photons from TAGH hits without fADC (tag "TDCONLY"), see TAGGER/DTAGHHit_factory_TDCOnly.cc.
// Set BeamPhoton:USE_TDC_ONLY=1 to add them to the default beam photons.

#ifndef _DBeamPhoton_factory_TDCOnly_
#define _DBeamPhoton_factory_TDCOnly_

#include <memory>
#include <JANA/JFactoryT.h>
#include <PID/DBeamPhoton.h>
#include <TAGGER/DTAGHHit.h>
#include "DResourcePool.h"

class DBeamPhoton_factory_TDCOnly:public JFactoryT<DBeamPhoton>
{
	public:
		DBeamPhoton_factory_TDCOnly(void)
		{
			SetTag("TDCONLY");
			dResourcePool_TMatrixFSym = std::make_shared<DResourcePool<TMatrixFSym>>();
			dResourcePool_TMatrixFSym->Set_ControlParams(20, 20, 50);
		}

		void BeginRun(const std::shared_ptr<const JEvent>& event) override;

	private:
		void Process(const std::shared_ptr<const JEvent>& event) override;

		double dTargetCenterZ = 0.0;
		std::shared_ptr<DResourcePool<TMatrixFSym>> dResourcePool_TMatrixFSym;
};

#endif // _DBeamPhoton_factory_TDCOnly_
