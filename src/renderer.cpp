#include <iostream>
#include <fstream>
#include <ctime>
#include <string>
#include "renderer.h"

#include <iostream>

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.getWidth(), camera.getHeight())), m_camera(camera), m_scene(std::move(scene)) {}

void Renderer::render(unsigned samples)
{
	m_image->forEach([this](unsigned x, unsigned y, const Color& color) {
		Ray r = m_camera.generateRay(x, y);

		auto intersection = m_scene->getIntersection(r);

		Color c(0, 0, 0);
		if (intersection.has_value())
		{
			c = intersection->surface.getMaterial().getColor();
		}
		m_image->setColor(x, y, c);
	});
}

const Image &Renderer::getImage() const
{
	return *m_image;
}