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

std::optional<Pose> checked(const Pose &pose)
{
	return validPose(pose) ? std::optional{pose} : std::nullopt;
}

// Moves each side outwards by canvas pixels, or inwards with a negative sign.
Pose expandPose(const Pose &pose, Insets by, double sign)
{
	return {pose.origin - (pose.xAxis * by.left + pose.yAxis * by.top) * sign, pose.xAxis, pose.yAxis,
		pose.width + sign * (by.left + by.right), pose.height + sign * (by.top + by.bottom)};
}

// A side without a border has nothing to hide the overlap under.
Insets overlapInsets(const LinkConfig &link)
{
	const auto side = [&link](double inset) {
		return inset > 0 ? link.overlap : 0.0;
	};
	const auto &ap = link.aperture;
	return {side(ap.left), side(ap.top), side(ap.right), side(ap.bottom)};
}

bool preservesCorners(const LinkConfig &link, Vec2 frameSourceSize)
{
	return link.preserveCorners && frameSourceSize.x >= minimumExtent && frameSourceSize.y >= minimumExtent;
}

Insets openingAperture(const LinkConfig &link, const Pose &opening, Vec2 frameSourceSize)
{
	return preservesCorners(link, frameSourceSize)
		       ? aspectAperture(link.aperture, link.borderScale, frameSourceSize,
					{opening.width, opening.height})
		       : effectiveAperture(link.aperture, link.borderScale);
}

// Inverse of openingAperture: finds the opening whose corner-preserving frame has this size.
std::optional<Insets> frameDrivenAperture(const LinkConfig &link, const Pose &frame, Vec2 frameSourceSize)
{
	const auto &ap = link.aperture;
	const double scale = link.borderScale;
	if (!preservesCorners(link, frameSourceSize))
		return effectiveAperture(ap, scale);
	const double openW = 1.0 - ap.left - ap.right;
	const double openH = 1.0 - ap.top - ap.bottom;
	const double openSrcW = frameSourceSize.x * openW;
	const double openSrcH = frameSourceSize.y * openH;
	if (openSrcW < minimumExtent || openSrcH < minimumExtent)
		return effectiveAperture(ap, scale);

	// The border follows the smaller opening scale. Try width first, then height.
	Vec2 opening;
	opening.x = frame.width / (1.0 + scale * (ap.left + ap.right) / openW);
	const double sx = opening.x / openSrcW;
	opening.y = frame.height - sx * scale * frameSourceSize.y * (ap.top + ap.bottom);
	if (opening.x < minimumExtent || opening.y < minimumExtent || opening.y / openSrcH < sx - 1e-9) {
		opening.y = frame.height / (1.0 + scale * (ap.top + ap.bottom) / openH);
		const double sy = opening.y / openSrcH;
		opening.x = frame.width - sy * scale * frameSourceSize.x * (ap.left + ap.right);
		if (opening.x < minimumExtent || opening.y < minimumExtent)
			return {};
	}
	return aspectAperture(ap, scale, frameSourceSize, opening);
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

bool validOverlap(double overlap)
{
	return std::isfinite(overlap) && overlap >= 0 && overlap <= maximumOverlap;
}

bool validCornerRadius(std::optional<double> radius)
{
	return !radius || (std::isfinite(*radius) && *radius >= 0 && *radius <= maximumCornerRadius);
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

Insets aspectAperture(Insets aperture, double borderScale, Vec2 frameSourceSize, Vec2 contentCanvasSize)
{
	if (!validInsets(aperture, Mode::Aperture) || !validBorderScale(borderScale) ||
	    frameSourceSize.x < minimumExtent || frameSourceSize.y < minimumExtent ||
	    contentCanvasSize.x < minimumExtent || contentCanvasSize.y < minimumExtent)
		return effectiveAperture(aperture, borderScale);

	const double openW = 1.0 - aperture.left - aperture.right;
	const double openH = 1.0 - aperture.top - aperture.bottom;
	const double openSrcW = frameSourceSize.x * openW;
	const double openSrcH = frameSourceSize.y * openH;
	if (openSrcW < minimumExtent || openSrcH < minimumExtent)
		return effectiveAperture(aperture, borderScale);

	const double sx = contentCanvasSize.x / openSrcW;
	const double sy = contentCanvasSize.y / openSrcH;
	const double sb = std::min(sx, sy) * borderScale;
	const double frameW = contentCanvasSize.x + sb * frameSourceSize.x * (aperture.left + aperture.right);
	const double frameH = contentCanvasSize.y + sb * frameSourceSize.y * (aperture.top + aperture.bottom);
	if (frameW < minimumExtent || frameH < minimumExtent)
		return effectiveAperture(aperture, borderScale);

	const Insets dst{(sb * frameSourceSize.x * aperture.left) / frameW,
			 (sb * frameSourceSize.y * aperture.top) / frameH,
			 (sb * frameSourceSize.x * aperture.right) / frameW,
			 (sb * frameSourceSize.y * aperture.bottom) / frameH};
	return validInsets(dst, Mode::Aperture) ? dst : effectiveAperture(aperture, borderScale);
}

Insets renderedAperture(const LinkConfig &link, const Pose &content, Vec2 frameSourceSize)
{
	return openingAperture(link, expandPose(content, overlapInsets(link), -1), frameSourceSize);
}

Insets mapOuterInsets(Insets outer, Insets srcAperture, Insets dstAperture)
{
	if (!validInsets(outer, Mode::Aperture) || !validInsets(srcAperture, Mode::Aperture) ||
	    !validInsets(dstAperture, Mode::Aperture))
		return outer;
	auto mapSide = [](double o, double s, double d) {
		if (s > 1e-9 && o <= s)
			return o * (d / s);
		return o;
	};
	const Insets mapped{mapSide(outer.left, srcAperture.left, dstAperture.left),
			    mapSide(outer.top, srcAperture.top, dstAperture.top),
			    mapSide(outer.right, srcAperture.right, dstAperture.right),
			    mapSide(outer.bottom, srcAperture.bottom, dstAperture.bottom)};
	return validInsets(mapped, Mode::Aperture) ? mapped : outer;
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

std::optional<Pose> solve(const LinkConfig &link, Endpoint driver, const Pose &pose, Vec2 frameSourceSize)
{
	const bool fromFrame = driver == Endpoint::Frame;
	if (!validPose(pose) || !validInsets(link.mode == Mode::Aperture ? link.aperture : link.margins, link.mode))
		return {};
	if (link.mode == Mode::FixedMargins)
		return checked(expandPose(pose, link.margins, fromFrame ? -1 : 1));
	if (!validBorderScale(link.borderScale) || !validOverlap(link.overlap))
		return {};

	if (fromFrame) {
		const auto insets = frameDrivenAperture(link, pose, frameSourceSize);
		if (!insets)
			return {};
		const auto opening = expandPose(pose,
						{insets->left * pose.width, insets->top * pose.height,
						 insets->right * pose.width, insets->bottom * pose.height},
						-1);
		return validPose(opening) ? checked(expandPose(opening, overlapInsets(link), 1)) : std::nullopt;
	}
	const auto opening = expandPose(pose, overlapInsets(link), -1);
	if (!validPose(opening))
		return {};
	const auto insets = openingAperture(link, opening, frameSourceSize);
	const auto width = opening.width / (1 - insets.left - insets.right);
	const auto height = opening.height / (1 - insets.top - insets.bottom);
	return checked(expandPose(
		opening, {insets.left * width, insets.top * height, insets.right * width, insets.bottom * height}, 1));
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

std::optional<Insets> detectOpaqueOuterInsets(const uint8_t *alpha, uint32_t width, uint32_t height, uint8_t threshold)
{
	if (!alpha || !width || !height)
		return {};
	uint32_t minX = width, maxX = 0, minY = height, maxY = 0;
	bool found = false;
	for (uint32_t y = 0; y < height; ++y) {
		const auto *row = alpha + static_cast<std::size_t>(y) * width;
		for (uint32_t x = 0; x < width; ++x) {
			if (row[x] < threshold)
				continue;
			found = true;
			minX = std::min(minX, x);
			maxX = std::max(maxX, x);
			minY = std::min(minY, y);
			maxY = std::max(maxY, y);
		}
	}
	if (!found)
		return {};

	// Mean alpha of the visible pixels in a line, so the shape of the frame does not matter.
	const auto lineAlpha = [&](bool column, uint32_t line) {
		uint64_t sum = 0, visible = 0;
		for (uint32_t i = column ? minY : minX, end = column ? maxY : maxX; i <= end; ++i) {
			const auto value = column ? alpha[static_cast<std::size_t>(i) * width + line]
						  : alpha[static_cast<std::size_t>(line) * width + i];
			if (value >= threshold) {
				sum += value;
				++visible;
			}
		}
		return visible ? static_cast<double>(sum) / static_cast<double>(visible) : 0.0;
	};
	// Lines to skip from one side. The depth limit keeps wide glows and shadows from being cut off.
	const auto softLines = [&](bool column, uint32_t first, uint32_t last, bool backwards) {
		const uint32_t depth = std::min(last - first, std::max(2u, (column ? width : height) / 64));
		std::vector<double> lines;
		for (uint32_t i = 0; i <= depth; ++i)
			lines.push_back(lineAlpha(column, backwards ? last - i : first + i));
		const double solid = 0.8 * std::ranges::max(lines);
		return static_cast<uint32_t>(
			std::ranges::find_if(lines, [solid](double value) { return value >= solid; }) - lines.begin());
	};
	const auto left = softLines(true, minX, maxX, false), right = softLines(true, minX, maxX, true);
	const auto top = softLines(false, minY, maxY, false), bottom = softLines(false, minY, maxY, true);
	if (left + right <= maxX - minX) {
		minX += left;
		maxX -= right;
	}
	if (top + bottom <= maxY - minY) {
		minY += top;
		maxY -= bottom;
	}
	const Insets result{static_cast<double>(minX) / width, static_cast<double>(minY) / height,
			    static_cast<double>(width - 1 - maxX) / width,
			    static_cast<double>(height - 1 - maxY) / height};
	return validInsets(result, Mode::Aperture) ? std::optional{result} : std::nullopt;
}

std::optional<FrameEdges> detectFrameEdges(const uint8_t *alpha, uint32_t width, uint32_t height)
{
	const auto outer = detectOpaqueOuterInsets(alpha, width, height);
	if (!outer)
		return {};
	const auto pixel = [](double inset, uint32_t extent) {
		return static_cast<uint32_t>(std::lround(inset * extent));
	};
	const uint32_t left = pixel(outer->left, width), right = width - 1 - pixel(outer->right, width);
	const uint32_t top = pixel(outer->top, height), bottom = height - 1 - pixel(outer->bottom, height);
	const uint32_t limit = std::min(right - left, bottom - top) / 4;
	// Distance from a corner to the first solid pixel along one of its sides.
	const auto rounding = [&](bool atRight, bool atBottom, bool alongX) {
		std::vector<uint8_t> side;
		for (uint32_t i = 0; i <= limit; ++i) {
			const auto x = alongX ? (atRight ? right - i : left + i) : (atRight ? right : left);
			const auto y = alongX ? (atBottom ? bottom : top) : (atBottom ? bottom - i : top + i);
			side.push_back(alpha[static_cast<std::size_t>(y) * width + x]);
		}
		const double solid = 0.8 * std::ranges::max(side);
		return std::ranges::find_if(side, [solid](uint8_t value) { return value >= solid; }) - side.begin();
	};
	std::ptrdiff_t largest = 0;
	for (const bool atRight : {false, true})
		for (const bool atBottom : {false, true})
			for (const bool alongX : {false, true})
				largest = std::max(largest, rounding(atRight, atBottom, alongX));
	const auto extent = static_cast<double>(largest);
	return FrameEdges{*outer, {extent / width, extent / height}};
}

std::array<std::optional<double>, 4> cornerRadii(const std::array<Vec2, 4> &visible, Vec2 canvasSize,
						 std::optional<double> radius, bool fillEdges)
{
	constexpr double reach = 1; // Hand-placed frames often miss the canvas edge by a fraction of a pixel.
	std::array<std::optional<double>, 4> result;
	for (std::size_t i = 0; i < result.size(); ++i) {
		const auto &at = visible[i];
		const bool atEdge = at.x <= reach || at.y <= reach || at.x >= canvasSize.x - reach ||
				    at.y >= canvasSize.y - reach;
		result[i] = fillEdges && atEdge ? 0 : radius;
	}
	return result;
}

double coveringRadius(Vec2 contentInset)
{
	const double x = std::max(contentInset.x, 0.0);
	const double y = std::max(contentInset.y, 0.0);
	return x + y + std::sqrt(2 * x * y);
}

std::optional<Vec2> effectiveSize(uint32_t width, uint32_t height, const std::array<int, 4> &crop)
{
	const auto x = int64_t{width} - crop[0] - crop[2];
	const auto y = int64_t{height} - crop[1] - crop[3];
	if (x <= 0 || y <= 0 || std::ranges::any_of(crop, [](int value) { return value < 0; }))
		return {};
	return Vec2{static_cast<double>(x), static_cast<double>(y)};
}

std::array<int, 4> coverCrop(uint32_t sourceWidth, uint32_t sourceHeight, double targetWidth, double targetHeight)
{
	if (!sourceWidth || !sourceHeight || !std::isfinite(targetWidth) || !std::isfinite(targetHeight) ||
	    targetWidth < minimumExtent || targetHeight < minimumExtent)
		return {0, 0, 0, 0};
	const double srcW = static_cast<double>(sourceWidth);
	const double srcH = static_cast<double>(sourceHeight);
	const double targetAspect = targetWidth / targetHeight;
	const double srcAspect = srcW / srcH;
	if (srcAspect > targetAspect) {
		const int effW = std::clamp(static_cast<int>(std::llround(srcH * targetAspect)), 1,
					    static_cast<int>(sourceWidth));
		const int total = static_cast<int>(sourceWidth) - effW;
		const int left = total / 2;
		return {left, 0, total - left, 0};
	}
	const int effH =
		std::clamp(static_cast<int>(std::llround(srcW / targetAspect)), 1, static_cast<int>(sourceHeight));
	const int total = static_cast<int>(sourceHeight) - effH;
	const int top = total / 2;
	return {0, top, 0, total - top};
}

Pose translatePose(const Pose &pose, Vec2 delta)
{
	Pose result = pose;
	result.origin = pose.origin + delta;
	return result;
}

Pose scalePoseXY(const Pose &pose, double factorX, double factorY)
{
	Pose result = pose;
	result.width = pose.width * factorX;
	result.height = pose.height * factorY;
	return result;
}

Pose insetPose(const Pose &pose, Insets normalizedInsets)
{
	if (!validPose(pose) || !validInsets(normalizedInsets, Mode::Aperture))
		return pose;
	const double left = normalizedInsets.left * pose.width;
	const double top = normalizedInsets.top * pose.height;
	const double width = pose.width * (1.0 - normalizedInsets.left - normalizedInsets.right);
	const double height = pose.height * (1.0 - normalizedInsets.top - normalizedInsets.bottom);
	if (width < minimumExtent || height < minimumExtent)
		return pose;
	return {pose.origin + pose.xAxis * left + pose.yAxis * top, pose.xAxis, pose.yAxis, width, height};
}

Bounds combinedBounds(const Pose &a, const Pose &b)
{
	const auto ac = corners(a);
	const auto bc = corners(b);
	Bounds result{ac[0].x, ac[0].y, ac[0].x, ac[0].y};
	for (const auto &list : {ac, bc}) {
		for (const auto &p : list) {
			result.minX = std::min(result.minX, p.x);
			result.minY = std::min(result.minY, p.y);
			result.maxX = std::max(result.maxX, p.x);
			result.maxY = std::max(result.maxY, p.y);
		}
	}
	return result;
}

std::optional<Vec2> placementDelta(const Bounds &pairBounds, Vec2 canvasSize, Vec2 normalizedAnchor, double margin)
{
	if (!within(pairBounds.minX) || !within(pairBounds.minY) || !within(pairBounds.maxX) ||
	    !within(pairBounds.maxY) || pairBounds.width() < 0 || pairBounds.height() < 0 || !within(canvasSize.x) ||
	    !within(canvasSize.y) || canvasSize.x < minimumExtent || canvasSize.y < minimumExtent ||
	    !std::isfinite(normalizedAnchor.x) || !std::isfinite(normalizedAnchor.y) || !within(margin) || margin < 0)
		return {};

	const double availW = canvasSize.x - 2.0 * margin - pairBounds.width();
	const double availH = canvasSize.y - 2.0 * margin - pairBounds.height();
	const double ax = std::clamp(normalizedAnchor.x, 0.0, 1.0);
	const double ay = std::clamp(normalizedAnchor.y, 0.0, 1.0);
	const double targetMinX = availW <= 0.0 ? (canvasSize.x - pairBounds.width()) * 0.5 : margin + ax * availW;
	const double targetMinY = availH <= 0.0 ? (canvasSize.y - pairBounds.height()) * 0.5 : margin + ay * availH;
	if (!within(targetMinX) || !within(targetMinY) || !within(targetMinX + pairBounds.width()) ||
	    !within(targetMinY + pairBounds.height()))
		return {};
	return Vec2{targetMinX - pairBounds.minX, targetMinY - pairBounds.minY};
}

Vec2 edgeNudge(const Bounds &placedBounds, Vec2 canvasSize, Vec2 frameOrigin, Vec2 texel)
{
	const auto axis = [](double low, double high, double size, double origin, double pixel) {
		const bool atStart = std::abs(low) < 1e-6;
		const bool atEnd = std::abs(high - size) < 1e-6;
		if (atStart == atEnd)
			return 0.0;
		const double bleed = std::max(0.0, (pixel - 1) / 2);
		// The small tolerance keeps a position already on the grid from moving a whole step.
		return (atStart ? std::floor((origin - bleed) * 2 + 1e-6) : std::ceil((origin + bleed) * 2 - 1e-6)) /
			       2 -
		       origin;
	};
	return {axis(placedBounds.minX, placedBounds.maxX, canvasSize.x, frameOrigin.x, texel.x),
		axis(placedBounds.minY, placedBounds.maxY, canvasSize.y, frameOrigin.y, texel.y)};
}

Vec2 normalizedPlacement(const Bounds &pairBounds, Vec2 canvasSize, double margin)
{
	const double availW = canvasSize.x - 2.0 * margin - pairBounds.width();
	const double availH = canvasSize.y - 2.0 * margin - pairBounds.height();
	const double u = availW <= minimumExtent ? 0.5 : std::clamp((pairBounds.minX - margin) / availW, 0.0, 1.0);
	const double v = availH <= minimumExtent ? 0.5 : std::clamp((pairBounds.minY - margin) / availH, 0.0, 1.0);
	return {u, v};
}

double fitPercent(const Bounds &pairBounds, Vec2 canvasSize, double margin)
{
	const double availW = std::max(minimumExtent, canvasSize.x - 2.0 * margin);
	const double availH = std::max(minimumExtent, canvasSize.y - 2.0 * margin);
	if (pairBounds.width() < minimumExtent || pairBounds.height() < minimumExtent)
		return 0.0;
	return 100.0 * std::max(pairBounds.width() / availW, pairBounds.height() / availH);
}

std::optional<double> fitScaleFactor(const Bounds &pairBounds, Vec2 canvasSize, double targetPercent, double margin)
{
	if (!within(canvasSize.x) || !within(canvasSize.y) || canvasSize.x < minimumExtent ||
	    canvasSize.y < minimumExtent || !within(margin) || margin < 0.0 || !std::isfinite(targetPercent) ||
	    targetPercent <= 0.0 || pairBounds.width() < minimumExtent || pairBounds.height() < minimumExtent)
		return {};
	const double availW = canvasSize.x - 2.0 * margin;
	const double availH = canvasSize.y - 2.0 * margin;
	if (availW < minimumExtent || availH < minimumExtent)
		return {};
	const double maxFitScale = std::min(availW / pairBounds.width(), availH / pairBounds.height());
	const double factor = (targetPercent / 100.0) * maxFitScale;
	return std::isfinite(factor) && factor > 0.0 ? std::optional{factor} : std::nullopt;
}

Vec2 snapNormalizedAnchor(Vec2 raw, double threshold)
{
	auto snapAxis = [threshold](double value) {
		const double clamped = std::clamp(value, 0.0, 1.0);
		if (threshold <= 0.0)
			return clamped;
		for (const double anchorPoint : {0.0, 0.5, 1.0})
			if (std::abs(clamped - anchorPoint) <= threshold)
				return anchorPoint;
		return clamped;
	};
	return {snapAxis(raw.x), snapAxis(raw.y)};
}

Vec2 anchor(double width, double height, Align horizontal, Align vertical)
{
	return {anchorOffset(width, horizontal), anchorOffset(height, vertical)};
}

} // namespace sl
