#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include "scene.h"
#include "renderer.h"
#include "camera.h"
#include <optional>
#include <stdexcept>
#include <string>
#include "cornell_box.h"
#include "cli.h"
#include "scene_file.h"
#include "random.h"

namespace
{
/* `name` is a built-in scene, or else the path of a JSON scene file. */
LoadedScene loadScene(const std::string &name)
{
	if (name == "cornell" || name == "cornell-mirror-spheres")
	{
		LoadedScene loaded;
		loaded.scene = std::make_unique<Scene>();
		if (name == "cornell")
		{
			buildCornellBox(*loaded.scene);
		}
		else
		{
			buildCornellBoxMirrorSpheres(*loaded.scene);
		}
		loaded.camera = cornellBoxCameraSettings();
		return loaded;
	}
	if (!std::filesystem::exists(name))
	{
		throw std::runtime_error("Unknown scene '" + name + "': it is not a built-in scene (cornell, cornell-mirror-spheres) and no such file exists");
	}
	return loadSceneFile(name);
}
} // namespace

int main(int argc, char *argv[])
{
	try
	{
		RenderOptions options;
		if (std::optional<int> exitCode = parseCommandLine(argc, argv, options, std::cout, std::cerr))
		{
			return *exitCode;
		}

		if (options.seed.has_value())
		{
			Random::seed(*options.seed);
		}

		LoadedScene loaded = loadScene(options.scene);
		Renderer renderer(loaded.camera.makeCamera(options.width, options.height), std::move(loaded.scene));

		auto begin = std::chrono::steady_clock::now();

		renderer.render(options.samples);

		auto end = std::chrono::steady_clock::now();
		double seconds = std::chrono::duration<double>(end - begin).count();
		std::cout << "Rendering took ";
		if (seconds >= 60.0)
		{
			const double minutes = std::floor(seconds / 60.0);
			std::cout << static_cast<long>(minutes) << " minutes and ";
			seconds -= minutes * 60.0;
		}
		std::cout << std::fixed << std::setprecision(2) << seconds << " seconds." << '\n';
		std::cout << "Saving image..." << '\n';

		std::string filename = options.output;
		if (filename.empty())
		{
			time_t now = time(nullptr);
			const tm *localTime = localtime(&now);
			if (localTime == nullptr)
			{
				throw std::runtime_error("Could not determine the current time for the output file name");
			}

			char buffer[30];
			strftime(buffer, sizeof(buffer), "image %d-%m-%Y %H-%M.bmp", localTime);
			filename = buffer;
		}
		std::ofstream out(filename, std::ofstream::out | std::ofstream::binary);
		encodeBmp(renderer.getImage(), out);
		out.flush();
		if (!out)
		{
			throw std::runtime_error("Could not write " + filename);
		}
	}
	catch (const std::exception &e)
	{
		std::cerr << e.what() << '\n';
		return 1;
	}
}
