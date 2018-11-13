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
	float pdfb = 0;

	while (true)
	{
		auto intersection = m_scene->getIntersection(ray);
		if (!intersection.has_value())
		{
			break;
		}

		Vec3f intersectionPoint = ray.origin + ray.direction * intersection->t;
		const Vec3f &normal = intersection->surface.getNormal();
		const Material &material = intersection->surface.getMaterial();
		const Color &objectColor = material.getColor();

		if (intersection->lightID >= 0 && (depth == 0 || specularReflection))
		{
			const auto &light = m_scene->getLight(intersection->lightID);
			Color emission = light.emission(intersectionPoint);
			color = color + coeff * emission;
		}

		// Light sampling
		if (!specularReflection)
		{
			const unsigned lightID = m_scene->chooseRandomLight();
			const auto &randomLight = m_scene->getLight(lightID);
			float pdfl;

			Vec3f lightPoint = randomLight.samplePoint(pdfl);
			Ray lightRay(intersectionPoint, normalize(lightPoint - intersectionPoint));
			if (dot(normal, lightRay.direction) >= 0 && m_scene->isPointVisible(intersectionPoint, lightPoint))
			{
				Color brdf = objectColor / M_PI * absDot(lightRay.direction, normal);
				pdfb = dot(lightRay.direction, normal) / M_PI;
				Color emission = randomLight.emission(intersectionPoint);

				pdfl = pdfl / m_scene->numberOfLights();
				float weight = 1 / (pdfb + pdfl);
				color = color + coeff * emission * brdf * weight;
			}
		}

		// BRDF sampling
		specularReflection = rng.nextFloat() <= material.getKs();
		const BRDFSample &sample =
			specularReflection
				? sampleSpecularBrdf(material, ray, intersectionPoint, normal)
				: sampleDiffuseBrdf(material, rng.nextFloat(), rng.nextFloat(), ray, intersectionPoint, normal);
		ray = sample.reflected;
		pdfb = sample.pdf;
		coeff = coeff * sample.brdf * absDot(normal, ray.direction) / pdfb;

		// Russian roulette
		float p = std::max(coeff.r, std::max(coeff.g, coeff.b));
		if (depth > 3)
		{
			if (rng.nextFloat() > p)
			{
				break;
			}
			coeff = coeff / p;
		}
		depth++;
	}
	return color;
}

const Image &Renderer::getImage() const
{
	return *m_image;
}