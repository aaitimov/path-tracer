#include <doctest/doctest.h>

#include <algorithm>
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

/* Parses `args`, adding a scene file argument first unless the test gives its own (--scene is
 * required). */
ParseOutcome parse(std::vector<std::string> args)
{
	if (std::find(args.begin(), args.end(), "--scene") == args.end() &&
		std::find(args.begin(), args.end(), "--help") == args.end())
	{
		args.insert(args.begin(), {"--scene", "any.json"});
	}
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

TEST_CASE("only the scene given: the other options have defaults and nothing is read from stdin")
{
	ParseOutcome r = parse({});
	CHECK_FALSE(r.exitCode.has_value());
	CHECK(r.options.samples == 64);
	CHECK(r.options.width == 512);
	CHECK(r.options.height == 512);
	CHECK(r.options.output.empty());
	CHECK(r.options.scene == "any.json");
	CHECK_FALSE(r.options.seed.has_value());
	CHECK_FALSE(r.options.denoise);
	CHECK_FALSE(r.options.cpu);
}

TEST_CASE("all options are parsed")
{
	ParseOutcome r = parse({"--samples", "10", "--width", "320", "--height", "200", "--output",
							"a.bmp", "--seed", "42", "--denoise", "--cpu"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.samples == 10);
	CHECK(r.options.width == 320);
	CHECK(r.options.height == 200);
	CHECK(r.options.output == "a.bmp");
	REQUIRE(r.options.seed.has_value());
	CHECK(*r.options.seed == 42);
	CHECK(r.options.denoise);
	CHECK(r.options.cpu);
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
	CHECK(parse({"--exposure", "21"}).exitCode.value_or(0) != 0);
	for (const char *notFinite : {"nan", "NaN", "inf", "-inf"})
	{
		CAPTURE(notFinite);
		CHECK(parse({"--exposure", notFinite}).exitCode.value_or(0) != 0);
	}
	CHECK(parse({"--exposure", "bright"}).exitCode.value_or(0) != 0);
	CHECK(parse({"--tone-map", "reinhard"}).exitCode.value_or(0) != 0);
	// The output must be an image the renderer can write, known before rendering.
	CHECK(parse({"-o", "out.jpg"}).exitCode.value_or(0) != 0);
	CHECK(parse({"-o", "out"}).exitCode.value_or(0) != 0);
	CHECK_FALSE(parse({"-o", "out.PNG"}).exitCode.has_value());
	CHECK_FALSE(parse({"-o", "out.bmp"}).exitCode.has_value());
}

TEST_CASE("--exposure and --tone-map set the display options; by default the image is clipped")
{
	ParseOutcome defaults = parse({});
	REQUIRE_FALSE(defaults.exitCode.has_value());
	CHECK(defaults.options.display.exposure == 0.f);
	CHECK(defaults.options.display.toneMap == ToneMap::Clip);

	ParseOutcome r = parse({"--exposure", "-1.5", "--tone-map", "filmic"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.display.exposure == -1.5f);
	CHECK(r.options.display.toneMap == ToneMap::Filmic);
	CHECK(parse({"--tone-map", "Clip"}).options.display.toneMap == ToneMap::Clip);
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

TEST_CASE("--scene takes a file path")
{
	ParseOutcome r = parse({"--scene", "scenes/cornell-mirror-spheres.json"});
	REQUIRE_FALSE(r.exitCode.has_value());
	CHECK(r.options.scene == "scenes/cornell-mirror-spheres.json");
}

TEST_CASE("--scene is required")
{
	ParseOutcome r = parse({"--scene"}); // a missing value
	CHECK(r.exitCode.has_value());

	// No --scene at all: parse() would add one, so call the parser directly.
	const char *argv[] = {"path-tracer", "--samples", "5"};
	RenderOptions options;
	std::ostringstream out, err;
	const std::optional<int> code = parseCommandLine(3, argv, options, out, err);
	REQUIRE(code.has_value());
	CHECK(*code != 0);
	CHECK(err.str().find("--scene") != std::string::npos);
}

TEST_CASE("--help works without --scene")
{
	const char *argv[] = {"path-tracer", "--help"};
	RenderOptions options;
	std::ostringstream out, err;
	const std::optional<int> code = parseCommandLine(2, argv, options, out, err);
	REQUIRE(code.has_value());
	CHECK(*code == 0);
	CHECK(out.str().find("--scene") != std::string::npos);
}
