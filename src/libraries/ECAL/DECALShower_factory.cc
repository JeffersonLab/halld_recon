// $Id$
//
//    File: DECALShower_factory.cc
// Created: Tue Mar 25 10:43:23 AM EDT 2025
// Creator: staylor (on Linux ifarm2401.jlab.org 5.14.0-503.19.1.el9_5.x86_64 x86_64)
//

/// For more information on the syntax changes between JANA1 and JANA2, visit: https://jeffersonlab.github.io/JANA2/#/jana1to2/jana1-to-jana2

#include <iostream>
#include <iomanip>

#include "DECALShower_factory.h"
#include <JANA/JEvent.h>
#include <DANA/DGeometryManager.h>
#include <JANA/Calibrations/JCalibrationManager.h>
#include <HDGEOMETRY/DGeometry.h>
#include <TRACKING/DTrackWireBased.h>
#include <units.h>

//------------------
// Init
//------------------
void DECALShower_factory::Init()
{
  auto app = GetApplication();
 
  POS_RES1=0.168;
  POS_RES2=0.0636;
  E_VAR1=6.49300e-04;
  E_VAR2=1.24109e-04;
  E_VAR3=4.70327e-05;
  app->SetDefaultParameter("ECAL:POS_RES1",POS_RES1);
  app->SetDefaultParameter("ECAL:POS_RES2",POS_RES2);
  app->SetDefaultParameter("ECAL:E_VAR2",E_VAR2);
  app->SetDefaultParameter("ECAL:E_VAR3",E_VAR3);
  app->SetDefaultParameter("ECAL:E_VAR1",E_VAR1);

  SHOWER_ENERGY_THRESHOLD = 50*k_MeV;
  app->SetDefaultParameter("ECAL:SHOWER_ENERGY_THRESHOLD", SHOWER_ENERGY_THRESHOLD);

  ENABLE_ENERGY_CORRECTION=true;
  app->SetDefaultParameter("ECAL:ENABLE_ENERGY_CORRECTION",ENABLE_ENERGY_CORRECTION);

  ENERGY_CORRECTION_TYPE = 1;
  app->SetDefaultParameter("ECAL:ENERGY_CORRECTION_TYPE",ENERGY_CORRECTION_TYPE);
  
}

//------------------
// BeginRun
//------------------
void DECALShower_factory::BeginRun(const std::shared_ptr<const JEvent>& event)
{
  auto runnumber = event->GetRunNumber();
  auto app = event->GetJApplication();
  auto geo_manager = app->GetService<DGeometryManager>();
  auto geom = geo_manager->GetDGeometry(runnumber);
  geom->GetECALZ(mECALz);
  mECALzBack=mECALz+20.;
  if (geom->HaveInsert()){
    event->GetSingle(dECALGeom);
  }
  geom->GetTargetZ(mVertexZ);

  // Get calibration constant
  auto jcalib = app->GetService<JCalibrationManager>()->GetJCalibration(runnumber);
  map<string, double> ecal_parms;
  jcalib->Get("ECAL/ecal_parms", ecal_parms);
  if (ecal_parms.find("ECAL_C_EFFECTIVE")!=ecal_parms.end()){
    ECAL_C_EFFECTIVE = ecal_parms["ECAL_C_EFFECTIVE"];
    //jout<<"ECAL_C_EFFECTIVE = "<<ECAL_C_EFFECTIVE<<endl;
  }
  else {
    // without it every ECAL shower time would use an uninitialised speed
    throw JException("ECAL/ecal_parms has no ECAL_C_EFFECTIVE");
  }
  map<string,double>ecal_E_correction_parms;
  jcalib->Get("ECAL/E_correction_parms",ecal_E_correction_parms);
  E_CORRECTION_PAR1=ecal_E_correction_parms["p1"];
  E_CORRECTION_PAR2=ecal_E_correction_parms["p2"];
  E_CORRECTION_PAR3=ecal_E_correction_parms["p3"];
  
  jcalib->Get("ECAL/E_correction_parms1",ecal_E_correction_parms);
  E_CORRECTION1_PAR1=ecal_E_correction_parms["p1"];
  E_CORRECTION1_PAR2=ecal_E_correction_parms["p2"];
  E_CORRECTION1_PAR3=ecal_E_correction_parms["p3"];
  E_CORRECTION1_PAR4=ecal_E_correction_parms["p4"];
  
}

//------------------
// Process
//------------------
void DECALShower_factory::Process(const std::shared_ptr<const JEvent>& event)
{
  vector<const DECALCluster*>clusters;
  event->Get(clusters);
  auto wbtracks=event->Get<DTrackWireBased>();

  for (size_t i=0;i<clusters.size();i++){
    const DECALCluster *cluster=clusters[i];

    double E=cluster->E;

    if (ENABLE_ENERGY_CORRECTION){
      if(ENERGY_CORRECTION_TYPE == 1)
	E=GetCorrectedEnergy1(cluster->E);
      else if(ENERGY_CORRECTION_TYPE == 2)
	E=GetCorrectedEnergy1(cluster->E);
    }
    
    if (E>SHOWER_ENERGY_THRESHOLD){
      DECALShower *shower=new DECALShower;
      shower->nBlocks=cluster->nBlocks;
      shower->isNearBorder=cluster->isNearBorder;
      shower->E=E;
      shower->E1E9=cluster->E1E9;
      shower->E9E25=cluster->E9E25;

      double z=GetCorrectedZ(E);
      shower->pos=DVector3(cluster->x,cluster->y,z);
      shower->t=cluster->t-(mECALzBack-z)/ECAL_C_EFFECTIVE;

      // Guess for covariance matrix
      TMatrixFSym cov(5);
      double sigx=POS_RES1/sqrt(E)+POS_RES2;
      double sigy=sigx;
      const double radiation_length=0.89*k_cm;
      double X0_over_E=radiation_length/E;
      cov(1,1)=sigx*sigx;
      cov(2,2)=sigy*sigy;
      cov(0,0)=E*E_VAR1+E_VAR2+E_VAR3*E*E;
      cov(3,3)=X0_over_E*X0_over_E*cov(0,0);
      cov(3,0)=cov(0,3)=X0_over_E*cov(0,0);
      // Time variance (was never set, i.e. 0). Placeholder resolution of
      // 0.3 ns until a measured parameterization is available.
      const double ECAL_TIME_RES=0.3; // ns
      cov(4,4)=ECAL_TIME_RES*ECAL_TIME_RES;
      shower->ExyztCovariance.ResizeTo(5,5);
      shower->ExyztCovariance=cov;

      // Find position of closest track to the shower
      double min_distance=1e6,timeTrack=1e6;
      DVector3 proj_pos_for_shower_shape(0,0,shower->pos.z());
      for (const auto& wbtrack:wbtracks){
	DVector3 proj_pos,proj_mom;
	double flight_time=0.;
	if (!wbtrack->GetProjection(SYS_ECAL,proj_pos,&proj_mom,&flight_time)) continue;
	proj_pos+=((shower->pos.z()-proj_pos.z())/proj_mom.z())*proj_mom;
	DVector3 diff=shower->pos-proj_pos;
	double d=diff.Perp();
	if (d<min_distance){
	  min_distance=d;
	  proj_pos_for_shower_shape=proj_pos;
	  timeTrack=(wbtrack->position().z()-mVertexZ)/SPEED_OF_LIGHT+flight_time;
	}
      }
      // Compute a couple of shower shaper parameters
      GetUV(cluster,shower->pos,proj_pos_for_shower_shape,shower->sumU,
	    shower->sumV);
      shower->docaTrack=min_distance;
      shower->timeTrack=timeTrack;
      shower->AddAssociatedObject(cluster);
	
      Insert(shower);
    } // Check on mininum energy
  } // loop over clusters
}

//------------------
// EndRun
//------------------
void DECALShower_factory::EndRun()
{
}

//------------------
// Finish
//------------------
void DECALShower_factory::Finish()
{
}

// Correct the measured energy to account for the unmeasured part of of the
// shower
double DECALShower_factory::GetCorrectedEnergy(double Ecluster) const {
  return E_CORRECTION_PAR1*Ecluster+E_CORRECTION_PAR2/sqrt(Ecluster)
    +E_CORRECTION_PAR3/Ecluster;
}

// New energy-correction parameterization using the MC shape
// for a 6-count flash-ADC amplitude threshold. (AS, 9/24/26)
double DECALShower_factory::GetCorrectedEnergy1(double Ecluster) const {
  double correct = 0;
  if((Ecluster > 0.05) && (Ecluster <= 0.15)){
    // The shape of the low-energy part has to be extracted from data.
    // for now, it is described by a hardcoded function
    double power = pow((Ecluster/0.0364548),2.72648);
    correct = 1.09411*(1.09297 - exp(-power))*Ecluster;
  } else if(Ecluster > 0.15){
    correct =  E_CORRECTION1_PAR1*Ecluster + E_CORRECTION1_PAR2*sqrt(Ecluster) +
      E_CORRECTION1_PAR3/Ecluster +  E_CORRECTION1_PAR4/Ecluster/Ecluster;
  } else correct = Ecluster;
  
  return correct;
  
}


// Correct the z-position of the shower to account for the shower depth
double DECALShower_factory::GetCorrectedZ(double E) const {
  // Crystal material properties
  const double radiation_length=0.89*k_cm;
  const double critical_energy=0.00964*k_GeV;
  // Assume photon-induced shower
  double dZmax=radiation_length*(0.5+log(E/critical_energy));

  return mECALz+dZmax;
}

// Compute the energy-weighted second moment of the shower along and
// perpendicular to an axis formed by  pointing from the shower to nearest
// track. This code mimics similar code in DFCALShower_factory.
void DECALShower_factory::GetUV(const DECALCluster *cluster,
				const DVector3 &showerPos,
				const DVector3 &trackPos,double &sumU,
				double &sumV) const{
  DVector3 u = ( showerPos-trackPos).Unit();
  DVector3 zhat(0,0,1 );
  DVector3 v = u.Cross(zhat);
  sumU=0.;
  sumV=0.;
  double sumE=0.;
  
  auto hits=cluster->Get<DECALHit>();
  for (const auto& hit:hits){
    DVector2 blockPos=dECALGeom->positionOnFace(hit->row,hit->column);
    DVector3 diff(blockPos.X()-showerPos.x(),blockPos.Y()-showerPos.y(),0.);
    sumU+=hit->E*pow(u.Dot(diff),2);
    sumV+=hit->E*pow(v.Dot(diff),2);
    sumE+=hit->E;
  }
  sumU/=sumE;
  sumV/=sumE;
}
