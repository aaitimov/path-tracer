#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class Scene;

/* An environment map: the light arriving from every direction along rays that leave the scene,
 * from a photograph of a real sky or room (an "HDRI"). It replaces the gradient sky (Sky). An
 * equirectangular (latitude-longitude) image of width x height texels, each linear RGB as 3 floats,
 * row by row from the top (straight up) to the bottom (straight down); its middle column is in the
 * direction -z, the columns to its right turn to the right (+x), as seen from inside
 * (environmentUv in shaders/lights.slang). */
struct Environment
{
	std::vector<float> texels; // 3 per texel
	std::uint32_t width = 0;   // 0: no environment map
	std::uint32_t height = 0;
	float intensity = 1.f; // scales the texels
	float rotation = 0.f;  // degrees about the vertical axis, turning the map to the left

	bool empty() const
	{
		return width == 0;
	}

	/* Reads a Radiance HDR (.hdr) file (`path` in UTF-8), the format HDRI sites offer. Throws
	 * std::runtime_error with the reason if it cannot, and for an 8-bit image, whose light could
	 * not be brighter than white. */
	static Environment load(const std::string &path);
};

/* The command line's environment options, which replace the scene file's environment map. */
struct EnvironmentOptions
{
	std::string path;				// a .hdr file; empty: keep the scene file's
	std::optional<float> intensity; // unset: the scene file's, or 1
	std::optional<float> rotation;	// degrees; unset: the scene file's, or 0
};

/* Loads the environment map the options name into `scene`, keeping the intensity and rotation it
 * had, and sets those the options give. Throws std::runtime_error if the file cannot be read, if
 * intensity or rotation is given without an environment map, or if the intensity is outside
 * [0, 1e6] or the rotation outside [-1e6, 1e6] degrees. loadSceneFile applies them, without
 * loading the scene file's own image if the options name one. */
void applyEnvironmentOptions(Scene &scene, const EnvironmentOptions &options);
