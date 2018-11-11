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
	Color white(0.5, 0.5, 0.5);

	Material rightWallMaterial(Color(0.025, 0.236, 0.025), 1.0f, 1, Color());
	Material leftWallMaterial(Color(0.57, 0.025, 0.025), 1.0f, 1, Color());
	Material whiteMaterial(white, 1.0f, 200, Color());

	std::unique_ptr<TriangleMesh> walls =
		TriangleMesh::Builder()
			.addTriangle(Vec3(549.6f, 0.0f, 559.2f), Vec3(556.0f, 548.8f, 559.2f), Vec3(556.0f, 548.8f, 0.0f), leftWallMaterial)
			.addTriangle(Vec3(556.0f, 548.8f, 0.0f), Vec3(552.8f, 0.0f, 0.0f), Vec3(549.6f, 0.0f, 559.2f), leftWallMaterial)
			.addTriangle(Vec3(0.0f, 548.8f, 0.0f), Vec3(0.0f, 548.8f, 559.2f), Vec3(0.0f, 0.0f, 559.2f), rightWallMaterial)
			.addTriangle(Vec3(0.0f, 0.0f, 559.2f), Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 548.8f, 0.0f), rightWallMaterial)
			.addTriangle(Vec3(549.6f, 0.0f, 559.2f), Vec3(0.0f, 0.0f, 559.2f), Vec3(0.0f, 548.8f, 559.2f), whiteMaterial)
			.addTriangle(Vec3(0.0f, 548.8f, 559.2f), Vec3(556.0f, 548.8f, 559.2f), Vec3(549.6f, 0.0f, 559.2f), whiteMaterial)
			.addTriangle(Vec3(0.0f, 548.8f, 0.0f), Vec3(556.0f, 548.8f, 0.0f), Vec3(556.0f, 548.8f, 559.2f), whiteMaterial)
			.addTriangle(Vec3(556.0f, 548.8f, 559.2f), Vec3(0.0f, 548.8f, 559.2f), Vec3(0.0f, 548.8f, 0.0f), whiteMaterial)
			.addTriangle(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 559.2f), Vec3(552.8f, 0.0f, 559.2f), whiteMaterial)
			.addTriangle(Vec3(552.8f, 0.0f, 559.2f), Vec3(552.8f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 0.0f), whiteMaterial)
			.build();

	Material blockMaterial(white, 1, 200, Color());

	std::unique_ptr<TriangleMesh> shortBlock =
		TriangleMesh::Builder()
			.addTriangle(Vec3(82.0f, 165.0f, 225.0f), Vec3(240.0f, 165.0f, 272.0f), Vec3(290.0f, 165.0f, 114.0f), blockMaterial)
			.addTriangle(Vec3(290.0f, 165.0f, 114.0f), Vec3(130.0f, 165.0f, 65.0f), Vec3(82.0f, 165.0f, 225.0f), blockMaterial)
			.addTriangle(Vec3(290.0f, 0.0f, 114.0f), Vec3(130.0f, 0.0f, 65.0f), Vec3(130.0f, 165.0f, 65.0f), blockMaterial)
			.addTriangle(Vec3(130.0f, 165.0f, 65.0f), Vec3(290.0f, 165.0f, 114.0f), Vec3(290.0f, 0.0f, 114.0f), blockMaterial)
			.addTriangle(Vec3(130.0f, 0.0f, 65.0f), Vec3(82.0f, 0.0f, 225.0f), Vec3(82.0f, 165.0f, 225.0f), blockMaterial)
			.addTriangle(Vec3(82.0f, 165.0f, 225.0f), Vec3(130.0f, 165.0f, 65.0f), Vec3(130.0f, 0.0f, 65.0f), blockMaterial)
			.addTriangle(Vec3(290.f, 0.0f, 114.0f), Vec3(290.0f, 165.0f, 114.0f), Vec3(240.0f, 165.0f, 272.0f), blockMaterial)
			.addTriangle(Vec3(240.0f, 165.0f, 272.0f), Vec3(240.0f, 0.0f, 272.0f), Vec3(290.0f, 0.0f, 114.0f), blockMaterial)
			.addTriangle(Vec3(240.0f, 165.0f, 272.0f), Vec3(82.0f, 165.0f, 225.0f), Vec3(82.0f, 0.0f, 225.0f), blockMaterial)
			.addTriangle(Vec3(82.0f, 0.0f, 225.0f), Vec3(240.0f, 0.0f, 272.0f), Vec3(240.0f, 165.0f, 272.0f), blockMaterial)
			.addTriangle(Vec3(130.0f, 0.0f, 65.0f), Vec3(290.0f, 0.0f, 114.0f), Vec3(240.0f, 0.0f, 272.0f), blockMaterial)
			.addTriangle(Vec3(240.0f, 0.0f, 272.0f), Vec3(82.0f, 0.0f, 225.0f), Vec3(130.0f, 0.0f, 65.0f), blockMaterial)
			.build();
	scene->addObject(std::move(shortBlock));

	// std::unique_ptr<TriangleMesh> tallBlock =
	// 	TriangleMesh::Builder()
	// 		.addTriangle(boxVertices[0], boxVertices[1], boxVertices[2], blockMaterial) //Bottom
	// 		.addTriangle(boxVertices[2], boxVertices[3], boxVertices[0], blockMaterial) //Bottom
	// 		.addTriangle(boxVertices[4], boxVertices[5], boxVertices[6], blockMaterial) //Top
	// 		.addTriangle(boxVertices[6], boxVertices[7], boxVertices[4], blockMaterial) //Top
	// 		.addTriangle(boxVertices[2], boxVertices[1], boxVertices[7], blockMaterial) //Right
	// 		.addTriangle(boxVertices[7], boxVertices[6], boxVertices[2], blockMaterial) //Right
	// 		.addTriangle(boxVertices[1], boxVertices[0], boxVertices[4], blockMaterial) //Back
	// 		.addTriangle(boxVertices[4], boxVertices[7], boxVertices[1], blockMaterial) //Back
	// 		.addTriangle(boxVertices[4], boxVertices[0], boxVertices[3], blockMaterial) //Left
	// 		.addTriangle(boxVertices[3], boxVertices[5], boxVertices[4], blockMaterial) //Left
	// 		.addTriangle(boxVertices[3], boxVertices[2], boxVertices[6], blockMaterial) //Front
	// 		.addTriangle(boxVertices[6], boxVertices[5], boxVertices[3], blockMaterial) //Front
	// 		.build();
	// scene->addObject(std::move(tallBlock));

	Material lightSourceMaterial = Material(Color(0.78, 0.78, 0.78), 1.0, 1, Color(1.0, 0.67, 0.21));
	std::unique_ptr<TriangleMesh> lightSourceShape =
		TriangleMesh::Builder()
			.addTriangle(Vec3(343.0f, 548.7f, 332.0f), Vec3(213.0f, 548.7f, 332.0f), Vec3(213.0f, 548.7f, 227.0f), lightSourceMaterial) // bottom
			.addTriangle(Vec3(213.0f, 548.7f, 227.0f), Vec3(343.0f, 548.7f, 227.0f), Vec3(343.0f, 548.7f, 332.0f), lightSourceMaterial) // bottom
			.build();

	scene->addObject(std::move(walls));
	scene->addLightSource(std::make_unique<LightSource>(std::move(lightSourceShape)));
}

int main(int argc, char *argv[])
{
	try
	{
		std::unique_ptr<Scene> scene = std::make_unique<Scene>();
		buildScene(scene);

		int width = 640;
		int height = 480;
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

		Vec3 position(278.0f, 273.0f, -800);
		Vec3 target = Vec3(278.0f, 273.0f, 1.0f);
		Vec3 up = Vec3(0.0f, 1.0f, 0.0f);
		Camera camera(position, target, up, 60, width, height);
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
