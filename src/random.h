#pragma once
#include <random>

class Random {
	
private:
	static std::mt19937 s_generator;
public:
	Random();
	
	double nextDouble(double min = 0.0, double max = 1.0);

	double nextInt(int min = 0, int max = 1);	

	static void seed(long s);
};