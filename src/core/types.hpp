// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <optional>
#include <string>

namespace sl {

struct Vec2 {
	double x{}, y{};
	bool operator==(const Vec2 &) const = default;
};

struct Bounds {
	double minX{}, minY{}, maxX{}, maxY{};
	double width() const { return maxX - minX; }
	double height() const { return maxY - minY; }
	bool operator==(const Bounds &) const = default;
};

struct Pose {
	Vec2 origin{}, xAxis{1, 0}, yAxis{0, 1};
	double width{}, height{};
};

struct Insets {
	double left{}, top{}, right{}, bottom{};
};

// Solid outer edge of the frame artwork, in fractions of its size.
struct FrameEdges {
	Insets outer{};
	// Extent of the largest corner rounding inside that edge.
	Vec2 rounding{};
};

enum class Endpoint { Content, Frame };
enum class Direction { ContentToFrame, FrameToContent, Bidirectional };
enum class Mode { Aperture, FixedMargins };
enum class Status { Active, Paused, Waiting, Missing, Unsupported, Conflict, Failed, Loading };

constexpr std::size_t index(Endpoint endpoint)
{
	return static_cast<std::size_t>(endpoint);
}

constexpr Endpoint other(Endpoint endpoint)
{
	return endpoint == Endpoint::Content ? Endpoint::Frame : Endpoint::Content;
}

struct Placement {
	std::string sceneUuid;
	int64_t itemId{};
	auto operator<=>(const Placement &) const = default;
};

struct ItemKey {
	Placement placement;
	std::string sourceUuid;
	bool operator==(const ItemKey &) const = default;
};

// Canvas pixels of Content hidden under each border side. Antialiased opening edges
// and frame rescaling blend roughly one canvas pixel, which would show the background.
inline constexpr double defaultOverlap = 1.5;

struct LinkConfig {
	std::string id;
	std::array<ItemKey, 2> items;
	Direction direction{Direction::ContentToFrame};
	Mode mode{Mode::Aperture};
	Insets aperture{}, margins{};
	double borderScale{1.0};
	double overlap{defaultOverlap};
	bool preserveCorners{false};
	// Outer corner radius in canvas pixels. Empty keeps the corners of the artwork.
	std::optional<double> cornerRadius;
	bool fillEdgeCorners{false};
	bool enabled{true};
	bool syncVisibility{false};
	Endpoint initialDriver{Endpoint::Content};
	std::array<bool, 2> removed{};
};

struct Snapshot {
	Status status{Status::Missing};
	Pose pose{};
	Vec2 position{}, scale{};
	double angle{};
	uint32_t alignment{}, width{}, height{};
	std::array<int, 4> crop{};
	bool matrixCurrent{};
	bool visible{true};
};

using Snapshots = std::array<Snapshot, 2>;

} // namespace sl
