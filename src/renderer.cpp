#include <iostream>
#include <fstream>
#include <ctime>
#include <string>
#include "renderer.h"
#include "random.h"

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.getWidth(), camera.getHeight())), m_camera(camera), m_scene(std::move(scene)) {}

void Renderer::render(unsigned nSamples)
{
	Random rng;
	m_image->forEach([&](unsigned x, unsigned y, const Color &color) {
		for (int i = 1; i <= nSamples; i++)
		{
			Ray r = m_camera.generateRay(x + rng.nextDouble(0.40, 0.60), y + rng.nextDouble(0.40, 0.60));

			auto intersection = m_scene->getIntersection(r);

			Color c(0, 0, 0);
			if (intersection.has_value())
			{
				c = intersection->surface.getMaterial().getColor();
			}
			m_image->setColor(x, y, (m_image->at(x, y) * (i - 1) + c) / i);
		}
	});
}

const Image &Renderer::getImage() const
{
	return *m_image;
}