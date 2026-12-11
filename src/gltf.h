#pragma once
#include <cstddef>
#include <string>
#include "scene_file.h"

/*
 * Reads a glTF 2.0 scene (`.gltf` with its files, or `.glb`) with cgltf: the meshes of the default
 * scene with their vertex normals and texture coordinates, the materials (see
 * docs/scene-format.md, "glTF files"), base colour, metallic-roughness, normal and emissive
 * textures, the first perspective camera, and point and directional lights (KHR_lights_punctual).
 * Without a camera, one is placed to see the whole scene; without any light (nor a material that
 * glows all over), the sky is a uniform white.
 *
 * Throws std::runtime_error with a message naming `path` on any problem: a file that cannot be
 * read or is not glTF, missing buffers or images, no triangles. With skipEnvironmentImage, the
 * environment map's image in the scene's extras is not read (another replaces it), only its
 * intensity and rotation.
 */
LoadedScene loadGltfFile(const std::string &path, bool skipEnvironmentImage = false);

/* The number of bytes base64 text decodes to, with or without its '=' padding. (Exposed for
 * testing.) */
std::size_t base64DecodedSize(const std::string &base64);
