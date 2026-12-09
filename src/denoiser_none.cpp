#include <stdexcept>
#include "denoiser.h"

struct Denoiser::State
{
};

Denoiser::Denoiser(Quality)
{
	throw std::runtime_error("this build has no denoiser (configure with -DPT_DENOISE=ON)");
}

Denoiser::~Denoiser() = default;

bool Denoiser::available()
{
	return false;
}

void Denoiser::denoise(const Image &, const Image &, const Image &, Image &) {}

void Denoiser::setQuality(Quality) {}

std::string Denoiser::device() const
{
	return {};
}
