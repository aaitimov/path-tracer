#include <iostream>
#include <fstream>
#include <ctime>
#include <string>
#include <exception>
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
			Ray ray = m_camera.generateRay(x + rng.nextDouble(), y + rng.nextDouble());

			Color c = tracePath(ray);
			m_image->setColor(x, y, (m_image->at(x, y) * (i - 1) + c) / i);
		}
	});
}

Color Renderer::tracePath(const Ray &cameraRay) const
{
	int depth = 0;
	Random rng;

	Ray ray = cameraRay;

	Color color(0, 0, 0);
	Color coeff(1, 1, 1);

	double pdfb = 0;

	while (true)
	{
		auto intersection = m_scene->getIntersection(ray);
		if (!intersection.has_value())
		{
			return color;
		}

		Vec3 intersectionPoint = ray.origin + ray.direction * intersection->t;
		const Vec3 &normal = intersection->surface.getNormal();
		const Material &material = intersection->surface.getMaterial();
		const Color &objectColor = material.getColor();

		if (intersection->lightSourceID >= 0)
		{
			double pdfl = dot(ray.direction, ray.direction) /
						  (std::abs(dot(ray.direction * -1, normal)) * 9);
			double weight = 1;

			if (depth > 1 && pdfb != 1)
			{
				weight = pdfb / (pdfl + pdfb);
			}
			const Color &emission = material.getEmission();
			color = color + coeff * emission * weight;
			return color;
		}

		// Light sampling
		if (material.getBRDFType() == DIFFUSE)
		{
			const LightSource &randomSource = m_scene->randomLightSource();

			LightSample sample = randomSource.sampleLight(intersectionPoint);
			if (dot(normal, sample.ray.direction) >= 0 && m_scene->isLightVisible(intersectionPoint, sample))
			{
				double pdfl = randomSource.pdf(sample.ray) / m_scene->getNumberOfLightSources();
				Color emission = sample.surface.getMaterial().getEmission();
				pdfb = dot(sample.ray.direction, normal) / M_PI;
				double weight = pdfl / (pdfb + pdfl);
				color = color + coeff * emission * dot(sample.ray.direction, normal) * (weight / pdfl) * objectColor / M_PI;
			}
		}

		// Russian roulette
		double p = std::max(objectColor.r, std::max(objectColor.g, objectColor.b));
		if (depth > 5)
		{
			if (rng.nextDouble() < p)
			{
				pdfb = pdfb * p;
			}
			else
			{
				return color;
			}
		}

		//BRDF sampling
		const BRDFSample &sample = material.sampleBRDF(rng.nextDouble(), rng.nextDouble(), ray, intersectionPoint, normal);
		ray = sample.reflected;
		pdfb = sample.pdf;
		coeff = coeff * sample.brdf * dot(normal, ray.direction) / sample.pdf;
		depth++;
	}
	return color;
}

Color Renderer::traceRay(const Ray &cameraRay) const
{
	Ray ray = cameraRay;
	auto intersection = m_scene->getIntersection(ray);
	if (!intersection.has_value())
	{
		return Color();
	}

	Vec3 intersectionPoint = ray.origin + ray.direction * intersection->t;
	const Vec3 &normal = intersection->surface.getNormal();
	const Material &material = intersection->surface.getMaterial();
	const Color &objectColor = material.getColor();

	if (intersection->lightSourceID >= 0)
	{
		return material.getEmission();
	}

	if (material.getBRDFType() == DIFFUSE)
	{
		const LightSource &randomSource = m_scene->randomLightSource();

		LightSample sample = randomSource.sampleLight(intersectionPoint);
		if (dot(normal, sample.ray.direction) >= 0 && m_scene->isLightVisible(intersectionPoint, sample))
		{
			const Color &emission = sample.surface.getMaterial().getEmission();
			return objectColor * emission;
		}
		else
		{
			return objectColor * Color(0.1, 0.1, 0.1);
		}
	}
	else
	{
		throw std::runtime_error("Specular reflection in ray-tracing is not supported yet");
	}
}

const Image &Renderer::getImage() const
{
	return *m_image;
}