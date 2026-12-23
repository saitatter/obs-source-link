// SPDX-License-Identifier: AGPL-3.0-or-later
#include "collection-storage.hpp"
#include "core/geometry.hpp"

#include <util/base.h>
#include <plugin-support.h>

#include <charconv>
#include <cmath>
#include <string_view>

namespace sl {
namespace {

constexpr auto storageKey = "obs-source-link";
constexpr long long schemaVersion = 1;

struct ArrayRelease {
	void operator()(obs_data_array_t *array) const { obs_data_array_release(array); }
};
using ArrayRef = std::unique_ptr<obs_data_array_t, ArrayRelease>;

constexpr std::array directions{"content-to-frame", "frame-to-content", "bidirectional"};
constexpr std::array modes{"aperture", "fixed-margins"};
constexpr std::array drivers{"content", "frame"};

obs_data_type type(obs_data_t *data, const char *key)
{
	auto *item = obs_data_item_byname(data, key);
	const auto result = item ? obs_data_item_gettype(item) : OBS_DATA_NULL;
	obs_data_item_release(&item);
	return result;
}

bool uuid(std::string_view token)
{
	if (token.size() != 36)
		return false;
	for (std::size_t i = 0; i < token.size(); ++i) {
		const auto ch = token[i];
		const bool separator = i == 8 || i == 13 || i == 18 || i == 23;
		const bool hex = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
		if (separator ? ch != '-' : !hex)
			return false;
	}
	return true;
}

bool itemId(std::string_view token, int64_t &id)
{
	if (token.empty() || token.front() < '1' || token.front() > '9')
		return false;
	const auto result = std::from_chars(token.data(), token.data() + token.size(), id);
	return result.ec == std::errc{} && result.ptr == token.data() + token.size();
}

bool readItem(obs_data_t *record, const char *field, ItemKey &key, bool &removed)
{
	DataRef data{obs_data_get_obj(record, field)};
	if (!data)
		return false;
	key.placement.sceneUuid = obs_data_get_string(data.get(), "sceneUuid");
	key.sourceUuid = obs_data_get_string(data.get(), "sourceUuid");
	if (obs_data_has_user_value(data.get(), "removed") && type(data.get(), "removed") != OBS_DATA_BOOLEAN)
		return false;
	removed = obs_data_get_bool(data.get(), "removed");
	return uuid(key.placement.sceneUuid) && uuid(key.sourceUuid) &&
	       itemId(obs_data_get_string(data.get(), "itemId"), key.placement.itemId);
}

void writeItem(obs_data_t *record, const char *field, const ItemKey &key, bool removed)
{
	DataRef data{obs_data_create()};
	obs_data_set_string(data.get(), "sceneUuid", key.placement.sceneUuid.c_str());
	obs_data_set_string(data.get(), "sourceUuid", key.sourceUuid.c_str());
	obs_data_set_string(data.get(), "itemId", std::to_string(key.placement.itemId).c_str());
	if (removed)
		obs_data_set_bool(data.get(), "removed", true);
	obs_data_set_obj(record, field, data.get());
}

bool readInsets(obs_data_t *record, const char *field, Insets &insets)
{
	DataRef data{obs_data_get_obj(record, field)};
	if (!data)
		return false;
	for (const auto *side : {"left", "top", "right", "bottom"})
		if (type(data.get(), side) != OBS_DATA_NUMBER)
			return false;
	insets = {obs_data_get_double(data.get(), "left"), obs_data_get_double(data.get(), "top"),
		  obs_data_get_double(data.get(), "right"), obs_data_get_double(data.get(), "bottom")};
	return true;
}

void writeInsets(obs_data_t *record, const char *field, Insets insets)
{
	DataRef data{obs_data_create()};
	obs_data_set_double(data.get(), "left", insets.left);
	obs_data_set_double(data.get(), "top", insets.top);
	obs_data_set_double(data.get(), "right", insets.right);
	obs_data_set_double(data.get(), "bottom", insets.bottom);
	obs_data_set_obj(record, field, data.get());
}

template<typename Enum, std::size_t N>
bool readEnum(obs_data_t *record, const char *field, const std::array<const char *, N> &keys, Enum &value)
{
	const std::string_view key = obs_data_get_string(record, field);
	for (std::size_t i = 0; i < N; ++i)
		if (key == keys[i]) {
			value = static_cast<Enum>(i);
			return true;
		}
	return false;
}

bool readRecord(obs_data_t *record, LinkConfig &link)
{
	link.id = obs_data_get_string(record, "id");
	link.enabled = obs_data_get_bool(record, "enabled");
	if (obs_data_has_user_value(record, "syncVisibility")) {
		if (type(record, "syncVisibility") != OBS_DATA_BOOLEAN)
			return false;
		link.syncVisibility = obs_data_get_bool(record, "syncVisibility");
	}
	if (obs_data_has_user_value(record, "borderScale")) {
		if (type(record, "borderScale") != OBS_DATA_NUMBER)
			return false;
		link.borderScale = obs_data_get_double(record, "borderScale");
		if (!validBorderScale(link.borderScale))
			return false;
	}
	if (obs_data_has_user_value(record, "overlap")) {
		if (type(record, "overlap") != OBS_DATA_NUMBER)
			return false;
		link.overlap = obs_data_get_double(record, "overlap");
		if (!validOverlap(link.overlap))
			return false;
	}
	if (obs_data_has_user_value(record, "preserveCorners")) {
		if (type(record, "preserveCorners") != OBS_DATA_BOOLEAN)
			return false;
		link.preserveCorners = obs_data_get_bool(record, "preserveCorners");
	}
	if (obs_data_has_user_value(record, "cornerRadius")) {
		if (type(record, "cornerRadius") != OBS_DATA_NUMBER)
			return false;
		link.cornerRadius = obs_data_get_double(record, "cornerRadius");
		if (!validCornerRadius(link.cornerRadius))
			return false;
	}
	if (obs_data_has_user_value(record, "fillEdgeCorners")) {
		if (type(record, "fillEdgeCorners") != OBS_DATA_BOOLEAN)
			return false;
		link.fillEdgeCorners = obs_data_get_bool(record, "fillEdgeCorners");
	}
	return uuid(link.id) && type(record, "enabled") == OBS_DATA_BOOLEAN &&
	       readItem(record, "content", link.items[0], link.removed[0]) &&
	       readItem(record, "frame", link.items[1], link.removed[1]) &&
	       readEnum(record, "direction", directions, link.direction) &&
	       readEnum(record, "geometryMode", modes, link.mode) &&
	       readEnum(record, "initialDriver", drivers, link.initialDriver) &&
	       readInsets(record, "aperture", link.aperture) && readInsets(record, "margins", link.margins);
}

DataRef writeRecord(const LinkConfig &link)
{
	DataRef record{obs_data_create()};
	obs_data_set_string(record.get(), "id", link.id.c_str());
	obs_data_set_bool(record.get(), "enabled", link.enabled);
	if (link.syncVisibility)
		obs_data_set_bool(record.get(), "syncVisibility", true);
	if (std::abs(link.borderScale - 1.0) > 1e-9)
		obs_data_set_double(record.get(), "borderScale", link.borderScale);
	if (std::abs(link.overlap - defaultOverlap) > 1e-9)
		obs_data_set_double(record.get(), "overlap", link.overlap);
	if (link.preserveCorners)
		obs_data_set_bool(record.get(), "preserveCorners", true);
	if (link.cornerRadius)
		obs_data_set_double(record.get(), "cornerRadius", *link.cornerRadius);
	if (link.fillEdgeCorners)
		obs_data_set_bool(record.get(), "fillEdgeCorners", true);
	obs_data_set_string(record.get(), "direction", directions[static_cast<std::size_t>(link.direction)]);
	obs_data_set_string(record.get(), "geometryMode", modes[static_cast<std::size_t>(link.mode)]);
	obs_data_set_string(record.get(), "initialDriver", drivers[index(link.initialDriver)]);
	writeItem(record.get(), "content", link.items[0], link.removed[0]);
	writeItem(record.get(), "frame", link.items[1], link.removed[1]);
	writeInsets(record.get(), "aperture", link.aperture);
	writeInsets(record.get(), "margins", link.margins);
	return record;
}

} // namespace

CollectionData loadCollection(obs_data_t *modules)
{
	DataRef data{obs_data_get_obj(modules, storageKey)};
	auto *first = data ? obs_data_first(data.get()) : nullptr;
	const bool empty = !first;
	obs_data_item_release(&first);
	if (empty)
		return {};
	auto *version = obs_data_item_byname(data.get(), "schemaVersion");
	const bool validVersion = version && obs_data_item_gettype(version) == OBS_DATA_NUMBER &&
				  obs_data_item_numtype(version) == OBS_DATA_NUM_INT &&
				  obs_data_item_get_int(version) == schemaVersion;
	obs_data_item_release(&version);
	if (!validVersion || type(data.get(), "links") != OBS_DATA_ARRAY) {
		obs_log(LOG_WARNING, "Unsupported collection data; preserving the original payload");
		return {{}, std::move(data)};
	}

	CollectionData result;
	LinkManager checked;
	ArrayRef records{obs_data_get_array(data.get(), "links")};
	for (std::size_t i = 0; i < obs_data_array_count(records.get()); ++i) {
		DataRef record{obs_data_array_item(records.get(), i)};
		LinkConfig link;
		if (!record || !readRecord(record.get(), link) || checked.find(link.id) ||
		    checked.put(link) != ConfigError::None) {
			obs_log(LOG_WARNING, "Ignoring invalid or conflicting collection link row %zu", i + 1);
			continue;
		}
		result.links.push_back(std::move(link));
	}
	return result;
}

void saveCollection(obs_data_t *modules, const LinkManager &links, obs_data_t *opaque)
{
	if (!modules)
		return;
	if (opaque) {
		obs_data_set_obj(modules, storageKey, opaque);
		return;
	}
	DataRef data{obs_data_create()};
	ArrayRef records{obs_data_array_create()};
	for (const auto &[id, link] : links.links())
		obs_data_array_push_back(records.get(), writeRecord(link.config).get());
	obs_data_set_int(data.get(), "schemaVersion", schemaVersion);
	obs_data_set_array(data.get(), "links", records.get());
	obs_data_set_obj(modules, storageKey, data.get());
}

} // namespace sl
