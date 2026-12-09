#include <iostream>
#include <fstream>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <memory>
#include "renderer.h"
#include <optional>
#include <stdexcept>
#include <string>
#include "cli.h"
#include "denoiser.h"
#include "gpu.h"
#include "scene_file.h"

int main(int argc, char *argv[])
{
	try
	{
		RenderOptions options;
		if (std::optional<int> exitCode =
				parseCommandLine(argc, argv, options, std::cout, std::cerr))
		{
			return *exitCode;
		}

		LoadedScene loaded = loadSceneFile(options.scene);
		Renderer renderer(loaded.camera.makeCamera(options.width, options.height),
						  std::move(loaded.scene));
		if (options.seed.has_value())
		{
			renderer.setSeed(*options.seed);
		}
		std::string device = "the CPU";
		if (!options.cpu)
		{
			std::string reason;
			if (renderer.useGpu(reason))
			{
				device = renderer.gpuName();
			}
			else if (hasGpuDevice())
			{
				// There is a GPU but it cannot be used: worth saying. Builds without a GPU backend
				// (Linux, Windows) render on the CPU without comment.
				std::cerr << "Rendering on the CPU: " << reason << '\n';
			}
		}

		// Before rendering, so that a build without a denoiser says so at once.
		std::unique_ptr<Denoiser> denoiser;
		if (options.denoise)
		{
			denoiser = std::make_unique<Denoiser>();
		}

		auto begin = std::chrono::steady_clock::now();

		renderer.render(options.samples);
		if (!renderer.gpuFailure().empty())
		{
			std::cerr << "The GPU failed, so the CPU rendered instead: " << renderer.gpuFailure()
					  << '\n';
			device = "the CPU";
		}

		auto end = std::chrono::steady_clock::now();
		double seconds = std::chrono::duration<double>(end - begin).count();
		std::cout << "Rendering on " << device << " took ";
		if (seconds >= 60.0)
		{
			const double minutes = std::floor(seconds / 60.0);
			std::cout << static_cast<long>(minutes) << " minutes and ";
			seconds -= minutes * 60.0;
		}
		std::cout << std::fixed << std::setprecision(2) << seconds << " seconds." << '\n';

		Image image = renderer.image();
		if (options.denoise)
		{
			begin = std::chrono::steady_clock::now();
			denoiser->denoise(image, renderer.albedo(), renderer.normal(), image);
			end = std::chrono::steady_clock::now();
			std::cout << "Denoising (" << denoiser->device() << ") took "
					  << std::chrono::duration<double>(end - begin).count() << " seconds." << '\n';
		}
		std::cout << "Saving image..." << '\n';

		std::string filename = options.output;
		if (filename.empty())
		{
			time_t now = time(nullptr);
			const tm *localTime = localtime(&now);
			if (localTime == nullptr)
			{
				throw std::runtime_error(
					"Could not determine the current time for the output file name");
			}

			char buffer[30];
			strftime(buffer, sizeof(buffer), "image %d-%m-%Y %H-%M.bmp", localTime);
			filename = buffer;
		}
		std::ofstream out(filename, std::ofstream::out | std::ofstream::binary);
		encodeBmp(image, out);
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
