#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include "scene.h"
#include "renderer.h"
#include "camera.h"
#include <optional>
#include <stdexcept>
#include <string>
#include "cornell_box.h"
#include "input.h"

int main(int argc, char *argv[])
{
	try
	{
		std::unique_ptr<Scene> scene = std::make_unique<Scene>();
		buildCornellBox(*scene);

		int width = 512;
		int height = 512;

		std::optional<unsigned> samples = readSampleCount(std::cin, std::cout);
		if (!samples.has_value())
		{
			std::cerr << "No valid number of samples was given.\n";
			return 1;
		}

		Camera camera = cornellBoxCamera(width, height);
		Renderer renderer(camera, std::move(scene));

		auto begin = std::chrono::system_clock::now();

		renderer.render(*samples);

		auto end = std::chrono::system_clock::now();
		long timeElapsed = std::chrono::duration_cast<std::chrono::seconds>(end - begin).count();
		std::cout << "Rendering took " << timeElapsed / 60 << " minutes and " << timeElapsed % 60 << " seconds." << '\n';
		std::cout << "Saving image..." << '\n';

		time_t now = time(nullptr);
		const tm *localTime = localtime(&now);
		if (localTime == nullptr)
		{
			throw std::runtime_error("Could not determine the current time for the output file name");
		}

		char filename[30];
		strftime(filename, sizeof(filename), "image %d-%m-%Y %H-%M.bmp", localTime);
		std::ofstream out(filename, std::ofstream::out | std::ofstream::binary);
		encodeBmp(renderer.getImage(), out);
		out.flush();
		if (!out)
		{
			throw std::runtime_error(std::string("Could not write ") + filename);
		}
	}
	catch (const std::exception &e)
	{
		std::cerr << e.what() << '\n';
		return 1;
	}
}
