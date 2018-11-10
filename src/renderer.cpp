#include <exception>
#include <algorithm>
#include "renderer.h"
#include "random.h"
#include "sample.h"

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

BRDFSample sampleDiffuseBrdf(const Material &material, double u1, double u2, const Ray &ray, const Vec3 &intersectionPoint, const Vec3 &normal)
{
	Vec3 sample = cosineWeightedHemisphereSample(u1, u2);
	Vec3 newDirection = sampleToWorldCoordinates(sample, normal);
	Ray reflected(intersectionPoint, normalize(newDirection));
	return BRDFSample(reflected, material.getColor() / M_PI, dot(reflected.direction, normal) / M_PI * material.getKd());
}

BRDFSample sampleSpecularBrdf(const Material &material, const Ray &ray, const Vec3 &intersectionPoint, const Vec3 &normal)
{
	Ray reflected(intersectionPoint, normalize(ray.direction - normal * dot(normal, ray.direction) * 2));
	return BRDFSample(reflected, material.getColor() / dot(reflected.direction, normal), material.getKs());
}

Color Renderer::tracePath(const Ray &cameraRay) const
{
	unsigned depth = 0;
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
			if (depth == 0)
			{
				return material.getColor();
			}
			double pdfl = dot(ray.direction, ray.direction) /
						  (std::abs(dot(ray.direction * -1, normal)) * 9);
			double weight = std::min(1.0, pdfb / (pdfl + pdfb));

			const Color &emission = material.getEmission();
			color = color + coeff * emission * weight;
			return color;
		}

		bool sampleDiffuse = rng.nextDouble() < material.getKd();
		// Light sampling
		if (sampleDiffuse)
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
		const BRDFSample &sample =
			sampleDiffuse
				? sampleDiffuseBrdf(material, rng.nextDouble(), rng.nextDouble(), ray, intersectionPoint, normal)
				: sampleSpecularBrdf(material, ray, intersectionPoint, normal);
		ray = sample.reflected;
		pdfb = sample.pdf;
		coeff = coeff * sample.brdf * dot(normal, ray.direction) / sample.pdf;
		depth++;
	}
	return color;
}

Color Renderer::traceRay(const Ray &ray, unsigned maxDepth) const
{
	Color diffuse, specular;

	auto intersection = m_scene->getIntersection(ray);
	if (!intersection.has_value())
	{
		return Color();
	}

	Vec3 intersectionPoint = ray.origin + ray.direction * intersection->t;
	const Vec3 &normal = intersection->surface.getNormal();
	const Material &material = intersection->surface.getMaterial();
	const Color &objectColor = material.getColor();
	const LightSource &randomSource = m_scene->randomLightSource();

	if (intersection->lightSourceID >= 0)
	{
		return material.getColor();
	}

	LightSample sample = randomSource.sampleLight(intersectionPoint);
	if (dot(normal, sample.ray.direction) >= 0 && m_scene->isLightVisible(intersectionPoint, sample))
	{
		const Color &emission = sample.surface.getMaterial().getEmission();
		diffuse = objectColor * emission * dot(sample.ray.direction, normal);
		Ray reflected(intersectionPoint, normalize(ray.direction - normal * dot(normal, ray.direction) * 2));
		specular = emission * std::pow(dot(reflected.direction, ray.direction), 10);
	}

	return diffuse * material.getKd() + specular * material.getKs();
}

const Image &Renderer::getImage() const
{
	return *m_image;
}