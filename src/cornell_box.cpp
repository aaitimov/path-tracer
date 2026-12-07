#include "cornell_box.h"
#include "light.h"
#include "objects.h"

namespace
{
/* The white diffuse material of the blocks and of the back wall, floor and ceiling. */
Material whiteDiffuse()
{
	return Material(Color(1.f, 1.f, 1.f), 1.f, 1);
}

void addShortBlock(Scene &scene)
{
	const Material blockMaterial = whiteDiffuse();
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
	scene.addObject(std::move(shortBlock));
}

void addTallBlock(Scene &scene)
{
	const Material blockMaterial = whiteDiffuse();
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
	scene.addObject(std::move(tallBlock));
}

/* The walls, floor, ceiling and the ceiling area light. */
void addWallsAndLight(Scene &scene)
{
	// Material leftWallMaterial(Color(0.75f, 0.25f, 0.25f), 1.f, 1);
	// Material rightWallMaterial(Color(0.25f, 0.25f, 0.75f), 1.f, 1);
	Material leftWallMaterial(Color(0.67f, 0.025f, 0.025f), 1.f, 1);
	Material rightWallMaterial(Color(0.025f, 0.236f, 0.025f), 1.f, 1);
	const Material whiteMaterial = whiteDiffuse();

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

	Material lightSourceMaterial = Material(Color(1.f, 1.f, 1.f), 1.0, 1);
	std::unique_ptr<TriangleMesh> lightSourceShape =
		TriangleMesh::Builder()
			.addTriangle(Vec3f(343.0f, 548.8f, 332.0f), Vec3f(213.0f, 548.8f, 332.0f), Vec3f(213.0f, 548.8f, 227.0f), lightSourceMaterial)
			.addTriangle(Vec3f(213.0f, 548.8f, 227.0f), Vec3f(343.0f, 548.8f, 227.0f), Vec3f(343.0f, 548.8f, 332.0f), lightSourceMaterial)
			.build();

	scene.addObject(std::move(walls));

	// Vec3f lightPoint(278.f, 548.5f, 279.5f);
	// float intensity = lengthSquared(lightPoint - Vec3f(278.f, 0, 279.5f));
	// scene.addLightSource(std::unique_ptr<Light>(new PointLight(lightPoint, Color(1.0f, 1.0f, 1.0f), intensity)));

	scene.addLightSource(std::unique_ptr<Light>(new AreaLight(std::move(lightSourceShape), Color(1.f, 1.f, 1.f) * 10)));
	// scene.addLightSource(std::unique_ptr<Light>(new AreaLight(std::move(lightSourceShape), Color(1.f, .67f, .21f) * 7)));
}
} // namespace

void buildCornellBox(Scene &scene)
{
	// The order the objects are added in is kept from the original single function.
	addShortBlock(scene);
	addTallBlock(scene);
	addWallsAndLight(scene);
}

void buildCornellBoxMirrorSpheres(Scene &scene)
{
	addTallBlock(scene);

	// Two perfect mirrors standing on the floor where the short block was (it covers x 82-290, z 65-272).
	const float radius = 55.f;
	const Material mirror(Color(0.95f, 0.95f, 0.95f), 0.f, 1);
	scene.addSphere(Sphere(Vec3f(135.f, radius, 115.f), radius, mirror));
	scene.addSphere(Sphere(Vec3f(240.f, radius, 225.f), radius, mirror));

	addWallsAndLight(scene);
}

CameraSettings cornellBoxCameraSettings()
{
	CameraSettings settings;
	settings.position = Vec3f(278.0f, 273.0f, -800.0f);
	settings.target = Vec3f(278.0f, 273.0f, 0.0f);
	settings.up = Vec3f(0.0f, 1.0f, 0.0f);
	settings.fov = 39.5f;
	return settings;
}

Camera cornellBoxCamera(unsigned width, unsigned height)
{
	return cornellBoxCameraSettings().makeCamera(width, height);
}
