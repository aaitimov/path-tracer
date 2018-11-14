#include <exception>
#include <algorithm>
#include <cmath>
#include "renderer.h"
#include "random.h"
#include "sample.h"

BRDFSample sampleDiffuseBrdf(const Material &material, float u1, float u2, const Ray &ray, const Vec3f &intersectionPoint, const Vec3f &normal)
{
	Vec3f sample = cosineWeightedHemisphereSample(u1, u2);
	Vec3f newDirection = sampleToWorldCoordinates(sample, normal);
	Ray reflected(intersectionPoint, newDirection);
	return BRDFSample(reflected, material.getColor() / M_PI, absDot(reflected.direction, normal) / M_PI * material.getKd());
}

BRDFSample sampleSpecularBrdf(const Material &material, const Ray &ray, const Vec3f &intersectionPoint, const Vec3f &normal)
{
	Ray reflected(intersectionPoint, normalize(ray.direction - normal * std::pow(dot(normal, ray.direction), material.getN()) * 2));
	return BRDFSample(reflected, material.getColor() / dot(reflected.direction, normal), material.getKs());
}

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.getWidth(), camera.getHeight())), m_camera(camera), m_scene(std::move(scene)) {}

void Renderer::render(unsigned nSamples)
{
	Random rng;
	m_image->forEach([&](unsigned x, unsigned y) {
		for (int i = 1; i <= nSamples; i++)
		{
			Ray ray = m_camera.generateRay(x + rng.nextFloat(), y + rng.nextFloat());

			Color c = tracePath(ray);
			m_image->setColor(x, y, (m_image->at(x, y) * (i - 1) + c) / i);
		}
	});
}

Color Renderer::tracePath(const Ray &cameraRay) const
{
	unsigned depth = 0;
	Random rng;

	Ray ray = cameraRay;

	Color color(0, 0, 0), coeff(1, 1, 1);

	bool specularReflection = false;

	while (true)
	{
		auto intersection = m_scene->getIntersection(ray);
		if (!intersection.has_value())
		{
			return color;
		}

		Vec3f intersectionPoint = ray.origin + ray.direction * intersection->t;
		const Vec3f &normal = intersection->normal;
		const Material &material = intersection->object.getMaterial();
		const Color &objectColor = material.getColor();

		// if (depth == 0 || specularReflection)
		// {
			color = color + coeff * intersection->emission;
		// }

		specularReflection = rng.nextFloat() <= material.getKs();

		float pdfl = 0.0f;
		// Light sampling
		if (!specularReflection)
		{
			const auto &randomLight = m_scene->chooseRandomLight();

			Ray lightRay;
			Color emission = randomLight.sampleEmission(*m_scene, intersectionPoint, normal, pdfl, lightRay);
			pdfl = pdfl / m_scene->numberOfLights();

			if (pdfl != 0.0f && !emission.isBlack())
			{
				Color brdf = objectColor / M_PI * absDot(lightRay.direction, normal);

				float pdfb = absDot(lightRay.direction, normal) / M_PI;

				if (pdfb != 0.0f && !brdf.isBlack())
				{
					float weight = pdfl  / (pdfb + pdfl);
					color = color + coeff * emission * brdf * weight / pdfl;
				}
			}
		}

		// BRDF sampling
		const BRDFSample &sample =
			specularReflection
				? sampleSpecularBrdf(material, ray, intersectionPoint, normal)
				: sampleDiffuseBrdf(material, rng.nextFloat(), rng.nextFloat(), ray, intersectionPoint, normal);
		ray = sample.reflected;
		coeff = coeff * sample.brdf * absDot(normal, ray.direction) / sample.pdf;

		// Russian roulette
		float p = std::max(coeff.r, std::max(coeff.g, coeff.b));
		if (depth > 3)
		{
			if (rng.nextFloat() > p)
			{
				return color;
			}
			coeff = coeff / p;
		}
		depth++;
	}
}

const Image &Renderer::getImage() const
{
	return *m_image;
}