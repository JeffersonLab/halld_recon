// Unit tests for the particle helpers of libraries/include/particleType.h.
//
// The tests check what callers rely on: masses in GeV that agree with the
// Review of Particle Physics, charges in units of e, and the name and PDG
// code conversions being inverse to each other. They do not copy the
// constants of the header, so a header that updates a mass to a newer PDG
// value still passes.

#include <string>

#include <particleType.h>

#include <JANA/external/catch2/catch.hpp>

namespace {
	// Relative agreement with the PDG value: tight enough to catch a wrong
	// particle or MeV in place of GeV, loose enough for PDG updates.
	constexpr double kMassRelTol = 1e-5;
}

TEST_CASE("ParticleMass gives the PDG mass in GeV", "[particleType]") {
	// PDG Review of Particle Physics 2024, in GeV
	CHECK(ParticleMass(Electron) == Approx(0.51099895e-3).epsilon(kMassRelTol));
	CHECK(ParticleMass(MuonMinus) == Approx(0.1056583755).epsilon(kMassRelTol));
	CHECK(ParticleMass(PiPlus)   == Approx(0.13957039).epsilon(kMassRelTol));
	CHECK(ParticleMass(Pi0)      == Approx(0.1349768).epsilon(kMassRelTol));
	CHECK(ParticleMass(KPlus)    == Approx(0.493677).epsilon(kMassRelTol));
	CHECK(ParticleMass(Eta)      == Approx(0.547862).epsilon(kMassRelTol));
	CHECK(ParticleMass(Proton)   == Approx(0.93827208816).epsilon(kMassRelTol));
	CHECK(ParticleMass(Neutron)  == Approx(0.93956542052).epsilon(kMassRelTol));
	CHECK(ParticleMass(Lambda)   == Approx(1.115683).epsilon(kMassRelTol));
}

TEST_CASE("ParticleMass of the photon is zero", "[particleType]") {
	CHECK(ParticleMass(Gamma) == 0.0);
}

TEST_CASE("A particle and its antiparticle have the same mass and opposite charge", "[particleType]") {
	auto pair = GENERATE(
		std::make_pair(Electron, Positron),
		std::make_pair(MuonMinus, MuonPlus),
		std::make_pair(PiMinus, PiPlus),
		std::make_pair(KMinus, KPlus),
		std::make_pair(AntiProton, Proton));
	INFO(ParticleType(pair.first) << " / " << ParticleType(pair.second));

	CHECK(ParticleMass(pair.first) == ParticleMass(pair.second));
	CHECK(ParticleCharge(pair.first) == -ParticleCharge(pair.second));
}

TEST_CASE("ParticleCharge gives the charge in units of e", "[particleType]") {
	CHECK(ParticleCharge(Gamma)    ==  0);
	CHECK(ParticleCharge(Pi0)      ==  0);
	CHECK(ParticleCharge(Neutron)  ==  0);
	CHECK(ParticleCharge(Electron) == -1);
	CHECK(ParticleCharge(PiPlus)   == +1);
	CHECK(ParticleCharge(Proton)   == +1);
}

TEST_CASE("PDGtype gives the PDG Monte Carlo particle number", "[particleType]") {
	CHECK(PDGtype(Gamma)    == 22);
	CHECK(PDGtype(Electron) == 11);
	CHECK(PDGtype(PiPlus)   == 211);
	CHECK(PDGtype(PiMinus)  == -211);
	CHECK(PDGtype(KPlus)    == 321);
	CHECK(PDGtype(Proton)   == 2212);
	CHECK(PDGtype(Neutron)  == 2112);
}

TEST_CASE("PDGtoPType inverts PDGtype", "[particleType]") {
	Particle_t p = GENERATE(Gamma, Positron, Electron, MuonPlus, MuonMinus,
	                        Pi0, PiPlus, PiMinus, KShort, KLong, KPlus, KMinus,
	                        Neutron, Proton, AntiProton, Eta, Lambda);
	INFO("particle " << ParticleType(p));

	CHECK(PDGtoPType(PDGtype(p)) == p);
}

TEST_CASE("ParticleEnum inverts ParticleType", "[particleType]") {
	Particle_t p = GENERATE(Gamma, Positron, Electron, MuonPlus, MuonMinus,
	                        Pi0, PiPlus, PiMinus, KShort, KLong, KPlus, KMinus,
	                        Neutron, Proton, AntiProton, Eta, Lambda);
	INFO("particle " << ParticleType(p));

	CHECK(ParticleEnum(ParticleType(p)) == p);
}

TEST_CASE("An unknown name gives UnknownParticle", "[particleType]") {
	CHECK(ParticleEnum("NoSuchParticle") == UnknownParticle);
}
