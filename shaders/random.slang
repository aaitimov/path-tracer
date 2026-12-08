// Random numbers for the renderer, written once for CPU and GPU (src/random.h wraps them for C++).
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

// A float in [0, 1): 24 random bits, the width of a float's mantissa, so 1 is never reached.
public float nextFloat(inout Rng rng)
{
	const uint bits = pcg4d(rng.key).x;
	rng.key.w += 1u;
	return float(bits >> 8u) * (1.0f / 16777216.0f);
}

// A whole number in [0, count), for count > 0.
public uint nextIndex(inout Rng rng, uint count)
{
	return min(uint(nextFloat(rng) * float(count)), count - 1u);
}

// For C++: the key alone, as four numbers.
export __extern_cpp uint4 slangMakeRng(uint seedLow, uint seedHigh, uint x, uint y, uint pass)
{
	return makeRng(seedLow, seedHigh, x, y, pass).key;
}

export __extern_cpp float slangNextFloat(inout uint4 key)
{
	Rng rng;
	rng.key = key;
	const float value = nextFloat(rng);
	key = rng.key;
	return value;
}

export __extern_cpp uint slangNextIndex(inout uint4 key, uint count)
{
	Rng rng;
	rng.key = key;
	const uint value = nextIndex(rng, count);
	key = rng.key;
	return value;
}
