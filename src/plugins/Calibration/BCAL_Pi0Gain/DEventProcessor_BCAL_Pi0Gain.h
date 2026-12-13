// $Id$
//
//    File: DEventProcessor_BCAL_Pi0Gain.h
// Created: Fri Oct 10 16:41:18 EDT 2014 (as BCAL_gainmatrix)
// Creator: wmcginle (on Linux ifarm1101 2.6.32-220.7.1.el6.x86_64 x86_64)
//
// BCAL pi0 histograms for the per-channel gain calibration (formerly the
// standalone plugin gainmatrixGluex). See README.md.
//

#ifndef _DEventProcessor_BCAL_Pi0Gain_
#define _DEventProcessor_BCAL_Pi0Gain_

#include <inttypes.h>

#include <JANA/JEventProcessor.h>
#include <BCAL/DBCALPoint.h>

#include <TH1.h>
#include <TH2.h>
#include <TH3.h>

using namespace std;

class DEventProcessor_BCAL_Pi0Gain : public JEventProcessor
{
	public:
		DEventProcessor_BCAL_Pi0Gain();
		~DEventProcessor_BCAL_Pi0Gain();
		const char* className(void) {return "DEventProcessor_BCAL_Pi0Gain";}

		uint32_t eventnum;
		Float_t E1;
		Float_t E1_raw;
		Float_t E2;
		Float_t E2_raw;
		uint32_t Run_Number;
		Int_t chan1;
		Int_t chan2;
		Float_t inv_mass;
		Float_t inv_mass_raw;

	private:
		void Init() override;						///< Called once at program start.
		void BeginRun(const std::shared_ptr<const JEvent>& event) override;	///< Called every time a new run number is detected.
		void Process(const std::shared_ptr<const JEvent>& event) override;	///< Called every event.
		void EndRun() override;						///< Called every time run number changes, provided brun has been called.
		void Finish() override;						///< Called after last event of last event source has been processed.

		// Event selection (JANA parameters BCAL_PI0GAIN:*)
		double MAX_BCAL_E;      ///< skip events with total BCAL shower energy above this (GeV)
		int    MAX_SHOWERS;     ///< skip events with more BCAL showers than this
		double DT_CUT;          ///< max |shower time - flight time - RF time| (ns), both showers of a pair
		double m_targetZ;       ///< target center (cm), for the RF time at the vertex
		double MIN_POINT_FRAC[5]; ///< [layer 1-4] min fraction of the summed point energy of a shower in one point to assign the shower to that point's channel

		bool PassesFrac(int layer, double frac) const {
			return layer >= 1 && layer <= 4 && frac > MIN_POINT_FRAC[layer];
		}
		static int Channel(const DBCALPoint *point) {  ///< 0-767
			return 16*(point->module()-1) + 4*(point->layer()-1) + (point->sector()-1);
		}

		TH2F* mass_v_chan;
		TH2F* mass_v_shE2;
		TH2F* mass_v_shE1;
		TH2F* mass_corr_v_chan;
		TH2F* mass_corr_v_shE2;
		TH2F* mass_corr_v_shE1;
		TH2F* Energy_v_chan;
		TH2I* PassedCorrelations;
		TH3F* shE1_shE2_mass;
		TH3F* shE1_shE2_mass_corr;
		TH1D* VertexY_hist;
		TH1D* VertexX_hist;
		TH1D* VertexZ_hist;
		TH1F* Shower_dt;
		TH1F* TotalEvents, *Layer4_Energy, *Layer3_Energy, *Layer2_Energy, *Layer1_Energy, *Layer_Probability, *Layer4_EnergyFraction, *Layer3_EnergyFraction, *Layer2_EnergyFraction, *Layer1_EnergyFraction;
};

#endif // _DEventProcessor_BCAL_Pi0Gain_
