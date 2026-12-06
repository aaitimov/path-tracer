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
	float pdf = absDot(reflected.direction, normal) / M_PI * material.getKd();
	// float pdf = M_2_PI;
	return BRDFSample(reflected, material.getColor() / M_PI, pdf);
}

BRDFSample sampleSpecularBrdf(const Material &material, const Ray &ray, const Vec3f &intersectionPoint, const Vec3f &normal)
{
	// Perfect mirror. The BRDF of a delta lobe is colour / |cos| so that the path tracer's
	// brdf * |cos| / pdf weight is colour / ks; the cosine is clamped so a grazing hit cannot give an
	// infinite value (its |cos| factor then drives the weight to zero instead of NaN).
	constexpr float kMinCosine = 1e-6f;
	Ray reflected(intersectionPoint, glm::reflect(ray.direction, normal));
	float cosine = std::max(absDot(reflected.direction, normal), kMinCosine);
	return BRDFSample(reflected, material.getColor() / cosine, material.getKs());
}

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.getWidth(), camera.getHeight())), m_camera(camera), m_scene(std::move(scene))
{
}

void Renderer::render(unsigned nSamples)
{
	Random rng;
	m_image->forEach([&](unsigned x, unsigned y) {
		// Seed per pixel so the result does not depend on which thread renders it, or when.
		Random::seedForPixel(x, y);
		for (unsigned i = 1; i <= nSamples; i++)
		{
			// Sequenced explicitly: the evaluation order of function arguments is unspecified, which
			// would make images differ between compilers.
			float jitterX = rng.nextFloat();
			float jitterY = rng.nextFloat();
			Ray ray = m_camera.generateRay(x + jitterX, y + jitterY);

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

	Color color(0.f, 0.f, 0.f);
	Color throughput(1.f, 1.f, 1.f);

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

		if (depth == 0 || specularReflection)
		{
			color = color + throughput * intersection->emission;
		}

		specularReflection = rng.nextFloat() < material.getKs();

		float lightPdf = 0.0f;
		// Light sampling
		if (!specularReflection && m_scene->numberOfLights() > 0)
		{
			const auto &randomLight = m_scene->chooseRandomLight();

			Ray lightRay;
			Color emission = randomLight.sampleEmission(*m_scene, intersectionPoint, normal, lightPdf, lightRay);
			lightPdf = lightPdf / m_scene->numberOfLights();

			if (lightPdf > 0.0f && !emission.isBlack())
			{
				Color brdf = objectColor / M_PI * absDot(lightRay.direction, normal);

				// float brdfPdf = M_2_PI;
				float brdfPdf = absDot(lightRay.direction, normal) / M_PI;

				if (brdfPdf > 0.0f && !brdf.isBlack())
				{
					color = color + throughput * emission * brdf / lightPdf;
				}
			}
		}

		// BRDF sampling
		const BRDFSample &sample =
			specularReflection
				? sampleSpecularBrdf(material, ray, intersectionPoint, normal)
				: sampleDiffuseBrdf(material, rng.nextFloat(), rng.nextFloat(), ray, intersectionPoint, normal);
		ray = sample.reflected;
		throughput = throughput * sample.brdf * absDot(normal, ray.direction) / sample.pdf;

		// Russian roulette
		float p = std::max(throughput.r, std::max(throughput.g, throughput.b));
		if (depth > 3)
		{
			if (rng.nextFloat() > p)
			{
				return color;
			}
			throughput = throughput / p;
		}
		depth++;
	}
}

const Image &Renderer::getImage() const
{
	return *m_image;
}
