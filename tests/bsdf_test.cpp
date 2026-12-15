#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <random>
#include <stdexcept>

#include "bsdf.h"
#include "geometry.h"
#include "material.h"

namespace
{
// Mirror reflection of an incoming direction about a unit normal.
Vec3f mirror(const Vec3f &d, const Vec3f &n)
{
	return d - n * (2.f * dot(d, n));
}

// The standard material at its two ends: a metal, and a dielectric (a diffuse base under a coat).
Material metal(const Color &color, float roughness)
{
	return Material::standard(color, 1.f, roughness);
}

Material coated(const Color &color, float roughness)
{
	return Material::standard(color, 0.f, roughness);
}

// The sample for a ray that arrives travelling along `d` at a surface with the given normal.
BsdfSample sampleFor(const Material &material, const Vec3f &d, const Vec3f &normal, float u1 = 0.3f,
					 float u2 = 0.6f)
{
	return sampleBsdf(material, -d, normal, u1, u2, 0.f, true);
}
} // namespace

TEST_CASE("a smooth metal (roughness 0) reflects about the normal, nearly like a mirror")
{
	// Not a perfect mirror: the GGX lobe keeps a minimum width, alpha = 0.001 (ggxAlpha in
	// shaders/bsdf.slang). The half vector tilts by about alpha * sqrt(u1 / (1 - u1)), and the
	// reflection twice that: under a hundredth of a radian for u1 up to 0.95.
	for (const Vec3f &normal : {Vec3f(0.f, 1.f, 0.f), normalize(Vec3f(1.f, 2.f, 0.5f))})
	{
		const Vec3f incoming[] = {normalize(Vec3f(1.f, -1.f, 0.f)),
								  normalize(Vec3f(0.3f, -2.f, 0.5f)),
								  normalize(Vec3f(-0.3f, -1.f, 0.1f))};
		const Material material = metal(Color(0.8f, 0.8f, 0.8f), 0.f);
		for (const Vec3f &d : incoming)
		{
			if (dot(d, normal) >= 0.f)
			{
				continue;
			}
			for (const float u1 : {0.05f, 0.5f, 0.95f})
			{
				const BsdfSample s = sampleFor(material, d, normal, u1, 0.7f);
				CHECK(dot(s.direction, mirror(d, normal)) > 0.99995f);
				CHECK_FALSE(s.isDelta);
			}
		}
	}
}

TEST_CASE("a smooth metal's sample weight is its colour, plus Fresnel's rise at grazing angles")
{
	// The path tracer's throughput update is f * |cos| / pdf: for a smooth metal, the Fresnel
	// reflectance (the colour head on) times the masking term G1, both close to 1 away from
	// grazing.
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material material = metal(Color(0.8f, 0.4f, 0.2f), 0.f);
	const BsdfSample head = sampleFor(material, Vec3f(0.f, -1.f, 0.f), normal);
	const Color w = head.f * (absDot(normal, head.direction) / head.pdf);
	CHECK(w.r == doctest::Approx(0.8f).epsilon(1e-3));
	CHECK(w.g == doctest::Approx(0.4f).epsilon(1e-3));
	CHECK(w.b == doctest::Approx(0.2f).epsilon(1e-3));
	const BsdfSample angled = sampleFor(material, normalize(Vec3f(1.f, -1.f, 0.2f)), normal);
	const Color v = angled.f * (absDot(normal, angled.direction) / angled.pdf);
	CHECK(v.b > 0.2f);
	CHECK(v.b < 0.21f);
}

TEST_CASE("grazing hits on a smooth metal give finite values and a bounded path weight")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material material = metal(Color(1.f, 0.5f, 0.25f), 0.f);
	for (float y : {-1e-8f, -1e-6f, -1e-3f, -0.05f})
	{
		const BsdfSample s = sampleFor(material, normalize(Vec3f(1.f, y, 0.f)), normal);
		const Color weight = s.f * (absDot(normal, s.direction) / s.pdf);
		CAPTURE(y);
		CHECK(std::isfinite(s.pdf));
		CHECK(std::isfinite(s.f.r));
		CHECK(s.f.r >= 0.f);
		// The path weight stays finite and at most 1 (Fresnel rises to 1 at grazing angles).
		CHECK(std::isfinite(weight.r));
		CHECK(std::isfinite(weight.b));
		CHECK(weight.r <= 1.0001f);
		CHECK(weight.b <= 1.0001f);
	}
}

TEST_CASE("diffuse sampling returns the Lambertian BRDF and a cosine pdf")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material material = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	const BsdfSample s = sampleFor(material, Vec3f(0.f, -1.f, 0.f), normal);
	const float cosine = dot(s.direction, normal);
	CHECK(cosine > 0.f);
	CHECK(s.f.r == doctest::Approx(0.5f / 3.14159265f).epsilon(1e-4));
	CHECK(s.pdf == doctest::Approx(cosine / 3.14159265f).epsilon(1e-4));
	CHECK_FALSE(s.isDelta);
}

TEST_CASE(
	"diffuse sampling never returns a direction in the surface plane, even for u1 at the top of its range")
{
	// With u1 = 1 (or the largest float below 1) the sample used to lie exactly in the tangent
	// plane: cos = 0, so pdf = 0 and the path tracer's f * cos / pdf became NaN, which turned a
	// pixel black.
	const Material material = Material::diffuse(Color(0.8f, 0.8f, 0.8f));
	const Vec3f normal(0.f, 1.f, 0.f);
	const float belowOne = std::nextafter(1.f, 0.f);
	for (float u1 : {1.f, belowOne, 0.9999f, 0.f})
	{
		for (float u2 : {0.f, 0.25f, 0.5f, 0.99f})
		{
			CAPTURE(u1);
			CAPTURE(u2);
			const BsdfSample s = sampleFor(material, Vec3f(0.f, -1.f, 0.f), normal, u1, u2);
			CHECK(std::isfinite(s.pdf));
			CHECK(s.pdf > 0.f);
			CHECK(dot(s.direction, normal) > 0.f);
		}
	}
}

TEST_CASE("bsdf: sampleBsdf, evalBsdf and pdfBsdf agree with each other for diffuse")
{
	// What sampleBsdf returns for a direction must equal what evalBsdf and pdfBsdf say about that
	// same direction, whatever the normal; MIS will rely on it.
	const Material material = Material::diffuse(Color(0.7f, 0.5f, 0.3f));
	std::mt19937 gen(42);
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	std::uniform_real_distribution<float> signedUnit(-1.f, 1.f);
	for (int i = 0; i < 500; ++i)
	{
		const Vec3f normal = normalize(Vec3f(signedUnit(gen), signedUnit(gen), signedUnit(gen)));
		const Vec3f wo = normal; // the incoming side; diffuse does not depend on it
		const BsdfSample s = sampleBsdf(material, wo, normal, unit(gen), unit(gen), 0.f, true);
		const Color f = evalBsdf(material, s.direction, wo, normal, true);
		CHECK(f.r == doctest::Approx(s.f.r).epsilon(1e-4));
		CHECK(f.g == doctest::Approx(s.f.g).epsilon(1e-4));
		CHECK(f.b == doctest::Approx(s.f.b).epsilon(1e-4));
		CHECK(pdfBsdf(material, s.direction, wo, normal, true) ==
			  doctest::Approx(s.pdf).epsilon(1e-4));
	}
}

TEST_CASE("bsdf: diffuse below the surface, and glass, a delta lobe")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f wo = normal;
	const Material diffuse = Material::diffuse(Color(1.f, 1.f, 1.f));
	const Vec3f below = normalize(Vec3f(1.f, -1.f, 0.f));
	CHECK(evalBsdf(diffuse, below, wo, normal, true).isBlack());
	CHECK(pdfBsdf(diffuse, below, wo, normal, true) == 0.f);

	const Material glass = Material::glass(Color(1.f, 1.f, 1.f), 1.5f);
	const Vec3f above = normalize(Vec3f(1.f, 1.f, 0.f));
	CHECK(isDelta(glass));
	CHECK_FALSE(isDelta(diffuse));
	CHECK(evalBsdf(glass, above, wo, normal, true).isBlack());
	CHECK(pdfBsdf(glass, above, wo, normal, true) == 0.f);
}

TEST_CASE("standard: specular scales the coat, and without it the surface is Lambertian")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Color color(0.7f, 0.5f, 0.3f);
	CHECK(Material::diffuse(color).specular() == 0.f);
	CHECK(Material::diffuse(color).type() == Material::Type::Standard);
	CHECK(Material::standard(color, 0.f, 0.5f).specular() == 1.f);
	CHECK_THROWS_AS(Material::standard(color, 0.f, 0.5f).withSpecular(1.5f), std::invalid_argument);
	CHECK_THROWS_AS(Material::standard(color, 0.f, 0.5f).withSpecular(std::nanf("")),
					std::invalid_argument);
	CHECK_THROWS_AS(Material::glass(color, 1.5f).withSpecular(0.f), std::invalid_argument);
	std::mt19937 gen(5);
	std::uniform_real_distribution<float> signedUnit(-1.f, 1.f);
	for (int i = 0; i < 200; ++i)
	{
		const Vec3f wi =
			normalize(Vec3f(signedUnit(gen), std::abs(signedUnit(gen)) + 0.01f, signedUnit(gen)));
		const Vec3f wo =
			normalize(Vec3f(signedUnit(gen), std::abs(signedUnit(gen)) + 0.01f, signedUnit(gen)));
		// Specular 0, at any roughness: exactly colour / pi, with a cosine pdf.
		for (const float roughness : {0.f, 0.3f, 1.f})
		{
			const Material matt = coated(color, roughness).withSpecular(0.f);
			const Color f = evalBsdf(matt, wi, wo, normal, true);
			CHECK(f.r == doctest::Approx(0.7f / 3.14159265f).epsilon(1e-5));
			CHECK(f.b == doctest::Approx(0.3f / 3.14159265f).epsilon(1e-5));
			CHECK(pdfBsdf(matt, wi, wo, normal, true) ==
				  doctest::Approx(wi.y / 3.14159265f).epsilon(1e-5));
		}
		// In between, more coat as specular grows (to within a hair: the base is divided by what
		// the coat leaves it on average, which grows with specular too), and the metal does not
		// care.
		const Color half = evalBsdf(coated(color, 0.3f).withSpecular(0.5f), wi, wo, normal, true);
		const Color full = evalBsdf(coated(color, 0.3f), wi, wo, normal, true);
		const Color none = evalBsdf(coated(color, 0.3f).withSpecular(0.f), wi, wo, normal, true);
		CHECK(half.r <= std::max(full.r, none.r) * 1.001f);
		CHECK(half.r >= std::min(full.r, none.r) * 0.999f);
		const Color m1 = evalBsdf(metal(color, 0.3f), wi, wo, normal, true);
		const Color m2 = evalBsdf(metal(color, 0.3f).withSpecular(0.f), wi, wo, normal, true);
		CHECK(m1.g == m2.g);
	}
}

TEST_CASE("bsdf: the average sample weight of a diffuse surface is its colour")
{
	// The estimate of the reflected share of the light, the mean of f * cos / pdf over samples, is
	// the albedo (here the colour), whatever the surface orientation.
	const Material material = Material::diffuse(Color(0.8f, 0.4f, 0.2f));
	const Vec3f normal = normalize(Vec3f(0.2f, 1.f, -0.4f));
	std::mt19937 gen(7);
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	Color sum(0.f, 0.f, 0.f);
	const int n = 20000;
	for (int i = 0; i < n; ++i)
	{
		const BsdfSample s = sampleBsdf(material, normal, normal, unit(gen), unit(gen), 0.f, true);
		sum = sum + s.f * (absDot(normal, s.direction) / s.pdf);
	}
	CHECK(sum.r / n == doctest::Approx(0.8f).epsilon(1e-3));
	CHECK(sum.g / n == doctest::Approx(0.4f).epsilon(1e-3));
	CHECK(sum.b / n == doctest::Approx(0.2f).epsilon(1e-3));
}

TEST_CASE("metal: the pdf is a density that matches the sampler")
{
	// The share of samples that end up above the surface must equal the integral of the pdf over
	// the upper hemisphere. It ties together the sampled distribution, the normalisation of GGX
	// and the change of variables from the half vector to the direction.
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f wo = normalize(Vec3f(std::sin(0.7f), std::cos(0.7f), 0.f));
	for (float roughness : {0.4f, 0.7f, 1.f})
	{
		const Material material = metal(Color(1.f, 1.f, 1.f), roughness);
		std::mt19937 gen(11);
		std::uniform_real_distribution<float> unit(0.f, 1.f);
		const int n = 300000;
		int valid = 0;
		double integral = 0.0;
		for (int i = 0; i < n; ++i)
		{
			const BsdfSample s =
				sampleBsdf(material, wo, normal, unit(gen), unit(gen), unit(gen), true);
			valid += !s.f.isBlack();
			// A uniformly random direction on the upper hemisphere (density 1 / 2 pi).
			const float cosT = unit(gen);
			const float sinT = std::sqrt(1.f - cosT * cosT);
			const float phi = unit(gen) * 6.2831853f;
			const Vec3f wi(sinT * std::cos(phi), cosT, sinT * std::sin(phi));
			integral += pdfBsdf(material, wi, wo, normal, true);
		}
		integral *= 6.2831853 / n;
		CAPTURE(roughness);
		CHECK(static_cast<double>(valid) / n == doctest::Approx(integral).epsilon(0.02));
		CHECK(integral <= 1.01);
	}
}

TEST_CASE("metal: the BRDF is reciprocal, and zero below the surface")
{
	const Vec3f normal = normalize(Vec3f(0.1f, 1.f, -0.2f));
	std::mt19937 gen(3);
	std::uniform_real_distribution<float> signedUnit(-1.f, 1.f);
	const Material material = metal(Color(0.9f, 0.6f, 0.3f), 0.4f);
	int checked = 0;
	for (int i = 0; i < 2000; ++i)
	{
		const Vec3f a = normalize(Vec3f(signedUnit(gen), signedUnit(gen), signedUnit(gen)));
		const Vec3f b = normalize(Vec3f(signedUnit(gen), signedUnit(gen), signedUnit(gen)));
		const Color ab = evalBsdf(material, a, b, normal, true);
		const Color ba = evalBsdf(material, b, a, normal, true);
		CHECK(ab.r == doctest::Approx(ba.r).epsilon(1e-3));
		CHECK(ab.g == doctest::Approx(ba.g).epsilon(1e-3));
		checked += !ab.isBlack();
		if (dot(a, normal) <= 0.f || dot(b, normal) <= 0.f)
		{
			CHECK(ab.isBlack());
		}
	}
	CHECK(checked > 100);
}

TEST_CASE("metal: a white metal reflects all the light, at every roughness and angle")
{
	// The mean of f * cos / pdf over samples is the share of the light reflected. The GGX lobe
	// alone reflects light that bounces once off the microfacets (at roughness 1 and normal
	// incidence 1 - ln 2, 31%: scripts/make_ggx_albedo.py checks it); the multiple-scattering lobe
	// gives back the rest (Kulla and Conty), up to the error of interpolating its tables (0.2%;
	// 0.7% at cos 0.05, nearer grazing than tested here).
	const Vec3f normal(0.f, 1.f, 0.f);
	for (float roughness : {0.1f, 0.3f, 0.6f, 1.f})
	{
		for (float cosO : {1.f, 0.5f, 0.15f})
		{
			const Material material = metal(Color(1.f, 1.f, 1.f), roughness);
			const Vec3f wo(std::sqrt(1.f - cosO * cosO), cosO, 0.f);
			std::mt19937 gen(5);
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			double sum = 0.0;
			const int n = 200000;
			for (int i = 0; i < n; ++i)
			{
				const BsdfSample s =
					sampleBsdf(material, wo, normal, unit(gen), unit(gen), unit(gen), true);
				sum += s.f.r * absDot(normal, s.direction) / s.pdf;
			}
			CAPTURE(roughness);
			CAPTURE(cosO);
			CHECK(sum / n == doctest::Approx(1.0).epsilon(0.005));
		}
	}
}

TEST_CASE("metal: the samples follow the pdf, band by band")
{
	// Stronger than comparing totals: the share of samples in each band of cosines must equal the
	// integral of the pdf over that band. At roughness 0.75 and a grazing wo the
	// multiple-scattering lobe takes many of the samples, so a sampler that does not follow its
	// shape shows.
	const Vec3f normal(0.f, 1.f, 0.f);
	for (float cosO : {0.9f, 0.3f})
	{
		const Material material = metal(Color(1.f, 1.f, 1.f), 0.75f);
		const Vec3f wo(std::sqrt(1.f - cosO * cosO), cosO, 0.f);
		std::mt19937 gen(17);
		std::uniform_real_distribution<float> unit(0.f, 1.f);
		constexpr int bands = 8;
		const int n = 400000;
		std::array<double, bands> sampled{};
		std::array<double, bands> integrated{};
		for (int i = 0; i < n; ++i)
		{
			const BsdfSample s =
				sampleBsdf(material, wo, normal, unit(gen), unit(gen), unit(gen), true);
			const float cosS = dot(normal, s.direction);
			if (!s.f.isBlack() && cosS > 0.f)
				sampled[std::min(bands - 1, static_cast<int>(cosS * bands))] += 1.0 / n;
			// A uniformly random direction on the upper hemisphere (density 1 / 2 pi).
			const float cosT = unit(gen);
			const float sinT = std::sqrt(1.f - cosT * cosT);
			const float phi = unit(gen) * 6.2831853f;
			const Vec3f wi(sinT * std::cos(phi), cosT, sinT * std::sin(phi));
			integrated[std::min(bands - 1, static_cast<int>(cosT * bands))] +=
				pdfBsdf(material, wi, wo, normal, true) * 6.2831853 / n;
		}
		CAPTURE(cosO);
		for (int b = 0; b < bands; ++b)
		{
			CAPTURE(b);
			// The two estimates' noise stays below 0.002 here; sampling the multiple-scattering
			// lobe by the cosine alone, against its pdf's (1 - E) * cos, is off by 0.0055.
			CHECK(std::abs(sampled[b] - integrated[b]) < 0.003);
		}
	}
}

TEST_CASE("metal: Fresnel brightens grazing reflections, and the colour tints them")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material material = metal(Color(0.9f, 0.5f, 0.1f), 0.3f);
	// Mirror configuration (wi and wo symmetric about the normal), so the half vector is the normal
	// and everything but Fresnel and masking is the same; compare a steep and a grazing pair.
	const Vec3f steepOut = normalize(Vec3f(0.2f, 1.f, 0.f));
	const Vec3f steepIn = normalize(Vec3f(-0.2f, 1.f, 0.f));
	const Vec3f grazingOut = normalize(Vec3f(4.f, 1.f, 0.f));
	const Vec3f grazingIn = normalize(Vec3f(-4.f, 1.f, 0.f));
	const Color steep = evalBsdf(material, steepIn, steepOut, normal, true);
	const Color grazing = evalBsdf(material, grazingIn, grazingOut, normal, true);
	// The Fresnel factor alone rises towards 1 for every channel, most for the darkest channel.
	CHECK(steep.r > steep.g);
	CHECK(steep.g > steep.b);
	CHECK((grazing.b / grazing.r) > (steep.b / steep.r));
}

TEST_CASE("metal: sampling never gives NaN or an unbounded weight, even at extremes")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const float belowOne = std::nextafter(1.f, 0.f);
	for (float roughness : {0.02f, 0.5f, 1.f})
	{
		const Material material = metal(Color(1.f, 0.8f, 0.6f), roughness);
		for (const Vec3f &wo :
			 {normal, normalize(Vec3f(1.f, 0.01f, 0.f)), normalize(Vec3f(1.f, 1.f, 1.f))})
		{
			for (float u1 : {0.f, 0.2f, 0.5f, belowOne, 1.f})
			{
				for (float u2 : {0.f, 0.3f, 0.99f})
				{
					for (float u3 : {0.f, 0.5f, belowOne})
					{
						const BsdfSample s = sampleBsdf(material, wo, normal, u1, u2, u3, true);
						CAPTURE(roughness);
						CAPTURE(u1);
						CAPTURE(u2);
						CAPTURE(u3);
						CHECK(std::isfinite(s.pdf));
						CHECK(s.pdf > 0.f);
						const float weight = s.f.r * absDot(normal, s.direction) / s.pdf;
						CHECK(std::isfinite(weight));
						// Each lobe's samples weigh at most its share of the light over its
						// probability, and the multiple-scattering lobe is picked at most half the
						// time (ggxMultipleChoice), so no weight exceeds 2: no fireflies.
						CHECK(weight <= 2.001f);
					}
				}
			}
		}
	}
}

// ---- Plastic: a coloured diffuse base under a white glossy coat.

namespace
{
// The albedo (share of the light reflected) of a material for light leaving along `wo`, by
// integrating f * cos over uniformly random directions of the upper hemisphere. It does not use
// the sampler, so it can be compared with the sampler's own estimate.
double albedoByIntegration(const Material &material, const Vec3f &wo, const Vec3f &normal, int n)
{
	std::mt19937 gen(21);
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	double sum = 0.0;
	for (int i = 0; i < n; ++i)
	{
		const float cosT = unit(gen);
		const float sinT = std::sqrt(1.f - cosT * cosT);
		const float phi = unit(gen) * 6.2831853f;
		const Vec3f wi(sinT * std::cos(phi), cosT, sinT * std::sin(phi));
		sum += evalBsdf(material, wi, wo, normal, true).g * cosT;
	}
	return sum * 6.2831853 / n;
}
} // namespace

TEST_CASE("dielectric: the pdf is a density that matches the sampler")
{
	// Same check as for glossy: the share of samples above the surface equals the integral of the
	// pdf. For plastic the diffuse half always lands above the surface, so the integral is close
	// to 1 but not above it.
	const Vec3f normal(0.f, 1.f, 0.f);
	for (float theta : {0.1f, 0.7f, 1.3f})
	{
		const Vec3f wo = normalize(Vec3f(std::sin(theta), std::cos(theta), 0.f));
		for (float roughness : {0.3f, 1.f})
		{
			const Material material = coated(Color(0.8f, 0.2f, 0.2f), roughness);
			std::mt19937 gen(11);
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			const int n = 300000;
			int valid = 0;
			double integral = 0.0;
			for (int i = 0; i < n; ++i)
			{
				const BsdfSample s =
					sampleBsdf(material, wo, normal, unit(gen), unit(gen), 0.f, true);
				valid += !s.f.isBlack();
				const float cosT = unit(gen);
				const float sinT = std::sqrt(1.f - cosT * cosT);
				const float phi = unit(gen) * 6.2831853f;
				const Vec3f wi(sinT * std::cos(phi), cosT, sinT * std::sin(phi));
				integral += pdfBsdf(material, wi, wo, normal, true);
			}
			integral *= 6.2831853 / n;
			CAPTURE(theta);
			CAPTURE(roughness);
			CHECK(static_cast<double>(valid) / n == doctest::Approx(integral).epsilon(0.02));
			CHECK(integral <= 1.01);
			CHECK(integral > 0.7);
		}
	}
}

TEST_CASE("dielectric: the BRDF is reciprocal, and zero below the surface")
{
	const Vec3f normal = normalize(Vec3f(0.1f, 1.f, -0.2f));
	std::mt19937 gen(3);
	std::uniform_real_distribution<float> signedUnit(-1.f, 1.f);
	const Material material = coated(Color(0.9f, 0.6f, 0.3f), 0.4f);
	int checked = 0;
	for (int i = 0; i < 2000; ++i)
	{
		const Vec3f a = normalize(Vec3f(signedUnit(gen), signedUnit(gen), signedUnit(gen)));
		const Vec3f b = normalize(Vec3f(signedUnit(gen), signedUnit(gen), signedUnit(gen)));
		const Color ab = evalBsdf(material, a, b, normal, true);
		const Color ba = evalBsdf(material, b, a, normal, true);
		CHECK(ab.r == doctest::Approx(ba.r).epsilon(1e-3));
		CHECK(ab.g == doctest::Approx(ba.g).epsilon(1e-3));
		checked += !ab.isBlack();
		if (dot(a, normal) <= 0.f || dot(b, normal) <= 0.f)
		{
			CHECK(ab.isBlack());
			CHECK(pdfBsdf(material, a, b, normal, true) == 0.f);
		}
	}
	CHECK(checked > 100);
}

TEST_CASE("dielectric: a white plastic reflects all the light, at every roughness and angle")
{
	// The albedo, from the sampler's weights and from direct integration of the BRDF (which must
	// agree), is 1: the base gets exactly the light the coat does not reflect, including what a
	// rough coat's single bounce loses (#136).
	const Vec3f normal(0.f, 1.f, 0.f);
	for (float theta : {0.f, 0.8f, 1.4f})
	{
		const Vec3f wo = normalize(Vec3f(std::sin(theta), std::cos(theta), 0.f));
		for (float roughness : {0.1f, 0.4f, 1.f})
		{
			const Material material = coated(Color(1.f, 1.f, 1.f), roughness);
			std::mt19937 gen(5);
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			double sum = 0.0;
			const int n = 200000;
			for (int i = 0; i < n; ++i)
			{
				const BsdfSample s =
					sampleBsdf(material, wo, normal, unit(gen), unit(gen), 0.f, true);
				sum += s.f.g * absDot(normal, s.direction) / s.pdf;
			}
			const double albedo = sum / n;
			CAPTURE(theta);
			CAPTURE(roughness);
			CHECK(albedo == doctest::Approx(1.0).epsilon(0.005));
			if (roughness >= 0.4f)
			{
				// A broad lobe is easy to integrate by uniform sampling.
				CHECK(albedo == doctest::Approx(albedoByIntegration(material, wo, normal, 400000))
									.epsilon(0.03));
			}
		}
	}
}

TEST_CASE("dielectric: the highlight is white and the base carries the colour")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material red = coated(Color(0.8f, 0.1f, 0.1f), 0.2f);
	const Material black = coated(Color(0.f, 0.f, 0.f), 0.2f);
	// Mirror configuration: the coat's highlight is at its peak.
	const Vec3f wo = normalize(Vec3f(0.5f, 1.f, 0.f));
	const Vec3f mirrorIn = normalize(Vec3f(-0.5f, 1.f, 0.f));
	const Color coat = evalBsdf(black, mirrorIn, wo, normal, true);
	CHECK(coat.r > 1.f); // a sharp, bright peak
	CHECK(coat.r == doctest::Approx(coat.g).epsilon(1e-4));
	CHECK(coat.r == doctest::Approx(coat.b).epsilon(1e-4));
	// Away from the highlight the base shows: red, with the coat adding nothing noticeable.
	const Vec3f away = normalize(Vec3f(0.6f, 1.f, 0.7f));
	const Color base = evalBsdf(red, away, wo, normal, true);
	CHECK(base.r > 5.f * base.g);
	CHECK(base.g == doctest::Approx(base.b).epsilon(1e-3));
	// The highlight of the red plastic is the coat plus the dim red base: still nearly grey, not
	// red.
	const Color peak = evalBsdf(red, mirrorIn, wo, normal, true);
	CHECK(peak.g > 0.9f * coat.g);
	CHECK(peak.r < 1.1f * peak.g);
}

TEST_CASE("dielectric: the coat takes more of the light at grazing angles")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material white = coated(Color(1.f, 1.f, 1.f), 0.3f);
	const Material black = coated(Color(0.f, 0.f, 0.f), 0.3f);
	const auto diffusePart = [&](const Vec3f &wi, const Vec3f &wo) {
		return evalBsdf(white, wi, wo, normal, true).g - evalBsdf(black, wi, wo, normal, true).g;
	};
	const float full = 1.f / 3.14159265f;
	// Straight on, the coat reflects 4% going in and going out, and the base is divided by the
	// 91.4% the coat leaves it on average (Eavg is 0.086 for a smooth coat, 1/21 of the way from
	// 0.04 to 1): about 1.008.
	const Vec3f up(0.f, 1.f, 0.f);
	CHECK(diffusePart(up, up) == doctest::Approx(full * 0.96f * 0.96f / 0.914f).epsilon(0.01));
	// At a grazing angle the coat reflects more of the light (a rough coat less than a smooth one
	// would, as its microfacets hide each other) and the base gets less.
	const Vec3f grazing = normalize(Vec3f(30.f, 1.f, 0.f));
	CHECK(diffusePart(up, grazing) < 0.75f * diffusePart(up, up));
}

TEST_CASE("dielectric: sampling never gives NaN or an unbounded weight, even at extremes")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const float belowOne = std::nextafter(1.f, 0.f);
	for (float roughness : {0.02f, 0.5f, 1.f})
	{
		const Material material = coated(Color(1.f, 0.8f, 0.6f), roughness);
		for (const Vec3f &wo :
			 {normal, normalize(Vec3f(1.f, 0.01f, 0.f)), normalize(Vec3f(1.f, 1.f, 1.f))})
		{
			for (float u1 : {0.f, 0.2f, 0.25f, 0.5f, 0.75f, belowOne, 1.f})
			{
				for (float u2 : {0.f, 0.3f, 0.99f})
				{
					const BsdfSample s = sampleBsdf(material, wo, normal, u1, u2, 0.f, true);
					CAPTURE(roughness);
					CAPTURE(u1);
					CAPTURE(u2);
					CHECK(std::isfinite(s.pdf));
					CHECK(s.pdf > 0.f);
					const float weight = s.f.r * absDot(normal, s.direction) / s.pdf;
					CHECK(std::isfinite(weight));
					// Each lobe is picked at least a quarter of the time, so a weight is at most
					// four times the largest weight of a single lobe.
					CHECK(weight <= 4.f);
				}
			}
		}
	}
}

namespace
{
// A glass sample for light leaving towards `wo`, at a surface whose normal faces `wo`'s side.
BsdfSample glassSample(const Material &material, const Vec3f &wo, float u1, bool frontFace = true)
{
	return sampleBsdf(material, glm::normalize(wo), Vec3f(0.f, 0.f, 1.f), u1, 0.5f, 0.f, frontFace);
}

// What sampleBsdf's sample multiplies the path's light by.
Color weightOf(const BsdfSample &s)
{
	return s.f * (std::abs(s.direction.z) / s.pdf);
}
} // namespace

TEST_CASE("glass: head on, 4% reflects and the rest goes straight through")
{
	// Fresnel at normal incidence for an IOR of 1.5: ((1.5 - 1) / (1.5 + 1))^2 = 0.04.
	const Material glass = Material::glass(Color(1.f, 0.9f, 0.8f), 1.5f);
	REQUIRE(isDelta(glass));
	const BsdfSample through = glassSample(glass, Vec3f(0.f, 0.f, 1.f), 0.05f);
	CHECK(through.direction.z == doctest::Approx(-1.f));
	const BsdfSample back = glassSample(glass, Vec3f(0.f, 0.f, 1.f), 0.03f);
	CHECK(back.direction.z == doctest::Approx(1.f));
	for (const BsdfSample &s : {through, back})
	{
		CHECK(s.isDelta);
		const Color w = weightOf(s); // the probabilities match the weights: the colour either way
		CHECK(w.r == doctest::Approx(1.f));
		CHECK(w.b == doctest::Approx(0.8f));
	}
}

TEST_CASE("glass: refraction follows Snell's law, both ways")
{
	const Material glass = Material::glass(Color(1.f, 1.f, 1.f), 1.5f);
	const float sin45 = std::sqrt(0.5f);
	// Into the glass at 45 degrees: sin t = sin 45 / 1.5. u1 = 0.9 is above the reflectance (5%).
	const BsdfSample in = glassSample(glass, Vec3f(-sin45, 0.f, sin45), 0.9f, true);
	CHECK(in.direction.x == doctest::Approx(sin45 / 1.5f));
	CHECK(in.direction.z < 0.f);
	// Out of it at 20 degrees: sin t = 1.5 sin 20.
	const float sin20 = std::sin(20.f * 3.14159265f / 180.f);
	const BsdfSample out =
		glassSample(glass, Vec3f(-sin20, 0.f, std::sqrt(1.f - sin20 * sin20)), 0.9f, false);
	CHECK(out.direction.x == doctest::Approx(1.5f * sin20));
	CHECK(out.direction.z < 0.f);
}

TEST_CASE("glass: from inside past the critical angle, all the light reflects")
{
	// The critical angle for 1.5 is about 41.8 degrees; at 60 nothing can leave.
	const Material glass = Material::glass(Color(1.f, 1.f, 1.f), 1.5f);
	const float sin60 = std::sqrt(3.f) / 2.f;
	for (const float u1 : {0.f, 0.5f, 0.999f})
	{
		const BsdfSample s = glassSample(glass, Vec3f(-sin60, 0.f, 0.5f), u1, false);
		CHECK(s.direction.x == doctest::Approx(sin60));
		CHECK(s.direction.z == doctest::Approx(0.5f));
	}
}

TEST_CASE("glass: with an IOR of 1 nothing reflects and nothing bends")
{
	const Material glass = Material::glass(Color(1.f, 1.f, 1.f), 1.f);
	const Vec3f wo = glm::normalize(Vec3f(-0.6f, 0.3f, 0.5f));
	for (const bool frontFace : {true, false})
	{
		const BsdfSample s = glassSample(glass, wo, 0.f, frontFace);
		CHECK(s.direction.x == doctest::Approx(-wo.x));
		CHECK(s.direction.y == doctest::Approx(-wo.y));
		CHECK(s.direction.z == doctest::Approx(-wo.z));
	}
}

TEST_CASE("thin glass: light passes straight through, or reflects off both sides together")
{
	// Head on, each side reflects r = 0.04; with the light bouncing between them the pane reflects
	// r + (1 - r)^2 r / (1 - r^2) = 2r / (1 + r), about 0.0769.
	const Material pane = Material::thinGlass(Color(1.f, 1.f, 1.f), 1.5f);
	REQUIRE(isDelta(pane));
	CHECK(pane.type() == Material::Type::ThinGlass);
	CHECK(glassSample(pane, Vec3f(0.f, 0.f, 1.f), 0.075f).direction.z == doctest::Approx(1.f));
	CHECK(glassSample(pane, Vec3f(0.f, 0.f, 1.f), 0.079f).direction.z == doctest::Approx(-1.f));
	// At an angle it does not bend, from either side.
	const Vec3f wo = glm::normalize(Vec3f(-0.6f, 0.3f, 0.5f));
	for (const bool frontFace : {true, false})
	{
		const BsdfSample s = glassSample(pane, wo, 0.9f, frontFace);
		CHECK(s.direction.x == doctest::Approx(-wo.x));
		CHECK(s.direction.z == doctest::Approx(-wo.z));
		CHECK(weightOf(s).g == doctest::Approx(1.f));
	}
}

TEST_CASE("glass: the IOR must be in [1, 4]")
{
	CHECK_THROWS_AS(Material::glass(Color(1.f, 1.f, 1.f), 0.9f), std::invalid_argument);
	CHECK_THROWS_AS(Material::thinGlass(Color(1.f, 1.f, 1.f), 4.5f), std::invalid_argument);
	CHECK(Material::glass(Color(1.f, 1.f, 1.f), 1.33f).ior() == 1.33f);
}

TEST_CASE("standard: metallic and roughness must be in [0, 1]")
{
	const Color white(1.f, 1.f, 1.f);
	CHECK_NOTHROW(Material::standard(white, 0.f, 0.f));
	CHECK_NOTHROW(Material::standard(white, 1.f, 1.f));
	CHECK_THROWS_AS(Material::standard(white, -0.1f, 0.5f), std::invalid_argument);
	CHECK_THROWS_AS(Material::standard(white, 1.1f, 0.5f), std::invalid_argument);
	CHECK_THROWS_AS(Material::standard(white, 0.5f, 1.1f), std::invalid_argument);
	CHECK_THROWS_AS(Material::standard(white, std::nanf(""), 0.5f), std::invalid_argument);
	CHECK_THROWS_AS(Material::standard(white, 0.5f, std::nanf("")), std::invalid_argument);
	const Material m = Material::standard(white, 0.25f, 0.5f);
	CHECK(m.type() == Material::Type::Standard);
	CHECK(m.metallic() == 0.25f);
	CHECK(m.roughness() == 0.5f);
	CHECK_FALSE(isDelta(m));
	CHECK_THROWS_AS(Material::glass(white, 1.5f).withMetallicRoughness(0), std::invalid_argument);
}

TEST_CASE("standard: between metallic 0 and 1, a blend of the two")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Color color(0.9f, 0.5f, 0.2f);
	const float roughness = 0.4f;
	const Material plastic = coated(color, roughness);
	const Material glossy = metal(color, roughness);
	std::mt19937 gen(9);
	std::uniform_real_distribution<float> signedUnit(-1.f, 1.f);
	for (int i = 0; i < 200; ++i)
	{
		const Vec3f wi =
			normalize(Vec3f(signedUnit(gen), std::abs(signedUnit(gen)), signedUnit(gen)));
		const Vec3f wo =
			normalize(Vec3f(signedUnit(gen), std::abs(signedUnit(gen)), signedUnit(gen)));
		const Color fp = evalBsdf(plastic, wi, wo, normal, true);
		const Color fg = evalBsdf(glossy, wi, wo, normal, true);
		const float pp = pdfBsdf(plastic, wi, wo, normal, true);
		const float pg = pdfBsdf(glossy, wi, wo, normal, true);
		for (const float m : {0.f, 0.3f, 1.f})
		{
			const Material standard = Material::standard(color, m, roughness);
			const Color f = evalBsdf(standard, wi, wo, normal, true);
			CHECK(f.r == doctest::Approx((1.f - m) * fp.r + m * fg.r).epsilon(1e-4));
			CHECK(f.b == doctest::Approx((1.f - m) * fp.b + m * fg.b).epsilon(1e-4));
			CHECK(pdfBsdf(standard, wi, wo, normal, true) ==
				  doctest::Approx((1.f - m) * pp + m * pg).epsilon(1e-4));
		}
	}
}

TEST_CASE("standard: the pdf matches the sampler, and no more light leaves than arrives")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	for (float theta : {0.2f, 1.1f})
	{
		const Vec3f wo = normalize(Vec3f(std::sin(theta), std::cos(theta), 0.f));
		for (float roughness : {0.f, 0.5f, 1.f})
		{
			const Material material = Material::standard(Color(1.f, 1.f, 1.f), 0.5f, roughness);
			std::mt19937 gen(13);
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			const int n = 200000;
			int valid = 0;
			double integral = 0.0;
			double albedo = 0.0;
			for (int i = 0; i < n; ++i)
			{
				const BsdfSample s =
					sampleBsdf(material, wo, normal, unit(gen), unit(gen), unit(gen), true);
				REQUIRE(std::isfinite(s.pdf));
				REQUIRE(std::isfinite(s.f.g));
				valid += !s.f.isBlack();
				albedo += s.f.g * absDot(normal, s.direction) / s.pdf;
				const float cosT = unit(gen);
				const float sinT = std::sqrt(1.f - cosT * cosT);
				const float phi = unit(gen) * 6.2831853f;
				integral +=
					pdfBsdf(material, Vec3f(sinT * std::cos(phi), cosT, sinT * std::sin(phi)), wo,
							normal, true);
			}
			integral *= 6.2831853 / n;
			albedo /= n;
			CAPTURE(theta);
			CAPTURE(roughness);
			CHECK(albedo <= 1.001);
			CHECK(albedo > 0.4);
			if (roughness >= 0.5f)
			{
				// Sharp lobes are too narrow for uniform sampling to integrate their pdf.
				CHECK(static_cast<double>(valid) / n == doctest::Approx(integral).epsilon(0.02));
			}
		}
	}
}

TEST_CASE("rough glass: the pdf and f match the sampler, the pdf is the sampler's density, and "
		  "white glass keeps all the light")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const float kSteep = 0.26f; // cos(75 degrees)
	for (bool frontFace : {true, false})
	{
		for (float theta : {0.1f, 0.7f, 1.3f})
		{
			const Vec3f wo = normalize(Vec3f(std::sin(theta), std::cos(theta), 0.f));
			for (float roughness : {0.2f, 0.5f, 0.9f})
			{
				const Material material = Material::glass(Color(1.f, 1.f, 1.f), 1.5f, roughness);
				REQUIRE_FALSE(isDelta(material));
				std::mt19937 gen(29);
				std::uniform_real_distribution<float> unit(0.f, 1.f);
				const int n = 200000;
				int valid = 0;
				int reflected = 0;
				int steep = 0; // valid samples more than 15 degrees away from the surface
				double integral = 0.0;
				double albedo = 0.0;
				for (int i = 0; i < n; ++i)
				{
					const BsdfSample s = sampleBsdf(material, wo, normal, unit(gen), unit(gen),
													unit(gen), frontFace);
					REQUIRE(std::isfinite(s.pdf));
					REQUIRE(std::isfinite(s.f.g));
					CHECK_FALSE(s.isDelta);
					if (!s.f.isBlack())
					{
						++valid;
						reflected += dot(s.direction, normal) > 0.f;
						steep += absDot(normal, s.direction) > kSteep;
						if (i % 50 == 0)
						{
							const Color f = evalBsdf(material, s.direction, wo, normal, frontFace);
							CHECK(f.g == doctest::Approx(s.f.g).epsilon(1e-3));
							CHECK(pdfBsdf(material, s.direction, wo, normal, frontFace) ==
								  doctest::Approx(s.pdf).epsilon(1e-3));
						}
					}
					albedo += s.f.g * absDot(normal, s.direction) / s.pdf;
					// A uniformly random direction on the whole sphere away from the surface
					// (density 1 / (4 pi (1 - kSteep))): rough glass sends light to both sides.
					// Near the surface the pdf of light refracted out of the glass has a sharp peak
					// (many microfacet normals bend light to nearly grazing), which uniform
					// directions would integrate too noisily.
					const float c = kSteep + (1.f - kSteep) * unit(gen);
					const float cosT = unit(gen) < 0.5f ? c : -c;
					const float sinT = std::sqrt(1.f - cosT * cosT);
					const float phi = unit(gen) * 6.2831853f;
					integral +=
						pdfBsdf(material, Vec3f(sinT * std::cos(phi), cosT, sinT * std::sin(phi)),
								wo, normal, frontFace);
				}
				integral *= 4.0 * 3.14159265 * (1.0 - kSteep) / n;
				albedo /= n;
				CAPTURE(frontFace);
				CAPTURE(theta);
				CAPTURE(roughness);
				// White glass keeps all the light: the lobes are scaled by 1 / E, which gives back
				// the light that bounces between microfacets (#136); to within the tables'
				// interpolation.
				CHECK(albedo == doctest::Approx(1.0).epsilon(0.015));
				if (roughness >= 0.5f)
				{
					// Sharp lobes are too narrow for uniform sampling to integrate their pdf.
					CHECK(static_cast<double>(steep) / n ==
						  doctest::Approx(integral).epsilon(0.03));
				}
				// From outside, most light goes in; from inside, past the critical angle (41.8
				// degrees for 1.5) most of it reflects back.
				if (frontFace)
				{
					CHECK(reflected < valid / 2);
				}
			}
		}
	}
}

TEST_CASE("rough glass: white glass keeps all the light at other indices of refraction too")
{
	// Water and diamond, from outside and from inside: the tables cover the index too.
	const Vec3f normal(0.f, 1.f, 0.f);
	for (const float ior : {1.33f, 2.4f})
	{
		for (const bool frontFace : {true, false})
		{
			for (const float theta : {0.f, 0.7f, 1.4f})
			{
				const Vec3f wo = normalize(Vec3f(std::sin(theta), std::cos(theta), 0.f));
				for (const float roughness : {0.3f, 1.f})
				{
					const Material material = Material::glass(Color(1.f, 1.f, 1.f), ior, roughness);
					std::mt19937 gen(31);
					std::uniform_real_distribution<float> unit(0.f, 1.f);
					double albedo = 0.0;
					const int n = 100000;
					for (int i = 0; i < n; ++i)
					{
						const BsdfSample s = sampleBsdf(material, wo, normal, unit(gen), unit(gen),
														unit(gen), frontFace);
						albedo += s.f.g * absDot(normal, s.direction) / s.pdf;
					}
					CAPTURE(ior);
					CAPTURE(frontFace);
					CAPTURE(theta);
					CAPTURE(roughness);
					CHECK(albedo / n == doctest::Approx(1.0).epsilon(0.02));
				}
			}
		}
	}
}

TEST_CASE("rough glass: nearly smooth, it refracts close to Snell's direction")
{
	// Into glass of index 1.5 at 45 degrees: sin(t) = sin(45) / 1.5.
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f wo = normalize(Vec3f(1.f, 1.f, 0.f));
	const float sinT = std::sin(0.785398f) / 1.5f;
	const Vec3f snell(-sinT, -std::sqrt(1.f - sinT * sinT), 0.f);
	const Material material = Material::glass(Color(1.f, 1.f, 1.f), 1.5f, 0.06f);
	std::mt19937 gen(3);
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	int refracted = 0;
	for (int i = 0; i < 1000; ++i)
	{
		const BsdfSample s =
			sampleBsdf(material, wo, normal, unit(gen), unit(gen), unit(gen), true);
		if (dot(s.direction, normal) < 0.f && !s.f.isBlack())
		{
			++refracted;
			CHECK(dot(s.direction, snell) > 0.995f); // within about 6 degrees
		}
	}
	CHECK(refracted > 900); // about 95% refracts at 45 degrees
}

TEST_CASE("rough glass: at roughness 0.0316 and below it is smooth glass, with delta lobes")
{
	for (float roughness : {0.f, 0.03f})
	{
		CAPTURE(roughness);
		const Material material = Material::glass(Color(1.f, 1.f, 1.f), 1.5f, roughness);
		CHECK(isDelta(material));
		const BsdfSample s = sampleFor(material, normalize(Vec3f(0.3f, -1.f, 0.f)),
									   Vec3f(0.f, 1.f, 0.f), 0.9f, 0.5f);
		CHECK(s.isDelta);
	}
	CHECK_FALSE(isDelta(Material::glass(Color(1.f, 1.f, 1.f), 1.5f, 0.04f)));
	CHECK_THROWS_AS(Material::glass(Color(1.f, 1.f, 1.f), 1.5f, 1.5f), std::invalid_argument);
	CHECK_THROWS_AS(Material::glass(Color(1.f, 1.f, 1.f), 1.5f, -0.1f), std::invalid_argument);
}

TEST_CASE("diffuse transmission: the pdf and f match the sampler over the whole sphere, and no "
		  "more light leaves than arrives")
{
	// A partly metal, coated surface that lets part of its diffuse light through. Directions on
	// both sides count now, so the pdf is integrated over the whole sphere.
	const Vec3f normal(0.f, 1.f, 0.f);
	for (float theta : {0.2f, 1.1f})
	{
		const Vec3f wo = normalize(Vec3f(std::sin(theta), std::cos(theta), 0.f));
		for (float specular : {0.f, 1.f})
		{
			const Material material = Material::standard(Color(0.9f, 0.9f, 0.9f), 0.25f, 0.7f)
										  .withSpecular(specular)
										  .withDiffuseTransmission(0.6f, Color(1.f, 1.f, 1.f));
			std::mt19937 gen(17);
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			const int n = 200000;
			int valid = 0;
			int below = 0;
			double integral = 0.0;
			double albedo = 0.0;
			for (int i = 0; i < n; ++i)
			{
				const BsdfSample s =
					sampleBsdf(material, wo, normal, unit(gen), unit(gen), unit(gen), true);
				REQUIRE(std::isfinite(s.pdf));
				REQUIRE(std::isfinite(s.f.g));
				if (!s.f.isBlack())
				{
					++valid;
					below += dot(s.direction, normal) < 0.f;
					CHECK(s.pdf == doctest::Approx(pdfBsdf(material, s.direction, wo, normal, true))
									   .epsilon(1e-4));
					CHECK(s.f.g ==
						  doctest::Approx(evalBsdf(material, s.direction, wo, normal, true).g)
							  .epsilon(1e-4));
				}
				albedo += s.f.g * absDot(normal, s.direction) / s.pdf;
				// A uniformly random direction of the whole sphere.
				const float cosT = 2.f * unit(gen) - 1.f;
				const float sinT = std::sqrt(1.f - cosT * cosT);
				const float phi = unit(gen) * 6.2831853f;
				integral +=
					pdfBsdf(material, Vec3f(sinT * std::cos(phi), cosT, sinT * std::sin(phi)), wo,
							normal, true);
			}
			integral *= 4.0 * 3.14159265358979323846 / n;
			albedo /= n;
			CAPTURE(theta);
			CAPTURE(specular);
			CHECK(static_cast<double>(valid) / n == doctest::Approx(integral).epsilon(0.02));
			CHECK(albedo <= 1.001);
			CHECK(albedo > 0.5);
			CHECK(below >
				  n / 4); // the diffuse light, 75% of the surface, goes through 60% of the time
		}
	}
}

TEST_CASE("diffuse transmission: a matt sheet that lets all of it through, and reciprocity")
{
	// Specular 0 and transmission 1: every sample goes through, and its weight is the
	// transmission colour, exactly (a Lambertian lobe on the far side).
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material sheet = Material::diffuse(Color(0.8f, 0.8f, 0.8f))
							   .withDiffuseTransmission(1.f, Color(0.2f, 0.5f, 0.9f));
	const Vec3f wo = normalize(Vec3f(0.4f, 1.f, 0.2f));
	for (const float u1 : {0.f, 0.3f, 0.99f})
	{
		const BsdfSample s = sampleBsdf(sheet, wo, normal, u1, 0.7f, 0.f, true);
		CHECK(dot(s.direction, normal) < 0.f);
		const Color weight = s.f * (absDot(normal, s.direction) / s.pdf);
		CHECK(weight.r == doctest::Approx(0.2f));
		CHECK(weight.g == doctest::Approx(0.5f));
		CHECK(weight.b == doctest::Approx(0.9f));
	}
	// Nothing is reflected.
	CHECK(evalBsdf(sheet, normalize(Vec3f(-0.3f, 1.f, 0.f)), wo, normal, true).isBlack());

	// Reciprocity through a coated sheet: swapping the directions (and so the side the normal
	// faces) gives the same value.
	const Material coatedSheet = Material::standard(Color(0.7f, 0.6f, 0.5f), 0.f, 0.5f)
									 .withDiffuseTransmission(0.4f, Color(1.f, 0.8f, 0.6f));
	const Vec3f wi = normalize(Vec3f(-0.5f, -1.f, 0.3f));
	const Color forward = evalBsdf(coatedSheet, wi, wo, normal, true);
	const Color backward = evalBsdf(coatedSheet, wo, wi, -normal, true);
	CHECK(forward.g > 0.f);
	CHECK(forward.r == doctest::Approx(backward.r));
	CHECK(forward.b == doctest::Approx(backward.b));
}

TEST_CASE("diffuse transmission: only on a standard material, and in [0, 1]")
{
	CHECK_THROWS_AS(
		Material::diffuse(Color(1.f, 1.f, 1.f)).withDiffuseTransmission(1.5f, Color(1.f, 1.f, 1.f)),
		std::invalid_argument);
	CHECK_THROWS_AS(Material::diffuse(Color(1.f, 1.f, 1.f))
						.withDiffuseTransmission(-0.1f, Color(1.f, 1.f, 1.f)),
					std::invalid_argument);
	CHECK_THROWS_AS(Material::glass(Color(1.f, 1.f, 1.f), 1.5f)
						.withDiffuseTransmission(0.5f, Color(1.f, 1.f, 1.f)),
					std::invalid_argument);
	const Material m = Material::diffuse(Color(1.f, 1.f, 1.f));
	CHECK(m.diffuseTransmission() == 0.f);
	CHECK(m.diffuseTransmissionColor().g == 1.f);
}
