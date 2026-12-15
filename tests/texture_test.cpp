#include <doctest/doctest.h>
#include <cmath>
#include <array>
#include <cstdint>
#include <optional>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "image.h"
#include "material.h"
#include "objects.h"
#include "scene.h"
#include "shaders.h"
#include "texture.h"

namespace
{
std::uint32_t rgb(unsigned r, unsigned g, unsigned b)
{
	return r | g << 8u | b << 16u | 255u << 24u;
}

// 2 x 2: red, green on the top row; blue, white on the bottom one.
Texture quadrants()
{
	return {2, 2, {rgb(255, 0, 0), rgb(0, 255, 0), rgb(0, 0, 255), rgb(255, 255, 255)}};
}

Color colorAt(const Scene &scene, TextureId texture, float u, float v)
{
	return textureColorInScene(scene.arrays(), texture, TexCoord(u, v));
}

void checkColor(const Color &c, float r, float g, float b)
{
	CHECK(c.r == doctest::Approx(r).epsilon(1e-5));
	CHECK(c.g == doctest::Approx(g).epsilon(1e-5));
	CHECK(c.b == doctest::Approx(b).epsilon(1e-5));
}

// A file in a directory of its own (ctest runs test cases in parallel), removed at the end.
struct TempFile
{
	std::filesystem::path dir;
	std::filesystem::path path;

	TempFile(const std::string &name, const std::string &contents)
		: dir(std::filesystem::temp_directory_path() / ("pt_texture_test_" + name)),
		  path(dir / name)
	{
		std::filesystem::create_directories(dir);
		std::ofstream(path, std::ios::binary) << contents;
	}
	TempFile(const TempFile &) = delete;
	TempFile &operator=(const TempFile &) = delete;
	~TempFile()
	{
		std::error_code ignored;
		std::filesystem::remove_all(dir, ignored);
	}
};
} // namespace

TEST_CASE("texture: the size must match the texels, and must not be zero")
{
	CHECK_NOTHROW(Texture(2, 1, {rgb(0, 0, 0), rgb(0, 0, 0)}));
	CHECK_THROWS_AS(Texture(2, 1, {rgb(0, 0, 0)}), std::invalid_argument);
	CHECK_THROWS_AS(Texture(0, 1, {}), std::invalid_argument);
}

TEST_CASE("texture: an image file is read row by row from the top left")
{
	// A file's first row is the image's top row.
	Image image(2, 2);
	image.set(0, 0, Color(1.f, 0.f, 0.f));
	image.set(1, 0, Color(0.f, 1.f, 0.f));
	image.set(0, 1, Color(0.f, 0.f, 1.f));
	image.set(1, 1, Color(1.f, 1.f, 1.f));
	std::ostringstream png;
	encodePng(image, png);
	const TempFile file("quadrants.png", png.str());

	const Texture texture = Texture::load(file.path.string());
	CHECK(texture.width() == 2);
	CHECK(texture.height() == 2);
	CHECK(texture.texels() == quadrants().texels());
}

TEST_CASE("texture: a file that cannot be read gives an error that names it")
{
	const TempFile file("not-an-image.png", "hello");
	try
	{
		Texture::load(file.path.string());
		FAIL("expected an error");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(std::string(e.what()).find("not-an-image.png") != std::string::npos);
	}
	CHECK_THROWS_AS(Texture::load((file.dir / "missing.png").string()), std::runtime_error);
}

TEST_CASE("texture: a high dynamic range file is refused rather than clipped")
{
	// A 1 x 1 Radiance file: its header, then one texel as RGBE (twice the brightest 8-bit value).
	const TempFile file("bright.hdr",
						std::string("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n") +
							"\x80\x80\x80\x82");
	try
	{
		Texture::load(file.path.string());
		FAIL("expected an error");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(std::string(e.what()).find("high dynamic range") != std::string::npos);
	}
}

TEST_CASE("texture: texel centres give the texel's colour; v runs up, so v = 1 is the top row")
{
	Scene scene;
	const TextureId id = scene.addTexture(quadrants());
	checkColor(colorAt(scene, id, 0.25f, 0.75f), 1.f, 0.f, 0.f); // top left
	checkColor(colorAt(scene, id, 0.75f, 0.75f), 0.f, 1.f, 0.f); // top right
	checkColor(colorAt(scene, id, 0.25f, 0.25f), 0.f, 0.f, 1.f); // bottom left
	checkColor(colorAt(scene, id, 0.75f, 0.25f), 1.f, 1.f, 1.f); // bottom right
}

TEST_CASE("texture: between texel centres the colour is blended (bilinear), and the image repeats")
{
	Scene scene;
	const TextureId id = scene.addTexture(quadrants());
	// Halfway between red and green, and a quarter of the way from red to blue.
	checkColor(colorAt(scene, id, 0.5f, 0.75f), 0.5f, 0.5f, 0.f);
	checkColor(colorAt(scene, id, 0.25f, 0.625f), 0.75f, 0.f, 0.25f);
	// The left edge blends with the right column (the image repeats).
	checkColor(colorAt(scene, id, 0.f, 0.75f), 0.5f, 0.5f, 0.f);
	// Whole repeats away, and below zero, it is the same.
	checkColor(colorAt(scene, id, 3.25f, 0.75f), 1.f, 0.f, 0.f);
	checkColor(colorAt(scene, id, -0.75f, -1.25f), 1.f, 0.f, 0.f);
	// Far away it is the same too, and coordinates too large to have a fraction give a colour.
	checkColor(colorAt(scene, id, 1000.25f, 0.75f), 1.f, 0.f, 0.f);
	for (const float huge : {5e9f, 1e36f, -1e36f, 3e38f})
	{
		const Color c = colorAt(scene, id, huge, huge);
		CHECK((std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b)));
	}
	// Coordinates that are not numbers still give a colour.
	const Color c = colorAt(scene, id, std::nanf(""), 0.5f);
	CHECK((std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b)));
}

TEST_CASE("texture: texels are sRGB, read as linear colour")
{
	Scene scene;
	const TextureId id =
		scene.addTexture(Texture(3, 1, {rgb(128, 188, 10), rgb(0, 0, 0), rgb(0, 0, 0)}));
	// The texel centre of column 0; sRGB 128 is 0.2158605, 188 is 0.5028865, and the curve's
	// linear part gives 10 / 255 / 12.92.
	checkColor(colorAt(scene, id, 1.f / 6.f, 0.5f), 0.2158605f, 0.5028865f, 10.f / 255.f / 12.92f);
}

TEST_CASE("texture: each texture reads its own texels, and materials refer to added ones only")
{
	Scene scene;
	const TextureId first = scene.addTexture(quadrants());
	const TextureId second = scene.addTexture(Texture(1, 1, {rgb(0, 255, 255)}));
	CHECK(first != second);
	checkColor(colorAt(scene, first, 0.25f, 0.75f), 1.f, 0.f, 0.f);
	checkColor(colorAt(scene, second, 0.3f, 0.6f), 0.f, 1.f, 1.f);

	const Material grey = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	CHECK(grey.texture() == kNoTexture);
	CHECK(grey.textured(second).texture() == second);
	CHECK_NOTHROW(scene.addMaterial(grey.textured(second)));
	CHECK_THROWS_AS(scene.addMaterial(grey.textured(second + 1)), std::invalid_argument);
	CHECK_THROWS_AS(Material::glass(Color(1.f, 1.f, 1.f), 1.5f).textured(first),
					std::invalid_argument);
	CHECK_THROWS_AS(Material::thinGlass(Color(1.f, 1.f, 1.f), 1.5f).textured(first),
					std::invalid_argument);
}

namespace
{
// A unit square in the xy-plane with vertex normals +z, texture coordinates from `uvAt` at its
// corners (x, y), and the material `normalMapped` with the normal map `map` at `scale`. Wound
// counter-clockwise seen from +z, or clockwise (against its vertex normals) if `clockwise`.
std::optional<Intersection> squareHit(const Material &normalMapped, const Texture &map,
									  TexCoord (*uvAt)(float, float), const Ray &ray, float scale,
									  bool clockwise = false)
{
	Scene scene;
	const TextureId texture = scene.addTexture(map);
	const MaterialId material = scene.addMaterial(normalMapped.withNormalMap(texture, scale));
	std::vector<Triangle> triangles;
	std::vector<TriangleShading> shading;
	const std::array<std::array<float, 2>, 6> corners{
		{{0.f, 0.f}, {1.f, 0.f}, {1.f, 1.f}, {0.f, 0.f}, {1.f, 1.f}, {0.f, 1.f}}};
	for (int i = 0; i < 6; i += 3)
	{
		const auto &a = corners[i];
		const auto &b = corners[clockwise ? i + 2 : i + 1];
		const auto &c = corners[clockwise ? i + 1 : i + 2];
		triangles.emplace_back(Point3f(a[0], a[1], 0.f), Point3f(b[0], b[1], 0.f),
							   Point3f(c[0], c[1], 0.f), material);
		const Normal3f up(0.f, 0.f, 1.f);
		shading.emplace_back(
			std::array<Normal3f, 3>{up, up, up},
			std::array<TexCoord, 3>{uvAt(a[0], a[1]), uvAt(b[0], b[1]), uvAt(c[0], c[1])});
	}
	scene.addMesh(triangles, shading);
	return scene.intersect(ray);
}

TexCoord alongXY(float x, float y)
{
	return TexCoord(x, y);
}

// u runs along +y and v along -x: the texture turned a quarter round.
TexCoord turned(float x, float y)
{
	return TexCoord(y, -x);
}

// u runs along -x: the texture mirrored.
TexCoord mirrored(float x, float y)
{
	return TexCoord(-x, y);
}

Vec3f normalOf(const Material &material, std::uint32_t texel, TexCoord (*uvAt)(float, float),
			   const Ray &ray, float scale = 1.f, bool clockwise = false)
{
	const auto hit = squareHit(material, Texture(1, 1, {texel}), uvAt, ray, scale, clockwise);
	REQUIRE(hit);
	return hit->shadingNormal;
}
} // namespace

TEST_CASE("normal map: red tilts the normal along u, green along v, as plain numbers")
{
	const Material grey = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	const Ray down(Point3f(0.3f, 0.6f, 1.f), Vec3f(0.f, 0.f, -1.f));
	// Red 192, green 128, blue 192: (0.506, 0.004, 0.506) in tangent space, about 45 degrees
	// towards +u. As sRGB colour, 192 would be 0.53 and 128 0.22: a clearly different tilt.
	const std::uint32_t towardsU = 0x00c080c0u;
	const Vec3f n = normalOf(grey, towardsU, alongXY, down);
	const Vec3f expected = glm::normalize(Vec3f(64.f, 0.5f, 64.f));
	CHECK(n.x == doctest::Approx(expected.x).epsilon(1e-3));
	CHECK(n.y == doctest::Approx(expected.y).epsilon(1e-2));
	CHECK(n.z == doctest::Approx(expected.z).epsilon(1e-3));
	// Green: along v (+y here).
	const Vec3f g = normalOf(grey, 0x00c0c080u, alongXY, down);
	CHECK(g.y == doctest::Approx(expected.x).epsilon(1e-3));
	// The texture turned a quarter round: u is +y, so the tilt is too.
	const Vec3f t = normalOf(grey, towardsU, turned, down);
	CHECK(t.y == doctest::Approx(expected.x).epsilon(1e-3));
	CHECK(std::abs(t.x) < 0.01f);
	// Mirrored: u is -x, and v still +y.
	CHECK(normalOf(grey, towardsU, mirrored, down).x == doctest::Approx(-expected.x).epsilon(1e-3));
	CHECK(normalOf(grey, 0x00c0c080u, mirrored, down).y ==
		  doctest::Approx(expected.x).epsilon(1e-3));
	// The flat colour (128, 128, 255) leaves the normal as it was.
	const Vec3f flat = normalOf(grey, 0x00ff8080u, alongXY, down);
	CHECK(flat.z == doctest::Approx(1.f).epsilon(1e-4));
}

TEST_CASE("normal map: seen from behind the tilt mirrors, and the scale scales it")
{
	const Material grey = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	const std::uint32_t towardsU = 0x00c080c0u;
	const Ray up(Point3f(0.3f, 0.6f, -1.f), Vec3f(0.f, 0.f, 1.f));
	const Vec3f n = normalOf(grey, towardsU, alongXY, up);
	CHECK(n.x < -0.6f); // the same surface, seen from below: its normal turned round
	CHECK(n.z < -0.6f);

	// Half the scale, half the tilt: (0.253, 0.002, 0.506).
	const Vec3f half = normalOf(grey, towardsU, alongXY,
								Ray(Point3f(0.3f, 0.6f, 1.f), Vec3f(0.f, 0.f, -1.f)), 0.5f);
	CHECK(half.x == doctest::Approx(glm::normalize(Vec3f(32.f, 0.25f, 64.f)).x).epsilon(1e-3));

	Scene scene;
	const TextureId texture = scene.addTexture(Texture(1, 1, {towardsU}));
	CHECK_THROWS_AS(grey.withNormalMap(texture, std::nanf("")), std::invalid_argument);
	CHECK(grey.withNormalMap(texture, 0.5f).normalScale() == 0.5f);
	CHECK(grey.withNormalMap(texture).normalMap() == texture);
	// A material may refer only to a texture the scene has.
	CHECK_THROWS(scene.addMaterial(grey.withNormalMap(texture + 1)));
}

TEST_CASE("normal map: blue follows the vertex normals, however the triangles are wound")
{
	// Wound clockwise seen from +z, against its vertex normals (+z): from above, the bumps still
	// tilt as for the counter-clockwise square, and from below as its underside.
	const Material grey = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	const std::uint32_t towardsU = 0x00c080c0u;
	const Ray down(Point3f(0.3f, 0.6f, 1.f), Vec3f(0.f, 0.f, -1.f));
	const Ray up(Point3f(0.3f, 0.6f, -1.f), Vec3f(0.f, 0.f, 1.f));
	for (const Ray &ray : {down, up})
	{
		const Vec3f wound = normalOf(grey, towardsU, alongXY, ray, 1.f, false);
		const Vec3f against = normalOf(grey, towardsU, alongXY, ray, 1.f, true);
		CHECK(against.x == doctest::Approx(wound.x).epsilon(1e-4));
		CHECK(against.z == doctest::Approx(wound.z).epsilon(1e-4));
	}
	// Tiny texture coordinates still count.
	const Vec3f tiny = normalOf(
		grey, towardsU, [](float x, float y) { return TexCoord(1e-6f * x, 1e-6f * y); }, down);
	CHECK(tiny.x > 0.6f);
}

TEST_CASE("mipmaps: each level halves the size, down to 1 x 1, averaging what the texels stand for")
{
	// 5 x 3: 2 x 1, then 1 x 1.
	const std::vector<Texture> levels = mipmapLevels(
		Texture(5, 3, std::vector<std::uint32_t>(15, rgb(10, 20, 30))), TextureEncoding::srgb);
	REQUIRE(levels.size() == 3);
	CHECK((levels[0].width() == 5 && levels[0].height() == 3));
	CHECK((levels[1].width() == 2 && levels[1].height() == 1));
	CHECK((levels[2].width() == 1 && levels[2].height() == 1));
	// A uniform texture stays the same colour.
	CHECK(levels[2].texels()[0] == rgb(10, 20, 30));

	// Black and white average to half the light: linear 0.5, which is sRGB 188 (0.503 against
	// 187's 0.497), not the 128 an average of the 8-bit values would give. As numbers, 0 and 255
	// average to 127.5, which rounds to 128. Alpha is always a number.
	const Texture halves(2, 1, {rgb(0, 0, 0), rgb(255, 255, 255)});
	CHECK(mipmapLevels(halves, TextureEncoding::srgb)[1].texels()[0] == rgb(188, 188, 188));
	CHECK(mipmapLevels(halves, TextureEncoding::linear)[1].texels()[0] == rgb(128, 128, 128));
	const Texture alpha(2, 1, {0x00000000u, 0xff000000u});
	CHECK(mipmapLevels(alpha, TextureEncoding::srgb)[1].texels()[0] == 0x80000000u);

	// An odd size: the last texel of the next level covers 3 (here all of them).
	const Texture three(3, 1, {rgb(255, 0, 0), rgb(0, 0, 0), rgb(0, 0, 0)});
	CHECK(mipmapLevels(three, TextureEncoding::linear)[1].texels()[0] == rgb(85, 0, 0));
	// A 1 x 1 texture is its only level.
	CHECK(mipmapLevels(Texture(1, 1, {rgb(1, 2, 3)}), TextureEncoding::srgb).size() == 1);
}

TEST_CASE("mipmaps: a lookup averages over its footprint, between the two nearest levels")
{
	Scene scene;
	const TextureId id = scene.addTexture(quadrants());
	const TexCoord red(0.25f, 0.75f);
	// Up to a texel wide (half the texture), the finest level, bilinear, as without a footprint.
	checkColor(textureColorInScene(scene.arrays(), id, red, 0.5f), 1.f, 0.f, 0.f);
	// Two texels or more wide: the 1 x 1 level, the mean of red, green, blue and white in linear
	// light (0.5 each), as sRGB 188.
	const float mean = srgbToLinearTable()[188];
	checkColor(textureColorInScene(scene.arrays(), id, red, 1.f), mean, mean, mean);
	checkColor(textureColorInScene(scene.arrays(), id, red, 1e30f), mean, mean, mean);
	// In between, blended by how far up the levels the footprint is: log2(0.75 * 2) of the way.
	const float w = std::log2(1.5f);
	checkColor(textureColorInScene(scene.arrays(), id, red, 0.75f), (1.f - w) + w * mean, w * mean,
			   w * mean);
	// A footprint that is not a number reads the finest level.
	checkColor(textureColorInScene(scene.arrays(), id, red, std::nanf("")), 1.f, 0.f, 0.f);
}

TEST_CASE("mipmaps: a hit's footprint is the cone's width there, in texture coordinates")
{
	// A flat triangle 2 x 2 in the xy-plane: its texture coordinates are its barycentric ones, so
	// a unit of texture coordinates is 2 units long.
	Scene scene;
	const MaterialId grey = scene.addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene.addMesh(
		{Triangle(Point3f(0.f, 0.f, 0.f), Point3f(2.f, 0.f, 0.f), Point3f(0.f, 2.f, 0.f), grey)});
	// Head on from 4 units away, a cone 0.02 wide at its origin that widens by 0.01 per unit:
	// 0.06 wide where it hits, which is 0.03 in texture coordinates.
	const Ray down(Point3f(0.5f, 0.5f, 4.f), Vec3f(0.f, 0.f, -1.f));
	const std::optional<Intersection> head = intersectScene(scene.arrays(), down, 0.02f, 0.01f);
	REQUIRE(head.has_value());
	CHECK(head->footprint == doctest::Approx(0.03f).epsilon(1e-4));
	// At 60 degrees from the normal (cos 0.5), 8 units away: 0.1 wide, stretched by 1 / sqrt(0.5).
	const Vec3f slant = glm::normalize(Vec3f(std::sqrt(3.f), 0.f, -1.f));
	const Ray across(Point3f(0.5f, 0.5f, 0.f) - 8.f * slant, slant);
	const std::optional<Intersection> slanted =
		intersectScene(scene.arrays(), across, 0.02f, 0.01f);
	REQUIRE(slanted.has_value());
	CHECK(slanted->footprint == doctest::Approx(0.05f / std::sqrt(0.5f)).epsilon(1e-4));
	// A ray without a width reads the finest level.
	const std::optional<Intersection> thin = intersectScene(scene.arrays(), down);
	REQUIRE(thin.has_value());
	CHECK(thin->footprint == 0.f);
}
