#pragma once
#include "camera.h"
#include "scene.h"

/* Populates the scene with the standard Cornell box: walls, two blocks and a ceiling area light. */
void buildCornellBox(Scene &scene);

/* The camera used for the standard Cornell box view. */
Camera cornellBoxCamera(unsigned width, unsigned height);
