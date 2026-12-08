// The shader code the CPU renderer runs: the build generates one C++ file from this and everything
// it imports (src/shaders.cpp includes it). The functions the C++ code calls are declared here, not
// in the modules: a Metal kernel that imports a module with such exports crashes the Slang compiler
// (2026.23.1, "Unknown addressspace").
import brdf;
import random;

// For C++: the key alone, as four numbers.
export __extern_cpp uint4 slangMakeRng(uint seedLow, uint seedHigh, uint x, uint y, uint pass)
{
	return makeRng(seedLow, seedHigh, x, y, pass).key;
}

export __extern_cpp float slangUnitFloat(uint bits)
{
	return unitFloat(bits);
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
