// SPDX-License-Identifier: AGPL-3.0-or-later
#include "geometry.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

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

bool validBorderScale(double scale)
{
	return std::isfinite(scale) && scale >= 0.05 && scale <= 10.0;
}

Insets effectiveAperture(Insets aperture, double borderScale)
{
	if (!validInsets(aperture, Mode::Aperture) || !validBorderScale(borderScale) ||
	    std::abs(borderScale - 1.0) <= 1e-9)
		return aperture;
	const double openW = 1.0 - aperture.left - aperture.right;
	const double openH = 1.0 - aperture.top - aperture.bottom;
	const double totalW = openW + borderScale * (aperture.left + aperture.right);
	const double totalH = openH + borderScale * (aperture.top + aperture.bottom);
	return {(borderScale * aperture.left) / totalW, (borderScale * aperture.top) / totalH,
		(borderScale * aperture.right) / totalW, (borderScale * aperture.bottom) / totalH};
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
	if (link.mode == Mode::Aperture && !validBorderScale(link.borderScale))
		return {};
	const auto insets = link.mode == Mode::Aperture ? effectiveAperture(link.aperture, link.borderScale)
							: link.margins;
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

std::optional<Insets> detectTransparentAperture(const uint8_t *alpha, uint32_t width, uint32_t height,
						uint8_t threshold)
{
	if (!alpha || width < 3 || height < 3)
		return {};
	const auto count = static_cast<std::size_t>(width) * height;
	// 0 = opaque, 1 = unvisited transparent, 2 = exterior or already visited transparent
	std::vector<uint8_t> mask(count, 0);
	for (std::size_t i = 0; i < count; ++i)
		if (alpha[i] < threshold)
			mask[i] = 1;

	std::vector<std::size_t> queue;
	auto enqueue = [&](uint32_t x, uint32_t y) {
		const auto idx = static_cast<std::size_t>(y) * width + x;
		if (mask[idx] == 1) {
			mask[idx] = 2;
			queue.push_back(idx);
		}
	};
	auto drain = [&](auto &&visit) {
		for (std::size_t head = 0; head < queue.size(); ++head) {
			const auto idx = queue[head];
			const auto x = static_cast<uint32_t>(idx % width);
			const auto y = static_cast<uint32_t>(idx / width);
			visit(x, y);
			if (x > 0)
				enqueue(x - 1, y);
			if (x + 1 < width)
				enqueue(x + 1, y);
			if (y > 0)
				enqueue(x, y - 1);
			if (y + 1 < height)
				enqueue(x, y + 1);
		}
		queue.clear();
	};

	for (uint32_t x = 0; x < width; ++x) {
		enqueue(x, 0);
		enqueue(x, height - 1);
	}
	for (uint32_t y = 1; y + 1 < height; ++y) {
		enqueue(0, y);
		enqueue(width - 1, y);
	}
	drain([](uint32_t, uint32_t) {});

	std::size_t bestArea = 0;
	uint32_t bestMinX = 0, bestMaxX = 0, bestMinY = 0, bestMaxY = 0;
	for (uint32_t y = 1; y + 1 < height; ++y) {
		for (uint32_t x = 1; x + 1 < width; ++x) {
			if (mask[static_cast<std::size_t>(y) * width + x] != 1)
				continue;
			uint32_t minX = x, maxX = x, minY = y, maxY = y;
			std::size_t area = 0;
			enqueue(x, y);
			drain([&](uint32_t px, uint32_t py) {
				++area;
				minX = std::min(minX, px);
				maxX = std::max(maxX, px);
				minY = std::min(minY, py);
				maxY = std::max(maxY, py);
			});
			if (area > bestArea) {
				bestArea = area;
				bestMinX = minX;
				bestMaxX = maxX;
				bestMinY = minY;
				bestMaxY = maxY;
			}
		}
	}
	if (bestArea == 0)
		return {};

	const Insets result{static_cast<double>(bestMinX) / width, static_cast<double>(bestMinY) / height,
			    static_cast<double>(width - 1 - bestMaxX) / width,
			    static_cast<double>(height - 1 - bestMaxY) / height};
	return validInsets(result, Mode::Aperture) && apertureFitsSource(result, width, height) ? std::optional{result}
												: std::nullopt;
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
