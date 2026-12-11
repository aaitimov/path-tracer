#include "environment.h"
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
