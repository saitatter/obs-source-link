// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "types.hpp"
#include <optional>

namespace sl {

inline constexpr double canvasLimit = 1e6;
inline constexpr double cornerTolerance = 0.42;
inline constexpr double minimumExtent = 1e-6;
inline constexpr double maximumOverlap = 50;
inline constexpr double maximumCornerRadius = 500;

Vec2 operator+(Vec2 a, Vec2 b);
Vec2 operator-(Vec2 a, Vec2 b);
Vec2 operator*(Vec2 vector, double scalar);
bool validPose(const Pose &pose);
bool validInsets(Insets insets, Mode mode);
bool validBorderScale(double scale);
bool validOverlap(double overlap);
bool validCornerRadius(std::optional<double> radius);
Insets effectiveAperture(Insets aperture, double borderScale);
Insets aspectAperture(Insets aperture, double borderScale, Vec2 frameSourceSize, Vec2 contentCanvasSize);
// Aperture insets of the frame as rendered around the given content.
Insets renderedAperture(const LinkConfig &link, const Pose &content, Vec2 frameSourceSize);
Insets mapOuterInsets(Insets outer, Insets srcAperture, Insets dstAperture);
bool apertureFitsSource(Insets insets, uint32_t width, uint32_t height);
bool samePose(const Pose &a, const Pose &b, double tolerance = cornerTolerance);
std::array<Vec2, 4> corners(const Pose &pose);
std::optional<Pose> boxPose(const std::array<Vec2, 4> &points);
std::optional<Pose> solve(const LinkConfig &link, Endpoint driver, const Pose &pose, Vec2 frameSourceSize = {});
std::optional<Insets> capture(const Pose &content, const Pose &frame);
std::optional<Insets> detectTransparentAperture(const uint8_t *alpha, uint32_t width, uint32_t height,
						uint8_t threshold = 128);
// Skips soft pixels outside the first solid line of each side.
std::optional<Insets> detectOpaqueOuterInsets(const uint8_t *alpha, uint32_t width, uint32_t height,
					      uint8_t threshold = 24);
std::optional<FrameEdges> detectFrameEdges(const uint8_t *alpha, uint32_t width, uint32_t height);
// Radius to draw for each visible corner, in the order of corners(). Empty keeps the artwork.
std::array<std::optional<double>, 4> cornerRadii(const std::array<Vec2, 4> &visible, Vec2 canvasSize,
						 std::optional<double> radius, bool fillEdges);
// Largest radius that keeps the corner of the content, this far inside the frame, covered.
double coveringRadius(Vec2 contentInset);
std::optional<Vec2> effectiveSize(uint32_t width, uint32_t height, const std::array<int, 4> &crop);
std::array<int, 4> coverCrop(uint32_t sourceWidth, uint32_t sourceHeight, double targetWidth, double targetHeight);
Pose translatePose(const Pose &pose, Vec2 delta);
Pose scalePoseXY(const Pose &pose, double factorX, double factorY);
Pose insetPose(const Pose &pose, Insets normalizedInsets);
Bounds combinedBounds(const Pose &a, const Pose &b);
std::optional<Vec2> placementDelta(const Bounds &pairBounds, Vec2 canvasSize, Vec2 normalizedAnchor,
				   double margin = 0.0);
// OBS rounds item positions to half pixels. Rounds the frame outwards instead at canvas sides
// the placed pair touches, so no background shows there.
// texel is the size of one frame pixel on the canvas. Enlarged frames blend soft neighbors into
// the solid edge, which has to move further out.
Vec2 edgeNudge(const Bounds &placedBounds, Vec2 canvasSize, Vec2 frameOrigin, Vec2 texel = {});
Vec2 normalizedPlacement(const Bounds &pairBounds, Vec2 canvasSize, double margin = 0.0);
double fitPercent(const Bounds &pairBounds, Vec2 canvasSize, double margin = 0.0);
std::optional<double> fitScaleFactor(const Bounds &pairBounds, Vec2 canvasSize, double targetPercent,
				     double margin = 0.0);
Vec2 snapNormalizedAnchor(Vec2 raw, double threshold = 0.06);

enum class Align { Start, Center, End };
Vec2 anchor(double width, double height, Align horizontal, Align vertical);

} // namespace sl
