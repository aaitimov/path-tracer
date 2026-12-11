#include "scene_file.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include "gltf.h"

Camera CameraSettings::makeCamera(unsigned width, unsigned height) const
{
	return Camera(position, target, up, fov, width, height);
}

LoadedScene loadSceneFile(const std::string &path, const EnvironmentOptions &environment)
{
	std::string extension = std::filesystem::u8path(path).extension().u8string();
	std::transform(extension.begin(), extension.end(), extension.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (extension != ".gltf" && extension != ".glb")
	{
		throw std::runtime_error(path + ": not a glTF file (.gltf or .glb); scenes are glTF 2.0 "
										"(docs/scene-format.md)");
	}
	LoadedScene loaded = loadGltfFile(path, !environment.path.empty());
	applyEnvironmentOptions(*loaded.scene, environment);
	return loaded;
}
