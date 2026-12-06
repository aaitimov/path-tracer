#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include "geometry.h"
#include "scene.h"
#include "renderer.h"
#include "camera.h"
#include "random.h"
#include "objects.h"
#include "cornell_box.h"
#include "light.h"

int main(int argc, char *argv[])
{
	try
	{
		std::unique_ptr<Scene> scene = std::make_unique<Scene>();
		buildCornellBox(*scene);

		int width = 512;
		int height = 512;
		int samples;

		std::cout << "Enter number of samples per pixel:" << '\n';
		while (std::cin >> samples)
		{
			if (samples > 0)
			{
				break;
			}
			std::cout << "Number of mutations must be greater than zero." << '\n';
		}

		Camera camera = cornellBoxCamera(width, height);
		Renderer renderer(camera, std::move(scene));

		auto begin = std::chrono::system_clock::now();

		renderer.render(samples);

		auto end = std::chrono::system_clock::now();
		long timeElapsed = std::chrono::duration_cast<std::chrono::seconds>(end - begin).count();
		std::cout << "Rendering took " << timeElapsed / 60 << " minutes and " << timeElapsed % 60 << " seconds." << '\n';
		std::cout << "Saving image..." << '\n';

		time_t now = time(nullptr);
		tm *time = localtime(&now);

		char filename[30];
		strftime(filename, sizeof(filename), "image %d-%m-%Y %H-%M.bmp", time);
		std::ofstream out(filename, std::ofstream::out | std::ofstream::binary);
		encodeBmp(renderer.getImage(), out);
	}
	catch (const std::exception &e)
	{
		std::cout << e.what() << '\n';
	}
}
