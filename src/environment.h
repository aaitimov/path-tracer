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

/* The environment map's brightness as a distribution to pick directions from, so that light
 * sampling aims at its bright parts (sampleEnvironment in shaders/lights.slang). Each texel's
 * weight is the luminance of the brightest texel of the 3 x 3 around it (the shader reads the map
 * bilinearly, so their light reaches its area) times the sine of its row's angle from straight up
 * (rows near the poles cover less of the sphere); a row is picked by `marginal`, then a column of
 * it by `conditional`. Both hold running shares, so a texel's probability is the difference of two
 * neighbours, which float subtraction gives exactly: the shader's pdf is the density it samples
 * with. */
struct EnvironmentDistribution
{
	std::vector<float> marginal; // per row: the share of rows 0..r, the last exactly 1
	std::vector<float>
		conditional; // per texel: the share of its row's columns 0..c, each row's last 1
	// Empty for an empty or all-black map, which is then not sampled (a ray finds it only by
	// leaving the scene).

	EnvironmentDistribution() = default;
	explicit EnvironmentDistribution(const Environment &environment);

	bool empty() const
	{
		return marginal.empty();
	}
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
