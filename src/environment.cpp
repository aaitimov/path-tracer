#include "environment.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <stb_image.h>
#include "scene.h"

namespace
{
constexpr float kMaxIntensity = 1e6f;
constexpr float kMaxRotation = 1e6f;
} // namespace

Environment Environment::load(const std::string &path)
{
	if (stbi_is_hdr(path.c_str()) == 0)
	{
		throw std::runtime_error("the environment map '" + path +
								 "' is not a Radiance HDR (.hdr) file, or cannot be read");
	}
	int width = 0;
	int height = 0;
	int channels = 0;
	const std::unique_ptr<float, void (*)(void *)> pixels(
		stbi_loadf(path.c_str(), &width, &height, &channels, 3), stbi_image_free);
	if (pixels == nullptr)
	{
		throw std::runtime_error("cannot read the environment map '" + path +
								 "': " + stbi_failure_reason());
	}
	const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3;
	if (count > std::numeric_limits<std::uint32_t>::max())
	{
		throw std::runtime_error("the environment map '" + path + "' is too large");
	}
	Environment environment;
	environment.width = static_cast<std::uint32_t>(width);
	environment.height = static_cast<std::uint32_t>(height);
	environment.texels.assign(pixels.get(), pixels.get() + count);
	for (float &value : environment.texels)
	{
		// Radiance files cannot hold negative values; guard against NaN and infinity anyway.
		if (!(value >= 0.f && value <= std::numeric_limits<float>::max()))
		{
			value = 0.f;
		}
	}
	return environment;
}

EnvironmentDistribution::EnvironmentDistribution(const Environment &environment)
{
	const std::size_t width = environment.width;
	const std::size_t height = environment.height;
	if (width == 0 || height == 0)
	{
		return;
	}
	// The shader reads the map bilinearly, so the light in a texel's area comes from it and its
	// neighbours: each texel weighs as the brightest of the 3 x 3 around it (columns wrap around,
	// rows stop at the poles). Otherwise a bright texel's light spills into neighbours that light
	// sampling seldom picks, and bounces that land there are fireflies.
	std::vector<double> luminance(width * height);
	for (std::size_t i = 0; i < width * height; ++i)
	{
		const float *texel = &environment.texels[3 * i];
		luminance[i] = 0.2126 * texel[0] + 0.7152 * texel[1] + 0.0722 * texel[2];
	}
	std::vector<double> rowSums(height, 0.0);
	conditional.resize(width * height);
	for (std::size_t row = 0; row < height; ++row)
	{
		const double theta = (static_cast<double>(row) + 0.5) / static_cast<double>(height) * kPi;
		const double sinTheta = std::sin(theta);
		std::vector<double> running(width);
		double sum = 0.0;
		for (std::size_t column = 0; column < width; ++column)
		{
			double brightest = 0.0;
			for (std::size_t r = row > 0 ? row - 1 : 0; r <= std::min(row + 1, height - 1); ++r)
			{
				for (std::size_t k = 0; k < 3; ++k)
				{
					const std::size_t c = (column + width - 1 + k) % width;
					brightest = std::max(brightest, luminance[r * width + c]);
				}
			}
			sum += brightest * sinTheta;
			running[column] = sum;
		}
		rowSums[row] = sum;
		for (std::size_t column = 0; column < width; ++column)
		{
			// A black row is never picked; its columns get even shares all the same.
			conditional[row * width + column] =
				sum > 0.0 ? static_cast<float>(running[column] / sum)
						  : static_cast<float>((static_cast<double>(column) + 1.0) /
											   static_cast<double>(width));
		}
		conditional[row * width + width - 1] = 1.f;
	}
	double total = 0.0;
	for (const double sum : rowSums)
	{
		total += sum;
	}
	if (!(total > 0.0))
	{
		conditional.clear();
		return;
	}
	marginal.resize(height);
	double running = 0.0;
	for (std::size_t row = 0; row < height; ++row)
	{
		running += rowSums[row];
		marginal[row] = static_cast<float>(running / total);
	}
	marginal[height - 1] = 1.f;
}

void applyEnvironmentOptions(Scene &scene, const EnvironmentOptions &options)
{
	if (options.intensity && !(*options.intensity >= 0.f && *options.intensity <= kMaxIntensity))
	{
		throw std::runtime_error("--environment-intensity must be a number in [0, 1e6]");
	}
	if (options.rotation && !(std::abs(*options.rotation) <= kMaxRotation))
	{
		throw std::runtime_error("--environment-rotation must be a number of degrees in "
								 "[-1e6, 1e6]");
	}
	if (!options.path.empty())
	{
		// The scene file's intensity and rotation stay, unless the options give others (its image
		// was not loaded: loadSceneFile with these options).
		Environment loaded = Environment::load(options.path);
		loaded.intensity = scene.environment().intensity;
		loaded.rotation = scene.environment().rotation;
		scene.setEnvironment(std::move(loaded));
	}
	if ((options.intensity || options.rotation) && scene.environment().empty())
	{
		throw std::runtime_error("--environment-intensity and --environment-rotation need an "
								 "environment map (--environment, or one in the scene file)");
	}
	if (options.intensity)
	{
		scene.setEnvironmentIntensity(*options.intensity);
	}
	if (options.rotation)
	{
		scene.setEnvironmentRotation(*options.rotation);
	}
}
