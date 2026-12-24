//
//    File: DTAGHHit_factory_TDCOnly.cc
// Created: Thu Dec 24 2026
//
// TAGH hits that have a TDC time but no fADC pulse.
//
// The small pulses of the low-energy TAGH counters are often below the fADC250 readout threshold,
// and the default factory drops hits without fADC. Coincidences with pair spectrometer pairs show
// that most of these hits at low photon energy are electrons that tag a real photon
// (2026-03 data: 28-45% more tags for counters 225-268, only 2-7% for counters 1-125).
//
// The hits are kept apart from the default ones, which do not change. There is no pulse height, so
// there is no time-walk correction; a constant shift puts the hits at the time of the normal hits.

#include <algorithm>
#include <cmath>
#include <vector>
using namespace std;

#include <JANA/JEvent.h>

#include "DTAGHHit_factory_TDCOnly.h"

//------------------
// Init
//------------------
void DTAGHHit_factory_TDCOnly::Init()
{
    auto app = GetApplication();

    MIN_ID = 201;
    app->SetDefaultParameter("TAGHHit:TDC_ONLY_MIN_ID", MIN_ID,
    "Lowest counter id for which hits without fADC are used (tag TDCONLY)");
    TIME_SHIFT = -0.65; // ns
    app->SetDefaultParameter("TAGHHit:TDC_ONLY_TIME_SHIFT", TIME_SHIFT,
    "Time in ns added to hits without fADC, in place of the time-walk correction");
    DELTA_T_NEIGHBOR_MAX = 3.0; // ns
    app->SetDefaultParameter("TAGHHit:TDC_ONLY_DELTA_T_NEIGHBOR_MAX", DELTA_T_NEIGHBOR_MAX,
    "A hit without fADC is dropped if the same or an adjacent counter has another hit within this time in ns");
}

//------------------
// Process
//------------------
void DTAGHHit_factory_TDCOnly::Process(const std::shared_ptr<const JEvent>& event)
{
    mData.clear();

    vector<const DTAGHHit*> hits;
    event->Get(hits, "Calib");

    // Hits that make a normal beam photon; an electron that crosses two counters must not be counted twice
    vector<const DTAGHHit*> full_hits, tdc_hits;
    for (auto hit : hits) {
        if (!hit->has_TDC) continue;
        if (hit->has_fADC) full_hits.push_back(hit);
        else if (hit->counter_id >= MIN_ID) tdc_hits.push_back(hit);
    }
    sort(tdc_hits.begin(), tdc_hits.end(), [](const DTAGHHit* a, const DTAGHHit* b) {
        return (a->counter_id == b->counter_id) ? a->t < b->t : a->counter_id < b->counter_id; });

    auto is_neighbor = [&](int id, double t, const DTAGHHit* other) {
        return abs(other->counter_id - id) <= 1 && fabs(other->t - t) < DELTA_T_NEIGHBOR_MAX; };

    for (auto hit : tdc_hits) {
        double t = hit->t + TIME_SHIFT;
        bool is_duplicate = false;
        for (auto other : full_hits) if (is_neighbor(hit->counter_id, t, other)) { is_duplicate = true; break; }
        if (!is_duplicate)
            for (auto other : mData) if (is_neighbor(hit->counter_id, t, other)) { is_duplicate = true; break; }
        if (is_duplicate) continue;

        DTAGHHit* new_hit = new DTAGHHit(*hit);
        new_hit->t = t;
        new_hit->AddAssociatedObject(hit);
        mData.push_back(new_hit);
    }
}
