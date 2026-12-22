// Unit tests for the particle helpers of libraries/include/particleType.h.
//
// The tests check relations that hold whatever the PDG values are: a particle
// and its antiparticle share a mass and have opposite charges, charges are in
// units of e, and the name and PDG code conversions are inverse to each other.
// They do not test mass values, which change with each PDG review.

#include <string>

#include <particleType.h>

#include <JANA/external/catch2/catch.hpp>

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
