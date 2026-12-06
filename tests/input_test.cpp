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

TEST_CASE("readSampleCount re-prompts on zero, negative, non-numeric and fractional input")
{
	std::istringstream in("0\n-5\nabc\n1.5\n12\n");
	std::ostringstream out;
	auto samples = readSampleCount(in, out);
	REQUIRE(samples.has_value());
	CHECK(*samples == 12);
	CHECK(out.str().find("mutations") == std::string::npos);
	CHECK(out.str().find("must be a whole number between 1 and") != std::string::npos);
}

TEST_CASE("readSampleCount rejects a whole line with trailing garbage instead of using part of it")
{
	// The first answer is rejected as a whole; the "5" on the same line must not become the next answer.
	std::istringstream in("0 5\n12abc\n3000000000 5\n8\n");
	std::ostringstream out;
	auto samples = readSampleCount(in, out);
	REQUIRE(samples.has_value());
	CHECK(*samples == 8);
}

TEST_CASE("readSampleCount accepts surrounding whitespace and a missing final newline")
{
	std::ostringstream out;
	std::istringstream padded("   64  \n");
	CHECK(readSampleCount(padded, out).value_or(0) == 64);
	std::istringstream noNewline("16");
	CHECK(readSampleCount(noNewline, out).value_or(0) == 16);
}

TEST_CASE("readSampleCount enforces the upper bound")
{
	std::ostringstream out;
	std::istringstream atLimit("1000000\n");
	CHECK(readSampleCount(atLimit, out).value_or(0) == 1000000);
	std::istringstream overLimit("1000001\n5\n");
	CHECK(readSampleCount(overLimit, out).value_or(0) == 5);
}

TEST_CASE("readSampleCount gives up on end of input instead of returning garbage")
{
	std::istringstream empty("");
	std::ostringstream out;
	CHECK_FALSE(readSampleCount(empty, out).has_value());

	std::istringstream onlyInvalid("0\nabc\n");
	CHECK_FALSE(readSampleCount(onlyInvalid, out).has_value());
}
