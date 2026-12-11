#pragma once
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include "environment.h"
#include "image.h"

namespace CLI
{
class App;
}

/* Options of a render, filled in from the command line. */
struct RenderOptions
{
	unsigned samples = 64;
	unsigned width = 512;
	unsigned height = 512;
	std::string scene;				   /* path of a glTF scene file (required) */
	std::string output;				   /* empty: a timestamped file name in the current directory */
	std::optional<std::uint64_t> seed; /* unset: seeded from std::random_device */
	bool denoise = false;			   /* denoise the image before saving it (src/denoiser.h) */
	bool cpu = false;				   /* render on the CPU even if there is a GPU */
	EnvironmentOptions environment;	   /* replace the scene's environment map */
	DisplayOptions display;			   /* exposure and tone mapping of the saved image */
};

/* Adds --environment, --environment-intensity and --environment-rotation to `app` (both programs
 * have them). */
void addEnvironmentOptions(CLI::App &app, EnvironmentOptions &options);

/* Adds --exposure and --tone-map to `app` (both programs have them). */
void addDisplayOptions(CLI::App &app, DisplayOptions &options);

/*
 * Parses argv into `options`. Returns nullopt when the render should go ahead. Otherwise the
 * program should exit with the returned code: 0 after --help (usage goes to `out`), non-zero after
 * an invalid command line (the message goes to `err`).
 */
std::optional<int> parseCommandLine(int argc, const char *const *argv, RenderOptions &options,
									std::ostream &out, std::ostream &err);
