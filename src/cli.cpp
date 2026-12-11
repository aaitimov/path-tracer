#include "cli.h"
#include <CLI/CLI.hpp>

namespace
{
constexpr unsigned kMaxSamples = 1000000;
constexpr unsigned kMaxDimension = 16384;
} // namespace

void addEnvironmentOptions(CLI::App &app, EnvironmentOptions &options)
{
	app.add_option("--environment", options.path,
				   "Light the scene with this environment map: an equirectangular Radiance HDR "
				   "(.hdr) image of the surroundings, as HDRI sites offer (replaces the scene's "
				   "sky)")
		->check(CLI::ExistingFile);
	app.add_option("--environment-intensity", options.intensity,
				   "Scale the environment map's light (default: the scene file's, or 1)")
		->check(CLI::NonNegativeNumber);
	app.add_option("--environment-rotation", options.rotation,
				   "Turn the environment map about the vertical axis by this many degrees, to the "
				   "left (default: the scene file's, or 0)");
}

std::optional<int> parseCommandLine(int argc, const char *const *argv, RenderOptions &options,
									std::ostream &out, std::ostream &err)
{
	CLI::App app{"A small Monte Carlo path tracer. Renders a glTF scene to a BMP image."};
	app.set_help_flag("-h,--help", "Print this help and exit");

	app.add_option("-s,--samples", options.samples,
				   "Samples per pixel (more means less noise, longer render)")
		->check(CLI::Range(1u, kMaxSamples))
		->capture_default_str();
	app.add_option("--width", options.width, "Image width in pixels")
		->check(CLI::Range(1u, kMaxDimension))
		->capture_default_str();
	app.add_option("--height", options.height, "Image height in pixels")
		->check(CLI::Range(1u, kMaxDimension))
		->capture_default_str();
	app.add_option("--scene", options.scene,
				   "Path of the scene: a glTF 2.0 file, .gltf or .glb (see scenes/ for examples)")
		->required()
		->capture_default_str();
	app.add_option(
		"-o,--output", options.output,
		"Output BMP path (default: 'image DD-MM-YYYY HH-MM.bmp' in the current directory)");
	app.add_flag(
		"--denoise", options.denoise,
		"Remove the noise with Intel Open Image Denoise before saving (an error, before rendering, "
		"if the build has no denoiser)");
	app.add_option("--seed", options.seed,
				   "Random seed; the same seed gives a bit-identical image on the same device "
				   "(default: random)");
	app.add_flag("--cpu", options.cpu,
				 "Render on the CPU even if there is a GPU (by default the GPU renders where the "
				 "build has one: Metal on macOS)");
	addEnvironmentOptions(app, options.environment);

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
