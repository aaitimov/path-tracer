#include <iostream>
#include <fstream>
#include <ctime>
#include <string>
#include "renderer.h"

Renderer::Renderer(Camera &camera, Scene &scene)
	: m_image(std::make_unique<Image>(camera.getWidth(), camera.getHeight())), m_camera(camera), m_scene(scene) {}

void Renderer::render(unsigned samples)
{
	m_image->forEach([this](unsigned x, unsigned y, Color color) {
		Ray r = m_camera.generateRay(x, y);
	});
}

std::unique_ptr<Image> Renderer::getImage() const {
	return std::make_unique<Image>(m_image);
}