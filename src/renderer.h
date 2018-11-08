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
	std::unique_ptr<Scene> m_scene;
	std::unique_ptr<Image> m_image;

public:
	Renderer(const Camera &camera, std::unique_ptr<Scene> scene);
	
	void render(unsigned samples);

	const Image& getImage() const;
};