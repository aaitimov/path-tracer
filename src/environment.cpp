#include "environment.h"
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <stb_image.h>
#include "scene.h"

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
	Environment environment = scene.environment();
	if (!options.path.empty())
	{
		const Environment loaded = Environment::load(options.path);
		environment.texels = loaded.texels;
		environment.width = loaded.width;
		environment.height = loaded.height;
	}
	if ((options.intensity || options.rotation) && environment.empty())
	{
		throw std::runtime_error("--environment-intensity and --environment-rotation need an "
								 "environment map (--environment, or one in the scene file)");
	}
	if (options.intensity)
	{
		if (!(*options.intensity >= 0.f && std::isfinite(*options.intensity)))
		{
			throw std::runtime_error("--environment-intensity must be a number >= 0");
		}
		environment.intensity = *options.intensity;
	}
	if (options.rotation)
	{
		if (!std::isfinite(*options.rotation))
		{
			throw std::runtime_error("--environment-rotation must be a number of degrees");
		}
		environment.rotation = *options.rotation;
	}
	scene.setEnvironment(std::move(environment));
}
