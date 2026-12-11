#pragma once
#include <array>
#include <vector>
#include <glm/glm.hpp>
#include "objects.h"
#include "scene.h"

/* Meshes the tests build in code. */

// A sphere of triangles (an octahedron, each face split into 4^levels) with smooth normals: the
// direction from the centre at each vertex. Leaning normals across each face, so every hit reads
// and interpolates the shading data.
inline void addSmoothSphere(Scene &scene, const Point3f &centre, float radius, MaterialId material)
{
	std::vector<std::array<Vec3f, 3>> faces;
	const Vec3f x(1.f, 0.f, 0.f), y(0.f, 1.f, 0.f), z(0.f, 0.f, 1.f);
	for (const Vec3f &sx : {x, -x})
	{
		for (const Vec3f &sy : {y, -y})
		{
			for (const Vec3f &sz : {z, -z})
			{
				// Counter-clockwise seen from outside.
				const bool flip = (sx.x * sy.y * sz.z) < 0.f;
				faces.push_back(flip ? std::array<Vec3f, 3>{sx, sz, sy}
									 : std::array<Vec3f, 3>{sx, sy, sz});
			}
		}
	}
	for (int level = 0; level < 3; ++level)
	{
		std::vector<std::array<Vec3f, 3>> finer;
		for (const auto &[a, b, c] : faces)
		{
			const Vec3f ab = glm::normalize(a + b), bc = glm::normalize(b + c),
						ca = glm::normalize(c + a);
			finer.push_back({a, ab, ca});
			finer.push_back({ab, b, bc});
			finer.push_back({ca, bc, c});
			finer.push_back({ab, bc, ca});
		}
		faces = finer;
	}
	std::vector<Triangle> triangles;
	std::vector<TriangleShading> shading;
	for (const auto &[a, b, c] : faces)
	{
		triangles.emplace_back(centre + radius * a, centre + radius * b, centre + radius * c,
							   material);
		shading.emplace_back(
			std::array<Normal3f, 3>{a, b, c},
			std::array<TexCoord, 3>{TexCoord(0.f), TexCoord(1.f, 0.f), TexCoord(0.f, 1.f)});
	}
	scene.addMesh(triangles, shading);
}
