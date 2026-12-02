
//
//    File: DCDCHit_factory.h
// Created: Tue Aug  6 11:29:56 EDT 2013
// Creator: davidl (on Darwin harriet.jlab.org 11.4.2 i386)
//

#ifndef _DCDCHit_factory_
#define _DCDCHit_factory_

#include <JANA/JFactoryT.h>
#include <DAQ/Df125CDCPulse.h>
#include <TTAB/DTranslationTable.h>

#include "DCDCHit.h"

using namespace std;


class DCDCHit_factory: public JFactoryT<DCDCHit>{
 public:
  DCDCHit_factory() = default;
  ~DCDCHit_factory() override = default;
  
  int Disable_CDC_TimingCuts;
  double DIGI_THRESHOLD = -1.0e8; // per instance: a file-scope copy was written by every thread's Init

  // timing cut limits
  double LowTCut;
  double HighTCut;
  
 private:
  void Init() override;
  void BeginRun(const std::shared_ptr<const JEvent>& event) override;
  void Process(const std::shared_ptr<const JEvent>& event) override;
  void EndRun() override;
  void Finish() override;
  
	bool USE_CDC;  
};

#endif // _DCDCHit_factory_

