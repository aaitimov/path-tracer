// Random numbers for the renderer, written once for CPU and GPU (src/random.h wraps them for C++,
// through shaders/cpu.slang).
//
// Each sample of each pixel has a stream of its own: draw number d gives coordinate d of a point of
// a scrambled Sobol sequence, so that the samples of a pixel are spread evenly rather than
// independently ("quasi-Monte Carlo"). A stream is a key, the pixel, the sample number, the seed
// and the dimension, with no hidden state: the result does not depend on which thread computes
// which pixel. See docs/techniques.md.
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
	// The pixel's x, the number of the sample in the pixel, the next dimension to draw, and the
	// pixel's y; x and y each scrambled by the seed, so that distinct pixels keep distinct keys.
	public uint4 key;
}

// The stream of sample `sample` (counted from 0) of pixel (x, y), in a render with the 64-bit seed
// (seedLow, seedHigh). It starts at dimension 0.
public Rng makeRng(uint seedLow, uint seedHigh, uint x, uint y, uint sample)
{
	const uint4 scramble = pcg4d(uint4(seedLow, seedHigh, 0x9e3779b9u, 0x85ebca6bu));
	Rng rng;
	rng.key = uint4(x ^ scramble.x, sample, 0u, y ^ scramble.y);
	return rng;
}

// The next draw comes from dimension `dimension` of the sample's point. The path tracer gives each
// kind of draw a fixed dimension (shaders/path.slang), so that a pixel's samples are spread evenly
// in every one of them.
public void setDimension(inout Rng rng, uint dimension)
{
	rng.key.z = dimension;
}

// Leaves the next dimension unused.
public void skipDimension(inout Rng rng)
{
	rng.key.z += 1u;
}

// Owen scrambling, on bits reversed (bit 0 is the most significant bit of the fraction): flips each
// bit depending on the seed and on all the bits before it (the more significant ones), which moves
// points around at random while keeping how evenly they are spread. The hash is from Vegdahl,
// "Building a Better LK Hash" (2021), an improvement on Laine and Karras (2011).
uint owenScrambleReversed(uint bits, uint seed)
{
	bits ^= bits * 0x3d20adeau;
	bits += seed;
	bits *= (seed >> 16u) | 1u;
	bits ^= bits * 0x05526c56u;
	bits ^= bits * 0x53a22864u;
	return bits;
}

// The first two dimensions of the Sobol sequence, bits reversed, at point `index`. The first is the
// index itself (the van der Corput sequence); the second multiplies it by Pascal's triangle mod 2,
// done here in five steps (bit j becomes the parity of the index's bits k that contain j, k & j ==
// j). The first 2^k points put one point in each of 2^k equal intervals of either dimension, and
// in each of 2^k equal boxes of the square (a (0, 2)-sequence).
uint sobolReversed(uint index, uint dimension)
{
	if (dimension == 0u)
	{
		return index;
	}
	uint bits = index;
	bits ^= (bits >> 1u) & 0x55555555u;
	bits ^= (bits >> 2u) & 0x33333333u;
	bits ^= (bits >> 4u) & 0x0f0f0f0fu;
	bits ^= (bits >> 8u) & 0x00ff00ffu;
	bits ^= (bits >> 16u) & 0x0000ffffu;
	return bits;
}

// 32 random bits: coordinate `dimension` of the sample's point, after Burley, "Practical Hash-based
// Owen Scrambling" (JCGT 2020). Dimensions come in pairs, each pair its own 2D Sobol sequence,
// Owen-scrambled with seeds of its own and with the samples in an order of their own (the index is
// scrambled too), so that different pairs are independent: a pixel's samples are evenly spread
// within a pair, and random across pairs ("padding").
uint nextBits(inout Rng rng)
{
	const uint4 seeds = pairSeeds(rng);
	const uint dimension = rng.key.z & 1u;
	rng.key.z += 1u;
	return reversebits(owenScrambleReversed(sobolReversed(seeds.x, dimension),
											dimension == 0u ? seeds.y : seeds.z));
}

// The sample's index in the pair's own order (x: the sample number, Owen-scrambled), and the
// pair's seeds for scrambling its two dimensions (y and z).
uint4 pairSeeds(Rng rng)
{
	uint4 seeds = pcg4d(uint4(rng.key.x, rng.key.w, rng.key.z >> 1u, 0x85ebca6bu));
	seeds.x = reversebits(owenScrambleReversed(reversebits(rng.key.y), seeds.x));
	return seeds;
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

// Two floats in [0, 1), for a 2D draw: the next pair of dimensions (2n, 2n + 1), so that a pixel's
// samples spread evenly over the square. From the start of a pair, the same numbers as two calls of
// nextFloat, computed once; from the middle of one, the next pair.
public float2 nextFloat2(inout Rng rng)
{
	rng.key.z = (rng.key.z + 1u) & ~1u;
	const uint4 seeds = pairSeeds(rng);
	rng.key.z += 2u;
	const uint first = owenScrambleReversed(sobolReversed(seeds.x, 0u), seeds.y);
	const uint second = owenScrambleReversed(sobolReversed(seeds.x, 1u), seeds.z);
	return float2(unitFloat(reversebits(first)), unitFloat(reversebits(second)));
}

// A whole number in [0, count), for count > 0. Each is equally likely up to 2^-32 (scaling the 32
// bits in integers; a float scaled by count would favour some indices by up to count * 2^-24).
public uint nextIndex(inout Rng rng, uint count)
{
	return uint((uint64_t(nextBits(rng)) * uint64_t(count)) >> 32u);
}
