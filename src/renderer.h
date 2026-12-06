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

/* Samples the diffuse lobe: cosine-weighted direction about the normal. */
BRDFSample sampleDiffuseBrdf(const Material &material, float u1, float u2, const Ray &ray, const Vec3f &intersectionPoint, const Vec3f &normal);

/* Perfect mirror reflection of the ray about the normal (the normal must face the ray). */
BRDFSample sampleSpecularBrdf(const Material &material, const Ray &ray, const Vec3f &intersectionPoint, const Vec3f &normal);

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
