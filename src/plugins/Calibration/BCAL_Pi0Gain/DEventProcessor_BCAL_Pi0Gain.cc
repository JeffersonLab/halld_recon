// $Id$
//
//    File: DEventProcessor_BCAL_Pi0Gain.cc
// Created: Fri Oct 10 16:41:18 EDT 2014 (as BCAL_gainmatrix)
// Creator: wmcginle (on Linux ifarm1101 2.6.32-220.7.1.el6.x86_64 x86_64)
//
// BCAL pi0 histograms for the per-channel gain calibration (formerly the
// standalone plugin gainmatrixGluex). See README.md.
//

#include "DEventProcessor_BCAL_Pi0Gain.h"

#include <TLorentzVector.h>
#include "TMath.h"

#include "DANA/DEvent.h"
#include "BCAL/DBCALShower.h"
#include "BCAL/DBCALCluster.h"
#include "BCAL/DBCALPoint.h"
#include "PID/DVertex.h"
#include "PID/DEventRFBunch.h"
#include "HDGEOMETRY/DGeometry.h"
#include "TRIGGER/DTrigger.h"

#include <vector>
#include <iostream>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

#include <JANA/JApplication.h>

static const double C_CM_NS = 29.9792458; // speed of light, cm/ns

// Routine used to create our DEventProcessor
extern "C"
{
	void InitPlugin(JApplication *locApplication)
	{
		InitJANAPlugin(locApplication);
		locApplication->Add(new DEventProcessor_BCAL_Pi0Gain()); //register this plugin
	}
} // "C"

DEventProcessor_BCAL_Pi0Gain::DEventProcessor_BCAL_Pi0Gain()
{
	SetTypeName(NAME_OF_THIS); // Provide JANA with the class's name
}

DEventProcessor_BCAL_Pi0Gain::~DEventProcessor_BCAL_Pi0Gain()
{
}

//------------------
// Init
//------------------
void DEventProcessor_BCAL_Pi0Gain::Init()
{
	auto app = GetApplication();

	MAX_BCAL_E = 12.0;
	MAX_SHOWERS = 4;   // pi0bcalskim_new NPHOT_MAX (nominal; 6 for PARAM_SET=LE)
	app->SetDefaultParameter("BCAL_PI0GAIN:MAX_BCAL_E", MAX_BCAL_E,
		"Skip events with total BCAL shower energy above this (GeV)");
	app->SetDefaultParameter("BCAL_PI0GAIN:MAX_SHOWERS", MAX_SHOWERS,
		"Skip events with more BCAL showers than this (pi0bcalskim_new NPHOT_MAX: 4, or 6 for LE)");
	DT_CUT = 2.0;
	app->SetDefaultParameter("BCAL_PI0GAIN:DT_CUT", DT_CUT,
		"Max |t_shower - flight time from vertex - t_RF| of both showers of a pair (ns)");

	// A shower is assigned to the channel of a point holding more than this
	// fraction of the shower energy, by the layer of that point
	MIN_POINT_FRAC[0] = 1.0; // unused
	MIN_POINT_FRAC[1] = 0.5;
	MIN_POINT_FRAC[2] = 0.5;
	MIN_POINT_FRAC[3] = 0.3;
	MIN_POINT_FRAC[4] = 0.1;
	for(int layer = 1; layer <= 4; layer++){
		app->SetDefaultParameter("BCAL_PI0GAIN:MIN_POINT_FRAC_L" + to_string(layer), MIN_POINT_FRAC[layer],
			"Min fraction of the shower energy in one layer-" + to_string(layer) + " point to assign the shower to its channel");
	}

	mass_v_chan = new TH2F("mass_v_chan","mass_v_chan",1536,0.,768.,300,.05,.25);
	mass_v_shE2 = new TH2F("mass_v_shE2","mass_v_shE2",5000,0,10,200,.05,.2);
	mass_v_shE1 = new TH2F("mass_v_shE1","mass_v_shE1",5000,0,10,200,.05,.2);
	mass_corr_v_chan = new TH2F("mass_corr_v_chan","mass_corr_v_chan",1536,0.,768.,300,.05,.25);
	mass_corr_v_shE2 = new TH2F("mass_corr_v_shE2","mass_corr_v_shE2",5000,0,10,200,.05,.2);
	mass_corr_v_shE1 = new TH2F("mass_corr_v_shE1","mass_corr_v_shE1",5000,0,10,200,.05,.2);
	shE1_shE2_mass = new TH3F("shE1_shE2_mass","shE1_shE2_mass",500,0,10,500,0,10,200,.05,.2);
	shE1_shE2_mass_corr = new TH3F("shE1_shE2_mass_corr","shE1_shE2_mass_corr",500,0,10,500,0,10,200,.05,.2);
	Energy_v_chan = new TH2F("Energy_v_chan","Energy_v_chan",1000,0.,1000,5000,0,10);
	TotalEvents = new TH1F("TotalEvents","Total Events",1,0.5,1.5);
	Layer4_Energy = new TH1F("Layer4_Energy","Shower Energy for Layer 4",52,0,13);
	Layer3_Energy = new TH1F("Layer3_Energy","Shower Energy for Layer 3",52,0,13);
	Layer2_Energy = new TH1F("Layer2_Energy","Shower Energy for Layer 2",52,0,13);
	Layer1_Energy = new TH1F("Layer1_Energy","Shower Energy for Layer 1",52,0,13);
	Layer_Probability = new TH1F("Layer_Probability","Events in Layers",4,0.5,4.5);
	Layer4_EnergyFraction = new TH1F("Layer4_EnergyFraction","Shower Energy Fraction for Layer 4",50,0,1);
	Layer3_EnergyFraction = new TH1F("Layer3_EnergyFraction","Shower Energy Fraction for Layer 3",50,0,1);
	Layer2_EnergyFraction = new TH1F("Layer2_EnergyFraction","Shower Energy Fraction for Layer 2",50,0,1);
	Layer1_EnergyFraction = new TH1F("Layer1_EnergyFraction","Shower Energy Fraction for Layer 1",50,0,1);
	PassedCorrelations = new TH2I("PassedCorrelations","PassedCorrelations",5,-0.5,4.5,5,-0.5,4.5);
	VertexX_hist = new TH1D("VertexX","VertexX",100,-4,4);
	VertexY_hist = new TH1D("VertexY","VertexY",100,-4,4);
	VertexZ_hist = new TH1D("VertexZ","VertexZ",250,-50,200);
	Shower_dt = new TH1F("Shower_dt","Shower time - flight time - RF time;#Deltat (ns)",400,-20,20);
}

//------------------
// BeginRun
//------------------
void DEventProcessor_BCAL_Pi0Gain::BeginRun(const std::shared_ptr<const JEvent> &event)
{
	Run_Number = event->GetRunNumber();
	m_targetZ = 65.0;
	DGeometry* dgeom = DEvent::GetDGeometry(event);
	if (dgeom) dgeom->GetTargetZ(m_targetZ);
}

//------------------
// Process
//------------------
void DEventProcessor_BCAL_Pi0Gain::Process(const std::shared_ptr<const JEvent> &event)
{
	eventnum = event->GetEventNumber();

	// Skip front-panel (LED pulser) triggers
	auto locTrigger = event->GetSingle<DTrigger>();
	if(locTrigger->Get_L1FrontPanelTriggerBits() != 0)
		return;

	vector<const DBCALShower*> locBCALShowers = event->Get<DBCALShower>();
	vector<const DVertex*> locVertex = event->Get<DVertex>();

	double BCAL_E = 0.;
	for(unsigned int i = 0 ; i < locBCALShowers.size() ; i++){
		BCAL_E += locBCALShowers[i]->E;
	}
	if (BCAL_E > MAX_BCAL_E || (int)locBCALShowers.size() > MAX_SHOWERS) return;

	double vertexX = 0.0;
	double vertexY = 0.0;
	double vertexZ = 0.0;
	for (unsigned int i = 0 ; i < locVertex.size(); i++)
	{
		vertexX = locVertex[i]->dSpacetimeVertex.X();
		vertexY = locVertex[i]->dSpacetimeVertex.Y();
		vertexZ = locVertex[i]->dSpacetimeVertex.Z();
	}

	// RF time of the event's bunch, at the vertex
	vector<const DEventRFBunch*> locRFBunches = event->Get<DEventRFBunch>();
	if (locRFBunches.empty()) return;
	double tRF = locRFBunches[0]->dTime + (vertexZ - m_targetZ)/C_CM_NS;

	TotalEvents->Fill(1);

	// Per shower: its points, the sum of their energies, and the one channel it
	// is assigned to: the point with the largest fraction of the summed point
	// energy among those above MIN_POINT_FRAC of their layer (-1 if none).
	const size_t nShowers = locBCALShowers.size();
	vector<vector<const DBCALPoint*>> points(nShowers);
	vector<double> Epts(nShowers, 0.);
	vector<int> chan(nShowers, -1), chanLayer(nShowers, 0);
	vector<double> dt(nShowers, 0.);  // shower time - flight time - RF time (ns)
	for(size_t i=0; i<nShowers; i++){
		const DBCALShower *s = locBCALShowers[i];
		double R = sqrt(pow(s->x - vertexX, 2) + pow(s->y - vertexY, 2) + pow(s->z - vertexZ, 2));
		dt[i] = s->t - R/C_CM_NS - tRF;
		s->Get(points[i]);
		for(auto pt : points[i]) Epts[i] += pt->E();
		if(Epts[i] <= 0.) continue;
		double bestFrac = 0.;
		for(auto pt : points[i]){
			double frac = pt->E()/Epts[i];
			if(PassesFrac(pt->layer(), frac) && frac > bestFrac){
				bestFrac = frac;
				chan[i] = Channel(pt);
				chanLayer[i] = pt->layer();
			}
		}
	}

	TH1F* hLayerE[5] = {nullptr, Layer1_Energy, Layer2_Energy, Layer3_Energy, Layer4_Energy};
	TH1F* hLayerFrac[5] = {nullptr, Layer1_EnergyFraction, Layer2_EnergyFraction, Layer3_EnergyFraction, Layer4_EnergyFraction};
	bool Passed[5] = {false, false, false, false, false};

	DEvent::GetLockService(event)->RootWriteLock();
	for(size_t i=0; i<nShowers; i++){
		for(auto pt : points[i]) Energy_v_chan->Fill(Channel(pt), pt->E());
		Shower_dt->Fill(dt[i]);
	}

	for(size_t i=0; i<nShowers; i++){
		const DBCALShower *s1 = locBCALShowers[i];
		double dx1 = s1->x - vertexX;
		double dy1 = s1->y - vertexY;
		double dz1 = s1->z - vertexZ;
		double R1 = sqrt(dx1*dx1 + dy1*dy1 + dz1*dz1);
		E1 = s1->E;
		E1_raw = s1->E_raw;
		TLorentzVector sh1_p(E1*dx1/R1, E1*dy1/R1, E1*dz1/R1, E1);
		TLorentzVector sh1_p_raw(E1_raw*dx1/R1, E1_raw*dy1/R1, E1_raw*dz1/R1, E1_raw);
		chan1 = chan[i];
		if (fabs(dt[i]) > DT_CUT) continue;

		for(size_t j=i+1; j<nShowers; j++){
			if (fabs(dt[j]) > DT_CUT) continue;
			const DBCALShower *s2 = locBCALShowers[j];
			double dx2 = s2->x - vertexX;
			double dy2 = s2->y - vertexY;
			double dz2 = s2->z - vertexZ; // shift to coordinate relative to center of target
			double R2 = sqrt(dx2*dx2 + dy2*dy2 + dz2*dz2);
			E2 = s2->E;
			E2_raw = s2->E_raw;
			TLorentzVector sh2_p(E2*dx2/R2, E2*dy2/R2, E2*dz2/R2, E2);
			TLorentzVector sh2_p_raw(E2_raw*dx2/R2, E2_raw*dy2/R2, E2_raw*dz2/R2, E2_raw);
			inv_mass = (sh1_p + sh2_p).M();
			inv_mass_raw = (sh1_p_raw + sh2_p_raw).M();
			chan2 = chan[j];

			const size_t pair[2] = {i, j};
			for(size_t k : pair){
				if(chan[k] >= 0){
					mass_v_chan->Fill(chan[k], inv_mass_raw);
					mass_corr_v_chan->Fill(chan[k], inv_mass);
					Layer_Probability->Fill(chanLayer[k]);
					hLayerE[chanLayer[k]]->Fill(locBCALShowers[k]->E_raw);
				}
				if(Epts[k] <= 0.) continue;
				for(auto pt : points[k]){
					int layer = pt->layer();
					if(layer < 1 || layer > 4) continue;
					double frac = pt->E()/Epts[k];
					hLayerFrac[layer]->Fill(frac);
					if(PassesFrac(layer, frac)) Passed[layer] = true;
				}
			}

			mass_v_shE2->Fill(E2_raw,inv_mass_raw);
			mass_v_shE1->Fill(E1_raw,inv_mass_raw);
			mass_corr_v_shE2->Fill(E2,inv_mass);
			mass_corr_v_shE1->Fill(E1,inv_mass);
			shE1_shE2_mass->Fill(E1_raw,E2_raw,inv_mass_raw);
			shE1_shE2_mass_corr->Fill(E1,E2,inv_mass);
			VertexX_hist->Fill(vertexX);
			VertexY_hist->Fill(vertexY);
			VertexZ_hist->Fill(vertexZ);
		}
	}

	// PassedCorrelations: (L,L) if a point in layer L passes, (L2,L1) if both do
	bool anyPassed = false;
	for(int L1=1; L1<=4; L1++){
		if(!Passed[L1]) continue;
		anyPassed = true;
		PassedCorrelations->Fill(L1, L1);
		for(int L2=L1+1; L2<=4; L2++)
			if(Passed[L2]) PassedCorrelations->Fill(L2, L1);
	}
	if(!anyPassed) PassedCorrelations->Fill(0.0, 0.0);
	DEvent::GetLockService(event)->RootUnLock();
}

//------------------
// EndRun
//------------------
void DEventProcessor_BCAL_Pi0Gain::EndRun()
{
}

//------------------
// Finish
//------------------
void DEventProcessor_BCAL_Pi0Gain::Finish()
{
}
