// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "scene-adapter.hpp"

namespace sl {

void registerBorderFilter();
void syncBorderFilter(const SceneEntry *entry, const LinkConfig &config, bool active, Insets dst,
		      const FrameEdges &edges = {});
bool stylesCorners(const LinkConfig &config);

} // namespace sl
