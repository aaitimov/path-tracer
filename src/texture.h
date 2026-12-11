#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/* Index of a texture in the scene's texture table (Scene::addTexture). */
using TextureId = std::uint32_t;

/* No texture: a material's colour is its own. */
constexpr TextureId kNoTexture = 0xffffffffu;

/* An image that colours a surface: width x height texels, row by row from the top left. Each is
 * 8-bit sRGB packed as r | g << 8 | b << 16 | a << 24, as image files store them; the shaders
 * decode them to linear colour when they read them (shaders/scene.slang, textureColor).
 *
 * Texture coordinates follow the OBJ convention: u runs left to right across the image and v
 * bottom to top, so (0, 0) is the bottom left corner. The image repeats outside [0, 1]. */
class Texture
{
private:
	unsigned m_width, m_height;
	std::vector<std::uint32_t> m_texels;

public:
	/* Throws std::invalid_argument if a size is zero or `texels` does not hold width x height. */
	Texture(unsigned width, unsigned height, std::vector<std::uint32_t> texels);

	/* Reads an 8-bit PNG, JPEG, BMP, TGA, GIF, PSD or PNM file (`path` in UTF-8). Throws
	 * std::runtime_error with the reason if it cannot, and for a high dynamic range (.hdr) file.
	 * The alpha channel is kept but nothing reads it yet. */
	static Texture load(const std::string &path);

	/* The same for an image file's bytes in memory (as glTF files embed them); `name` is for the
	 * error messages. */
	static Texture decode(const unsigned char *bytes, std::size_t size, const std::string &name);

	unsigned width() const;
	unsigned height() const;
	const std::vector<std::uint32_t> &texels() const;
};

/* The linear value of each 8-bit sRGB value, 256 of them (the IEC 61966-2-1 curve): the table the
 * shaders decode texels with (SceneView.srgbToLinear). */
const std::vector<float> &srgbToLinearTable();

/* A texture as the shaders see it: its texels at `offset` in the scene's texel array. The layout
 * is TextureData in shaders/scene.slang (checked in src/shaders.cpp). */
struct TextureData
{
	std::uint32_t offset;
	std::uint32_t width;
	std::uint32_t height;
	std::uint32_t pad = 0;
};
