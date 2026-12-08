// $Id$
//
//    File: DFCALGeometry_factory.cc
// Created: Wed Aug 24 10:09:27 EST 2005
// Creator: shepherd (on Darwin 129-79-159-16.dhcp-bl.indiana.edu 8.2.0 powerpc)
//

#include <cassert>

#include "DFCALGeometry_factory.h"

#include <JANA/JEvent.h>

#include "DFCALGeometry.h"
#include <HDGEOMETRY/DGeometry.h>
#include <DANA/DGeometryManager.h>

//------------------
// BeginRun
//------------------
void DFCALGeometry_factory::BeginRun(const std::shared_ptr<const JEvent>& event)
{
	// Not PERSISTENT: a persistent factory is never processed again, so JANA never
	// calls BeginRun for a later run and the first run's geometry stays in use.
	// The object is inserted in every event and owned here.
	SetFactoryFlag(NOT_OBJECT_OWNER);
	auto runnumber = event->GetRunNumber();
	auto it = m_geometries.find(runnumber);
	if (it != m_geometries.end()) {
		m_current = it->second;
		return;
	}
	auto app = event->GetJApplication();
	auto geo_manager = app->GetService<DGeometryManager>();
	auto dgeom = geo_manager->GetDGeometry(runnumber);
	m_current = new DFCALGeometry(dgeom);
	m_geometries[runnumber] = m_current;
}

//------------------
// Process
//------------------
void DFCALGeometry_factory::Process(const std::shared_ptr<const JEvent>& event)
{
	if (m_current) Insert(m_current);
}

//------------------
// Finish
//------------------
void DFCALGeometry_factory::Finish()
{
	for (auto& p : m_geometries) {
		delete p.second;
	}
	m_geometries.clear();
	m_current = nullptr;
}

