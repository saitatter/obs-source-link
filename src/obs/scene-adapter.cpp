// SPDX-License-Identifier: AGPL-3.0-or-later
#include "scene-adapter.hpp"
#include "core/geometry.hpp"

#include <obs-frontend-api.h>
#include <graphics/matrix4.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace sl {
namespace {

struct SceneList {
	obs_frontend_source_list list{};
	~SceneList() { obs_frontend_source_list_free(&list); }
};

bool visualItem(obs_sceneitem_t *item)
{
	const auto *source = obs_sceneitem_get_source(item);
	return source && !obs_sceneitem_is_group(item) && !obs_source_is_scene(source) &&
	       (obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) != 0;
}

Align horizontal(uint32_t alignment)
{
	if (alignment & OBS_ALIGN_RIGHT)
		return Align::End;
	return alignment & OBS_ALIGN_LEFT ? Align::Start : Align::Center;
}

Align vertical(uint32_t alignment)
{
	if (alignment & OBS_ALIGN_BOTTOM)
		return Align::End;
	return alignment & OBS_ALIGN_TOP ? Align::Start : Align::Center;
}

Vec2 alignedOffset(double width, double height, uint32_t alignment)
{
	return anchor(width, height, horizontal(alignment), vertical(alignment));
}

std::array<Vec2, 4> boxCorners(obs_sceneitem_t *item)
{
	matrix4 matrix;
	obs_sceneitem_get_box_transform(item, &matrix);
	const Vec2 translation{matrix.t.x, matrix.t.y};
	vec4_set(&matrix.t, 0, 0, 0, 1);
	std::array<Vec2, 4> result;
	for (std::size_t i = 0; i < result.size(); ++i) {
		vec3 point;
		vec3_set(&point, static_cast<float>(i % 2), static_cast<float>(i / 2), 0);
		vec3_transform(&point, &point, &matrix);
		result[i] = translation + Vec2{point.x, point.y};
	}
	return result;
}

Snapshot snapshot(obs_sceneitem_t *item, Endpoint endpoint)
{
	Snapshot result;
	if (!item)
		return result;
	result.visible = obs_sceneitem_visible(item);
	result.status = Status::Unsupported;
	if (!visualItem(item))
		return result;

	auto *source = obs_sceneitem_get_source(item);
	result.width = obs_source_get_width(source);
	result.height = obs_source_get_height(source);

	obs_transform_info info{};
	obs_sceneitem_get_info2(item, &info);
	obs_sceneitem_crop crop{};
	obs_sceneitem_get_crop(item, &crop);
	result.crop = {crop.left, crop.top, crop.right, crop.bottom};
	result.position = {info.pos.x, info.pos.y};
	result.scale = {info.scale.x, info.scale.y};
	result.angle = info.rot;
	result.alignment = info.alignment;

	if (info.bounds_type != OBS_BOUNDS_NONE || !std::isfinite(info.rot) || !std::isfinite(info.scale.x) ||
	    !std::isfinite(info.scale.y) || info.scale.x <= 0 || info.scale.y <= 0 ||
	    (endpoint == Endpoint::Frame && result.crop != std::array<int, 4>{}))
		return result;
	if (!result.width || !result.height) {
		result.status = Status::Waiting;
		return result;
	}
	const auto size = effectiveSize(result.width, result.height, result.crop);
	if (!size)
		return result;

	// OBS computes the extent in float and truncates it before calculating the alignment.
	const auto width = static_cast<float>(size->x) * info.scale.x;
	const auto height = static_cast<float>(size->y) * info.scale.y;
	const double radians = static_cast<double>(info.rot) * std::numbers::pi / 180;
	const Vec2 x{std::cos(radians), std::sin(radians)};
	const Vec2 y{-x.y, x.x};
	const auto offset = alignedOffset(width, height, info.alignment);
	const Pose predicted{result.position - x * offset.x - y * offset.y, x, y, width, height};
	if (!validPose(predicted))
		return result;
	const auto points = boxCorners(item);
	const auto cached = boxPose(points);
	// Inactive scenes can retain a previous matrix after crop or intrinsic-size changes.
	// The public transform fields describe the next unbounded box in that case.
	result.matrixCurrent = cached && samePose(*cached, predicted, 0.20);
	if (!cached && std::ranges::any_of(points, [](Vec2 p) { return !std::isfinite(p.x) || !std::isfinite(p.y); }))
		return result;
	result.pose = result.matrixCurrent ? *cached : predicted;
	result.status = Status::Active;
	return result;
}

obs_sceneitem_t *resolve(obs_scene_t *scene, const LinkConfig &config, std::size_t endpoint)
{
	if (config.removed[endpoint])
		return nullptr;
	const auto &key = config.items[endpoint];
	auto *item = obs_scene_find_sceneitem_by_id(scene, key.placement.itemId);
	if (!item || obs_sceneitem_get_scene(item) != scene)
		return nullptr;
	const auto *source = obs_sceneitem_get_source(item);
	return source && !obs_source_removed(source) && key.sourceUuid == obs_source_get_uuid(source) ? item : nullptr;
}

struct SceneAccess {
	const LinkConfig &config;
	Snapshots result{};
	const Snapshots *baseline{};
	const Write *write{};
	WriteResult applied;
};

float stableScale(double extent, double sourceExtent)
{
	auto scale = static_cast<float>(extent / sourceExtent);
	// Keep integer anchors on the same side of their truncation boundary after
	// OBS converts the scale between canvas-relative and logical coordinates.
	if (extent < canvasLimit - 1 && std::abs(extent - std::round(extent)) < 0.0002)
		for (int i = 0; i < 3; ++i)
			scale = std::nextafter(scale, std::numeric_limits<float>::infinity());
	return scale;
}

std::optional<obs_transform_info> buildTransform(obs_sceneitem_t *item, const Snapshot &before, const Pose &pose)
{
	const auto size = effectiveSize(before.width, before.height, before.crop);
	if (!item || before.status != Status::Active || !size || !validPose(pose))
		return {};
	obs_transform_info info{};
	obs_sceneitem_get_info2(item, &info);
	info.scale.x = stableScale(pose.width, size->x);
	info.scale.y = stableScale(pose.height, size->y);
	const auto offset = alignedOffset(static_cast<float>(size->x) * info.scale.x,
					  static_cast<float>(size->y) * info.scale.y, info.alignment);
	const auto position = pose.origin + pose.xAxis * offset.x + pose.yAxis * offset.y;
	const auto angle = std::atan2(pose.xAxis.y, pose.xAxis.x) * 180 / std::numbers::pi;
	info.rot = static_cast<float>(before.angle + std::remainder(angle - before.angle, 360.0));
	info.pos.x = static_cast<float>(position.x);
	info.pos.y = static_cast<float>(position.y);
	if (!std::isfinite(info.scale.x) || !std::isfinite(info.scale.y) || info.scale.x <= 0 || info.scale.y <= 0 ||
	    !std::isfinite(info.rot) || !std::isfinite(info.pos.x) || !std::isfinite(info.pos.y))
		return {};
	return info;
}

void accessScene(void *opaque, obs_scene_t *scene)
{
	auto &access = *static_cast<SceneAccess *>(opaque);
	std::array items{resolve(scene, access.config, 0), resolve(scene, access.config, 1)};
	access.result = {snapshot(items[0], Endpoint::Content), snapshot(items[1], Endpoint::Frame)};
	if (!access.write)
		return;
	if (!sameInput(access.result[0], (*access.baseline)[0]) || !sameInput(access.result[1], (*access.baseline)[1]))
		return;

	const auto follower = index(access.write->follower);
	auto *item = items[follower];
	const auto info = buildTransform(item, access.result[follower], access.write->desired);
	if (!info) {
		access.applied.result = ApplyResult::Invalid;
		return;
	}
	obs_sceneitem_set_info2(item, &*info);
	access.applied = {ApplyResult::Applied, snapshot(item, access.write->follower)};
}

obs_scene_t *parentScene(const SceneEntry *entry, const LinkConfig &config)
{
	if (!entry || entry->uuid != config.items[0].placement.sceneUuid ||
	    entry->uuid != config.items[1].placement.sceneUuid || obs_source_removed(entry->source.get()))
		return nullptr;
	return obs_scene_from_source(entry->source.get());
}

} // namespace

std::optional<Vec2> canvasSize()
{
	obs_video_info info{};
	if (!obs_get_video_info(&info) || !info.base_width || !info.base_height)
		return {};
	return Vec2{static_cast<double>(info.base_width), static_cast<double>(info.base_height)};
}

std::vector<SceneEntry> frontendScenes()
{
	SceneList sources;
	obs_frontend_get_scenes(&sources.list);
	std::vector<SceneEntry> scenes;
	for (std::size_t i = 0; i < sources.list.sources.num; ++i) {
		auto *source = sources.list.sources.array[i];
		if (SourceRef retained{obs_source_get_ref(source)}; retained && obs_scene_from_source(source))
			scenes.push_back(
				{obs_source_get_uuid(source), obs_source_get_name(source), std::move(retained)});
	}
	return scenes;
}

std::string editedScene()
{
	SourceRef scene{obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
								   : obs_frontend_get_current_scene()};
	return scene ? obs_source_get_uuid(scene.get()) : "";
}

std::vector<ItemEntry> sceneItems(const SceneEntry &entry)
{
	std::vector<ItemEntry> items;
	struct Context {
		const SceneEntry &entry;
		std::vector<ItemEntry> &items;
	} context{entry, items};
	obs_scene_enum_items(
		obs_scene_from_source(entry.source.get()),
		[](obs_scene_t *, obs_sceneitem_t *item, void *opaque) {
			if (visualItem(item)) {
				auto &ctx = *static_cast<Context *>(opaque);
				auto *source = obs_sceneitem_get_source(item);
				ctx.items.push_back(
					{{{ctx.entry.uuid, obs_sceneitem_get_id(item)}, obs_source_get_uuid(source)},
					 obs_source_get_name(source)});
			}
			return true;
		},
		&context);
	std::ranges::sort(items, {}, [](const ItemEntry &item) { return item.key.placement.itemId; });
	return items;
}

std::vector<ItemKey> selectedSceneItems(const SceneEntry &entry)
{
	std::vector<ItemKey> items;
	struct Context {
		const SceneEntry &entry;
		std::vector<ItemKey> &items;
	} context{entry, items};
	obs_scene_enum_items(
		obs_scene_from_source(entry.source.get()),
		[](obs_scene_t *, obs_sceneitem_t *item, void *opaque) {
			if (visualItem(item) && obs_sceneitem_selected(item)) {
				auto &ctx = *static_cast<Context *>(opaque);
				auto *source = obs_sceneitem_get_source(item);
				ctx.items.push_back(
					{{ctx.entry.uuid, obs_sceneitem_get_id(item)}, obs_source_get_uuid(source)});
			}
			return true;
		},
		&context);
	return items;
}

Snapshots inspect(const SceneEntry *entry, const LinkConfig &config)
{
	SceneAccess access{config, {}, nullptr, nullptr, {}};
	if (auto *scene = parentScene(entry, config))
		obs_scene_atomic_update(scene, accessScene, &access);
	return access.result;
}

WriteResult apply(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline, const Write &write)
{
	SceneAccess access{config, {}, &baseline, &write, {}};
	if (auto *scene = parentScene(entry, config))
		obs_scene_atomic_update(scene, accessScene, &access);
	return access.applied;
}

PairWriteResult applyPair(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline,
			  const std::array<Pose, 2> &desired, std::optional<std::array<int, 4>> contentCrop)
{
	struct PairAccess {
		const LinkConfig &config;
		const Snapshots &baseline;
		const std::array<Pose, 2> &desired;
		std::optional<std::array<int, 4>> contentCrop;
		PairWriteResult applied;
	} access{config, baseline, desired, contentCrop, {}};
	if (auto *scene = parentScene(entry, config)) {
		obs_scene_atomic_update(
			scene,
			[](void *opaque, obs_scene_t *s) {
				auto &a = *static_cast<PairAccess *>(opaque);
				std::array items{resolve(s, a.config, 0), resolve(s, a.config, 1)};
				const Snapshots current{snapshot(items[0], Endpoint::Content),
							snapshot(items[1], Endpoint::Frame)};
				if (!sameInput(current[0], a.baseline[0]) || !sameInput(current[1], a.baseline[1]))
					return;
				Snapshot contentBefore = current[0];
				if (a.contentCrop)
					contentBefore.crop = *a.contentCrop;
				const auto info0 = buildTransform(items[0], contentBefore, a.desired[0]);
				const auto info1 = buildTransform(items[1], current[1], a.desired[1]);
				if (!info0 || !info1) {
					a.applied.result = ApplyResult::Invalid;
					return;
				}
				if (a.contentCrop) {
					obs_sceneitem_crop crop{(*a.contentCrop)[0], (*a.contentCrop)[1],
								(*a.contentCrop)[2], (*a.contentCrop)[3]};
					obs_sceneitem_set_crop(items[0], &crop);
				}
				obs_sceneitem_set_info2(items[0], &*info0);
				obs_sceneitem_set_info2(items[1], &*info1);
				a.applied = {ApplyResult::Applied, Snapshots{snapshot(items[0], Endpoint::Content),
									     snapshot(items[1], Endpoint::Frame)}};
			},
			&access);
	}
	return access.applied;
}

bool applyVisibility(const SceneEntry *entry, const LinkConfig &config, const VisibilityWrite &write)
{
	struct VisibilityAccess {
		const LinkConfig &config;
		VisibilityWrite write;
		bool applied{};
	} access{config, write, false};
	if (auto *scene = parentScene(entry, config)) {
		obs_scene_atomic_update(
			scene,
			[](void *opaque, obs_scene_t *s) {
				auto &a = *static_cast<VisibilityAccess *>(opaque);
				if (auto *item = resolve(s, a.config, index(a.write.follower))) {
					obs_sceneitem_set_visible(item, a.write.visible);
					a.applied = true;
				}
			},
			&access);
	}
	return access.applied;
}

std::string itemImagePath(const SceneEntry *entry, const LinkConfig &config, Endpoint endpoint)
{
	struct PathAccess {
		const LinkConfig &config;
		std::size_t endpoint;
		std::string path;
	} access{config, index(endpoint), {}};
	if (!entry || entry->uuid != config.items[access.endpoint].placement.sceneUuid ||
	    obs_source_removed(entry->source.get()))
		return {};
	if (auto *scene = obs_scene_from_source(entry->source.get())) {
		obs_scene_atomic_update(
			scene,
			[](void *opaque, obs_scene_t *s) {
				auto &a = *static_cast<PathAccess *>(opaque);
				auto *item = resolve(s, a.config, a.endpoint);
				auto *source = item ? obs_sceneitem_get_source(item) : nullptr;
				if (!source)
					return;
				if (auto *settings = obs_source_get_settings(source)) {
					if (const auto *file = obs_data_get_string(settings, "file"); file && *file)
						a.path = file;
					obs_data_release(settings);
				}
			},
			&access);
	}
	return access.path;
}

} // namespace sl
