// DBCALLEDTag.h
//
// Identify BCAL LED pulses in events whose L1 front-panel bits do not say so, e.g. LED pulses that
// coincide with a physics trigger ("leaked" LED events), and tell which end was pulsed.
//
// An LED pulse injects light at one end of every module. Its signature, measured in 2025 and 2026
// data (BCAL/bcal_high_energy_showers_plan.md and the bcal_led_study plugin), is:
//   * a BCAL energy far above anything a <= 12 GeV beam can deposit: raw DBCALHit energy summed over
//     both ends ~1000 GeV for a full pulse and >= 150 GeV for weaker ones, compared with < 21 GeV for
//     physics events (99.99% below 12 GeV at 11.6 GeV beam);
//   * light starting at the pulsed end, so the cells with a hit on both ends all have
//     t_US - t_DS = +L/c_eff (~ +22.7 ns) for a downstream pulse and -22.7 ns for an upstream pulse.
// The energy split between the two ends is NOT a reliable indicator of the end (the near end
// saturates), so the end comes from the time difference.
//
// Two versions:
//   FromHits    : raw data (DBCALHits), used by DTrigger_factory
//   FromShowers : BCAL showers only (REST), used by DEventSourceREST. The showers of an LED pulse are
//                 placed at the clamped z of the pulsed end (17 cm or 407 cm)
// Both return 0 (no LED), 0x100 (upstream BCAL LED) or 0x200 (downstream BCAL LED), the L1
// front-panel bits of the real BCAL LED triggers.

#ifndef _DBCALLEDTag_
#define _DBCALLEDTag_

#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "BCAL/DBCALHit.h"

namespace DBCALLEDTag {

constexpr uint32_t kUpstreamLEDBit = 0x100;
constexpr uint32_t kDownstreamLEDBit = 0x200;

struct HitParameters {
	double EMIN = 30.;      // minimum raw DBCALHit energy, summed over both ends (GeV)
	double DT_END = 15.;    // |t_US - t_DS| (ns) above which a cell counts as lit from one end
	unsigned NEND = 20;     // minimum number of such cells on the pulsed side
	double END_RATIO = 4.;  // cells on the pulsed side must outnumber the other side by this factor
};

struct ShowerParameters {
	double EMIN = 30.;      // minimum summed BCAL shower energy (GeV)
	double Z_LO = 30.;      // a shower with z < Z_LO is at the upstream end (cm, global z)
	double Z_HI = 395.;     // a shower with z > Z_HI is at the downstream end
	unsigned NEND = 3;      // minimum number of showers at the pulsed end
	double END_RATIO = 4.;  // showers at the pulsed end must outnumber those at the other end by this factor
};

// Decide the end from counts on the upstream and downstream side.
inline uint32_t DecideEnd(unsigned n_us, unsigned n_ds, unsigned nmin, double ratio)
{
	if (n_ds >= nmin && n_ds >= ratio * n_us) return kDownstreamLEDBit;
	if (n_us >= nmin && n_us >= ratio * n_ds) return kUpstreamLEDBit;
	return 0;
}

inline uint32_t FromHits(const std::vector<const DBCALHit*>& hits, const HitParameters& p = HitParameters())
{
	double esum = 0.;
	for (auto h : hits) esum += h->E;
	if (esum < p.EMIN) return 0;  // fast exit for (almost) every physics event

	// highest-energy hit on each end of each cell
	std::unordered_map<int, std::pair<const DBCALHit*, const DBCALHit*>> cells;
	for (auto h : hits) {
		// cell key as in DBCALGeometry::cellId (DBCALHit::cellId is not filled by DBCALHit_factory)
		auto& c = cells[(h->module << 8) | (h->layer << 4) | h->sector];
		const DBCALHit*& slot = (h->end == DBCALGeometry::kUpstream) ? c.first : c.second;
		if (slot == nullptr || h->E > slot->E) slot = h;
	}
	unsigned n_from_ds = 0, n_from_us = 0;  // light arrived first at the downstream / upstream end
	for (auto& kv : cells) {
		if (kv.second.first == nullptr || kv.second.second == nullptr) continue;
		double dt = kv.second.first->t - kv.second.second->t;  // t_US - t_DS
		if (dt > p.DT_END) n_from_ds++;
		else if (dt < -p.DT_END) n_from_us++;
	}
	return DecideEnd(n_from_us, n_from_ds, p.NEND, p.END_RATIO);
}

// showers given as (z, E) pairs, z in global coordinates (cm), E in GeV
inline uint32_t FromShowers(const std::vector<std::pair<double, double>>& showers,
                            const ShowerParameters& p = ShowerParameters())
{
	double esum = 0.;
	unsigned n_lo = 0, n_hi = 0;
	for (auto& s : showers) {
		esum += s.second;
		if (s.first < p.Z_LO) n_lo++;
		else if (s.first > p.Z_HI) n_hi++;
	}
	if (esum < p.EMIN) return 0;
	return DecideEnd(n_lo, n_hi, p.NEND, p.END_RATIO);
}

}  // namespace DBCALLEDTag

#endif  // _DBCALLEDTag_
