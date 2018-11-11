#include <exception>
#include <algorithm>
#include <cmath>
#include "renderer.h"
#include "random.h"
#include "sample.h"

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.getWidth(), camera.getHeight())), m_camera(camera), m_scene(std::move(scene)) {}

Color Renderer::radiance(const Ray &ray, int depth, Random &rng) const
{
	auto intersection = m_scene->getIntersection(ray);
	if (!intersection.has_value())
	{
		return Color();
	}

	Vec3 x = ray.origin + ray.direction * intersection->t,
		 n = intersection->surface.getNormal(),
		 nl = dot(n, ray.direction) < 0 ? n : n * -1;

	Color f = intersection->surface.getMaterial().getColor();

	double p = f.r > f.g && f.r > f.b ? f.r : f.g > f.b ? f.g : f.b; // max refl
	if (++depth > 5)
		if (rng.nextFloat() < p)
			f = f * (1 / p);
		else
			return intersection->surface.getMaterial().getEmission(); //R.R.

	double r1 = 2 * M_PI * rng.nextFloat(),
		   r2 = rng.nextFloat(),
		   r2s = sqrt(r2);

	Vec3 w = nl,
		 u = normalize(cross(fabs(w.x) > .1 ? Vec3(0, 1, 0) : Vec3(1, 0, 0), w)),
		 v = cross(w, u);

	Vec3 d = normalize(u * cos(r1) * r2s + v * sin(r1) * r2s + w * sqrt(1 - r2));
	return intersection->surface.getMaterial().getEmission() + f * radiance(Ray(x, d), depth, rng);
}

void Renderer::render(unsigned nSamples)
{
	Random rng;
	m_image->forEach([&](unsigned x, unsigned y) {
		for (int i = 1; i <= nSamples; i++)
		{
			Ray ray = m_camera.generateRay(x + rng.nextFloat(), y + rng.nextFloat());

			Color c = radiance(ray, 0, rng);
			m_image->setColor(x, y, (m_image->at(x, y) * (i - 1) + c) / i);
		}
	});
}

BRDFSample sampleDiffuseBrdf(const Material &material, float u1, float u2, const Ray &ray, const Vec3 &intersectionPoint, const Vec3 &normal)
{
	Vec3 sample = cosineWeightedHemisphereSample(u1, u2);
	Vec3 newDirection = sampleToWorldCoordinates(sample, normal);
	Ray reflected(intersectionPoint, newDirection);
	return BRDFSample(reflected, material.getColor() / M_PI, std::abs(dot(reflected.direction, normal)) / M_PI * material.getKd());
}

BRDFSample sampleSpecularBrdf(const Material &material, const Ray &ray, const Vec3 &intersectionPoint, const Vec3 &normal)
{
	Ray reflected(intersectionPoint, normalize(ray.direction - normal * std::pow(dot(normal, ray.direction), material.getN()) * 2));
	return BRDFSample(reflected, material.getColor() / dot(reflected.direction, normal), material.getKs());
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

		Vec3 intersectionPoint = ray.origin + ray.direction * intersection->t;
		const Vec3 &normal = intersection->surface.getNormal();
		const Material &material = intersection->surface.getMaterial();
		const Color &objectColor = material.getColor();

		if (intersection->lightSourceID >= 0)
		{
			if (depth == 0)
			{
				color = material.getColor();
			}
			else
			{
				const Color &emission = material.getEmission();
				color = color + coeff * emission;
			}
			break;
		}

		// Light sampling
		if (!specularReflection)
		{
			const LightSource &randomSource = m_scene->randomLightSource();

			LightSample sample = randomSource.sampleLight(intersectionPoint);
			if (dot(normal, sample.ray.direction) >= 0 && m_scene->isLightVisible(intersectionPoint, sample))
			{
				float pdfl = randomSource.pdf(sample.ray) / m_scene->getNumberOfLightSources();
				float weight = (pdfl * pdfl) / (pdfb + pdfl);

				Color brdf = objectColor / M_PI * std::abs(dot(sample.ray.direction, normal));
				pdfb = dot(sample.ray.direction, normal) / M_PI;
				const Color &emission = sample.surface.getMaterial().getEmission();
				color = color + coeff * emission * brdf * weight / pdfl;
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
		coeff = coeff * sample.brdf * std::abs(dot(normal, ray.direction)) / pdfb;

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