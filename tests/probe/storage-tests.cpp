// SPDX-License-Identifier: AGPL-3.0-or-later
#include "obs/collection-storage.hpp"

#include <limits>
#include <stdexcept>

using namespace sl;

void storageTests()
{
	const auto require = [](bool ok) {
		if (!ok)
			throw std::runtime_error("Collection storage regression");
	};
	DataRef modules{obs_data_create()};
	require(loadCollection(nullptr).links.empty());
	require(loadCollection(modules.get()).links.empty());

	LinkManager manager;
	for (int i = 0; i < 3; ++i) {
		LinkConfig link;
		link.id = "c0000000-0000-0000-0000-00000000000" + std::to_string(i);
		link.items = {ItemKey{{"d0000000-0000-0000-0000-000000000000", 9007199254740993 + i},
				      "a0000000-0000-0000-0000-000000000000"},
			      ItemKey{{"d0000000-0000-0000-0000-000000000000", 5000 + i},
				      "b0000000-0000-0000-0000-000000000000"}};
		link.direction = static_cast<Direction>(i);
		link.initialDriver = initialAuthority(link);
		link.mode = i == 1 ? Mode::FixedMargins : Mode::Aperture;
		link.enabled = i != 1;
		link.removed[1] = i == 1;
		link.aperture = {.1, .2, .05, .11};
		link.margins = {10, 20, 5, 11};
		link.overlap = i == 2 ? 0 : defaultOverlap;
		link.cornerRadius = i ? std::optional{12.0 * (i - 1)} : std::nullopt;
		link.fillEdgeCorners = i == 2;
		require(manager.put(link) == ConfigError::None);
	}
	saveCollection(modules.get(), manager, nullptr);
	DataRef parsed{obs_data_create_from_json(obs_data_get_json(modules.get()))};
	auto restored = loadCollection(parsed.get());
	require(restored.links.size() == 3 && !restored.opaque);
	for (const auto &link : restored.links) {
		const auto &original = manager.find(link.id)->config;
		require(link.items == original.items && link.direction == original.direction &&
			link.mode == original.mode && link.enabled == original.enabled &&
			link.initialDriver == original.initialDriver && link.removed == original.removed &&
			link.aperture.right == .05 && link.margins.bottom == 11 && link.overlap == original.overlap &&
			link.cornerRadius == original.cornerRadius && link.fillEdgeCorners == original.fillEdgeCorners);
	}
	DataRef data{obs_data_get_obj(parsed.get(), "obs-source-link")};
	auto *array = obs_data_get_array(data.get(), "links");
	DataRef record{obs_data_array_item(array, 0)};
	DataRef item{obs_data_get_obj(record.get(), "content")};
	for (const auto *invalid : {"9223372036854775808", "bad", "1e9", "-2"}) {
		obs_data_set_string(item.get(), "itemId", invalid);
		require(loadCollection(parsed.get()).links.size() == 2);
	}
	obs_data_set_string(item.get(), "itemId", "9007199254740993");
	obs_data_set_string(record.get(), "enabled", "yes");
	require(loadCollection(parsed.get()).links.size() == 2);
	obs_data_set_bool(record.get(), "enabled", true);
	obs_data_set_string(record.get(), "direction", "unknown");
	require(loadCollection(parsed.get()).links.size() == 2);
	obs_data_set_string(record.get(), "direction", "content-to-frame");
	DataRef aperture{obs_data_get_obj(record.get(), "aperture")};
	obs_data_set_double(record.get(), "overlap", -1);
	require(loadCollection(parsed.get()).links.size() == 2);
	obs_data_set_double(record.get(), "overlap", 3);
	require(loadCollection(parsed.get()).links.front().overlap == 3);
	obs_data_set_double(record.get(), "cornerRadius", -1);
	require(loadCollection(parsed.get()).links.size() == 2);
	obs_data_set_double(record.get(), "cornerRadius", 0);
	require(loadCollection(parsed.get()).links.front().cornerRadius == 0);
	obs_data_set_double(aperture.get(), "left", std::numeric_limits<double>::infinity());
	require(loadCollection(parsed.get()).links.size() == 2);
	obs_data_set_double(aperture.get(), "left", .95);
	require(loadCollection(parsed.get()).links.size() == 2);
	obs_data_array_release(array);

	obs_data_set_int(data.get(), "schemaVersion", 77);
	obs_data_set_string(data.get(), "futureField", "survives");
	restored = loadCollection(parsed.get());
	require(restored.opaque && restored.links.empty());
	DataRef future{obs_data_create()};
	saveCollection(future.get(), manager, restored.opaque.get());
	DataRef futureData{obs_data_get_obj(future.get(), "obs-source-link")};
	require(obs_data_get_int(futureData.get(), "schemaVersion") == 77);
	require(std::string(obs_data_get_string(futureData.get(), "futureField")) == "survives");
}
