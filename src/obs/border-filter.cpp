// SPDX-License-Identifier: AGPL-3.0-or-later
#include "border-filter.hpp"
#include "collection-storage.hpp"
#include "core/geometry.hpp"

#include <obs-module.h>
#include <graphics/vec4.h>
#include <plugin-support.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace sl {
namespace {

constexpr auto filterId = "obs-source-link-border";
constexpr auto filterName = "Source Link Border";

struct BorderFilter {
	obs_source_t *context{};
	gs_effect_t *effect{};
	gs_eparam_t *srcParam{};
	gs_eparam_t *dstParam{};
	vec4 srcInsets{};
	vec4 dstInsets{};
};

const char *filterDisplayName(void *)
{
	return obs_module_text("Filter.BorderName");
}

void filterUpdate(void *data, obs_data_t *settings)
{
	auto *filter = static_cast<BorderFilter *>(data);
	vec4_set(&filter->srcInsets, static_cast<float>(obs_data_get_double(settings, "src_left")),
		 static_cast<float>(obs_data_get_double(settings, "src_top")),
		 static_cast<float>(obs_data_get_double(settings, "src_right")),
		 static_cast<float>(obs_data_get_double(settings, "src_bottom")));
	vec4_set(&filter->dstInsets, static_cast<float>(obs_data_get_double(settings, "dst_left")),
		 static_cast<float>(obs_data_get_double(settings, "dst_top")),
		 static_cast<float>(obs_data_get_double(settings, "dst_right")),
		 static_cast<float>(obs_data_get_double(settings, "dst_bottom")));
}

void *filterCreate(obs_data_t *settings, obs_source_t *source)
{
	auto *filter = new BorderFilter{};
	filter->context = source;
	char *path = obs_module_file("effects/nine-slice.effect");
	if (path) {
		obs_enter_graphics();
		filter->effect = gs_effect_create_from_file(path, nullptr);
		if (filter->effect) {
			filter->srcParam = gs_effect_get_param_by_name(filter->effect, "src_insets");
			filter->dstParam = gs_effect_get_param_by_name(filter->effect, "dst_insets");
		}
		obs_leave_graphics();
		bfree(path);
	}
	if (!filter->effect)
		obs_log(LOG_WARNING, "Failed to load effects/nine-slice.effect");
	filterUpdate(filter, settings);
	return filter;
}

void filterDestroy(void *data)
{
	auto *filter = static_cast<BorderFilter *>(data);
	if (filter->effect) {
		obs_enter_graphics();
		gs_effect_destroy(filter->effect);
		obs_leave_graphics();
	}
	delete filter;
}

void filterRender(void *data, gs_effect_t *)
{
	auto *filter = static_cast<BorderFilter *>(data);
	if (!filter->effect) {
		obs_source_skip_video_filter(filter->context);
		return;
	}
	if (!obs_source_process_filter_begin(filter->context, GS_RGBA, OBS_ALLOW_DIRECT_RENDERING))
		return;
	if (filter->srcParam)
		gs_effect_set_vec4(filter->srcParam, &filter->srcInsets);
	if (filter->dstParam)
		gs_effect_set_vec4(filter->dstParam, &filter->dstInsets);
	obs_source_process_filter_end(filter->context, filter->effect, 0, 0);
}

bool needsFilter(const LinkConfig &config, bool active, Insets dst)
{
	const auto &ap = config.aperture;
	const bool changed = std::abs(dst.left - ap.left) > 1e-4 || std::abs(dst.top - ap.top) > 1e-4 ||
			     std::abs(dst.right - ap.right) > 1e-4 || std::abs(dst.bottom - ap.bottom) > 1e-4;
	return active && config.enabled && !config.removed[1] && config.mode == Mode::Aperture &&
	       validBorderScale(config.borderScale) && changed &&
	       (ap.left > 0 || ap.top > 0 || ap.right > 0 || ap.bottom > 0);
}

using FilterSettings = std::array<std::pair<const char *, double>, 8>;

bool matches(obs_source_t *filter, const FilterSettings &wanted)
{
	DataRef current{obs_source_get_settings(filter)};
	return std::ranges::all_of(wanted, [&current](const auto &entry) {
		return std::abs(obs_data_get_double(current.get(), entry.first) - entry.second) <= 1e-7;
	});
}

SourceRef resolveFrameSource(const SceneEntry *entry, const LinkConfig &config)
{
	if (!entry || entry->uuid != config.items[1].placement.sceneUuid || obs_source_removed(entry->source.get()))
		return {};
	struct Lookup {
		const LinkConfig &config;
		SourceRef source;
	} lookup{config, {}};
	if (auto *scene = obs_scene_from_source(entry->source.get())) {
		obs_scene_atomic_update(
			scene,
			[](void *opaque, obs_scene_t *s) {
				auto &l = *static_cast<Lookup *>(opaque);
				auto *item = obs_scene_find_sceneitem_by_id(s, l.config.items[1].placement.itemId);
				if (!item || obs_sceneitem_get_scene(item) != s)
					return;
				auto *src = obs_sceneitem_get_source(item);
				if (src && !obs_source_removed(src) &&
				    l.config.items[1].sourceUuid == obs_source_get_uuid(src))
					l.source.reset(obs_source_get_ref(src));
			},
			&lookup);
	}
	return std::move(lookup.source);
}

} // namespace

void registerBorderFilter()
{
	obs_source_info info{};
	info.id = filterId;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO;
	info.get_name = filterDisplayName;
	info.create = filterCreate;
	info.destroy = filterDestroy;
	info.update = filterUpdate;
	info.video_render = filterRender;
	obs_register_source(&info);
}

void syncBorderFilter(const SceneEntry *entry, const LinkConfig &config, bool active, Insets dst)
{
	SourceRef frame = resolveFrameSource(entry, config);
	if (!frame)
		return;
	SourceRef existing{obs_source_get_filter_by_name(frame.get(), filterName)};
	if (!needsFilter(config, active, dst)) {
		if (existing)
			obs_source_filter_remove(frame.get(), existing.get());
		return;
	}

	const auto &src = config.aperture;
	const FilterSettings wanted{{{"src_left", src.left},
				     {"src_top", src.top},
				     {"src_right", src.right},
				     {"src_bottom", src.bottom},
				     {"dst_left", dst.left},
				     {"dst_top", dst.top},
				     {"dst_right", dst.right},
				     {"dst_bottom", dst.bottom}}};
	if (existing && matches(existing.get(), wanted))
		return;
	DataRef settings{obs_data_create()};
	for (const auto &[key, value] : wanted)
		obs_data_set_double(settings.get(), key, value);
	if (existing) {
		obs_source_update(existing.get(), settings.get());
	} else if (SourceRef created{obs_source_create_private(filterId, filterName, settings.get())}) {
		obs_source_filter_add(frame.get(), created.get());
	}
}

} // namespace sl
