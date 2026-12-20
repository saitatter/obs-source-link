// SPDX-License-Identifier: AGPL-3.0-or-later
#include "geometry.hpp"

#include <algorithm>
#include <cmath>

namespace sl {
namespace {

double dot(Vec2 a, Vec2 b)
{
	return a.x * b.x + a.y * b.y;
}

double length(Vec2 vector)
{
	return std::hypot(vector.x, vector.y);
}

bool within(double value)
{
	return std::isfinite(value) && std::abs(value) <= canvasLimit;
}

bool near(Vec2 a, Vec2 b, double tolerance)
{
	return length(a - b) <= tolerance;
}

double anchorOffset(double extent, Align alignment)
{
	const auto whole = std::trunc(extent);
	switch (alignment) {
	case Align::Start:
		return 0;
	case Align::Center:
		return std::trunc(whole / 2);
	case Align::End:
		return whole;
	}
	return 0;
}

} // namespace

Vec2 operator+(Vec2 a, Vec2 b)
{
	return {a.x + b.x, a.y + b.y};
}

Vec2 operator-(Vec2 a, Vec2 b)
{
	return {a.x - b.x, a.y - b.y};
}

Vec2 operator*(Vec2 vector, double scalar)
{
	return {vector.x * scalar, vector.y * scalar};
}

std::array<Vec2, 4> corners(const Pose &pose)
{
	const auto x = pose.xAxis * pose.width;
	const auto y = pose.yAxis * pose.height;
	return {pose.origin, pose.origin + x, pose.origin + y, pose.origin + x + y};
}

bool validPose(const Pose &pose)
{
	constexpr double axisTolerance = 1e-5;
	return within(pose.width) && within(pose.height) && pose.width >= minimumExtent &&
	       pose.height >= minimumExtent && std::abs(length(pose.xAxis) - 1) <= axisTolerance &&
	       near(pose.yAxis, {-pose.xAxis.y, pose.xAxis.x}, axisTolerance) &&
	       std::ranges::all_of(corners(pose), [](Vec2 p) { return within(p.x) && within(p.y); });
}

bool validInsets(Insets insets, Mode mode)
{
	const std::array values{insets.left, insets.top, insets.right, insets.bottom};
	if (!std::ranges::all_of(values, [](double value) { return within(value) && value >= 0; }))
		return false;
	return mode == Mode::FixedMargins ||
	       (1 - insets.left - insets.right >= minimumExtent && 1 - insets.top - insets.bottom >= minimumExtent);
}

bool apertureFitsSource(Insets insets, uint32_t width, uint32_t height)
{
	return (1 - insets.left - insets.right) * width >= 1 - 1e-9 &&
	       (1 - insets.top - insets.bottom) * height >= 1 - 1e-9;
}

bool samePose(const Pose &a, const Pose &b, double tolerance)
{
	const auto ac = corners(a);
	const auto bc = corners(b);
	for (std::size_t i = 0; i < ac.size(); ++i)
		if (!near(ac[i], bc[i], tolerance))
			return false;
	return true;
}

std::optional<Pose> boxPose(const std::array<Vec2, 4> &points)
{
	const auto x = points[1] - points[0];
	const auto y = points[2] - points[0];
	const auto width = length(x);
	const auto height = length(y);
	if (!(width >= minimumExtent && height >= minimumExtent))
		return {};
	const Pose pose{points[0], x * (1 / width), y * (1 / height), width, height};
	if (!validPose(pose) || !near(points[3], corners(pose)[3], 0.125))
		return {};
	return pose;
}

std::optional<Pose> solve(const LinkConfig &link, Endpoint driver, const Pose &pose)
{
	const auto insets = link.mode == Mode::Aperture ? link.aperture : link.margins;
	if (!validPose(pose) || !validInsets(insets, link.mode))
		return {};
	Pose result = pose;
	const bool fromFrame = driver == Endpoint::Frame;
	auto offsetX = insets.left;
	auto offsetY = insets.top;
	if (link.mode == Mode::Aperture) {
		const auto u = 1 - insets.left - insets.right;
		const auto v = 1 - insets.top - insets.bottom;
		result.width = fromFrame ? pose.width * u : pose.width / u;
		result.height = fromFrame ? pose.height * v : pose.height / v;
		offsetX *= fromFrame ? pose.width : result.width;
		offsetY *= fromFrame ? pose.height : result.height;
	} else {
		const double sign = fromFrame ? -1 : 1;
		result.width += sign * (insets.left + insets.right);
		result.height += sign * (insets.top + insets.bottom);
	}
	const auto offset = pose.xAxis * offsetX + pose.yAxis * offsetY;
	result.origin = fromFrame ? pose.origin + offset : pose.origin - offset;
	return validPose(result) ? std::optional{result} : std::nullopt;
}

std::optional<Insets> capture(const Pose &content, const Pose &frame)
{
	if (!validPose(content) || !validPose(frame) || !near(content.xAxis, frame.xAxis, 0.000175) ||
	    !near(content.yAxis, frame.yAxis, 0.000175))
		return {};
	const auto delta = content.origin - frame.origin;
	const auto x = dot(delta, frame.xAxis);
	const auto y = dot(delta, frame.yAxis);
	Insets result{x / frame.width, y / frame.height, 1 - (x + content.width) / frame.width,
		      1 - (y + content.height) / frame.height};
	for (auto *side : {&result.left, &result.top, &result.right, &result.bottom})
		if (*side < 0 && *side >= -1e-8)
			*side = 0;
	return validInsets(result, Mode::Aperture) ? std::optional{result} : std::nullopt;
}

std::optional<Vec2> effectiveSize(uint32_t width, uint32_t height, const std::array<int, 4> &crop)
{
	const auto x = int64_t{width} - crop[0] - crop[2];
	const auto y = int64_t{height} - crop[1] - crop[3];
	if (x <= 0 || y <= 0 || std::ranges::any_of(crop, [](int value) { return value < 0; }))
		return {};
	return Vec2{static_cast<double>(x), static_cast<double>(y)};
}

Vec2 anchor(double width, double height, Align horizontal, Align vertical)
{
	return {anchorOffset(width, horizontal), anchorOffset(height, vertical)};
}

} // namespace sl
