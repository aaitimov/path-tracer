#include <doctest/doctest.h>

#include <sstream>

#include "input.h"

TEST_CASE("readSampleCount returns a valid positive number")
{
	std::istringstream in("64\n");
	std::ostringstream out;
	auto samples = readSampleCount(in, out);
	REQUIRE(samples.has_value());
	CHECK(*samples == 64);
	CHECK(out.str().find("samples per pixel") != std::string::npos);
}

TEST_CASE("readSampleCount re-prompts on zero, negative and non-numeric input")
{
	std::istringstream in("0\n-5\nabc\n12 trailing\n");
	std::ostringstream out;
	auto samples = readSampleCount(in, out);
	REQUIRE(samples.has_value());
	CHECK(*samples == 12);
	CHECK(out.str().find("mutations") == std::string::npos);
	CHECK(out.str().find("must be a positive whole number") != std::string::npos);
}

TEST_CASE("readSampleCount gives up on end of input instead of returning garbage")
{
	std::istringstream empty("");
	std::ostringstream out;
	CHECK_FALSE(readSampleCount(empty, out).has_value());

	std::istringstream onlyInvalid("0\nabc\n");
	CHECK_FALSE(readSampleCount(onlyInvalid, out).has_value());
}

TEST_CASE("readSampleCount rejects values that do not fit")
{
	std::istringstream in("99999999999999999999\n7\n");
	std::ostringstream out;
	auto samples = readSampleCount(in, out);
	REQUIRE(samples.has_value());
	CHECK(*samples == 7);
}
