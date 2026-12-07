#include <doctest/doctest.h>

#include "test_scenes.h"
#include "view_controller.h"

namespace
{
ViewController controller(unsigned width = 400, unsigned height = 200)
{
	return ViewController(loadSceneByName("cornell").camera, width, height);
}

// The size a frame renders at, read back from its camera.
unsigned widthOf(const ViewController::Frame &frame)
{
	return frame.camera.width();
}
unsigned heightOf(const ViewController::Frame &frame)
{
	return frame.camera.height();
}
} // namespace

TEST_CASE("view: the first frame is full size and starts the renderer; later ones continue")
{
	ViewController view = controller();
	const auto first = view.frame(1000);
	CHECK(first.restart);
	CHECK_FALSE(first.preview);
	CHECK(widthOf(first) == 400);
	CHECK(heightOf(first) == 200);
	for (std::uint64_t t = 1010; t < 5000; t += 500)
	{
		const auto next = view.frame(t);
		CHECK_FALSE(next.restart);
		CHECK_FALSE(next.preview);
	}
	CHECK_FALSE(view.moving(9999));
}

TEST_CASE("view: moving renders small, and a moment after it stops it goes back to full size")
{
	ViewController view = controller();
	view.frame(0);
	view.orbit(5.f, 0.f, 1000);

	const auto moving = view.frame(1000);
	CHECK(moving.preview);
	CHECK(moving.restart);
	CHECK(widthOf(moving) == 100); // 400 / 4
	CHECK(heightOf(moving) == 50);

	// Still moving, within the settle time: keeps rendering (and refining) at the small size.
	const auto still = view.frame(1000 + ViewController::kSettleMilliseconds - 1);
	CHECK(still.preview);
	CHECK_FALSE(still.restart);
	CHECK(view.moving(1000 + ViewController::kSettleMilliseconds - 1));

	// Settled: the full size, which is a new size, so the renderer restarts there.
	const auto settled = view.frame(1000 + ViewController::kSettleMilliseconds);
	CHECK_FALSE(settled.preview);
	CHECK(settled.restart);
	CHECK(widthOf(settled) == 400);
	CHECK_FALSE(view.moving(1000 + ViewController::kSettleMilliseconds));

	// And then it just refines.
	CHECK_FALSE(view.frame(5000).restart);
}

TEST_CASE("view: every input restarts the renderer, and counts as moving")
{
	ViewController view = controller();
	view.frame(0);
	const auto settle = [&](std::uint64_t t) { view.frame(t); };
	view.orbit(1.f, 1.f, 1000);
	CHECK(view.moving(1001));
	CHECK(view.frame(1001).restart);
	settle(2000);
	view.pan(1.f, 1.f, 3000);
	CHECK(view.moving(3001));
	CHECK(view.frame(3001).restart);
	settle(4000);
	view.zoom(1.f, 5000);
	CHECK(view.moving(5001));
	CHECK(view.frame(5001).restart);
	settle(6000);
	view.reset(7000);
	CHECK(view.moving(7001));
	CHECK(view.frame(7001).restart);
}

TEST_CASE("view: a new window size restarts at that size, and a tiny window still renders")
{
	ViewController view = controller();
	view.frame(0);
	view.resize(640, 480);
	const auto resized = view.frame(10);
	CHECK(resized.restart);
	CHECK_FALSE(resized.preview);
	CHECK(widthOf(resized) == 640);
	CHECK(heightOf(resized) == 480);
	view.resize(640, 480); // the same size again: nothing changes
	CHECK_FALSE(view.frame(20).restart);

	ViewController tiny = controller(2, 3);
	tiny.frame(0);
	tiny.orbit(1.f, 0.f, 100);
	const auto small = tiny.frame(100);
	CHECK(widthOf(small) == 1); // never 0
	CHECK(heightOf(small) == 1);
}

TEST_CASE("view: the frame's camera follows the mouse and the window's aspect")
{
	ViewController view = controller(300, 100);
	const auto before = view.frame(0);
	view.orbit(40.f, 0.f, 10000);
	const auto after = view.frame(20000); // settled: full size
	CHECK(widthOf(after) == 300);
	// The orbit moved the camera: the centre ray differs from before.
	const Vec3f a = before.camera.generateRay(149.5f, 49.5f).direction;
	const Vec3f b = after.camera.generateRay(149.5f, 49.5f).direction;
	CHECK(glm::length(a - b) > 0.05f);
	// The origin is on the sphere around the target.
	const Point3f origin = after.camera.generateRay(0.f, 0.f).origin;
	CHECK(glm::distance(origin, Point3f(278.f, 273.f, 0.f)) ==
		  doctest::Approx(800.f).epsilon(1e-3));
}

TEST_CASE("view: panning is scaled by the window height")
{
	// Dragging by the window's whole height slides the scene by the height of the view at the
	// target (2 * tan(fov / 2) * distance), whatever the window's size.
	for (unsigned height : {100u, 480u})
	{
		ViewController view = controller(300, height);
		view.frame(0);
		view.pan(0.f, static_cast<float>(height), 10);
		const Point3f origin = view.frame(10000).camera.generateRay(0.f, 0.f).origin;
		CHECK(origin.y - 273.f ==
			  doctest::Approx(2.f * std::tan(glm::radians(39.5f) * 0.5f) * 800.f).epsilon(1e-3));
	}
}
