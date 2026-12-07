#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include <cmath>
#include <iomanip>
#include "scene.h"
#include "renderer.h"
#include "camera.h"
#include <optional>
#include <stdexcept>
#include <string>
#include "cornell_box.h"
#include "cli.h"
#include "random.h"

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

		std::unique_ptr<Scene> scene = std::make_unique<Scene>();
		if (options.scene == "cornell-mirror-spheres")
		{
			buildCornellBoxMirrorSpheres(*scene);
		}
		else
		{
			buildCornellBox(*scene);
		}

		Camera camera = cornellBoxCamera(options.width, options.height);
		Renderer renderer(camera, std::move(scene));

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
