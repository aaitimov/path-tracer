#pragma once
#include <memory>
#include <string>
#include "camera.h"
#include "environment.h"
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

/* Loads a glTF 2.0 scene, a `.gltf` or `.glb` file (loadGltfFile in gltf.h; what is read is in
 * docs/scene-format.md), and applies the command line's environment options to it
 * (applyEnvironmentOptions); if they name an environment map, the file's own image is not read.
 * Throws std::runtime_error, naming the file, for any other extension or a file it cannot load,
 * and for bad environment options. */
LoadedScene loadSceneFile(const std::string &path, const EnvironmentOptions &environment = {});
