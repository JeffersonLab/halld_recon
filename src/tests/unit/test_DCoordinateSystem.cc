// Unit tests for DCoordinateSystem (libraries/include/DCoordinateSystem.h),
// the local frame of a detector element such as a CDC or FDC wire: origin
// plus orthonormal axes s, t, u (u along the wire).
//
// Contracts tested: ToLab and FromLab are inverse to each other, the local
// origin is the frame origin, a point at local (0, 0, u) lies on the wire u
// away from the origin, the transforms keep distances, and the double and
// DVector3 overloads agree.

#include <cmath>

#include <DCoordinateSystem.h>

#include <JANA/external/catch2/catch.hpp>

namespace {

	// A wire frame tilted from the z axis by a stereo-like angle, rotated
	// about z by phi, and placed off the beam line.
	DCoordinateSystem MakeWireFrame(double stereo, double phi) {
		DCoordinateSystem f;
		f.origin.SetXYZ(40.0 * std::cos(phi), 40.0 * std::sin(phi), 92.0);
		f.udir.SetXYZ(-std::sin(stereo) * std::sin(phi), std::sin(stereo) * std::cos(phi), std::cos(stereo));
		f.sdir.SetXYZ(std::cos(phi), std::sin(phi), 0.0);   // radial, perpendicular to udir
		f.tdir = f.udir.Cross(f.sdir);                     // completes a right-handed frame
		f.L = 150.0;
		return f;
	}

	void RequireClose(const DVector3 &a, const DVector3 &b, double margin) {
		CHECK(a.x() == Approx(b.x()).margin(margin));
		CHECK(a.y() == Approx(b.y()).margin(margin));
		CHECK(a.z() == Approx(b.z()).margin(margin));
	}

	const DVector3 kPoints[] = {
		DVector3(0.0, 0.0, 0.0), DVector3(1.0, -2.0, 3.0),
		DVector3(-0.4, 0.8, -75.0), DVector3(12.5, 3.25, 60.0)
	};
}

TEST_CASE("The test frame is orthonormal", "[DCoordinateSystem]") {
	// Guards the fixture: the contracts below hold for orthonormal axes.
	DCoordinateSystem f = MakeWireFrame(0.1, 0.7);
	CHECK(f.sdir.Mag() == Approx(1.0));
	CHECK(f.tdir.Mag() == Approx(1.0));
	CHECK(f.udir.Mag() == Approx(1.0));
	CHECK(f.sdir.Dot(f.tdir) == Approx(0.0).margin(1e-15));
	CHECK(f.sdir.Dot(f.udir) == Approx(0.0).margin(1e-15));
	CHECK(f.tdir.Dot(f.udir) == Approx(0.0).margin(1e-15));
}

TEST_CASE("ToLab of the local origin is the frame origin", "[DCoordinateSystem]") {
	DCoordinateSystem f = MakeWireFrame(0.1, 0.7);
	DVector3 p(0.0, 0.0, 0.0);
	f.ToLab(p);
	RequireClose(p, f.origin, 1e-12);
}

TEST_CASE("A local point (0, 0, u) lies on the wire, u from its origin", "[DCoordinateSystem]") {
	const double stereo = GENERATE(0.0, 0.1, -0.1);
	DCoordinateSystem f = MakeWireFrame(stereo, 2.1);
	for (double u : {-75.0, -1.0, 0.5, 75.0}) {
		INFO("stereo " << stereo << ", u " << u);
		DVector3 p(0.0, 0.0, u);
		f.ToLab(p);
		RequireClose(p, f.origin + u * f.udir, 1e-12);
		CHECK((p - f.origin).Mag() == Approx(std::fabs(u)));
	}
}

TEST_CASE("With zero stereo the wire runs along z", "[DCoordinateSystem]") {
	DCoordinateSystem f = MakeWireFrame(0.0, 2.1);
	DVector3 a(0.0, 0.0, -50.0), b(0.0, 0.0, 50.0);
	f.ToLab(a);
	f.ToLab(b);
	CHECK(a.x() == Approx(b.x()).margin(1e-12));
	CHECK(a.y() == Approx(b.y()).margin(1e-12));
	CHECK(b.z() - a.z() == Approx(100.0));
}

TEST_CASE("FromLab inverts ToLab and ToLab inverts FromLab", "[DCoordinateSystem]") {
	DCoordinateSystem f = MakeWireFrame(-0.07, 4.0);
	for (const DVector3 &p0 : kPoints) {
		INFO("point (" << p0.x() << ", " << p0.y() << ", " << p0.z() << ")");
		DVector3 p = p0;
		f.ToLab(p);
		f.FromLab(p);
		RequireClose(p, p0, 1e-12);

		DVector3 q = p0;
		f.FromLab(q);
		f.ToLab(q);
		RequireClose(q, p0, 1e-12);
	}
}

TEST_CASE("ToLab keeps distances", "[DCoordinateSystem]") {
	DCoordinateSystem f = MakeWireFrame(0.1, 1.3);
	DVector3 a = kPoints[1], b = kPoints[3];
	const double before = (a - b).Mag();
	f.ToLab(a);
	f.ToLab(b);
	CHECK((a - b).Mag() == Approx(before));
}

TEST_CASE("The double and DVector3 overloads agree", "[DCoordinateSystem]") {
	DCoordinateSystem f = MakeWireFrame(0.1, 0.7);
	for (const DVector3 &p0 : kPoints) {
		DVector3 v = p0;
		double x = p0.x(), y = p0.y(), z = p0.z();
		f.ToLab(v);
		f.ToLab(x, y, z);
		RequireClose(DVector3(x, y, z), v, 0.0);

		f.FromLab(v);
		f.FromLab(x, y, z);
		RequireClose(DVector3(x, y, z), v, 0.0);
	}
}
