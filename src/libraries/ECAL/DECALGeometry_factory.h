// $Id$
/*
 *  File: DECALGeometry_factory.h
 *
 *  Created on 03/26/2025 by S.T.
 */

#ifndef _DECALGeometry_factory_
#define _DECALGeometry_factory_

#include <map>

#include <JANA/JFactoryT.h>
#include "DECALGeometry.h"
#include <HDGEOMETRY/DGeometry.h>
#include <DANA/DGeometryManager.h>
#include <JANA/Calibrations/JCalibrationManager.h>

class DECALGeometry_factory:public JFactoryT<DECALGeometry>{
public:
  DECALGeometry_factory() = default;
  ~DECALGeometry_factory() override = default;
private:
  //------------------
  // BeginRun
  //------------------
  void BeginRun(const std::shared_ptr<const JEvent>& event){
    // Not PERSISTENT: a persistent factory is never processed again, so JANA never
    // calls BeginRun for a later run and the first run's geometry stays in use.
    // The object is inserted in every event and owned here.
    SetFactoryFlag(NOT_OBJECT_OWNER);
    auto runnumber = event->GetRunNumber();
    auto it = m_geometries.find(runnumber);
    if (it != m_geometries.end()) {
      m_current = it->second;  // nullptr for a run without the insert
      return;
    }
    auto app = event->GetJApplication();
    auto geo_manager = app->GetService<DGeometryManager>();
    auto dgeom = geo_manager->GetDGeometry(runnumber);
    m_current = nullptr;
    if (dgeom->HaveInsert()){
      auto jcalib =  app->GetService<JCalibrationManager>()->GetJCalibration(runnumber);
      m_current = new DECALGeometry(dgeom,jcalib);
    }
    m_geometries[runnumber] = m_current;
  }
  //------------------
  // Process
  //------------------
  void Process(const std::shared_ptr<const JEvent>& event){
    if (m_current) Insert(m_current);
  }
  //------------------
  // Finish
  //------------------
  void Finish(){
    for (auto& p : m_geometries) {
      delete p.second;
    }
    m_geometries.clear();
    m_current = nullptr;
  }

  // One geometry per run, kept until Finish: users that cached the pointer of an earlier run keep a valid object
  std::map<int, DECALGeometry*> m_geometries;
  DECALGeometry *m_current = nullptr;
};

#endif // _DECALGeometry_factory_
