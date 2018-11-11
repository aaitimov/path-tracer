#pragma once
#include <random>

class Random
{

private:
	static std::mt19937 s_generator;

public:
	float nextFloat(float min = 0.0, float max = 1.0) const;

	float nextInt(int min = 0, int max = 1) const;

	static void seed(long s);
};