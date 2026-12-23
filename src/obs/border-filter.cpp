// SPDX-License-Identifier: AGPL-3.0-or-later
#include "border-filter.hpp"
#include "collection-storage.hpp"
#include "core/geometry.hpp"

#include <obs-module.h>
#include <graphics/matrix4.h>
#include <graphics/vec2.h>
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
	gs_eparam_t *outerParam{};
	gs_eparam_t *radiiParam{};
	gs_eparam_t *extentParam{};
	gs_eparam_t *sizeParam{};
	Insets artwork{}; // Aperture insets in the frame artwork.
	Insets drawn{};   // The same insets with the requested border thickness.
	FrameEdges edges{};
	std::optional<double> cornerRadius;
	bool fillEdgeCorners{};
	double overlap{};
};

Insets readInsets(obs_data_t *settings, const char *left, const char *top, const char *right, const char *bottom)
{
	return {obs_data_get_double(settings, left), obs_data_get_double(settings, top),
		obs_data_get_double(settings, right), obs_data_get_double(settings, bottom)};
}

void setInsets(gs_eparam_t *param, Insets insets)
{
	vec4 value;
	vec4_set(&value, static_cast<float>(insets.left), static_cast<float>(insets.top),
		 static_cast<float>(insets.right), static_cast<float>(insets.bottom));
	gs_effect_set_vec4(param, &value);
}

const char *filterDisplayName(void *)
{
	return obs_module_text("Filter.BorderName");
}

void filterUpdate(void *data, obs_data_t *settings)
{
	auto *filter = static_cast<BorderFilter *>(data);
	filter->artwork = readInsets(settings, "src_left", "src_top", "src_right", "src_bottom");
	filter->drawn = readInsets(settings, "dst_left", "dst_top", "dst_right", "dst_bottom");
	filter->edges.outer = readInsets(settings, "outer_left", "outer_top", "outer_right", "outer_bottom");
	filter->edges.rounding = {obs_data_get_double(settings, "rounding_x"),
				  obs_data_get_double(settings, "rounding_y")};
	const double radius = obs_data_get_double(settings, "corner_radius");
	filter->cornerRadius = radius < 0 ? std::nullopt : std::optional{radius};
	filter->fillEdgeCorners = obs_data_get_double(settings, "fill_edge_corners") > 0;
	filter->overlap = obs_data_get_double(settings, "overlap");
}

// Corners depend on where this frame is drawn. The matrix is read for every draw, so scenes that
// share the source, including both sides of a transition, each get their own corners.
void setCornerParams(const BorderFilter &filter)
{
	vec4 radii;
	vec4_set(&radii, -1, -1, -1, -1);
	vec2 size, extent;
	vec2_set(&size, 1, 1);
	vec2_zero(&extent);
	const auto &outer = filter.edges.outer;
	auto *target = obs_filter_get_target(filter.context);
	const Vec2 source{static_cast<double>(obs_source_get_base_width(target)),
			  static_cast<double>(obs_source_get_base_height(target))};
	const bool styled = filter.cornerRadius || filter.fillEdgeCorners;
	if (const auto canvas = styled ? canvasSize() : std::nullopt; canvas && source.x > 0 && source.y > 0) {
		matrix4 matrix;
		gs_matrix_get(&matrix);
		const Vec2 xAxis{matrix.x.x, matrix.x.y}, yAxis{matrix.y.x, matrix.y.y};
		const Vec2 origin{matrix.t.x, matrix.t.y};
		const Vec2 drawn{std::hypot(xAxis.x, xAxis.y) * source.x, std::hypot(yAxis.x, yAxis.y) * source.y};
		std::array<Vec2, 4> visible;
		for (std::size_t i = 0; i < visible.size(); ++i)
			visible[i] = origin + xAxis * (source.x * (i % 2 ? 1 - outer.right : outer.left)) +
				     yAxis * (source.y * (i / 2 ? 1 - outer.bottom : outer.top));
		const auto wanted = cornerRadii(visible, *canvas, filter.cornerRadius, filter.fillEdgeCorners);
		const auto radius = [&](std::size_t i) {
			if (!wanted[i])
				return -1.f;
			const auto &opening = filter.drawn;
			const Vec2 content{(i % 2 ? opening.right - outer.right : opening.left - outer.left) * drawn.x -
						   filter.overlap,
					   (i / 2 ? opening.bottom - outer.bottom : opening.top - outer.top) * drawn.y -
						   filter.overlap};
			return static_cast<float>(std::min(*wanted[i], coveringRadius(content)));
		};
		vec4_set(&radii, radius(0), radius(1), radius(2), radius(3));
		vec2_set(&size, static_cast<float>(drawn.x), static_cast<float>(drawn.y));
		vec2_set(&extent, static_cast<float>(filter.edges.rounding.x * drawn.x),
			 static_cast<float>(filter.edges.rounding.y * drawn.y));
	}
	setInsets(filter.outerParam, outer);
	gs_effect_set_vec4(filter.radiiParam, &radii);
	gs_effect_set_vec2(filter.extentParam, &extent);
	gs_effect_set_vec2(filter.sizeParam, &size);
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
			filter->outerParam = gs_effect_get_param_by_name(filter->effect, "outer_insets");
			filter->radiiParam = gs_effect_get_param_by_name(filter->effect, "corner_radii");
			filter->extentParam = gs_effect_get_param_by_name(filter->effect, "corner_extent");
			filter->sizeParam = gs_effect_get_param_by_name(filter->effect, "drawn_size");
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
	setInsets(filter->srcParam, filter->artwork);
	setInsets(filter->dstParam, filter->drawn);
	setCornerParams(*filter);
	// Sources render premultiplied alpha.
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_end(filter->context, filter->effect, 0, 0);
	gs_blend_state_pop();
}

bool needsFilter(const LinkConfig &config, bool active, Insets dst)
{
	const auto &ap = config.aperture;
	const bool changed = stylesCorners(config) || std::abs(dst.left - ap.left) > 1e-4 ||
			     std::abs(dst.top - ap.top) > 1e-4 || std::abs(dst.right - ap.right) > 1e-4 ||
			     std::abs(dst.bottom - ap.bottom) > 1e-4;
	return active && config.enabled && !config.removed[1] && config.mode == Mode::Aperture &&
	       validBorderScale(config.borderScale) && changed &&
	       (ap.left > 0 || ap.top > 0 || ap.right > 0 || ap.bottom > 0);
}

using FilterSettings = std::array<std::pair<const char *, double>, 17>;

bool matches(obs_source_t *filter, const FilterSettings &wanted)
{
	DataRef current{obs_source_get_settings(filter)};
	return std::ranges::all_of(wanted, [&current](const auto &entry) {
		return std::abs(obs_data_get_double(current.get(), entry.first) - entry.second) <= 1e-7;
	});
}

} // namespace

void registerBorderFilter()
{
	obs_source_info info{};
	info.id = filterId;
	info.type = OBS_SOURCE_TYPE_FILTER;
	// Matching the color handling of the source keeps soft edges unchanged and lets OBS draw it
	// directly, without an intermediate texture.
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB;
	info.get_name = filterDisplayName;
	info.create = filterCreate;
	info.destroy = filterDestroy;
	info.update = filterUpdate;
	info.video_render = filterRender;
	obs_register_source(&info);
}

bool stylesCorners(const LinkConfig &config)
{
	return config.cornerRadius || config.fillEdgeCorners;
}

void syncBorderFilter(const LinkConfig &config, bool active, Insets dst, const FrameEdges &edges)
{
	const auto frame = endpointSource(config, Endpoint::Frame);
	if (!frame)
		return;
	SourceRef existing{obs_source_get_filter_by_name(frame.get(), filterName)};
	if (!needsFilter(config, active, dst)) {
		if (existing)
			obs_source_filter_remove(frame.get(), existing.get());
		return;
	}

	const auto &src = config.aperture;
	// The border may be drawn thicker or thinner than in the artwork.
	const auto outer = mapOuterInsets(edges.outer, src, dst);
	const auto drawnRounding = [](double rounding, double srcBorder, double dstBorder) {
		return srcBorder > 0 ? rounding * dstBorder / srcBorder : rounding;
	};
	const FilterSettings wanted{
		{{"src_left", src.left},
		 {"src_top", src.top},
		 {"src_right", src.right},
		 {"src_bottom", src.bottom},
		 {"dst_left", dst.left},
		 {"dst_top", dst.top},
		 {"dst_right", dst.right},
		 {"dst_bottom", dst.bottom},
		 {"outer_left", outer.left},
		 {"outer_top", outer.top},
		 {"outer_right", outer.right},
		 {"outer_bottom", outer.bottom},
		 {"rounding_x", drawnRounding(edges.rounding.x, src.left + src.right, dst.left + dst.right)},
		 {"rounding_y", drawnRounding(edges.rounding.y, src.top + src.bottom, dst.top + dst.bottom)},
		 {"corner_radius", config.cornerRadius.value_or(-1)},
		 {"fill_edge_corners", config.fillEdgeCorners ? 1 : 0},
		 {"overlap", config.overlap}}};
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
