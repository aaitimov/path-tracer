#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "image.h"

/* Removes the noise from a rendered image with Intel Open Image Denoise (OIDN, a pretrained neural
 * network), where the build has it (PT_DENOISE; src/denoiser_none.cpp otherwise). It runs on the
 * GPU where OIDN supports one (Metal on Apple silicon), and otherwise on the CPU. */
class Denoiser
{
private:
	struct State;
	std::unique_ptr<State> m_state;

public:
	/* Fast: for interactive previews (about 20 ms for 512 x 512 on an M1); High: the best OIDN
	 * does (about 70 ms). */
	enum class Quality : std::uint8_t
	{
		Fast,
		High
	};

	/* Throws std::runtime_error if the build has no denoiser or OIDN cannot start. */
	explicit Denoiser(Quality quality = Quality::High);
	~Denoiser();
	Denoiser(const Denoiser &) = delete;
	Denoiser &operator=(const Denoiser &) = delete;

	/* Whether this build has a denoiser. */
	static bool available();

	/* Writes into `output` the noisy `color` (linear, high dynamic range) denoised, helped by the
	 * noise-free `albedo` and `normal` of the surfaces the pixels see (Renderer::albedo, normal).
	 * All four have the same size; `output` may be `color`. Throws std::runtime_error if OIDN
	 * fails. */
	void denoise(const Image &color, const Image &albedo, const Image &normal, Image &output);

	/* Changes the quality of later denoise calls (the buffers are kept; the filter is set up again,
	 * which takes a little time the first call after). */
	void setQuality(Quality quality);

	/* Where it runs, e.g. "Metal" or "CPU". */
	std::string device() const;
};
