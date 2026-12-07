#pragma once
#include "camera.h"
#include "scene.h"
#include "scene_file.h"

/* Populates the scene with the standard Cornell box: walls, two blocks and a ceiling area light. */
void buildCornellBox(Scene &scene);

/* The same room with the short block replaced by two mirror spheres. */
void buildCornellBoxMirrorSpheres(Scene &scene);

/* The camera used for the standard Cornell box view. */
Camera cornellBoxCamera(unsigned width, unsigned height);

/* The same camera as settings, for code that picks the image size later. */
CameraSettings cornellBoxCameraSettings();
