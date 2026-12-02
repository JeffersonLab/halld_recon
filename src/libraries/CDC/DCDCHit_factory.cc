// $Id$
//
//    File: DCDCHit_factory.cc
// Created: Tue Aug  6 11:29:56 EDT 2013
// Creator: davidl (on Darwin harriet.jlab.org 11.4.2 i386)
//


#include <iostream>
#include <iomanip>
#include <cmath>
#include <CDC/DCDCHit.h>

#include <JANA/JEvent.h>
#include <JANA/Calibrations/JCalibrationManager.h>

#include "DCDCHit_factory.h"

static double DIGI_THRESHOLD = -1.0e8;

//------------------
// Init
//------------------
void DCDCHit_factory::Init()
{
  auto app = GetApplication();
  USE_CDC=true;
  app->SetDefaultParameter("CDC:ENABLE",USE_CDC);
  if (USE_CDC==false) return; // RESOURCE_UNAVAILABLE;
  
  LowTCut = -10000.;
  HighTCut = 10000.;

  Disable_CDC_TimingCuts = 0; // this can be changed by a parameter in brun()
  // Note: That has to be done in brun() because the parameters are read from ccdb at every call to brun()

  app->SetDefaultParameter("CDCHit:Disable_TimingCuts", Disable_CDC_TimingCuts,
                              "Disable CDC timing Cuts if this variable is not zero!");
  

  app->SetDefaultParameter("CDC:DIGI_THRESHOLD",DIGI_THRESHOLD,
			      "Do not convert CDC digitized hits into DCDCHit objects"
			      " that would have q less than this");
  
  // Setting this flag makes it so that JANA does not delete the objects in _data.
  // This factory will manage this memory.
  SetFactoryFlag(NOT_OBJECT_OWNER);  // TODO: Make sure we don't need PERSISTENT as well
}

//------------------
// BeginRun
//------------------
void DCDCHit_factory::BeginRun(const std::shared_ptr<const JEvent>& event)
{
  if (USE_CDC==false) return; // RESOURCE_UNAVAILABLE;

  /// Read in calibration constants
  auto runnumber = event->GetRunNumber();
  auto app = event->GetJApplication();
  auto jcalib = app->GetService<JCalibrationManager>()->GetJCalibration(runnumber);

  vector<double> cdc_timing_cuts;
  
  if (jcalib->Get("/CDC/timing_cut", cdc_timing_cuts)){
    LowTCut = -60.;
    HighTCut = 900.;
    jout << "Error loading /CDC/timing_cut ! set defaul values -60. and 900." << jendl;
  } else {
    LowTCut = cdc_timing_cuts[0];
    HighTCut = cdc_timing_cuts[1];
    //jout<<"CDC Timing Cuts: "<<LowTCut<<" ... "<<HighTCut<<endl;
  }
  
  app->SetDefaultParameter("CDCHit:LowTCut", LowTCut,"Minimum acceptable CDC hit time (ns)");
  app->SetDefaultParameter("CDCHit:HighTCut", HighTCut, "Maximum acceptable CDC hit time (ns)");
  
  //jout<<LowTCut<<" / "<<HighTCut<<endl;

  if (Disable_CDC_TimingCuts) {
    
    LowTCut = -10000.;
    HighTCut = 10000.;
    jout << "Disable CDC Hit Timing Cuts!" << jendl;
    
  }
}

//------------------
// Process
//------------------
void DCDCHit_factory::Process(const std::shared_ptr<const JEvent>& event)
{ 
  if (USE_CDC==false) return; // RESOURCE_UNAVAILABLE; // TODO: Verify
 
  // Clear _data vector
  mData.clear();

  vector<const DCDCHit*> hits;
  event->Get(hits, "Calib");
  
  
  // The correlated-hit removal (Mark4Removal) was switched off in 600d77917b and removed in 07ea0e0782;
  // the afterpulse filter of DCDCHit_factory_Calib (CDC:ECHO_OPT) does that job.

  for (int k=0 ;k<(int) hits.size(); k++){
    const DCDCHit *hit = hits[k];

    // remove hits with small charge: not really used
    if (hit->q < DIGI_THRESHOLD) {
      continue;
    }

    // remove hits with amplitudes 0 or less
    if ( hit->amp <= 0 ) { 
      continue;
     }

    // remove hits with failed timing alorithm
    if ( (hit->QF & 0x1) != 0 ) { 
        continue;
    }

    // remove hits ouside of the timing cut
    if ( (hit->t < LowTCut) || (hit->t > HighTCut) ){
      continue;
    }

    
    Insert( const_cast<DCDCHit*>(hit) );
    
  }
}

//------------------
// EndRun
//------------------
void DCDCHit_factory::EndRun()
{
}

//------------------
// Finish
//------------------
void DCDCHit_factory::Finish()
{
}
