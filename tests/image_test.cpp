#include <doctest/doctest.h>
#include <string>
#include <sstream>
#include <cmath>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <limits>
#include <memory>
#include <vector>

#include "image.h"

#include <stb_image.h>

TEST_CASE("Image::forEach visits every pixel exactly once, whatever the size")
{
	const unsigned sizes[][2] = {{1, 1}, {1, 5}, {7, 1}, {3, 7}, {64, 33}, {100, 2}, {5, 301}};
	for (const auto &size : sizes)
	{
		const unsigned width = size[0], height = size[1];
		CAPTURE(width);
		CAPTURE(height);
		Image image(width, height);
		std::vector<std::atomic<int>> visits(static_cast<std::size_t>(width) * height);
		image.forEach([&](unsigned x, unsigned y) {
			REQUIRE_MESSAGE(x < width, "x out of range");
			REQUIRE_MESSAGE(y < height, "y out of range");
			visits[static_cast<std::size_t>(y) * width + x]++;
		});
		for (const auto &count : visits)
		{
			CHECK(count.load() == 1);
		}
	}
}

TEST_CASE("a copied Image is independent of the original")
{
	// Image used to own a raw array with no copy rules, so a copy shared it and freed it twice.
	Image original(4, 3);
	original.set(2, 1, Color(0.25f, 0.5f, 0.75f));
	{
		Image copy = original;
		CHECK(copy.width() == 4);
		CHECK(copy.height() == 3);
		CHECK(copy.at(2, 1).g == 0.5f);
		copy.set(2, 1, Color(1.f, 1.f, 1.f));
		CHECK(original.at(2, 1).g == 0.5f); // not shared
	}
	CHECK(original.at(2, 1).b == 0.75f); // still alive after the copy is gone

	Image assigned(1, 1);
	assigned = original;
	CHECK(assigned.width() == 4);
	CHECK(assigned.at(2, 1).r == 0.25f);
}

TEST_CASE("toRgba8 gives gamma-encoded, clamped bytes from the top row down")
{
	Image image(2, 2);
	image.set(0, 0, Color(1.f, 0.f, 0.f));	  // top left: red
	image.set(1, 0, Color(0.5f, 0.5f, 0.5f)); // top right: mid grey (0.5^(1/2.2) * 255 = 186)
	image.set(0, 1, Color(2.f, -1.f, std::nanf(""))); // bottom left: out of range
	image.set(1, 1, Color(0.f, 0.f, 1.f));			  // bottom right: blue
	std::vector<unsigned char> rgba;
	toRgba8(image, rgba);
	REQUIRE(rgba.size() == 16);
	const unsigned char expected[16] = {255, 0, 0, 255, 186, 186, 186, 255,
										255, 0, 0, 255, 0,	 0,	  255, 255};
	for (int i = 0; i < 16; ++i)
	{
		CAPTURE(i);
		CHECK(rgba[i] == expected[i]);
	}
}

TEST_CASE("toRgba8 and encodeBmp agree on every pixel")
{
	Image image(5, 3); // width 5: the BMP rows are padded
	for (unsigned y = 0; y < 3; ++y)
	{
		for (unsigned x = 0; x < 5; ++x)
		{
			image.set(x, y, Color(0.1f * x, 0.3f * y, 0.05f * (x + y)));
		}
	}
	std::ostringstream bmp;
	encodeBmp(image, bmp);
	const std::string bytes = bmp.str();
	std::vector<unsigned char> rgba;
	toRgba8(image, rgba);
	const unsigned rowSize = 3 * 5 + (4 - (3 * 5) % 4) % 4;
	for (unsigned y = 0; y < 3; ++y)
	{
		for (unsigned x = 0; x < 5; ++x)
		{
			const std::size_t at = 54 + (2 - y) * rowSize + 3 * x; // BMP rows are stored bottom-up
			const std::size_t i = 4 * (y * 5 + x);
			CAPTURE(x);
			CAPTURE(y);
			CHECK(static_cast<unsigned char>(bytes[at + 2]) == rgba[i]); // BMP stores B, G, R
			CHECK(static_cast<unsigned char>(bytes[at + 1]) == rgba[i + 1]);
			CHECK(static_cast<unsigned char>(bytes[at]) == rgba[i + 2]);
		}
	}
}

TEST_CASE("displayValue: the default clips, exposure scales by powers of two, filmic rolls off")
{
	const DisplayOptions clip;
	CHECK(displayValue(0.25f, clip) == 0.25f);
	CHECK(displayValue(7.f, clip) == 1.f);
	CHECK(displayValue(-1.f, clip) == 0.f);
	CHECK(displayValue(std::nanf(""), clip) == 0.f);

	DisplayOptions brighter;
	brighter.exposure = 1.f;
	CHECK(displayValue(0.25f, brighter) == 0.5f);
	DisplayOptions darker;
	darker.exposure = -2.f;
	CHECK(displayValue(2.f, darker) == 0.5f);

	// The ACES fit: 0 stays 0; 1 goes to about 0.80; brighter light rolls off and reaches white at
	// about 7.2; up to there every brighter input is brighter.
	DisplayOptions filmic;
	filmic.toneMap = ToneMap::Filmic;
	CHECK(displayValue(0.f, filmic) == 0.f);
	CHECK(displayValue(1.f, filmic) == doctest::Approx(0.8038f).epsilon(1e-3));
	CHECK(displayValue(4.f, filmic) == doctest::Approx(0.9734f).epsilon(1e-3));
	CHECK(displayValue(7.f, filmic) < 1.f);
	CHECK(displayValue(7.5f, filmic) == 1.f);
	CHECK(displayValue(100.f, filmic) == 1.f);
	CHECK(displayValue(std::numeric_limits<float>::infinity(), filmic) == 1.f);
	CHECK(displayValue(std::nanf(""), filmic) == 0.f);
	float previous = 0.f;
	for (float light = 0.01f; light < 7.f; light *= 1.1f)
	{
		const float value = displayValue(light, filmic);
		CHECK(value > previous);
		previous = value;
	}
}

TEST_CASE("toRgba8 and encodeBmp apply the display options, the same way")
{
	Image image(1, 1);
	image.set(0, 0, Color(0.25f, 2.f, 0.05f));
	DisplayOptions display;
	display.exposure = 1.f;
	display.toneMap = ToneMap::Filmic;
	std::vector<unsigned char> rgba;
	toRgba8(image, rgba, display);
	const auto byte = [&](float light) {
		return static_cast<unsigned char>(
			std::lround(std::pow(displayValue(light, display), 1.f / 2.2f) * 255.f));
	};
	CHECK(rgba[0] == byte(0.25f));
	CHECK(rgba[1] == byte(2.f));
	CHECK(rgba[1] < 255); // filmic: not clipped at 4 times the display's white
	CHECK(rgba[2] == byte(0.05f));
	std::ostringstream bmp;
	encodeBmp(image, bmp, display);
	const std::string bytes = bmp.str();
	CHECK(static_cast<unsigned char>(bytes[54 + 2]) == rgba[0]); // BMP stores B, G, R
	CHECK(static_cast<unsigned char>(bytes[54 + 1]) == rgba[1]);
	CHECK(static_cast<unsigned char>(bytes[54]) == rgba[2]);
}

namespace
{
// A small image with values below 0, between 0 and 1, and above 1; an odd width.
Image testImage()
{
	Image image(5, 3);
	for (unsigned y = 0; y < 3; ++y)
	{
		for (unsigned x = 0; x < 5; ++x)
		{
			image.set(x, y, Color(0.4f * x - 0.2f, 0.3f * y, 0.05f * (x + y)));
		}
	}
	return image;
}

// The pixels of a PNG, decoded with stb_image, as RGB bytes from the top row down.
std::vector<unsigned char> decodePng(const std::string &bytes, int &width, int &height)
{
	int channels = 0;
	unsigned char *pixels =
		stbi_load_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()),
							  static_cast<int>(bytes.size()), &width, &height, &channels, 3);
	REQUIRE(pixels != nullptr);
	std::vector<unsigned char> result(pixels,
									  pixels + static_cast<std::size_t>(width) * height * 3);
	stbi_image_free(pixels);
	return result;
}
} // namespace

TEST_CASE("encodePng: a PNG with the same pixels as toRgba8, with the display options applied")
{
	const Image image = testImage();
	for (const DisplayOptions display : {DisplayOptions{}, DisplayOptions{1.5f, ToneMap::Filmic}})
	{
		std::ostringstream png;
		encodePng(image, png, display);
		int width = 0;
		int height = 0;
		const std::vector<unsigned char> pixels = decodePng(png.str(), width, height);
		CHECK(width == 5);
		CHECK(height == 3);
		std::vector<unsigned char> rgba;
		toRgba8(image, rgba, display);
		for (std::size_t i = 0; i < 15; ++i)
		{
			CAPTURE(i);
			CHECK(pixels[3 * i] == rgba[4 * i]);
			CHECK(pixels[3 * i + 1] == rgba[4 * i + 1]);
			CHECK(pixels[3 * i + 2] == rgba[4 * i + 2]);
		}
	}
}

TEST_CASE("saveImage: PNG or BMP by the extension, in any case; another extension is refused")
{
	CHECK(isImageFileName("a.png"));
	CHECK(isImageFileName("dir.x/A.PNG"));
	CHECK(isImageFileName("a.Bmp"));
	CHECK_FALSE(isImageFileName("a.jpg"));
	CHECK_FALSE(isImageFileName("png"));
	CHECK_FALSE(isImageFileName("a.png.txt"));

	const Image image = testImage();
	const std::filesystem::path dir =
		std::filesystem::temp_directory_path() / "pt_image_test_save_image";
	std::filesystem::remove_all(dir);
	std::filesystem::create_directories(dir);
	const auto read = [](const std::filesystem::path &path) {
		std::ifstream in(path, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	};

	saveImage(image, (dir / "out.PNG").string());
	std::ostringstream png;
	encodePng(image, png);
	CHECK(read(dir / "out.PNG") == png.str());

	saveImage(image, (dir / "out.bmp").string());
	std::ostringstream bmp;
	encodeBmp(image, bmp);
	CHECK(read(dir / "out.bmp") == bmp.str());

	CHECK_THROWS_AS(saveImage(image, (dir / "out.jpg").string()), std::invalid_argument);
	CHECK_FALSE(std::filesystem::exists(dir / "out.jpg"));
	CHECK_THROWS_AS(saveImage(image, (dir / "missing" / "out.png").string()), std::runtime_error);
	std::filesystem::remove_all(dir);
}
