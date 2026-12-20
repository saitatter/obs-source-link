// SPDX-License-Identifier: AGPL-3.0-or-later
#include "check.hpp"
#include "core/geometry.hpp"
#include "core/link-manager.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <random>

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

} // namespace

int main()
{
	geometry();
	apertureDetection();
	borderScaling();
	policy();
	visibilityPolicy();
	manager();
}
