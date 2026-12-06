#pragma once
#include <random>

class Random
{

  private:
	static std::mt19937 s_generator;

  public:
	int nextInt(int min = 0, int max = 1) const;

	float nextFloat(float min = 0.0, float max = 1.0f) const;

	double nextDouble(double min = 0.0, double max = 1.0) const;

	static void seed(long s);
};