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
#include "light.h"

void buildScene(std::unique_ptr<Scene> &scene)
{
	Color white(1.f, 1.f, 1.f);

	// Material leftWallMaterial(Color(0.75f, 0.25f, 0.25f), 1.f, 1);
	// Material rightWallMaterial(Color(0.25f, 0.25f, 0.75f), 1.f, 1);
	Material leftWallMaterial(Color(0.67f, 0.025f, 0.025f), 1.f, 1);
	Material rightWallMaterial(Color(0.025f, 0.236f, 0.025f), 1.f, 1);
	Material whiteMaterial(white, 1.0f, 1);

	std::unique_ptr<TriangleMesh> walls =
		TriangleMesh::Builder()
			.addTriangle(Vec3f(549.6f, 0.0f, 559.2f), Vec3f(556.0f, 548.8f, 559.2f), Vec3f(556.0f, 548.8f, 0.0f), leftWallMaterial)
			.addTriangle(Vec3f(556.0f, 548.8f, 0.0f), Vec3f(552.8f, 0.0f, 0.0f), Vec3f(549.6f, 0.0f, 559.2f), leftWallMaterial)
			.addTriangle(Vec3f(0.0f, 548.8f, 0.0f), Vec3f(0.0f, 548.8f, 559.2f), Vec3f(0.0f, 0.0f, 559.2f), rightWallMaterial)
			.addTriangle(Vec3f(0.0f, 0.0f, 559.2f), Vec3f(0.0f, 0.0f, 0.0f), Vec3f(0.0f, 548.8f, 0.0f), rightWallMaterial)
			.addTriangle(Vec3f(549.6f, 0.0f, 559.2f), Vec3f(0.0f, 0.0f, 559.2f), Vec3f(0.0f, 548.8f, 559.2f), whiteMaterial)
			.addTriangle(Vec3f(0.0f, 548.8f, 559.2f), Vec3f(556.0f, 548.8f, 559.2f), Vec3f(549.6f, 0.0f, 559.2f), whiteMaterial)
			.addTriangle(Vec3f(0.0f, 548.8f, 0.0f), Vec3f(556.0f, 548.8f, 0.0f), Vec3f(556.0f, 548.8f, 559.2f), whiteMaterial)
			.addTriangle(Vec3f(556.0f, 548.8f, 559.2f), Vec3f(0.0f, 548.8f, 559.2f), Vec3f(0.0f, 548.8f, 0.0f), whiteMaterial)
			.addTriangle(Vec3f(0.0f, 0.0f, 0.0f), Vec3f(0.0f, 0.0f, 559.2f), Vec3f(552.8f, 0.0f, 559.2f), whiteMaterial)
			.addTriangle(Vec3f(552.8f, 0.0f, 559.2f), Vec3f(552.8f, 0.0f, 0.0f), Vec3f(0.0f, 0.0f, 0.0f), whiteMaterial)
			.build();

	Material blockMaterial(white, 1.f, 1);

	std::unique_ptr<TriangleMesh> shortBlock =
		TriangleMesh::Builder()
			.addTriangle(Vec3f(82.0f, 165.0f, 225.0f), Vec3f(240.0f, 165.0f, 272.0f), Vec3f(290.0f, 165.0f, 114.0f), blockMaterial)
			.addTriangle(Vec3f(290.0f, 165.0f, 114.0f), Vec3f(130.0f, 165.0f, 65.0f), Vec3f(82.0f, 165.0f, 225.0f), blockMaterial)
			.addTriangle(Vec3f(290.0f, 0.0f, 114.0f), Vec3f(130.0f, 0.0f, 65.0f), Vec3f(130.0f, 165.0f, 65.0f), blockMaterial)
			.addTriangle(Vec3f(130.0f, 165.0f, 65.0f), Vec3f(290.0f, 165.0f, 114.0f), Vec3f(290.0f, 0.0f, 114.0f), blockMaterial)
			.addTriangle(Vec3f(130.0f, 0.0f, 65.0f), Vec3f(82.0f, 0.0f, 225.0f), Vec3f(82.0f, 165.0f, 225.0f), blockMaterial)
			.addTriangle(Vec3f(82.0f, 165.0f, 225.0f), Vec3f(130.0f, 165.0f, 65.0f), Vec3f(130.0f, 0.0f, 65.0f), blockMaterial)
			.addTriangle(Vec3f(290.f, 0.0f, 114.0f), Vec3f(290.0f, 165.0f, 114.0f), Vec3f(240.0f, 165.0f, 272.0f), blockMaterial)
			.addTriangle(Vec3f(240.0f, 165.0f, 272.0f), Vec3f(240.0f, 0.0f, 272.0f), Vec3f(290.0f, 0.0f, 114.0f), blockMaterial)
			.addTriangle(Vec3f(240.0f, 165.0f, 272.0f), Vec3f(82.0f, 165.0f, 225.0f), Vec3f(82.0f, 0.0f, 225.0f), blockMaterial)
			.addTriangle(Vec3f(82.0f, 0.0f, 225.0f), Vec3f(240.0f, 0.0f, 272.0f), Vec3f(240.0f, 165.0f, 272.0f), blockMaterial)
			.build();
	scene->addObject(std::move(shortBlock));

	std::unique_ptr<TriangleMesh> tallBlock =
		TriangleMesh::Builder()
			.addTriangle(Vec3f(423.0f, 330.0f, 247.0f), Vec3f(265.0f, 330.0f, 296.0f), Vec3f(314.0f, 330.0f, 456.0f), blockMaterial)
			.addTriangle(Vec3f(314.0f, 330.0f, 456.0f), Vec3f(472.0f, 330.0f, 406.0f), Vec3f(423.0f, 330.0f, 247.0f), blockMaterial)
			.addTriangle(Vec3f(472.0f, 330.0f, 406.0f), Vec3f(314.0f, 330.0f, 456.0f), Vec3f(314.0f, 0.0f, 456.0f), blockMaterial)
			.addTriangle(Vec3f(314.0f, 0.0f, 456.0f), Vec3f(472.0f, 0.0f, 406.0f), Vec3f(472.0f, 330.0f, 406.0f), blockMaterial)
			.addTriangle(Vec3f(265.0f, 330.0f, 296.0f), Vec3f(265.0f, 0.0f, 296.0f), Vec3f(314.0f, 0.0f, 456.0f), blockMaterial)
			.addTriangle(Vec3f(314.0f, 0.0f, 456.0f), Vec3f(314.0f, 330.0f, 456.0f), Vec3f(265.0f, 330.0f, 296.0f), blockMaterial)
			.addTriangle(Vec3f(423.0f, 330.0f, 247.0f), Vec3f(472.0f, 330.0f, 406.0f), Vec3f(472.0f, 0.0f, 406.0f), blockMaterial)
			.addTriangle(Vec3f(472.0f, 0.0f, 406.0f), Vec3f(423.0f, 0.0f, 247.0f), Vec3f(423.0f, 330.0f, 247.0f), blockMaterial)
			.addTriangle(Vec3f(423.0f, 330.0f, 247.0f), Vec3f(423.0f, 0.0f, 247.0f), Vec3f(265.0f, 0.0f, 296.0f), blockMaterial)
			.addTriangle(Vec3f(265.0f, 0.0f, 296.0f), Vec3f(265.0f, 330.0f, 296.0f), Vec3f(423.0f, 330.0f, 247.0f), blockMaterial)
			.build();
	scene->addObject(std::move(tallBlock));

	Color yellowEmission(1.0, 0.67, 0.21);
	Material lightSourceMaterial = Material(Color(1.f, 1.f, 1.f), 1.0, 1);
	std::unique_ptr<TriangleMesh> lightSourceShape =
		TriangleMesh::Builder()
			.addTriangle(Vec3f(343.0f, 548.8f, 332.0f), Vec3f(213.0f, 548.8f, 332.0f), Vec3f(213.0f, 548.8f, 227.0f), lightSourceMaterial)
			.addTriangle(Vec3f(213.0f, 548.8f, 227.0f), Vec3f(343.0f, 548.8f, 227.0f), Vec3f(343.0f, 548.8f, 332.0f), lightSourceMaterial)
			.build();

	scene->addObject(std::move(walls));
	// scene->addObject(std::move(lightSourceShape));

	// Vec3f lightPoint(278.f, 548.5f, 279.5f);
	// float intensity = (lightPoint - Vec3f(278.f, 0, 279.5f)).norm();
	// scene->addLightSource(std::unique_ptr<Light>(new PointLight(Vec3f(278.f, 548.5f, 279.5f), Color(1.0f, 1.0f, 1.0f), intensity)));

	// scene->addLightSource(std::unique_ptr<Light>(new AreaLight(std::move(lightSourceShape), Color(1.f, 1.f, 1.f) * 10)));
	scene->addLightSource(std::unique_ptr<Light>(new AreaLight(std::move(lightSourceShape), Color(1.f, .67f, .21f) * 7)));
}

int main(int argc, char *argv[])
{
	try
	{
		std::unique_ptr<Scene> scene = std::make_unique<Scene>();
		buildScene(scene);

		int width = 512;
		int height = 512;
		int samples;

		std::cout << "Enter number of samples per pixel:" << std::endl;
		while (std::cin >> samples)
		{
			if (samples > 0)
			{
				break;
			}
			std::cout << "Number of mutations must be greater than zero." << std::endl;
		}

		Vec3f position(278.0f, 273.0f, -800.0f);
		Vec3f target = Vec3f(278.0f, 273.0f, 0.0f);
		Vec3f up = Vec3f(0.0f, 1.0f, 0.0f);
		Camera camera(position, target, up, 39.5, width, height);
		Renderer renderer(camera, std::move(scene));

		auto begin = std::chrono::system_clock::now();

		renderer.render(samples);

		auto end = std::chrono::system_clock::now();
		long timeElapsed = std::chrono::duration_cast<std::chrono::seconds>(end - begin).count();
		std::cout << "Rendering took " << timeElapsed / 60 << " minutes and " << timeElapsed % 60 << " seconds." << std::endl;
		std::cout << "Saving image..." << std::endl;

		time_t now = time(0);
		tm *time = localtime(&now);

		char filename[30];
		strftime(filename, sizeof(filename), "image %d-%m-%Y %H-%M.bmp", time);
		std::ofstream out(filename, std::ofstream::out | std::ofstream::binary);
		encodeBmp(renderer.getImage(), out);
	}
	catch (std::exception e)
	{
		std::cout << e.what() << std::endl;
	}
}
