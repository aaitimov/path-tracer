#pragma once
#include <memory>
#include <string>
#include "camera.h"
#include "scene.h"
#include "scene_file.h"

/* The scenes under scenes/, loaded as the renderer loads them. */
inline LoadedScene loadSceneByName(const std::string &name)
{
	return loadSceneFile(std::string(PT_SCENES_DIR) + "/" + name + ".gltf");
}

inline std::unique_ptr<Scene> cornellBoxScene()
{
	return std::move(loadSceneByName("cornell").scene);
}

inline std::unique_ptr<Scene> cornellBoxMirrorSpheresScene()
{
	return std::move(loadSceneByName("cornell-mirror-spheres").scene);
}

inline Camera cornellBoxCamera(unsigned width, unsigned height)
{
	return loadSceneByName("cornell").camera.makeCamera(width, height);
}
