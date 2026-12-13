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
#include "TRIGGER/DTrigger.h"

#include <vector>
#include <iostream>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

#include <JANA/JApplication.h>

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
	MAX_SHOWERS = 20;
	app->SetDefaultParameter("BCAL_PI0GAIN:MAX_BCAL_E", MAX_BCAL_E,
		"Skip events with total BCAL shower energy above this (GeV)");
	app->SetDefaultParameter("BCAL_PI0GAIN:MAX_SHOWERS", MAX_SHOWERS,
		"Skip events with more BCAL showers than this");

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
	Layer_Probability = new TH1F("Layer_Probability","Events in Layers",3,0.5,3.5);
	Layer4_EnergyFraction = new TH1F("Layer4_EnergyFraction","Shower Energy Fraction for Layer 4",50,0,1);
	Layer3_EnergyFraction = new TH1F("Layer3_EnergyFraction","Shower Energy Fraction for Layer 3",50,0,1);
	Layer2_EnergyFraction = new TH1F("Layer2_EnergyFraction","Shower Energy Fraction for Layer 2",50,0,1);
	Layer1_EnergyFraction = new TH1F("Layer1_EnergyFraction","Shower Energy Fraction for Layer 1",50,0,1);
	PassedCorrelations = new TH2I("PassedCorrelations","PassedCorrelations",5,-0.5,4.5,5,-0.5,4.5);
	VertexX_hist = new TH1D("VertexX","VertexX",100,-4,4);
	VertexY_hist = new TH1D("VertexY","VertexY",100,-4,4);
	VertexZ_hist = new TH1D("VertexZ","VertexZ",250,-50,200);
}

//------------------
// BeginRun
//------------------
void DEventProcessor_BCAL_Pi0Gain::BeginRun(const std::shared_ptr<const JEvent> &event)
{
	Run_Number = event->GetRunNumber();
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
	vector<const DBCALPoint*> locBCALPoints = event->Get<DBCALPoint>();
	vector<const DVertex*> locVertex = event->Get<DVertex>();

	double BCAL_E = 0.;
	for(unsigned int i = 0 ; i < locBCALShowers.size() ; i++){
		BCAL_E += locBCALShowers[i]->E;
	}
	if (BCAL_E > MAX_BCAL_E || (int)locBCALShowers.size() > MAX_SHOWERS) return;

	bool Passed1 = false;
	bool Passed2 = false;
	bool Passed3 = false;
	bool Passed4 = false;

	double vertexX = 0.0;
	double vertexY = 0.0;
	double vertexZ = 0.0;
	for (unsigned int i = 0 ; i < locVertex.size(); i++)
	{
		vertexX = locVertex[i]->dSpacetimeVertex.X();
		vertexY = locVertex[i]->dSpacetimeVertex.Y();
		vertexZ = locVertex[i]->dSpacetimeVertex.Z();
	}

	TotalEvents->Fill(1);

	DEvent::GetLockService(event)->RootWriteLock();
	for(unsigned int i=0; i<locBCALShowers.size(); i++){
		const DBCALShower *s1 = locBCALShowers[i];
		vector<const DBCALPoint*> associated_points1;
		s1->Get(associated_points1);
		double dx1 = s1->x - vertexX;
		double dy1 = s1->y - vertexY;
		double dz1 = s1->z - vertexZ;
		double R1 = sqrt(dx1*dx1 + dy1*dy1 + dz1*dz1);
		E1 = s1->E;
		E1_raw = s1->E_raw;
		for(unsigned int loc_k = 0; loc_k < associated_points1.size(); loc_k++){
			int module1a = associated_points1[loc_k]->module();
			int layer1a = associated_points1[loc_k]->layer();
			int sector1a = associated_points1[loc_k]->sector();
			int channel1a = 16*(module1a-1)+4*(layer1a-1)+(sector1a-1);
			Energy_v_chan->Fill(channel1a,associated_points1[loc_k]->E());
		}
		TLorentzVector sh1_p(E1*dx1/R1, E1*dy1/R1, E1*dz1/R1, E1);
		TLorentzVector sh1_p_raw(E1_raw*dx1/R1, E1_raw*dy1/R1, E1_raw*dz1/R1, E1_raw);
		chan1 = -99;

		for(unsigned int j=i+1; j<locBCALShowers.size(); j++){
			const DBCALShower *s2 = locBCALShowers[j];
			vector<const DBCALPoint*> associated_points2;
			s2->Get(associated_points2);
			double dx2 = s2->x - vertexX;
			double dy2 = s2->y - vertexY;
			double dz2 = s2->z - vertexZ; // shift to coordinate relative to center of target
			double R2 = sqrt(dx2*dx2 + dy2*dy2 + dz2*dz2);
			E2 = s2->E;
			E2_raw = s2->E_raw;
			TLorentzVector sh2_p(E2*dx2/R2, E2*dy2/R2, E2*dz2/R2, E2);
			TLorentzVector sh2_p_raw(E2_raw*dx2/R2, E2_raw*dy2/R2, E2_raw*dz2/R2, E2_raw);
			TLorentzVector ptot = sh1_p+sh2_p;
			TLorentzVector ptot_raw = sh1_p_raw + sh2_p_raw ;
			inv_mass = ptot.M();
			inv_mass_raw = ptot_raw.M();
			chan2 = -99;

			for(unsigned int loc_k = 0; loc_k < associated_points1.size(); loc_k++){
				int module1 = associated_points1[loc_k]->module();
				int layer1 = associated_points1[loc_k]->layer();
				int sector1 = associated_points1[loc_k]->sector();
				int channel1 = 16*(module1-1)+4*(layer1-1)+(sector1-1);
				if(PassesFrac(associated_points1[loc_k], E1_raw)) chan1 = channel1;
				if(PassesFrac(associated_points1[loc_k], E1_raw) && locBCALShowers.size()==2) {
					mass_v_chan->Fill(chan1,inv_mass_raw);
					Layer_Probability->Fill(layer1);
					if(layer1 == 4) Layer4_Energy->Fill(E1_raw);
					if(layer1 == 3) Layer3_Energy->Fill(E1_raw);
					if(layer1 == 2) Layer2_Energy->Fill(E1_raw);
					if(layer1 == 1) Layer1_Energy->Fill(E1_raw);
				}
				if(layer1 == 4 && locBCALShowers.size()==2) {
					Layer4_EnergyFraction->Fill(associated_points1[loc_k]->E()/E1_raw);
					if (PassesFrac(associated_points1[loc_k], E1_raw)) Passed4 = true;
				}
				if(layer1 == 3 && locBCALShowers.size()==2) {
					Layer3_EnergyFraction->Fill(associated_points1[loc_k]->E()/E1_raw);
					if (PassesFrac(associated_points1[loc_k], E1_raw)) Passed3 = true;
				}
				if(layer1 == 2 && locBCALShowers.size()==2) {
					Layer2_EnergyFraction->Fill(associated_points1[loc_k]->E()/E1_raw);
					if (PassesFrac(associated_points1[loc_k], E1_raw)) Passed2 = true;
				}
				if(layer1 == 1 && locBCALShowers.size()==2) {
					Layer1_EnergyFraction->Fill(associated_points1[loc_k]->E()/E1_raw);
					if (PassesFrac(associated_points1[loc_k], E1_raw)) Passed1 = true;
				}
				if(PassesFrac(associated_points1[loc_k], E1) && locBCALShowers.size()==2) mass_corr_v_chan->Fill(chan1,inv_mass);
			}

			for(unsigned int loc_p = 0 ; loc_p < associated_points2.size(); loc_p++){
				int module2 = associated_points2[loc_p]->module();
				int layer2 = associated_points2[loc_p]->layer();
				int sector2 = associated_points2[loc_p]->sector();
				int channel2 = 16*(module2-1)+4*(layer2-1)+(sector2-1);
				if(PassesFrac(associated_points2[loc_p], E2_raw)) chan2 = channel2;
				if(PassesFrac(associated_points2[loc_p], E2_raw) && locBCALShowers.size()==2) {
					mass_v_chan->Fill(chan2,inv_mass_raw);
					Layer_Probability->Fill(layer2);
					if(layer2 == 4) Layer4_Energy->Fill(E2_raw);
					if(layer2 == 3) Layer3_Energy->Fill(E2_raw);
					if(layer2 == 2) Layer2_Energy->Fill(E2_raw);
					if(layer2 == 1) Layer1_Energy->Fill(E2_raw);
				}
				if(layer2 == 4 && locBCALShowers.size()==2) {
					Layer4_EnergyFraction->Fill(associated_points2[loc_p]->E()/E2_raw);
					if (PassesFrac(associated_points2[loc_p], E2_raw)) Passed4 = true;
				}
				if(layer2 == 3 && locBCALShowers.size()==2) {
					Layer3_EnergyFraction->Fill(associated_points2[loc_p]->E()/E2_raw);
					if (PassesFrac(associated_points2[loc_p], E2_raw)) Passed3 = true;
				}
				if(layer2 == 2 && locBCALShowers.size()==2) {
					Layer2_EnergyFraction->Fill(associated_points2[loc_p]->E()/E2_raw);
					if (PassesFrac(associated_points2[loc_p], E2_raw)) Passed2 = true;
				}
				if(layer2 == 1 && locBCALShowers.size()==2) {
					Layer1_EnergyFraction->Fill(associated_points2[loc_p]->E()/E2_raw);
					if (PassesFrac(associated_points2[loc_p], E2_raw)) Passed1 = true;
				}
				if(PassesFrac(associated_points2[loc_p], E2) && locBCALShowers.size()==2) mass_corr_v_chan->Fill(chan2,inv_mass);
			}

			if (locBCALShowers.size()==2) { // test cut for reducing background in LE bins
				mass_v_shE2->Fill(E2_raw,inv_mass_raw);
				mass_v_shE1->Fill(E1_raw,inv_mass_raw);
				mass_corr_v_shE2->Fill(E2,inv_mass);
				mass_corr_v_shE1->Fill(E1,inv_mass);
				shE1_shE2_mass->Fill(E1_raw,E2_raw,inv_mass_raw);
				shE1_shE2_mass_corr->Fill(E1,E2,inv_mass);
			}
			VertexX_hist->Fill(vertexX);
			VertexY_hist->Fill(vertexY);
			VertexZ_hist->Fill(vertexZ);
		}
	}

	if (Passed1) PassedCorrelations->Fill(1,1);
	if (Passed2) PassedCorrelations->Fill(2,2);
	if (Passed3) PassedCorrelations->Fill(3,3);
	if (Passed4) PassedCorrelations->Fill(4,4);
	if (Passed1 && Passed2) PassedCorrelations->Fill(2,1);
	if (Passed1 && Passed3) PassedCorrelations->Fill(3,1);
	if (Passed1 && Passed4) PassedCorrelations->Fill(4,1);
	if (Passed2 && Passed3) PassedCorrelations->Fill(3,2);
	if (Passed2 && Passed4) PassedCorrelations->Fill(4,2);
	if (Passed3 && Passed4) PassedCorrelations->Fill(4,3);
	if (!Passed1 && !Passed2 && !Passed3 && !Passed4) PassedCorrelations->Fill(0.0,0.0);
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
