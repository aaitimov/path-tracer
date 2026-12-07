#include <doctest/doctest.h>

#include <sstream>
#include <string>
#include <vector>

#include "cli.h"

namespace
{
struct ParseOutcome
{
	std::optional<int> exitCode;
	RenderOptions options;
	std::string out;
	std::string err;
};

ParseOutcome parse(std::vector<std::string> args)
{
	args.insert(args.begin(), "path-tracer");
	std::vector<const char *> argv;
	for (const std::string &a : args)
	{
		argv.push_back(a.c_str());
	}
	ParseOutcome r;
	std::ostringstream out, err;
	r.exitCode = parseCommandLine(static_cast<int>(argv.size()), argv.data(), r.options, out, err);
	r.out = out.str();
	r.err = err.str();
	return r;
}
} // namespace

TEST_CASE("no arguments give the defaults and do not read stdin")
{
	ParseOutcome r = parse({});
	CHECK_FALSE(r.exitCode.has_value());
	CHECK(r.options.samples == 64);
	CHECK(r.options.width == 512);
	CHECK(r.options.height == 512);
	CHECK(r.options.output.empty());
	CHECK(r.options.scene == "cornell");
	CHECK_FALSE(r.options.seed.has_value());
}

TEST_CASE("all options are parsed")
{
	ParseOutcome r = parse({"--samples", "10", "--width", "320", "--height", "200", "--output", "a.bmp", "--seed", "42"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.samples == 10);
	CHECK(r.options.width == 320);
	CHECK(r.options.height == 200);
	CHECK(r.options.output == "a.bmp");
	REQUIRE(r.options.seed.has_value());
	CHECK(*r.options.seed == 42);
}

TEST_CASE("short options work")
{
	ParseOutcome r = parse({"-s", "7", "-o", "b.bmp"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.samples == 7);
	CHECK(r.options.output == "b.bmp");
}

TEST_CASE("--help prints usage and exits with 0")
{
	ParseOutcome r = parse({"--help"});
	REQUIRE(r.exitCode.has_value());
	CHECK(*r.exitCode == 0);
	CHECK(r.out.find("--samples") != std::string::npos);
}

TEST_CASE("invalid values are rejected with a non-zero exit code and a message")
{
	for (const char *bad : {"0", "-5", "abc", "1.5", "1000001"})
	{
		CAPTURE(bad);
		ParseOutcome r = parse({"--samples", bad});
		REQUIRE(r.exitCode.has_value());
		CHECK(*r.exitCode != 0);
		CHECK_FALSE(r.err.empty());
	}
	CHECK(parse({"--width", "0"}).exitCode.value_or(0) != 0);
	CHECK(parse({"--height", "100000"}).exitCode.value_or(0) != 0);
	CHECK(parse({"--seed", "-1"}).exitCode.value_or(0) != 0);
}

TEST_CASE("unknown options and stray positional arguments are rejected")
{
	CHECK(parse({"--bogus"}).exitCode.value_or(0) != 0);
	CHECK(parse({"64"}).exitCode.value_or(0) != 0);
}

TEST_CASE("the limits themselves are accepted")
{
	ParseOutcome r = parse({"--samples", "1000000", "--width", "1", "--height", "16384"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.samples == 1000000);
	CHECK(r.options.height == 16384);
}

TEST_CASE("--scene accepts the known scenes and rejects others")
{
	ParseOutcome r = parse({"--scene", "cornell-mirror-spheres"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.scene == "cornell-mirror-spheres");
	CHECK_FALSE(parse({"--scene", "cornell"}).exitCode.has_value());
	ParseOutcome bad = parse({"--scene", "nope"});
	REQUIRE(bad.exitCode.has_value());
	CHECK(*bad.exitCode != 0);
	CHECK_FALSE(bad.err.empty());
}
