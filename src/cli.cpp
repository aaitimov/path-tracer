#include "cli.h"
#include <CLI/CLI.hpp>

namespace
{
constexpr unsigned kMaxSamples = 1000000;
constexpr unsigned kMaxDimension = 16384;
} // namespace

std::optional<int> parseCommandLine(int argc, const char *const *argv, RenderOptions &options, std::ostream &out, std::ostream &err)
{
	CLI::App app{"A small Monte Carlo path tracer. Renders a Cornell box to a BMP image."};
	app.set_help_flag("-h,--help", "Print this help and exit");

	app.add_option("-s,--samples", options.samples, "Samples per pixel (more means less noise, longer render)")
		->check(CLI::Range(1u, kMaxSamples))
		->capture_default_str();
	app.add_option("--width", options.width, "Image width in pixels")
		->check(CLI::Range(1u, kMaxDimension))
		->capture_default_str();
	app.add_option("--height", options.height, "Image height in pixels")
		->check(CLI::Range(1u, kMaxDimension))
		->capture_default_str();
	app.add_option("--scene", options.scene, "Scene name (a file in scenes/, e.g. cornell, cornell-mirror-spheres) or the path of a JSON scene file")
		->capture_default_str();
	app.add_option("-o,--output", options.output, "Output BMP path (default: 'image DD-MM-YYYY HH-MM.bmp' in the current directory)");
	app.add_option("--seed", options.seed, "Random seed; the same seed gives a bit-identical image (default: random)");

	try
	{
		app.parse(argc, argv);
	}
	catch (const CLI::ParseError &e)
	{
		return app.exit(e, out, err);
	}
	return std::nullopt;
}
