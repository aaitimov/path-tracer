#pragma once
#include <memory>
#include "camera.h"
#include "scene.h"
#include "image.h"

struct BRDFSample
{
	Ray reflected;
	Color brdf;
	float pdf;

	BRDFSample(const Ray &reflected, const Color &brdf, float pdf)
		: reflected(reflected), brdf(brdf), pdf(pdf) {};
};

class Renderer
{
  protected:
	Camera m_camera;
	std::unique_ptr<Scene> m_scene;
	std::unique_ptr<Image> m_image;

  public:
	Renderer(const Camera &camera, std::unique_ptr<Scene> scene);

	void render(unsigned samples);

	Color radiance(const Ray &ray, int depth, Random &rng) const;

	Color tracePath(const Ray &ray) const;

	const Image &getImage() const;
};