// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/update-policy.hpp"
#include <memory>
#include <vector>

#include <obs.h>

namespace sl {

struct SourceRelease {
	void operator()(obs_source_t *source) const { obs_source_release(source); }
};
using SourceRef = std::unique_ptr<obs_source_t, SourceRelease>;

struct SceneEntry {
	std::string uuid;
	std::string label;
	SourceRef source;
};

struct ItemEntry {
	ItemKey key;
	std::string label;
};

enum class ApplyResult { Applied, Stale, Invalid };

struct WriteResult {
	ApplyResult result{ApplyResult::Stale};
	std::optional<Snapshot> observed;
};

struct PairWriteResult {
	ApplyResult result{ApplyResult::Stale};
	std::optional<Snapshots> observed;
};

std::optional<Vec2> canvasSize();
std::vector<SceneEntry> frontendScenes();
std::string editedScene();
std::vector<ItemEntry> sceneItems(const SceneEntry &entry);
std::vector<ItemKey> selectedSceneItems(const SceneEntry &entry);
Snapshots inspect(const SceneEntry *entry, const LinkConfig &config);
WriteResult apply(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline, const Write &write);
PairWriteResult applyPair(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline,
			  const std::array<Pose, 2> &desired, std::optional<std::array<int, 4>> contentCrop = {});
bool applyVisibility(const SceneEntry *entry, const LinkConfig &config, const VisibilityWrite &write);
// Looks the source up by UUID, without taking the scene lock that rendering also uses.
SourceRef endpointSource(const LinkConfig &config, Endpoint endpoint);
std::string imagePath(const LinkConfig &config, Endpoint endpoint);

} // namespace sl
