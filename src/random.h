#pragma once
#include <cstdint>

/* Random numbers for rendering: the C++ side of shaders/random.slang, so that the CPU and a GPU
 * draw the same numbers. A stream belongs to one pixel and one pass over the image of a render with
 * a given seed, and there is no hidden state: what a pixel gets does not depend on which thread
 * renders it, or when. */
class Rng
{
private:
	std::uint32_t m_key[4];
	friend struct ShaderLayout; // src/shaders.cpp passes the key to the shaders

public:
	/* The stream of pixel (x, y) in pass `pass` (0 for the first). */
	Rng(std::uint64_t seed, unsigned x, unsigned y, unsigned pass);

	/* A float in [0, 1): 1 itself is never returned. */
	float nextFloat();

	/* A whole number in [0, count), for count > 0. */
	unsigned nextIndex(unsigned count);

	/* The float nextFloat makes from 32 random bits (exposed for testing). */
	static float unitFloat(std::uint32_t bits);
};
