#pragma once
#include <memory>
#include "camera.h"
#include "scene.h"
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

	Color tracePath(const Ray& ray) const;

	Color traceRay(const Ray& ray) const;

	const Image& getImage() const;
};