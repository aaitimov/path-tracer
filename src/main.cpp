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
	Material wallMaterials[] = {
		Material(Color(0.50, 0.05, 0.05), DIFFUSE, Color()), //Left
		Material(Color(0.75, 0.75, 0.75), DIFFUSE, Color()), //Back
		Material(Color(0.05, 0.50, 0.05), DIFFUSE, Color()), //Right
		Material(Color(0.05, 0.05, 0.05), DIFFUSE, Color()), //Front
		Material(Color(0.75, 0.75, 0.75), DIFFUSE, Color()), //Bottom
		Material(Color(0.75, 0.75, 0.75), DIFFUSE, Color()), //Top
	};

	Vec3 wallsVertices[8] = {
		Vec3(-5, -5, 16),
		Vec3(-5, -5, -11),
		Vec3(-5, 5, 16),
		Vec3(-5, 5, -11),
		Vec3(5, -5, -11),
		Vec3(5, 5, -11),
		Vec3(5, -5, 16),
		Vec3(5, 5, 16)};
	std::unique_ptr<TriangleMesh> walls =
		TriangleMesh::Builder()
			.addTriangle(wallsVertices[0], wallsVertices[1], wallsVertices[2], wallMaterials[0])
			.addTriangle(wallsVertices[2], wallsVertices[1], wallsVertices[3], wallMaterials[0])
			.addTriangle(wallsVertices[1], wallsVertices[4], wallsVertices[3], wallMaterials[1])
			.addTriangle(wallsVertices[3], wallsVertices[4], wallsVertices[5], wallMaterials[1])
			.addTriangle(wallsVertices[4], wallsVertices[6], wallsVertices[5], wallMaterials[2])
			.addTriangle(wallsVertices[5], wallsVertices[6], wallsVertices[7], wallMaterials[2])
			.addTriangle(wallsVertices[6], wallsVertices[0], wallsVertices[7], wallMaterials[3])
			.addTriangle(wallsVertices[7], wallsVertices[0], wallsVertices[2], wallMaterials[3])
			.addTriangle(wallsVertices[0], wallsVertices[6], wallsVertices[1], wallMaterials[4])
			.addTriangle(wallsVertices[6], wallsVertices[4], wallsVertices[1], wallMaterials[4])
			.addTriangle(wallsVertices[2], wallsVertices[3], wallsVertices[7], wallMaterials[5])
			.addTriangle(wallsVertices[7], wallsVertices[3], wallsVertices[5], wallMaterials[5])
			.build();
	Material boxMaterial(Color(0.0, 0.10, 0.25), DIFFUSE, Color());

	Vec3 boxVertices[8] = {
		Vec3(0.5, -5, -6.0),
		Vec3(3.0, -5, -7.0),
		Vec3(4.0, -5, -4.5),
		Vec3(1.5, -5, -3.5),
		Vec3(0.5, 1, -6.0),
		Vec3(1.5, 1, -3.5),
		Vec3(4.0, 1, -4.5),
		Vec3(3.0, 1, -7.0)

	};
	std::unique_ptr<TriangleMesh> box =
		TriangleMesh::Builder()
			.addTriangle(boxVertices[0], boxVertices[1], boxVertices[2], boxMaterial) //Bottom
			.addTriangle(boxVertices[2], boxVertices[3], boxVertices[0], boxMaterial) //Bottom
			.addTriangle(boxVertices[4], boxVertices[5], boxVertices[6], boxMaterial) //Top
			.addTriangle(boxVertices[6], boxVertices[7], boxVertices[4], boxMaterial) //Top
			.addTriangle(boxVertices[2], boxVertices[1], boxVertices[7], boxMaterial) //Right
			.addTriangle(boxVertices[7], boxVertices[6], boxVertices[2], boxMaterial) //Right
			.addTriangle(boxVertices[1], boxVertices[0], boxVertices[4], boxMaterial) //Back
			.addTriangle(boxVertices[4], boxVertices[7], boxVertices[1], boxMaterial) //Back
			.addTriangle(boxVertices[4], boxVertices[0], boxVertices[3], boxMaterial) //Left
			.addTriangle(boxVertices[3], boxVertices[5], boxVertices[4], boxMaterial) //Left
			.addTriangle(boxVertices[3], boxVertices[2], boxVertices[6], boxMaterial) //Front
			.addTriangle(boxVertices[6], boxVertices[5], boxVertices[3], boxMaterial) //Front
			.build();

	scene->addObject(std::move(box));

	Material lightSourceMaterial = Material(Color(), DIFFUSE, Color(1, 1, 1));
	std::unique_ptr<TriangleMesh> lightSourceShape =
		TriangleMesh::Builder()
			.addTriangle(Vec3(1, 4.99, -5), Vec3(-1, 4.99, -5), Vec3(-1, 4.99, -7), lightSourceMaterial)
			.addTriangle(Vec3(-1, 4.99, -7), Vec3(1, 4.99, -7), Vec3(1, 4.99, -5), lightSourceMaterial)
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

		int width = 1024;
		int height = 768;
		int samples = 0;

		std::cout << "Enter number of samples per pixel:" << std::endl;
		while (std::cin >> samples)
		{
			if (samples > 0)
			{
				break;
			}
			std::cout << "Number of mutations must be greater than zero." << std::endl;
		}

		Vec3 position(0, 0, 15);
		Vec3 target = Vec3(0, 0, -1);
		Vec3 up = Vec3(0, 1, 0);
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
