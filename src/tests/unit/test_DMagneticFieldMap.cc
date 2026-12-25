// Unit tests for the analytic magnetic field maps
// (libraries/HDGEOMETRY/DMagneticFieldMapNoField, DMagneticFieldMapConst),
// used through the DMagneticFieldMap interface the track fitter calls.
//
// Contracts tested: the no-field map is zero everywhere; a constant solenoid
// map (Br = Bphi = 0) is the same field (0, 0, Bz) at every position with zero
// gradient; a radial term Br points away from the beam line; and every
// overload of the interface reports the same field.

#include <cmath>

#include <DMagneticFieldMapConst.h>
#include <DMagneticFieldMapNoField.h>

#include <JANA/external/catch2/catch.hpp>

namespace {

	struct Sample {
		double x, y, z;
	};

	// Points inside and outside the solenoid, on and off the beam line
	const Sample kPoints[] = {
		{0.0, 0.0, 0.0}, {0.0, 0.0, 65.0}, {10.0, -5.0, 100.0},
		{-30.0, 40.0, 350.0}, {55.0, 0.0, -20.0}, {1e-3, 2e-3, 600.0}
	};

	// The field at a point through every overload of the interface
	struct FieldViews {
		double fromDoubles[3];
		double fromVector[3];
		double bicubic[3];
		double withGradient[3];
		double gradient[9];
		DMagneticFieldMap::DBfieldCartesian_t data;
		double bz;
	};

	FieldViews Query(const DMagneticFieldMap &map, const Sample &p) {
		FieldViews v;
		map.GetField(p.x, p.y, p.z, v.fromDoubles[0], v.fromDoubles[1], v.fromDoubles[2]);

		DVector3 b;
		map.GetField(DVector3(p.x, p.y, p.z), b);
		v.fromVector[0] = b.x(); v.fromVector[1] = b.y(); v.fromVector[2] = b.z();

		map.GetFieldBicubic(p.x, p.y, p.z, v.bicubic[0], v.bicubic[1], v.bicubic[2]);

		double *g = v.gradient;
		map.GetFieldAndGradient(p.x, p.y, p.z,
			v.withGradient[0], v.withGradient[1], v.withGradient[2],
			g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], g[8]);

		map.GetFieldAndGradient(p.x, p.y, p.z, v.data);
		v.bz = map.GetBz(p.x, p.y, p.z);
		return v;
	}

	void RequireField(const FieldViews &v, double bx, double by, double bz) {
		const double *views[] = {v.fromDoubles, v.fromVector, v.bicubic, v.withGradient};
		const char *names[] = {"GetField(doubles)", "GetField(DVector3)", "GetFieldBicubic", "GetFieldAndGradient"};
		for (int k = 0; k < 4; k++) {
			INFO(names[k]);
			CHECK(views[k][0] == Approx(bx).margin(1e-12));
			CHECK(views[k][1] == Approx(by).margin(1e-12));
			CHECK(views[k][2] == Approx(bz).margin(1e-12));
		}
		INFO("GetFieldAndGradient(DBfieldCartesian_t)");
		CHECK(v.data.Bx == Approx(bx).margin(1e-12));
		CHECK(v.data.By == Approx(by).margin(1e-12));
		CHECK(v.data.Bz == Approx(bz).margin(1e-12));
		CHECK(v.data.Bmag == Approx(std::sqrt(bx * bx + by * by + bz * bz)).margin(1e-12));
		CHECK(v.bz == Approx(bz).margin(1e-12));
	}

	void RequireZeroGradient(const FieldViews &v) {
		for (int k = 0; k < 9; k++) {
			INFO("gradient component " << k);
			CHECK(v.gradient[k] == 0.0);
		}
		const double fromData[9] = {
			v.data.dBxdx, v.data.dBxdy, v.data.dBxdz,
			v.data.dBydx, v.data.dBydy, v.data.dBydz,
			v.data.dBzdx, v.data.dBzdy, v.data.dBzdz};
		for (int k = 0; k < 9; k++) {
			INFO("DBfieldCartesian_t gradient component " << k);
			CHECK(fromData[k] == 0.0);
		}
	}
}

TEST_CASE("The no-field map is zero with zero gradient everywhere", "[DMagneticFieldMap]") {
	DMagneticFieldMapNoField noField(static_cast<JCalibration *>(nullptr));
	const DMagneticFieldMap &map = noField;
	for (const Sample &p : kPoints) {
		INFO("at (" << p.x << ", " << p.y << ", " << p.z << ")");
		FieldViews v = Query(map, p);
		RequireField(v, 0.0, 0.0, 0.0);
		RequireZeroGradient(v);
	}
}

TEST_CASE("A constant solenoid map is the same field everywhere with zero gradient", "[DMagneticFieldMap]") {
	const double bz = GENERATE(1.9, -2.0, 0.0);
	DMagneticFieldMapConst solenoid(0.0, 0.0, bz);
	const DMagneticFieldMap &map = solenoid;
	for (const Sample &p : kPoints) {
		INFO("Bz = " << bz << " at (" << p.x << ", " << p.y << ", " << p.z << ")");
		FieldViews v = Query(map, p);
		RequireField(v, 0.0, 0.0, bz);
		RequireZeroGradient(v);
	}
}

TEST_CASE("A radial term Br points away from the beam line with magnitude Br", "[DMagneticFieldMap]") {
	const double br = 0.3, bz = 1.5;
	DMagneticFieldMapConst map(br, 0.0, bz);
	for (const Sample &p : kPoints) {
		const double r = std::sqrt(p.x * p.x + p.y * p.y);
		if (r == 0.0) continue;   // the radial direction is undefined on the beam line
		INFO("at (" << p.x << ", " << p.y << ", " << p.z << ")");
		FieldViews v = Query(map, p);
		RequireField(v, br * p.x / r, br * p.y / r, bz);
	}
}
