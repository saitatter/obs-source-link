// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/link-manager.hpp"
#include <obs-data.h>
#include <memory>
#include <vector>

namespace sl {

struct DataRelease {
	void operator()(obs_data_t *data) const { obs_data_release(data); }
};

using DataRef = std::unique_ptr<obs_data_t, DataRelease>;

struct CollectionData {
	std::vector<LinkConfig> links;
	DataRef opaque;
};

CollectionData loadCollection(obs_data_t *modules);
void saveCollection(obs_data_t *modules, const LinkManager &links, obs_data_t *opaque);

} // namespace sl
