// Unit tests for the 2x2 and 3x3 matrices of the Kalman track fit
// (libraries/include/DMatrix2x2.h, DMatrix3x3.h through DMatrixSIMD.h).
//
// Each test states a mathematical property (A*A^-1 = 1, det(AB) = det(A)det(B),
// chi2 = R^T C^-1 R), not the formula inside the class, so any implementation
// must pass them.

#include <DMatrixSIMD.h>

#include <JANA/external/catch2/catch.hpp>

namespace {

	// Build from rows through element access, which both the scalar and the
	// SSE2 class offer (only the scalar class has a 9-value constructor).
	DMatrix3x3 M3(double a, double b, double c,
	              double d, double e, double f,
	              double g, double h, double i) {
		const double v[9] = {a, b, c, d, e, f, g, h, i};
		DMatrix3x3 m;
		for (int r = 0; r < 3; r++)
			for (int k = 0; k < 3; k++) m(r, k) = v[3 * r + k];
		return m;
	}

	void RequireIdentity(const DMatrix2x2 &m, double margin) {
		for (int i = 0; i < 2; i++)
			for (int j = 0; j < 2; j++) {
				INFO("element (" << i << "," << j << ")");
				CHECK(m(i, j) == Approx(i == j ? 1.0 : 0.0).margin(margin));
			}
	}

	void RequireIdentity(const DMatrix3x3 &m, double margin) {
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 3; j++) {
				INFO("element (" << i << "," << j << ")");
				CHECK(m(i, j) == Approx(i == j ? 1.0 : 0.0).margin(margin));
			}
	}

	// Independent reference product on plain values
	DMatrix3x3 ReferenceProduct(const DMatrix3x3 &a, const DMatrix3x3 &b) {
		DMatrix3x3 r;
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 3; j++) {
				double s = 0.0;
				for (int k = 0; k < 3; k++) s += a(i, k) * b(k, j);
				r(i, j) = s;
			}
		return r;
	}

	DMatrix2x2 ReferenceProduct(const DMatrix2x2 &a, const DMatrix2x2 &b) {
		DMatrix2x2 r;
		for (int i = 0; i < 2; i++)
			for (int j = 0; j < 2; j++)
				r(i, j) = a(i, 0) * b(0, j) + a(i, 1) * b(1, j);
		return r;
	}

	// A symmetric positive-definite 3x3 covariance
	DMatrix3x3 Covariance3() {
		return M3(2.0, 0.3, -0.1,
		                  0.3, 1.5,  0.2,
		                 -0.1, 0.2,  0.9);
	}
}

TEST_CASE("DMatrix2x2 Invert gives the inverse", "[DMatrix2x2]") {
	DMatrix2x2 a(3.0, 1.0, -2.0, 4.0);   // not symmetric
	DMatrix2x2 inv = a.Invert();
	RequireIdentity(ReferenceProduct(a, inv), 1e-14);
	RequireIdentity(ReferenceProduct(inv, a), 1e-14);
}

TEST_CASE("DMatrix2x2 Determinant is multiplicative", "[DMatrix2x2]") {
	DMatrix2x2 a(3.0, 1.0, -2.0, 4.0);
	DMatrix2x2 b(0.5, -1.0, 2.0, 1.5);
	DMatrix2x2 ab = ReferenceProduct(a, b);
	CHECK(ab.Determinant() == Approx(a.Determinant() * b.Determinant()));
	CHECK(DMatrix2x2(1.0, 0.0, 0.0, 1.0).Determinant() == 1.0);
	DMatrix2x2 inv = a.Invert();
	CHECK(inv.Determinant() == Approx(1.0 / a.Determinant()));
}

TEST_CASE("DMatrix2x2 Chi2 is R^T C^-1 R for a covariance C", "[DMatrix2x2]") {
	DMatrix2x1 r(0.3, -0.7);

	SECTION("uncorrelated: the sum of squared pulls") {
		DMatrix2x2 c(0.04, 0.0, 0.0, 0.25);
		CHECK(c.Chi2(r) == Approx(0.3 * 0.3 / 0.04 + 0.7 * 0.7 / 0.25));
	}
	SECTION("correlated: agrees with the explicit inverse") {
		DMatrix2x2 c(0.04, 0.03, 0.03, 0.25);
		DMatrix2x2 inv = c.Invert();
		double expected = r(0) * (inv(0, 0) * r(0) + inv(0, 1) * r(1))
		                + r(1) * (inv(1, 0) * r(0) + inv(1, 1) * r(1));
		CHECK(c.Chi2(r) == Approx(expected));
	}
	SECTION("scaling the covariance by k scales chi2 by 1/k") {
		DMatrix2x2 c(0.04, 0.03, 0.03, 0.25);
		DMatrix2x2 c4(0.16, 0.12, 0.12, 1.0);
		CHECK(c4.Chi2(r) == Approx(c.Chi2(r) / 4.0));
	}
	SECTION("a zero residual has zero chi2") {
		DMatrix2x2 c(0.04, 0.03, 0.03, 0.25);
		CHECK(c.Chi2(DMatrix2x1(0.0, 0.0)) == 0.0);
	}
}

TEST_CASE("DMatrix3x3 Invert gives the inverse of a general matrix", "[DMatrix3x3]") {
	DMatrix3x3 a = M3(2.0, -1.0, 0.5,
	             0.3,  4.0, 1.0,
	            -1.2,  0.7, 3.0);
	DMatrix3x3 inv = a.Invert();
	RequireIdentity(ReferenceProduct(a, inv), 1e-14);
	RequireIdentity(ReferenceProduct(inv, a), 1e-14);
}

TEST_CASE("DMatrix3x3 InvertSym gives the inverse of a symmetric matrix", "[DMatrix3x3]") {
	DMatrix3x3 c = Covariance3();
	DMatrix3x3 inv = c.InvertSym();
	RequireIdentity(ReferenceProduct(c, inv), 1e-14);
	RequireIdentity(ReferenceProduct(inv, c), 1e-14);
	// The inverse of a symmetric matrix is symmetric
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			CHECK(inv(i, j) == Approx(inv(j, i)).margin(1e-15));
}

TEST_CASE("DMatrix3x3 InvertSym and Invert agree on a symmetric matrix", "[DMatrix3x3]") {
	DMatrix3x3 c = Covariance3();
	DMatrix3x3 a = c.InvertSym();
	DMatrix3x3 b = c.Invert();
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			CHECK(a(i, j) == Approx(b(i, j)));
}

// The SSE2 DMatrix3x3 (built only with USE_SSE2, which no build defines) has
// no Determinant().
#ifndef USE_SSE2
TEST_CASE("DMatrix3x3 Determinant", "[DMatrix3x3]") {
	SECTION("of a triangular matrix is the product of its diagonal") {
		DMatrix3x3 t = M3(2.0, 5.0, -7.0,
		             0.0, 3.0,  1.0,
		             0.0, 0.0, -0.5);
		CHECK(t.Determinant() == Approx(-3.0));
	}
	SECTION("is multiplicative") {
		DMatrix3x3 a = Covariance3();
		DMatrix3x3 b = M3(2.0, -1.0, 0.5, 0.3, 4.0, 1.0, -1.2, 0.7, 3.0);
		CHECK(ReferenceProduct(a, b).Determinant() == Approx(a.Determinant() * b.Determinant()));
	}
	SECTION("swapping two rows flips the sign") {
		DMatrix3x3 a = M3(2.0, -1.0, 0.5, 0.3, 4.0, 1.0, -1.2, 0.7, 3.0);
		DMatrix3x3 s = M3(0.3, 4.0, 1.0, 2.0, -1.0, 0.5, -1.2, 0.7, 3.0);
		CHECK(s.Determinant() == Approx(-a.Determinant()));
	}
}
#endif // USE_SSE2
