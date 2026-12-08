// Random numbers for the renderer, written once for CPU and GPU (src/random.h wraps them for C++,
// through shaders/cpu.slang).
//
// Counter-based: a number is a hash of a key, and the key holds the pixel, the pass over the image,
// the seed and how many numbers were drawn before. There is no hidden state, every pixel and pass
// has a stream of its own that cannot run into another one, and the result does not depend on
// which thread computes which pixel. See docs/techniques.md.
module random;

// pcg4d from Jarzynski and Olano, "Hash Functions for GPU Rendering" (JCGT 2020): four 32-bit
// numbers in, four out, every output bit depending on every input bit.
uint4 pcg4d(uint4 v)
{
	v = v * 1664525u + 1013904223u;
	v.x += v.y * v.w;
	v.y += v.z * v.x;
	v.z += v.x * v.y;
	v.w += v.y * v.z;
	v ^= v >> 16u;
	v.x += v.y * v.w;
	v.y += v.z * v.x;
	v.z += v.x * v.y;
	v.w += v.y * v.z;
	return v;
}

public struct Rng
{
	// x, y and pass, each scrambled by the seed; the number of draws so far.
	public uint4 key;
}

// The stream of pixel (x, y) in pass `pass` of a render with the 64-bit seed (seedLow, seedHigh).
// The scrambling is the same for the whole render, so distinct (x, y, pass) keep distinct keys.
public Rng makeRng(uint seedLow, uint seedHigh, uint x, uint y, uint pass)
{
	const uint4 scramble = pcg4d(uint4(seedLow, seedHigh, 0x9e3779b9u, 0x85ebca6bu));
	Rng rng;
	rng.key = uint4(x ^ scramble.x, y ^ scramble.y, pass ^ scramble.z, 0u);
	return rng;
}

// 32 random bits.
uint nextBits(inout Rng rng)
{
	const uint bits = pcg4d(rng.key).x;
	rng.key.w += 1u;
	return bits;
}

// The top 24 of 32 random bits as a float in [0, 1): 24 bits are the width of a float's mantissa,
// so the conversion is exact and the largest value is 1 - 2^-24.
public float unitFloat(uint bits)
{
	return float(bits >> 8u) * (1.0f / 16777216.0f);
}

// A float in [0, 1).
public float nextFloat(inout Rng rng)
{
	return unitFloat(nextBits(rng));
}

// A whole number in [0, count), for count > 0. Each is equally likely up to 2^-32 (scaling the 32
// bits in integers; a float scaled by count would favour some indices by up to count * 2^-24).
public uint nextIndex(inout Rng rng, uint count)
{
	return uint((uint64_t(nextBits(rng)) * uint64_t(count)) >> 32u);
}
