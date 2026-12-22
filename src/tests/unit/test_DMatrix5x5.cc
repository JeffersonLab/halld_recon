// Unit tests for the 5x5 matrix of the Kalman track fit
// (libraries/include/DMatrix5x5.h through DMatrixSIMD.h).
//
// The tests state the mathematical contract of each operation (C.SandwichMultiply(J)
// is J*C*J^T, C.InvertSym() is C^-1 for a symmetric C), not how it is computed,
// so any implementation - scalar, SSE2 or a future faster one - must pass them.

#include <DMatrixSIMD.h>

#include <JANA/external/catch2/catch.hpp>

namespace {

	// A symmetric positive-definite matrix with the shape of a track
	// covariance: diagonal dominant, small correlations.
	DMatrix5x5 MakeCovariance() {
		const double c[5][5] = {
			{ 4.0,  0.3, -0.2,  0.1,  0.05},
			{ 0.3,  3.0,  0.4, -0.1,  0.02},
			{-0.2,  0.4,  2.5,  0.2, -0.03},
			{ 0.1, -0.1,  0.2,  1.5,  0.01},
			{ 0.05, 0.02,-0.03, 0.01, 0.8 }
		};
		DMatrix5x5 m;
		for (int i = 0; i < 5; i++)
			for (int j = 0; j < 5; j++)
				m(i, j) = c[i][j];
		return m;
	}

	// A general (not symmetric) matrix with the shape of a track propagation
	// Jacobian: identity plus off-diagonal terms.
	DMatrix5x5 MakeJacobian() {
		DMatrix5x5 m;
		for (int i = 0; i < 5; i++) {
			for (int j = 0; j < 5; j++) {
				m(i, j) = (i == j ? 1.0 : 0.0) + 0.01 * (i + 1) * (j - 2);
			}
		}
		m(0, 2) = 0.7;
		m(1, 3) = -0.4;
		return m;
	}

	void RequireClose(const DMatrix5x5 &a, const DMatrix5x5 &b, double margin) {
		for (int i = 0; i < 5; i++) {
			for (int j = 0; j < 5; j++) {
				INFO("element (" << i << "," << j << ")");
				CHECK(a(i, j) == Approx(b(i, j)).margin(margin));
			}
		}
	}

	DMatrix5x5 Identity() {
		DMatrix5x5 m;
		for (int i = 0; i < 5; i++) m(i, i) = 1.0;
		return m;
	}

	// Independent reference: the textbook product, on plain arrays, sharing no
	// code with the class under test.
	DMatrix5x5 ReferenceProduct(const DMatrix5x5 &a, const DMatrix5x5 &b) {
		double x[5][5], y[5][5], z[5][5];
		for (int i = 0; i < 5; i++)
			for (int j = 0; j < 5; j++) { x[i][j] = a(i, j); y[i][j] = b(i, j); }
		for (int i = 0; i < 5; i++) {
			for (int j = 0; j < 5; j++) {
				z[i][j] = 0.0;
				for (int k = 0; k < 5; k++) z[i][j] += x[i][k] * y[k][j];
			}
		}
		DMatrix5x5 r;
		for (int i = 0; i < 5; i++)
			for (int j = 0; j < 5; j++) r(i, j) = z[i][j];
		return r;
	}

	DMatrix5x5 ReferenceTranspose(const DMatrix5x5 &a) {
		DMatrix5x5 r;
		for (int i = 0; i < 5; i++)
			for (int j = 0; j < 5; j++) r(i, j) = a(j, i);
		return r;
	}
}

TEST_CASE("DMatrix5x5 default constructor gives zeros", "[DMatrix5x5]") {
	DMatrix5x5 m;
	for (int i = 0; i < 5; i++)
		for (int j = 0; j < 5; j++)
			CHECK(m(i, j) == 0.0);
}

TEST_CASE("DMatrix5x5 transpose swaps rows and columns", "[DMatrix5x5]") {
	DMatrix5x5 j = MakeJacobian();
	DMatrix5x5 jt = j.Transpose();
	for (int r = 0; r < 5; r++)
		for (int c = 0; c < 5; c++)
			CHECK(jt(r, c) == j(c, r));
}

TEST_CASE("DMatrix5x5 product with the identity is the matrix", "[DMatrix5x5]") {
	DMatrix5x5 j = MakeJacobian();
	DMatrix5x5 one = Identity();
	RequireClose(j * one, j, 0.0);
	RequireClose(one * j, j, 0.0);
}

TEST_CASE("DMatrix5x5 product is the matrix product", "[DMatrix5x5]") {
	DMatrix5x5 c = MakeCovariance();
	DMatrix5x5 j = MakeJacobian();
	// Both orders: the product of two different matrices does not commute
	RequireClose(j * c, ReferenceProduct(j, c), 1e-14);
	RequireClose(c * j, ReferenceProduct(c, j), 1e-14);
}

TEST_CASE("DMatrix5x5 SandwichMultiply equals J*C*J^T", "[DMatrix5x5]") {
	DMatrix5x5 c = MakeCovariance();
	DMatrix5x5 j = MakeJacobian();
	DMatrix5x5 expected = ReferenceProduct(ReferenceProduct(j, c), ReferenceTranspose(j));
	DMatrix5x5 sandwich = c.SandwichMultiply(j);
	RequireClose(sandwich, expected, 1e-12);

	// The result of a sandwich of a symmetric matrix is symmetric
	for (int r = 0; r < 5; r++)
		for (int k = 0; k < 5; k++)
			CHECK(sandwich(r, k) == Approx(sandwich(k, r)).margin(1e-12));
}

TEST_CASE("DMatrix5x5 InvertSym gives the inverse", "[DMatrix5x5]") {
	DMatrix5x5 c = MakeCovariance();
	DMatrix5x5 inv = c.InvertSym();
	RequireClose(ReferenceProduct(c, inv), Identity(), 1e-12);
	RequireClose(ReferenceProduct(inv, c), Identity(), 1e-12);
}
