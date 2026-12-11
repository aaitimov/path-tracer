/* The realtime viewer: a window that shows the scene being refined pass by pass, with mouse
 * controls for the camera. Built only with -DPT_BUILD_VIEWER=ON. See docs/viewer.md.
 *
 * All the logic (orbiting, accumulating samples, colour conversion) lives in the core library and
 * is tested there; this file is the window, the event loop and the pacing. */
#include <SDL3/SDL.h>

#include <CLI/CLI.hpp>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cli.h"
#include "image.h"
#include "renderer.h"
#include "scene_file.h"
#include "denoiser.h"
#include "view_controller.h"

namespace
{
struct Options
{
	std::string scene;
	unsigned width = 512;
	unsigned height = 512;
	std::optional<unsigned> maxSamples; // unset: kMaxSamples, or kMaxDenoisedSamples when denoising
	unsigned frames = 0;				// 0: run until the window is closed
	std::string screenshot;
	std::optional<std::uint64_t> seed;
	bool cpu = false;	  // render on the CPU even if there is a GPU
	bool denoise = false; // start with denoising on (the D key toggles it)
	EnvironmentOptions environment;
	DisplayOptions display; // the starting exposure and tone mapping (keys change them)
};

constexpr Uint64 kTitleIntervalMilliseconds = 250;

// Where refining stops unless --max-samples says otherwise. A denoised image hardly changes after
// about a hundred samples, so with denoising on it stops much earlier.
constexpr unsigned kMaxSamples = 1024;
constexpr unsigned kMaxDenoisedSamples = 128;

std::string timestampedName()
{
	const std::time_t now = std::time(nullptr);
	char text[64];
	std::strftime(text, sizeof text, "viewer %Y-%m-%d %H-%M-%S.bmp", std::localtime(&now));
	return text;
}

// The exposure keys' step, in stops, and how far they go.
constexpr float kExposureStep = 0.5f;
constexpr float kMaxExposure = 20.f;

bool saveBmp(const Image &image, const DisplayOptions &display, const std::string &path)
{
	std::ofstream file(path, std::ios::binary);
	if (!file)
	{
		return false;
	}
	encodeBmp(image, file, display);
	return static_cast<bool>(file);
}

// The streaming texture the image is uploaded to, recreated when the render size changes.
class Display
{
private:
	SDL_Renderer *m_renderer;
	SDL_Texture *m_texture = nullptr;
	unsigned m_width = 0;
	unsigned m_height = 0;
	std::vector<unsigned char> m_pixels;

public:
	explicit Display(SDL_Renderer *renderer) : m_renderer(renderer) {}

	Display(const Display &) = delete;
	Display &operator=(const Display &) = delete;

	~Display()
	{
		if (m_texture != nullptr)
		{
			SDL_DestroyTexture(m_texture);
		}
	}

	bool show(const Image &image, const DisplayOptions &display)
	{
		if (m_texture == nullptr || image.width() != m_width || image.height() != m_height)
		{
			if (m_texture != nullptr)
			{
				SDL_DestroyTexture(m_texture);
			}
			m_width = image.width();
			m_height = image.height();
			m_texture =
				SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
								  static_cast<int>(m_width), static_cast<int>(m_height));
			if (m_texture == nullptr)
			{
				return false;
			}
			SDL_SetTextureScaleMode(m_texture, SDL_SCALEMODE_LINEAR);
		}
		toRgba8(image, m_pixels, display);
		SDL_UpdateTexture(m_texture, nullptr, m_pixels.data(), static_cast<int>(4 * m_width));
		SDL_RenderClear(m_renderer);
		SDL_RenderTexture(m_renderer, m_texture, nullptr, nullptr); // stretched over the window
		SDL_RenderPresent(m_renderer);
		return true;
	}
};

int run(const Options &options)
{
	LoadedScene loaded = loadSceneFile(options.scene, options.environment);
	ViewController view(loaded.camera, options.width, options.height);
	Renderer renderer(view.frame(0).camera, std::move(loaded.scene));
	if (options.seed.has_value())
	{
		renderer.setSeed(*options.seed);
	}
	std::string device = options.cpu ? "CPU" : useGpuIfAvailable(renderer, std::cerr);

	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		std::cerr << "Could not start SDL: " << SDL_GetError() << "\n";
		return 1;
	}
	SDL_Window *window = SDL_CreateWindow("path-tracer-viewer", static_cast<int>(options.width),
										  static_cast<int>(options.height), SDL_WINDOW_RESIZABLE);
	SDL_Renderer *sdlRenderer = window != nullptr ? SDL_CreateRenderer(window, nullptr) : nullptr;
	if (sdlRenderer == nullptr)
	{
		std::cerr << "Could not open a window: " << SDL_GetError() << "\n";
		if (window != nullptr)
		{
			SDL_DestroyWindow(window);
		}
		SDL_Quit();
		return 1;
	}

	const std::string sceneName = std::filesystem::path(options.scene).filename().string();
	Display screen(sdlRenderer);

	// Denoising: the denoised image is remade when the image has new samples, with OIDN's fast
	// setting, and once more with its best (sharper, about 3 times slower) when refining stops.
	std::unique_ptr<Denoiser> denoiser;
	bool denoise = false;
	Image denoised(1, 1);
	unsigned denoisedSamples = 0; // of the image `denoised` was made from; 0: none
	bool denoisedBest = false;	  // whether `denoised` was made at the best quality, or tried to
	auto setDenoise = [&](bool on) {
		if (on && denoiser == nullptr)
		{
			try
			{
				denoiser = std::make_unique<Denoiser>(Denoiser::Quality::Fast);
			}
			catch (const std::exception &failure)
			{
				std::cerr << "Cannot denoise: " << failure.what() << "\n";
				return;
			}
		}
		denoise = on;
		denoisedSamples = 0;
	};
	setDenoise(options.denoise);
	DisplayOptions display = options.display;
	// What the window shows, and what S and --screenshot save.
	auto shown = [&]() -> const Image & { return denoise ? denoised : renderer.image(); };
	auto maxSamples = [&]() {
		return options.maxSamples.value_or(denoise ? kMaxDenoisedSamples : kMaxSamples);
	};

	Uint64 lastTitle = 0;
	double passMilliseconds = 0.0;
	unsigned frameCount = 0;
	bool running = true;
	int exitCode = 0;

	auto handle = [&](const SDL_Event &event) {
		switch (event.type)
		{
		case SDL_EVENT_QUIT:
			running = false;
			break;
		case SDL_EVENT_KEY_DOWN:
			if (event.key.key == SDLK_ESCAPE)
			{
				running = false;
			}
			else if (event.key.key == SDLK_R)
			{
				view.reset(SDL_GetTicks());
			}
			else if (event.key.key == SDLK_D && !event.key.repeat)
			{
				setDenoise(!denoise);
			}
			else if (event.key.key == SDLK_EQUALS || event.key.key == SDLK_KP_PLUS)
			{
				display.exposure = std::min(display.exposure + kExposureStep, kMaxExposure);
			}
			else if (event.key.key == SDLK_MINUS || event.key.key == SDLK_KP_MINUS)
			{
				display.exposure = std::max(display.exposure - kExposureStep, -kMaxExposure);
			}
			else if (event.key.key == SDLK_0)
			{
				display.exposure = 0.f;
			}
			else if (event.key.key == SDLK_T && !event.key.repeat)
			{
				display.toneMap =
					display.toneMap == ToneMap::Clip ? ToneMap::Filmic : ToneMap::Clip;
			}
			else if (event.key.key == SDLK_S && !event.key.repeat)
			{
				const std::string name = timestampedName();
				if (saveBmp(shown(), display, name))
				{
					std::cout << "saved " << name << "\n";
				}
				else
				{
					std::cerr << "could not write " << name << "\n";
				}
			}
			break;
		case SDL_EVENT_MOUSE_MOTION:
			if ((event.motion.state & SDL_BUTTON_LMASK) != 0 &&
				(SDL_GetModState() & SDL_KMOD_SHIFT) == 0)
			{
				view.orbit(event.motion.xrel, event.motion.yrel, SDL_GetTicks());
			}
			else if ((event.motion.state &
					  (SDL_BUTTON_LMASK | SDL_BUTTON_MMASK | SDL_BUTTON_RMASK)) != 0)
			{
				// Shift + left drag, or the middle or right button.
				view.pan(event.motion.xrel, event.motion.yrel, SDL_GetTicks());
			}
			break;
		case SDL_EVENT_MOUSE_WHEEL:
			view.zoom(event.wheel.y, SDL_GetTicks());
			break;
		default:
			break;
		}
	};

	while (running)
	{
		int windowWidth = 0;
		int windowHeight = 0;
		SDL_GetWindowSize(window, &windowWidth, &windowHeight);
		if (windowWidth > 0 && windowHeight > 0)
		{
			view.resize(static_cast<unsigned>(windowWidth), static_cast<unsigned>(windowHeight));
		}

		// Nothing to compute: wait for the mouse instead of keeping every core busy.
		const bool idle = renderer.samples() >= maxSamples() && !view.moving(SDL_GetTicks());
		SDL_Event event;
		bool haveEvent = (idle && options.frames == 0) ? SDL_WaitEventTimeout(&event, 100)
													   : SDL_PollEvent(&event);
		while (haveEvent)
		{
			handle(event);
			haveEvent = SDL_PollEvent(&event);
		}
		if (!running)
		{
			break;
		}

		const ViewController::Frame frame = view.frame(SDL_GetTicks());
		if (frame.restart)
		{
			renderer.setCamera(frame.camera);
			denoisedSamples = 0; // a new image, even if it has as many samples as the last one
		}
		if (frame.preview || renderer.samples() < maxSamples())
		{
			const auto start = std::chrono::steady_clock::now();
			renderer.render(1);
			if (device != "CPU" && renderer.gpuName().empty())
			{
				std::cerr << "The GPU failed, rendering on the CPU from now on: "
						  << renderer.gpuFailure() << "\n";
				device = "CPU";
			}
			const std::chrono::duration<double, std::milli> elapsed =
				std::chrono::steady_clock::now() - start;
			passMilliseconds = elapsed.count();
		}

		const bool finished = !frame.preview && renderer.samples() >= maxSamples();
		if (denoise && (denoisedSamples != renderer.samples() || (finished && !denoisedBest)))
		{
			try
			{
				if (denoised.width() != renderer.image().width() ||
					denoised.height() != renderer.image().height())
				{
					denoised = Image(renderer.image().width(), renderer.image().height());
				}
				denoiser->setQuality(finished ? Denoiser::Quality::High : Denoiser::Quality::Fast);
				denoiser->denoise(renderer.image(), renderer.albedo(), renderer.normal(), denoised);
				denoisedSamples = renderer.samples();
				denoisedBest = finished;
			}
			catch (const std::exception &failure)
			{
				if (finished && denoisedSamples == renderer.samples())
				{
					// Only the final, best denoise failed: keep showing the fast one.
					std::cerr << "Denoising at the best quality failed, keeping the fast result: "
							  << failure.what() << "\n";
					denoisedBest = true;
				}
				else
				{
					std::cerr << "Denoising failed, turning it off: " << failure.what() << "\n";
					setDenoise(false);
				}
			}
		}

		if (!screen.show(shown(), display))
		{
			std::cerr << "Could not create a texture: " << SDL_GetError() << "\n";
			exitCode = 1;
			break;
		}

		if (SDL_GetTicks() - lastTitle >= kTitleIntervalMilliseconds)
		{
			char title[256];
			char exposure[32] = "";
			if (display.exposure != 0.f)
			{
				std::snprintf(exposure, sizeof exposure, " - %+.1f EV", display.exposure);
			}
			std::snprintf(
				title, sizeof title, "%s - %s - %u spp - %.0f ms per pass - %ux%u%s%s%s%s",
				sceneName.c_str(), device.c_str(), renderer.samples(), passMilliseconds,
				renderer.image().width(), renderer.image().height(), denoise ? " - denoised" : "",
				exposure, display.toneMap == ToneMap::Filmic ? " - filmic" : "",
				frame.preview ? " (preview)" : "");
			SDL_SetWindowTitle(window, title);
			lastTitle = SDL_GetTicks();
		}

		if (options.frames != 0 && ++frameCount >= options.frames)
		{
			running = false;
		}
	}

	if (exitCode == 0 && !options.screenshot.empty())
	{
		if (saveBmp(shown(), display, options.screenshot))
		{
			std::cout << "wrote " << options.screenshot << " (" << renderer.samples() << " spp, "
					  << renderer.image().width() << "x" << renderer.image().height() << ")\n";
		}
		else
		{
			std::cerr << "could not write " << options.screenshot << "\n";
			exitCode = 1;
		}
	}

	SDL_DestroyRenderer(sdlRenderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return exitCode;
}
} // namespace

int main(int argc, char **argv)
{
	Options options;
	CLI::App app{"Shows a scene in a window and refines it as you look around.\n"
				 "Left drag: orbit. Shift + left drag, or middle/right drag: pan. Wheel: zoom.\n"
				 "R: reset the view. S: save the image. Esc: quit."};
	app.add_option("--scene", options.scene, "Scene file: glTF 2.0 (.gltf, .glb)")
		->required()
		->check(CLI::ExistingFile);
	app.add_option("--width", options.width, "Window width in pixels")
		->check(CLI::Range(16u, 8192u));
	app.add_option("--height", options.height, "Window height in pixels")
		->check(CLI::Range(16u, 8192u));
	app.add_option(
		   "--max-samples", options.maxSamples,
		   "Stop refining at this many samples per pixel (the processor then idles; default " +
			   std::to_string(kMaxSamples) + ", or " + std::to_string(kMaxDenoisedSamples) +
			   " with denoising on)")
		->check(CLI::Range(1u, 100000000u));
	app.add_option("--seed", options.seed, "Random seed (the same seed gives the same image)");
	app.add_flag("--denoise", options.denoise,
				 "Start with denoising on (Intel Open Image Denoise; the D key toggles it)");
	app.add_flag("--cpu", options.cpu,
				 "Render on the CPU even if there is a GPU (by default the GPU renders where this "
				 "build has one: Metal, on macOS)");
	app.add_option("--frames", options.frames,
				   "Run this many passes and exit instead of waiting for the window to close "
				   "(for tests; use with --screenshot)");
	app.add_option("--screenshot", options.screenshot, "Write the final image to this BMP file");
	addEnvironmentOptions(app, options.environment);
	addDisplayOptions(app, options.display);
	CLI11_PARSE(app, argc, argv);

	try
	{
		return run(options);
	}
	catch (const std::exception &error)
	{
		std::cerr << "error: " << error.what() << "\n";
		return 1;
	}
}
