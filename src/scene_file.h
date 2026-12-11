#pragma once
#include <iosfwd>
#include <memory>
#include <string>
#include "camera.h"
#include "scene.h"

/* The camera as written in a scene file. The image size is chosen at render time, so it is not part
 * of it. */
struct CameraSettings
{
	Point3f position;
	Point3f target;
	Vec3f up{0.f, 1.f, 0.f};
	float fov = 40.f; /* vertical field of view in degrees */

	Camera makeCamera(unsigned width, unsigned height) const;
};

struct LoadedScene
{
	std::unique_ptr<Scene> scene;
	CameraSettings camera;
};

/*
 * Reads a JSON scene description (see docs/scene-format.md). Relative "obj" paths are resolved
 * against `baseDir`. Throws std::runtime_error with a message naming `source` and the offending
 * part of the file on any problem: bad JSON, unknown keys, a wrong type, an unknown material name,
 * a missing OBJ file, no light source.
 */
LoadedScene parseScene(std::istream &in, const std::string &source, const std::string &baseDir);

/* Opens `path` and parses it; OBJ paths are relative to the file's directory. A `.gltf` or `.glb`
 * file is read as glTF instead (loadGltfFile in gltf.h). */
LoadedScene loadSceneFile(const std::string &path);
