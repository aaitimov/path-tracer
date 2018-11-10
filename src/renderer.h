#pragma once
#include <memory>
#include "camera.h"
#include "scene.h"
#include "image.h"

struct BRDFSample
{
	Ray reflected;
	Color brdf;
	double pdf;

	BRDFSample(Ray reflected, Color brdf, double pdf)
		: reflected(reflected), brdf(brdf), pdf(pdf){};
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

	Color tracePath(const Ray &ray) const;

	Color traceRay(const Ray &ray, unsigned maxDepth = 5) const;

	const Image &getImage() const;
};