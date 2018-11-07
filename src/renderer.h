#pragma once
#include <memory>
#include "camera.h"
#include "scene.h"
#include "random.h"
#include "image.h"

class Renderer
{
protected:
	Camera m_camera;
	Scene m_scene;
	std::unique_ptr<Image> m_image;

public:
	Renderer(Camera &camera, Scene &scene);
	
	void render(unsigned samples);

	std::unique_ptr<Image> getImage() const;
};