// Unit tests for SplitString (libraries/include/SplitString.h): split a string
// on a delimiter, convert each non-empty field to T and append it to a vector.

#include <string>
#include <vector>

#include <SplitString.h>

#include <JANA/external/catch2/catch.hpp>

TEST_CASE("SplitString splits on the default space delimiter", "[SplitString]") {
	std::vector<std::string> words;
	SplitString<std::string>("danarest FCAL_invmass occupancy_online", words);
	REQUIRE(words == std::vector<std::string>{"danarest", "FCAL_invmass", "occupancy_online"});
}

TEST_CASE("SplitString converts each field to the element type", "[SplitString]") {
	std::vector<int> runs;
	SplitString<int>("30274,30275,30276", runs, ",");
	REQUIRE(runs == std::vector<int>{30274, 30275, 30276});

	std::vector<double> values;
	SplitString<double>("0.5:1.25:-3", values, ":");
	REQUIRE(values.size() == 3);
	CHECK(values[0] == Approx(0.5));
	CHECK(values[1] == Approx(1.25));
	CHECK(values[2] == Approx(-3.0));
}

TEST_CASE("SplitString skips empty fields", "[SplitString]") {
	std::vector<std::string> fields;
	SplitString<std::string>(",a,,b,", fields, ",");
	REQUIRE(fields == std::vector<std::string>{"a", "b"});
}

TEST_CASE("SplitString appends to the vector it is given", "[SplitString]") {
	std::vector<int> v{1};
	SplitString<int>("2 3", v);
	REQUIRE(v == std::vector<int>{1, 2, 3});

	SplitString<int>("", v);
	REQUIRE(v.size() == 3);
}
