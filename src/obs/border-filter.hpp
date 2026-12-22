// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "scene-adapter.hpp"
#include <optional>

namespace sl {

void registerBorderFilter();
void syncBorderFilter(const SceneEntry *entry, const LinkConfig &config, bool active,
		      std::optional<Insets> dstOverride = {});

} // namespace sl
