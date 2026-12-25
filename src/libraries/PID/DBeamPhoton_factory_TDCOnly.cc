//
//    File: DBeamPhoton_factory_TDCOnly.cc
// Created: Thu Dec 24 2026
//

#include <vector>
using namespace std;

#include "DBeamPhoton_factory_TDCOnly.h"

#include <JANA/JEvent.h>
#include "DANA/DGeometryManager.h"
#include "HDGEOMETRY/DGeometry.h"

//------------------
// BeginRun
//------------------
void DBeamPhoton_factory_TDCOnly::BeginRun(const std::shared_ptr<const JEvent>& event)
{
	auto geo_manager = event->GetJApplication()->GetService<DGeometryManager>();
	dTargetCenterZ = 0.0;
	geo_manager->GetDGeometry(event->GetRunNumber())->GetTargetZ(dTargetCenterZ);
}

//------------------
// Process
//------------------
void DBeamPhoton_factory_TDCOnly::Process(const std::shared_ptr<const JEvent>& event)
{
	mData.clear();

	vector<const DTAGHHit*> hits;
	event->Get(hits, "TDCONLY");

	for(auto hit : hits)
	{
		DBeamPhoton* gamma = new DBeamPhoton();
		gamma->setPID(Gamma);
		gamma->setMomentum(DVector3(0.0, 0.0, hit->E));
		gamma->setPosition(DVector3(0.0, 0.0, dTargetCenterZ));
		gamma->setTime(hit->t);
		gamma->dCounter = hit->counter_id;
		gamma->dSystem = SYS_TAGH;
		gamma->dIsTDCOnly = true;
		gamma->AddAssociatedObject(hit);

		auto locCovarianceMatrix = dResourcePool_TMatrixFSym->Get_SharedResource();
		locCovarianceMatrix->ResizeTo(7, 7);
		locCovarianceMatrix->Zero();
		gamma->setErrorMatrix(locCovarianceMatrix);
		mData.push_back(gamma);
	}
}
