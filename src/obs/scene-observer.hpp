// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "scene-adapter.hpp"

#include <QObject>
#include <QThread>

#include <functional>
#include <map>
#include <mutex>
#include <set>

namespace sl {

struct ItemEvents {
	Observation transform{};
	Observation visibility{};
	bool removed{};
};

struct EventBatch {
	uint64_t generation{};
	std::map<Placement, ItemEvents> items;
	bool topology{};
	uint64_t notifications{};
};

class SceneObserver {
public:
	SceneObserver(QObject &context, std::function<void()> dispatch);
	~SceneObserver();
	void start();
	void stop();
	void watch(const std::vector<SceneEntry> &scenes, const std::set<std::string> &sceneIds,
		   std::set<Placement> endpoints);
	EventBatch take();
	uint64_t generation() const { return generation_; }
	WriteResult write(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline,
			  const Write &write);
	PairWriteResult writePair(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline,
				  const std::array<Pose, 2> &desired,
				  std::optional<std::array<int, 4>> contentCrop = {});
	bool writeVisibility(const SceneEntry *entry, const LinkConfig &config, const VisibilityWrite &write);

private:
	struct Watch;
	enum class SignalKind { Transform, Visibility, Removed, Topology };
	void submit(const Watch *watch, obs_sceneitem_t *item, SignalKind kind, bool topology);
	static void transformed(void *data, calldata_t *params);
	static void visibilityChanged(void *data, calldata_t *params);
	static void removed(void *data, calldata_t *params);
	static void added(void *data, calldata_t *);
	static void renamed(void *data, calldata_t *);

	QObject &context_;
	std::function<void()> dispatch_;
	QThread *const uiThread_;
	std::mutex mutex_;
	uint64_t generation_{}, sequence_{};
	EventBatch batch_;
	std::set<Placement> endpoints_;
	std::map<std::string, std::unique_ptr<Watch>> watches_;
	std::array<std::optional<Placement>, 2> writing_;
	std::optional<Placement> writingVisibility_;
	bool scheduled_{}, accepting_{};
};

} // namespace sl
