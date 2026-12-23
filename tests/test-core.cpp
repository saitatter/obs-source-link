// SPDX-License-Identifier: AGPL-3.0-or-later
#include "check.hpp"
#include "core/geometry.hpp"
#include "core/link-manager.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <vector>

using namespace sl;

namespace {

Pose pose(double x, double y, double width, double height, double angle = 0)
{
	const double rad = angle * std::numbers::pi / 180;
	return {{x, y}, {std::cos(rad), std::sin(rad)}, {-std::sin(rad), std::cos(rad)}, width, height};
}

void geometry()
{
	LinkConfig link;
	link.overlap = 0;
	link.aperture = {.1, .1, .1, .1};
	CHECK(samePose(solve(link, Endpoint::Content, pose(100, 200, 500, 300)).value(), pose(37.5, 162.5, 625, 375),
		       1e-9));
	link.aperture = {.1, .2, .05, .1};
	CHECK(samePose(solve(link, Endpoint::Frame, pose(20, 40, 1000, 600)).value(), pose(120, 160, 850, 420), 1e-9));
	const auto rotated = pose(20, 40, 1000, 600, 90);
	const auto inner = solve(link, Endpoint::Frame, rotated).value();
	CHECK(samePose(inner, pose(-100, 140, 850, 420, 90), 1e-9));
	CHECK(samePose(solve(link, Endpoint::Content, inner).value(), rotated, 1e-9));
	link.aperture = {};
	CHECK(samePose(solve(link, Endpoint::Frame, rotated).value(), rotated, 0));
	link.mode = Mode::FixedMargins;
	link.margins = {10, 20, 30, 40};
	CHECK(samePose(solve(link, Endpoint::Content, pose(100, 100, 500, 300)).value(), pose(90, 80, 540, 360), 1e-9));
	CHECK(!solve(link, Endpoint::Frame, pose(0, 0, 39, 50)));
	CHECK(!capture(pose(10, 10, 20, 20, 10), pose(0, 0, 100, 100)));
	CHECK(!capture(pose(-1, 10, 20, 20), pose(0, 0, 100, 100)));
	CHECK(!validInsets({std::numeric_limits<double>::quiet_NaN(), 0, 0, 0}, Mode::Aperture));
	CHECK(!validInsets({0, 0, std::numeric_limits<double>::infinity(), 0}, Mode::FixedMargins));
	CHECK(!validInsets({-.01, 0, 0, 0}, Mode::Aperture));
	CHECK(!validInsets({.5, 0, .5, 0}, Mode::Aperture));
	CHECK(!validInsets({0, .9999999, 0, 0}, Mode::Aperture));
	CHECK(!apertureFitsSource({.99, 0, 0, 0}, 99, 9));
	CHECK(!validPose(pose(1e8, 0, 100, 100)));
	CHECK(!validPose(pose(0, 0, 0, 100)));
	CHECK(!effectiveSize(100, 10, {80, 0, 20, 0}));
	const auto size = effectiveSize(1920, 1080, {160, 0, 160, 0}).value();
	CHECK(800 / size.x == .5 && 540 / size.y == .5);
	CHECK(samePose(pose(10, 20, 500, 300, 359.999), pose(10, 20, 500, 300)));

	auto invalidCorners = corners(rotated);
	std::swap(invalidCorners[1], invalidCorners[2]);
	CHECK(!boxPose(invalidCorners));
	invalidCorners = corners(rotated);
	invalidCorners[2] = invalidCorners[2] + rotated.xAxis * 12;
	CHECK(!boxPose(invalidCorners));
	invalidCorners = corners(rotated);
	invalidCorners[3].x += 2;
	CHECK(!boxPose(invalidCorners));

	for (const auto h : {Align::Start, Align::Center, Align::End})
		for (const auto v : {Align::Start, Align::Center, Align::End})
			for (const double angle : {30, 90, 180}) {
				const auto target = pose(10, 20, 333.75, 553.75, angle);
				const auto offset = anchor(target.width, target.height, h, v);
				CHECK(offset.x == (h == Align::Start ? 0 : h == Align::Center ? 166 : 333));
				CHECK(offset.y == (v == Align::Start ? 0 : v == Align::Center ? 276 : 553));
				const auto position = target.origin + target.xAxis * offset.x + target.yAxis * offset.y;
				CHECK(std::abs((position - target.xAxis * offset.x - target.yAxis * offset.y).x - 10) <
				      1e-9);
			}

	std::mt19937 rng(0x896de1);
	std::uniform_real_distribution<double> unit;
	for (int i = 0; i < 2500; ++i) {
		const auto frame = pose(unit(rng) * 800, unit(rng) * 800, 20 + unit(rng) * 3000, 20 + unit(rng) * 3000,
					unit(rng) * 360);
		link.mode = i % 2 ? Mode::FixedMargins : Mode::Aperture;
		link.aperture = {unit(rng) * .45, unit(rng) * .45, unit(rng) * .45, unit(rng) * .45};
		link.margins = {unit(rng) * 8, unit(rng) * 8, unit(rng) * 8, unit(rng) * 8};
		const auto content = solve(link, Endpoint::Frame, frame).value();
		CHECK(samePose(solve(link, Endpoint::Content, content).value(), frame, 1e-8));
		CHECK(samePose(boxPose(corners(frame)).value(), frame, 1e-8));
		if (link.mode == Mode::Aperture) {
			const auto insets = capture(content, frame).value();
			CHECK(std::abs(insets.left - link.aperture.left) < 1e-9);
			CHECK(std::abs(insets.top - link.aperture.top) < 1e-9);
			CHECK(std::abs(insets.right - link.aperture.right) < 1e-9);
			CHECK(std::abs(insets.bottom - link.aperture.bottom) < 1e-9);
		}
	}
}

struct Fake {
	LinkConfig config;
	Runtime state;
	Snapshots pair;
	std::array<Observation, 2> events{};
	int64_t time{};
	unsigned writes{};
	bool settersWork{true};

	explicit Fake(Direction direction)
	{
		config.direction = direction;
		config.overlap = 0;
		config.aperture = {.1, .1, .1, .1};
		change(Endpoint::Content, pose(100, 100, 400, 240), 0);
		change(Endpoint::Frame, pose(50, 70, 500, 300), 0);
	}

	void change(Endpoint endpoint, const Pose &next, uint64_t sequence, bool echo = false)
	{
		auto &at = pair[index(endpoint)];
		at.status = Status::Active;
		at.width = at.height = 1000;
		at.position = next.origin;
		at.scale = {next.width / at.width, next.height / at.height};
		at.angle = std::atan2(next.xAxis.y, next.xAxis.x) * 180 / std::numbers::pi;
		at.pose = next;
		at.matrixCurrent = true;
		events[index(endpoint)] = {sequence, echo};
	}

	std::optional<Write> run()
	{
		const auto result = reconcile(config, state, pair, events, time);
		events = {};
		if (result) {
			++writes;
			if (settersWork)
				change(result->follower, result->desired, 1, true);
		}
		return result;
	}
};

void policy()
{
	for (const auto direction : {Direction::ContentToFrame, Direction::FrameToContent, Direction::Bidirectional}) {
		Fake f(direction);
		CHECK(!f.run());
		const auto driver = initialAuthority(f.config);
		const auto follower = other(driver);
		f.change(driver, pose(25, 35, 600, 500, 30), 2);
		CHECK(f.run()->follower == follower);
		CHECK(!f.run());
		f.events[index(follower)] = {3, false};
		CHECK(!f.run());
		f.change(follower, pose(40, 50, 400, 600, 80), 4);
		CHECK(f.run()->follower == (direction == Direction::Bidirectional ? driver : follower));
		CHECK(!f.run());
		CHECK(f.writes == 2);
	}

	Fake f(Direction::Bidirectional);
	CHECK(!f.run());
	f.change(Endpoint::Content, pose(30, 40, 500, 300), 1);
	CHECK(f.run()->follower == Endpoint::Frame);
	f.change(Endpoint::Frame, pose(90, 45, 200, 160), 2);
	CHECK(f.run()->follower == Endpoint::Content);
	CHECK(!f.run());

	auto moved = f.pair;
	for (auto &item : moved)
		item.pose.origin = item.pose.origin + Vec2{50, 50};
	f.change(Endpoint::Content, moved[0].pose, 3);
	f.change(Endpoint::Frame, moved[1].pose, 4);
	CHECK(!f.run());
	f.change(Endpoint::Content, pose(1, 2, 50, 50), 5);
	f.change(Endpoint::Frame, pose(100, 100, 200, 200), 6);
	CHECK(f.run()->follower == Endpoint::Content);
	CHECK(!f.run());
	auto &a = f.pair[0];
	a.width = 2000;
	a.pose.width *= 2;
	CHECK(f.run()->follower == Endpoint::Content);
	CHECK(!f.run());
	a.status = Status::Waiting;
	CHECK(!f.run() && f.state.status == Status::Waiting);
	a.status = Status::Active;
	a.pose.width /= 2;
	CHECK(f.run()->follower == Endpoint::Content);
	CHECK(!f.run());
	f.config.enabled = false;
	f.change(Endpoint::Frame, pose(0, 0, 400, 400), 7);
	CHECK(!f.run() && f.state.status == Status::Paused);
	f.config.enabled = true;
	f.state = {};
	f.state.forced = Endpoint::Frame;
	CHECK(f.run()->follower == Endpoint::Content);
	a.status = Status::Missing;
	CHECK(!f.run() && f.state.status == Status::Missing);
	CHECK(!f.state.pending);

	Fake retry(Direction::ContentToFrame);
	CHECK(!retry.run());
	retry.settersWork = false;
	retry.change(Endpoint::Content, pose(100, 100, 70, 90), 7);
	CHECK(retry.run());
	retry.time = 39;
	CHECK(!retry.run());
	retry.time = 40;
	CHECK(retry.run());
	retry.time = 80;
	CHECK(!retry.run() && retry.state.status == Status::Failed);
	retry.time = 1000;
	CHECK(!retry.run() && retry.writes == 2);

	Fake delayed(Direction::ContentToFrame);
	CHECK(!delayed.run());
	delayed.change(Endpoint::Content, pose(20, 20, 200, 160, 30), 1);
	CHECK(delayed.run());
	delayed.pair[1].matrixCurrent = false;
	CHECK(!delayed.run() && delayed.state.pending);
	delayed.pair[1].matrixCurrent = true;
	CHECK(!delayed.run() && !delayed.state.pending && delayed.writes == 1);
	CHECK(delayed.state.confirmedWrites == 1);

	Fake conflict(Direction::Bidirectional);
	CHECK(!conflict.run());
	for (int i = 0; i < 20; ++i) {
		conflict.time = i * 10;
		conflict.change(i % 2 ? Endpoint::Content : Endpoint::Frame, pose(i * 20, 0, 50, 60), i + 5);
		conflict.run();
		conflict.run();
	}
	CHECK(conflict.state.status == Status::Conflict && conflict.writes < 16);
}

void manager()
{
	LinkManager manager;
	LinkConfig link;
	link.id = "one";
	link.items = {ItemKey{{"scene", 9007199254740993}, "camera"}, ItemKey{{"scene", 2}, "frame"}};
	CHECK(manager.put(link) == ConfigError::None);
	CHECK(manager.affected(link.items[0].placement).contains("one"));
	auto copy = link;
	copy.id = "two";
	CHECK(manager.put(copy) == ConfigError::Duplicate);
	copy.items[1].placement.itemId = 3;
	CHECK(manager.put(copy) == ConfigError::Occupied);
	copy.enabled = false;
	CHECK(manager.put(copy) == ConfigError::None);
	copy.items[1] = copy.items[0];
	CHECK(manager.put(copy) == ConfigError::Invalid);
	manager.markRemoved(link.items[0].placement);
	CHECK(manager.find("one")->config.removed[0] && manager.find("one")->runtime.status == Status::Missing);
	CHECK(manager.find("two")->config.removed[0] && manager.find("two")->runtime.status == Status::Paused);
	manager.erase("one");
	CHECK(manager.affected(link.items[0].placement).size() == 1);
	manager.clear();
	CHECK(manager.affected(link.items[0].placement).empty());
}

void apertureDetection()
{
	// 100x60 frame with outer transparent margin (2px) and interior hole at x=[10,89], y=[12,51]
	constexpr uint32_t w = 100, h = 60;
	std::vector<uint8_t> alpha(w * h, 255);
	for (uint32_t y = 0; y < h; ++y)
		for (uint32_t x = 0; x < w; ++x) {
			const bool outer = x < 2 || x >= w - 2 || y < 2 || y >= h - 2;
			const bool hole = x >= 10 && x < 90 && y >= 12 && y < 52;
			const bool tinyDot = x == 5 && y == 5;
			if (outer || hole || tinyDot)
				alpha[y * w + x] = 0;
		}
	const auto detected = detectTransparentAperture(alpha.data(), w, h);
	CHECK(detected.has_value());
	CHECK(std::abs(detected->left - 0.10) < 1e-9);
	CHECK(std::abs(detected->top - 0.20) < 1e-9);
	CHECK(std::abs(detected->right - 0.10) < 1e-9);
	CHECK(std::abs(detected->bottom - (8.0 / 60.0)) < 1e-9);

	std::vector<uint8_t> opaque(w * h, 255);
	CHECK(!detectTransparentAperture(opaque.data(), w, h).has_value());
	std::vector<uint8_t> clear(w * h, 0);
	CHECK(!detectTransparentAperture(clear.data(), w, h).has_value());
}

void borderScaling()
{
	LinkConfig base;
	base.aperture = {0.10, 0.20, 0.05, 0.10};
	base.borderScale = 1.0;
	base.overlap = 0;
	const auto content = pose(200, 150, 850, 420);
	const auto frame1x = solve(base, Endpoint::Content, content);
	CHECK(frame1x.has_value());
	// At 1x: left=100, right=50, top=120, bottom=60 -> frame is 1000x600 at (100, 30)
	CHECK(std::abs(frame1x->width - 1000.0) < 1e-6);
	CHECK(std::abs(frame1x->height - 600.0) < 1e-6);

	auto thick = base;
	thick.borderScale = 2.0;
	const auto frame2x = solve(thick, Endpoint::Content, content);
	CHECK(frame2x.has_value());
	// At 2x: left=200, right=100, top=240, bottom=120 -> frame is 1150x780 at (0, -90)
	CHECK(std::abs(frame2x->width - 1150.0) < 1e-6);
	CHECK(std::abs(frame2x->height - 780.0) < 1e-6);
	CHECK(std::abs(frame2x->origin.x - 0.0) < 1e-6);
	CHECK(std::abs(frame2x->origin.y - (-90.0)) < 1e-6);
	const auto back2x = solve(thick, Endpoint::Frame, *frame2x);
	CHECK(back2x && samePose(*back2x, content, 1e-6));

	auto thin = base;
	thin.borderScale = 0.5;
	const auto frameHalf = solve(thin, Endpoint::Content, content);
	CHECK(frameHalf.has_value());
	// At 0.5x: left=50, right=25, top=60, bottom=30 -> frame is 925x510 at (150, 90)
	CHECK(std::abs(frameHalf->width - 925.0) < 1e-6);
	CHECK(std::abs(frameHalf->height - 510.0) < 1e-6);
	CHECK(std::abs(frameHalf->origin.x - 150.0) < 1e-6);
	CHECK(std::abs(frameHalf->origin.y - 90.0) < 1e-6);

	CHECK(!validBorderScale(0.0) && !validBorderScale(-1.0) && validBorderScale(1.0) && validBorderScale(2.5));
}

void contentOverlap()
{
	LinkConfig link;
	link.aperture = {0.1, 0.2, 0.05, 0.1};
	CHECK(link.overlap == defaultOverlap);
	link.overlap = 2;
	// A 1000x600 frame opens at (120, 160) for 850x420; Content reaches 2 px under every side.
	const auto frame = pose(20, 40, 1000, 600);
	const auto content = solve(link, Endpoint::Frame, frame).value();
	CHECK(samePose(content, pose(118, 158, 854, 424), 1e-9));
	CHECK(samePose(solve(link, Endpoint::Content, content).value(), frame, 1e-9));

	// The same canvas distance applies when rotated.
	const auto turned = solve(link, Endpoint::Frame, pose(20, 40, 1000, 600, 90)).value();
	CHECK(samePose(turned, pose(-98, 138, 854, 424, 90), 1e-9));

	// Sides without a border stay flush instead of leaking outside the frame.
	link.aperture = {0, 0.2, 0, 0.1};
	CHECK(samePose(solve(link, Endpoint::Frame, frame).value(), pose(20, 158, 1000, 424), 1e-9));

	// Fixed margins keep their exact distance.
	link.mode = Mode::FixedMargins;
	link.margins = {10, 10, 10, 10};
	CHECK(samePose(solve(link, Endpoint::Content, pose(100, 100, 50, 50)).value(), pose(90, 90, 70, 70), 1e-9));

	link.mode = Mode::Aperture;
	link.aperture = {0.1, 0.2, 0.05, 0.1};
	CHECK(!solve(link, Endpoint::Content, pose(0, 0, 4, 100)));
	for (const double invalid : {-1.0, maximumOverlap + 1, std::numeric_limits<double>::quiet_NaN()}) {
		CHECK(!validOverlap(invalid));
		link.overlap = invalid;
		CHECK(!solve(link, Endpoint::Frame, frame));
	}

	// Every border mode stays invertible, so bidirectional links do not drift.
	std::mt19937 rng(0x51ea);
	std::uniform_real_distribution<double> unit;
	const Vec2 frameSource{1000, 600};
	for (int i = 0; i < 2500; ++i) {
		link.overlap = unit(rng) * 4;
		link.preserveCorners = i % 2;
		link.borderScale = 0.5 + unit(rng) * 2;
		link.aperture = {unit(rng) * .3, unit(rng) * .3, unit(rng) * .3, unit(rng) * .3};
		const auto start = pose(unit(rng) * 800, unit(rng) * 800, 20 + unit(rng) * 2000, 20 + unit(rng) * 2000,
					unit(rng) * 360);
		const auto outer = solve(link, Endpoint::Content, start, frameSource).value();
		CHECK(samePose(solve(link, Endpoint::Frame, outer, frameSource).value(), start, 1e-6));
	}
}

void visibilityPolicy()
{
	LinkConfig link;
	link.direction = Direction::ContentToFrame;
	link.syncVisibility = false;
	VisibilityRuntime state;
	Snapshots pair;
	pair[0].status = Status::Active;
	pair[1].status = Status::Active;
	pair[0].visible = false;
	pair[1].visible = true;
	CHECK(!reconcileVisibility(link, state, pair, {}).has_value());

	link.syncVisibility = true;
	auto write = reconcileVisibility(link, state, pair, {});
	CHECK(write && write->follower == Endpoint::Frame && !write->visible);
	pair[1].visible = false;
	CHECK(!reconcileVisibility(link, state, pair, {}).has_value());

	// Follower manually toggled back on in one-way mode -> reconciles back to driver.
	pair[1].visible = true;
	write = reconcileVisibility(link, state, pair, {Observation{}, Observation{1, false}});
	CHECK(write && write->follower == Endpoint::Frame && !write->visible);
	pair[1].visible = false;
	CHECK(!reconcileVisibility(link, state, pair, {Observation{}, Observation{2, true}}).has_value());

	// Bidirectional visibility sync with echo suppression.
	link.direction = Direction::Bidirectional;
	state = {};
	pair[0].visible = true;
	pair[1].visible = true;
	CHECK(!reconcileVisibility(link, state, pair, {}).has_value());
	pair[1].visible = false;
	write = reconcileVisibility(link, state, pair, {Observation{}, Observation{3, false}});
	CHECK(write && write->follower == Endpoint::Content && !write->visible);
	pair[0].visible = false;
	CHECK(!reconcileVisibility(link, state, pair, {Observation{4, true}, Observation{}}).has_value());
	pair[0].visible = true;
	write = reconcileVisibility(link, state, pair, {Observation{5, false}, Observation{}});
	CHECK(write && write->follower == Endpoint::Frame && write->visible);
}

void placement()
{
	auto near = [](double a, double b, double eps = 1e-6) {
		return std::abs(a - b) <= eps;
	};
	const Vec2 canvas{1920, 1080};
	const Pose content{{120, 110}, {1, 0}, {0, 1}, 320, 180};
	const Pose frame{{100, 100}, {1, 0}, {0, 1}, 360, 200};
	const auto bounds = combinedBounds(content, frame);
	CHECK(near(bounds.minX, 100) && near(bounds.minY, 100));
	CHECK(near(bounds.maxX, 460) && near(bounds.maxY, 300));

	// All 8 cardinal points + center with 0 margin.
	const auto nw = placementDelta(bounds, canvas, {0.0, 0.0}, 0.0);
	CHECK(nw && near(bounds.minX + nw->x, 0) && near(bounds.minY + nw->y, 0));
	const auto se = placementDelta(bounds, canvas, {1.0, 1.0}, 0.0);
	CHECK(se && near(bounds.maxX + se->x, 1920) && near(bounds.maxY + se->y, 1080));
	const auto center = placementDelta(bounds, canvas, {0.5, 0.5}, 0.0);
	CHECK(center && near(bounds.minX + center->x, 780) && near(bounds.minY + center->y, 440));
	const auto north = placementDelta(bounds, canvas, {0.5, 0.0}, 0.0);
	CHECK(north && near(bounds.minX + north->x, 780) && near(bounds.minY + north->y, 0));

	// Intermediate point between NW and N with 24 px margin.
	const auto custom = placementDelta(bounds, canvas, {0.25, 0.0}, 24.0);
	CHECK(custom);
	const auto movedContent = translatePose(content, *custom);
	const auto movedFrame = translatePose(frame, *custom);
	const auto movedBounds = combinedBounds(movedContent, movedFrame);
	CHECK(near(movedBounds.minY, 24.0));
	CHECK(near(movedBounds.minX, 24.0 + 0.25 * (1920.0 - 48.0 - 360.0)));
	const auto roundTrip = normalizedPlacement(movedBounds, canvas, 24.0);
	CHECK(near(roundTrip.x, 0.25) && near(roundTrip.y, 0.0));

	// Rotated pair stays inside canvas bounds.
	const double rad = 30.0 * std::numbers::pi / 180.0;
	const Vec2 rx{std::cos(rad), std::sin(rad)};
	const Vec2 ry{-rx.y, rx.x};
	const Pose rotFrame{{500, 400}, rx, ry, 400, 200};
	const Pose rotContent{{520, 420}, rx, ry, 300, 150};
	const auto rotBounds = combinedBounds(rotContent, rotFrame);
	const auto rotNe = placementDelta(rotBounds, canvas, {1.0, 0.0}, 10.0);
	CHECK(rotNe);
	const auto movedRotBounds = combinedBounds(translatePose(rotContent, *rotNe), translatePose(rotFrame, *rotNe));
	CHECK(near(movedRotBounds.maxX, 1910.0) && near(movedRotBounds.minY, 10.0));

	// Oversized pair centers gracefully without inverting.
	const Bounds oversized{0, 0, 2000, 1200};
	const auto overDelta = placementDelta(oversized, canvas, {1.0, 0.0}, 20.0);
	CHECK(overDelta && near(oversized.minX + overDelta->x, -40.0) && near(oversized.minY + overDelta->y, -60.0));

	// Snap helper: cardinal points, edge-sliding between points, and free interior.
	const auto snappedCorner = snapNormalizedAnchor({0.03, 0.04}, 0.06);
	CHECK(near(snappedCorner.x, 0.0) && near(snappedCorner.y, 0.0));
	const auto snappedEdge = snapNormalizedAnchor({0.25, 0.03}, 0.06);
	CHECK(near(snappedEdge.x, 0.25) && near(snappedEdge.y, 0.0));
	const auto freeInterior = snapNormalizedAnchor({0.25, 0.30}, 0.06);
	CHECK(near(freeInterior.x, 0.25) && near(freeInterior.y, 0.30));

	// Invalid inputs rejected.
	CHECK(!placementDelta(bounds, {0, 1080}, {0.5, 0.5}, 0.0).has_value());
	CHECK(!placementDelta(bounds, canvas, {0.5, 0.5}, -5.0).has_value());

	// Outer transparent padding detection and insetPose.
	constexpr uint32_t imgW = 100, imgH = 100;
	std::vector<uint8_t> imgAlpha(imgW * imgH, 0);
	for (uint32_t y = 20; y < 80; ++y)
		for (uint32_t x = 10; x < 90; ++x)
			imgAlpha[static_cast<std::size_t>(y) * imgW + x] = 255;
	const auto outer = detectOpaqueOuterInsets(imgAlpha.data(), imgW, imgH);
	CHECK(outer && near(outer->left, 0.10) && near(outer->top, 0.20) && near(outer->right, 0.10) &&
	      near(outer->bottom, 0.20));
	const Pose paddedFrame{{0, 0}, {1, 0}, {0, 1}, 500, 400};
	const Pose trimmed = insetPose(paddedFrame, *outer);
	CHECK(near(trimmed.origin.x, 50) && near(trimmed.origin.y, 80) && near(trimmed.width, 400) &&
	      near(trimmed.height, 240));
	// Snapping to Bottom-Left with 0 px margin aligns the visible border, pushing transparent padding off-canvas.
	const auto visBounds = combinedBounds(trimmed, trimmed);
	const auto bl = placementDelta(visBounds, canvas, {0.0, 1.0}, 0.0);
	CHECK(bl && near(paddedFrame.origin.x + bl->x, -50.0) && near(visBounds.minX + bl->x, 0.0) &&
	      near(visBounds.maxY + bl->y, 1080.0));

	// Antialiased edges and faint stray pixels outside the solid border are skipped.
	constexpr uint32_t softW = 320, softH = 256;
	std::vector<uint8_t> soft(softW * softH, 0);
	const auto fill = [&](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, uint8_t value) {
		for (uint32_t y = y0; y < y1; ++y)
			for (uint32_t x = x0; x < x1; ++x)
				soft[static_cast<std::size_t>(y) * softW + x] = value;
	};
	fill(19, 29, 300, 201, 64);
	fill(20, 30, 299, 200, 250);
	fill(60, 201, 90, 203, 26);
	const auto solidOuter = detectOpaqueOuterInsets(soft.data(), softW, softH);
	CHECK(solidOuter && near(solidOuter->left * softW, 20) && near(solidOuter->top * softH, 30) &&
	      near(solidOuter->right * softW, 21) && near(solidOuter->bottom * softH, 56));
	// An evenly translucent frame keeps its own edge.
	std::ranges::fill(soft, uint8_t{0});
	fill(20, 30, 299, 200, 90);
	const auto glass = detectOpaqueOuterInsets(soft.data(), softW, softH);
	CHECK(glass && near(glass->left * softW, 20) && near(glass->bottom * softH, 56));

	// Corner rounding is measured from the artwork.
	CHECK(detectFrameEdges(soft.data(), softW, softH)->rounding == Vec2{});
	std::ranges::fill(soft, uint8_t{0});
	for (int y = 30; y < 200; ++y)
		for (int x = 20; x < 299; ++x) {
			const double dx = std::max({40 - x - 0.5, x + 0.5 - 279, 0.0});
			const double dy = std::max({50 - y - 0.5, y + 0.5 - 180, 0.0});
			if (std::hypot(dx, dy) <= 20)
				soft[static_cast<std::size_t>(y) * softW + static_cast<std::size_t>(x)] = 255;
		}
	const auto edges = detectFrameEdges(soft.data(), softW, softH);
	CHECK(edges && near(edges->outer.left * softW, 20) && near(edges->outer.bottom * softH, 56));
	CHECK(edges->rounding.x * softW > 12 && edges->rounding.x * softW < 20 &&
	      near(edges->rounding.x * softW, edges->rounding.y * softH));

	// Only corners at a canvas edge are filled; the others follow the chosen radius.
	const std::array<Vec2, 4> docked{{{-0.4, 0.3}, {300, 0.3}, {-0.4, 200}, {300, 200}}};
	using Radii = std::array<std::optional<double>, 4>;
	CHECK((cornerRadii(docked, canvas, {}, true) == Radii{0.0, 0.0, 0.0, std::nullopt}));
	CHECK((cornerRadii(docked, canvas, 12.0, true) == Radii{0.0, 0.0, 0.0, 12.0}));
	CHECK((cornerRadii(docked, canvas, 12.0, false) == Radii{12.0, 12.0, 12.0, 12.0}));
	CHECK((cornerRadii(docked, canvas, {}, false) == Radii{}));
	CHECK((cornerRadii({{{1700, 900}, {1920, 900}, {1700, 1079.5}, {1920, 1079.5}}}, canvas, 5.0, true) ==
	       Radii{5.0, 0.0, 0.0, 0.0}));
	CHECK(!detectFrameEdges(nullptr, softW, softH) && !detectFrameEdges(soft.data(), 0, softH));
	// Fully transparent artwork has no edge. A single pixel or line has no rounding.
	std::ranges::fill(soft, uint8_t{0});
	CHECK(!detectFrameEdges(soft.data(), softW, softH));
	soft[100 * softW + 50] = 255;
	CHECK(detectFrameEdges(soft.data(), softW, softH)->rounding == Vec2{});
	// The measured rounding stays within a quarter of the artwork, even for an ellipse.
	for (int y = 0; y < static_cast<int>(softH); ++y)
		for (int x = 0; x < static_cast<int>(softW); ++x)
			soft[static_cast<std::size_t>(y) * softW + static_cast<std::size_t>(x)] =
				std::hypot((x + 0.5) / softW - 0.5, (y + 0.5) / softH - 0.5) <= 0.5 ? 255 : 0;
	const auto ellipse = detectFrameEdges(soft.data(), softW, softH);
	CHECK(ellipse && ellipse->rounding.x * softW <= softH / 4.0 && ellipse->rounding.y <= 0.25);
	// The largest radius passes exactly through the content corner.
	const double covering = coveringRadius({12, 9});
	CHECK(near(covering - std::hypot(covering - 12, covering - 9), 0) && coveringRadius({-1, 5}) == 5);
	CHECK(validCornerRadius({}) && validCornerRadius(0.0) && !validCornerRadius(-1.0) &&
	      !validCornerRadius(maximumCornerRadius + 1));

	// After the half-pixel rounding in OBS, the visible edge still covers the canvas side it touches.
	const auto obsRound = [](double value) {
		return std::floor(value * 2 + 0.5) / 2;
	};
	for (int step = 0; step < 200; ++step) {
		const double scale = 0.3 + step * 0.0037;
		const Pose box{{37.3, 21.9}, {1, 0}, {0, 1}, softW * scale, softH * scale};
		const auto visible = insetPose(box, *solidOuter);
		const auto edges = combinedBounds(visible, visible);
		for (const double side : {0.0, 1.0}) {
			auto move = *placementDelta(edges, canvas, {side, side}, 0.0);
			const Bounds placed{edges.minX + move.x, edges.minY + move.y, edges.maxX + move.x,
					    edges.maxY + move.y};
			move = move + edgeNudge(placed, canvas, box.origin + move);
			const Vec2 shift{obsRound(box.origin.x + move.x) - box.origin.x,
					 obsRound(box.origin.y + move.y) - box.origin.y};
			const double gapX = side == 0.0 ? edges.minX + shift.x : canvas.x - edges.maxX - shift.x;
			const double gapY = side == 0.0 ? edges.minY + shift.y : canvas.y - edges.maxY - shift.y;
			CHECK(gapX < 1e-5 && gapX > -0.51 && gapY < 1e-5 && gapY > -0.51);
		}
	}
	CHECK(edgeNudge({40, 40, 100, 100}, canvas, {30.3, 30.3}).x == 0);
	// An enlarged frame moves out until the last canvas pixel samples only solid frame pixels.
	CHECK(edgeNudge({0, 0, 900, 700}, canvas, {-40, -60}, {0.5, 1}) == Vec2{});
	CHECK((edgeNudge({0, 0, 900, 700}, canvas, {-40, -60}, {2, 3}) == Vec2{-0.5, -1}));
	CHECK((edgeNudge({1020, 380, 1920, 1080}, canvas, {1000, 350}, {2, 3}) == Vec2{0.5, 1}));

	// Uniform scaling preserves aspect ratio and stays pinned to anchor + margin.
	const Pose scaledFrame = scalePoseXY(frame, 1.5, 1.5);
	CHECK(near(scaledFrame.width, 540.0) && near(scaledFrame.height, 300.0));
	const auto scaledBounds = combinedBounds(scaledFrame, scaledFrame);
	const auto pinnedTr = placementDelta(scaledBounds, canvas, {1.0, 0.0}, 20.0);
	CHECK(pinnedTr && near(scaledBounds.maxX + pinnedTr->x, 1900.0) && near(scaledBounds.minY + pinnedTr->y, 20.0));

	// Fit scaling constrains by the limiting axis (height for a taller-than-16:9 pair) so top/bottom never clip.
	const Bounds tallPair{0, 0, 400, 300};
	const auto fullFit = fitScaleFactor(tallPair, canvas, 100.0, 0.0);
	CHECK(fullFit && near(tallPair.height() * *fullFit, 1080.0) && near(tallPair.width() * *fullFit, 1440.0));
	CHECK(near(fitPercent({0, 0, 1440, 1080}, canvas, 0.0), 100.0));
	const auto halfFitWithMargin = fitScaleFactor(tallPair, canvas, 50.0, 40.0);
	CHECK(halfFitWithMargin && near(tallPair.height() * *halfFitWithMargin, 500.0));

	// Smart cover crop preserves camera aspect ratio without squishing.
	const auto squareCrop = coverCrop(1920, 1080, 400, 400);
	CHECK(squareCrop == std::array<int, 4>({420, 0, 420, 0}));
	const auto wideCrop = coverCrop(1920, 1080, 960, 270);
	CHECK(wideCrop == std::array<int, 4>({0, 270, 0, 270}));
	const auto matchCrop = coverCrop(1920, 1080, 640, 360);
	CHECK(matchCrop == std::array<int, 4>({0, 0, 0, 0}));

	// Aspect-preserving 9-slice solve round-trips exactly in both directions.
	LinkConfig crisp;
	crisp.mode = Mode::Aperture;
	crisp.aperture = {0.1, 0.1, 0.1, 0.1};
	crisp.preserveCorners = true;
	crisp.overlap = 0;
	const Vec2 frameSrc{1000, 600};
	const Pose sqContent{{200, 200}, {1, 0}, {0, 1}, 480, 480};
	const auto crispFrame = solve(crisp, Endpoint::Content, sqContent, frameSrc);
	CHECK(crispFrame && near(crispFrame->width, 600.0) && near(crispFrame->height, 552.0));
	const auto crispBack = solve(crisp, Endpoint::Frame, *crispFrame, frameSrc);
	CHECK(crispBack && samePose(*crispBack, sqContent, 1e-6));
	const Pose wideContent{{200, 200}, {1, 0}, {0, 1}, 800, 240};
	const auto crispWideFrame = solve(crisp, Endpoint::Content, wideContent, frameSrc);
	CHECK(crispWideFrame && near(crispWideFrame->width, 900.0) && near(crispWideFrame->height, 300.0));
	const auto crispWideBack = solve(crisp, Endpoint::Frame, *crispWideFrame, frameSrc);
	CHECK(crispWideBack && samePose(*crispWideBack, wideContent, 1e-6));
}

} // namespace

int main()
{
	geometry();
	apertureDetection();
	borderScaling();
	contentOverlap();
	policy();
	visibilityPolicy();
	placement();
	manager();
}
