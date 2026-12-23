// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "collection-storage.hpp"
#include "scene-observer.hpp"

#include <obs-frontend-api.h>
#include <QElapsedTimer>
#include <QPointer>
#include <QString>
#include <QTimer>

namespace sl {

class SourceLinksDock;

struct PlacementInfo {
	Vec2 canvas{};
	Bounds bounds{};
};

class FrontendController final : public QObject {
public:
	FrontendController();
	~FrontendController() override;
	bool start();
	void shutdown();

	bool ready() const { return ready_; }
	bool editable() const { return ready_ && !opaque_; }
	bool paused() const { return paused_; }
	const std::string &selected() const { return selected_; }
	const std::string &manualScene() const { return manual_; }
	const std::vector<SceneEntry> &scenes() const { return scenes_; }
	const LinkManager &links() const { return links_; }
	std::vector<ItemEntry> items() const;
	std::optional<LinkConfig> draftFromSelection() const;
	std::string frameImagePath(const LinkConfig &config) const;
	std::optional<Insets> detectOpening(const LinkConfig &config) const;
	Snapshots snapshots(const LinkConfig &config) const;
	std::optional<PlacementInfo> placementInfo(const std::string &id) const;
	uint64_t generation() const { return observer_.generation(); }

	void selectScene(std::string scene);
	QString describe(const LinkConfig &config, bool &acceptable) const;
	QString saveLink(LinkConfig config);
	QString setEnabled(const std::string &id, bool enabled, Endpoint driver);
	QString syncLink(const std::string &id, Endpoint driver);
	QString placeLink(const std::string &id, Vec2 normalizedAnchor, double margin);
	QString resizeLink(const std::string &id, double widthPercent, Vec2 anchor, double margin);
	QString resizeLinkNonUniform(const std::string &id, double widthPercent, double heightPercent, Vec2 anchor,
				     double margin);
	void removeLink(const std::string &id);
	void pauseAll();

private:
	static void frontendEvent(obs_frontend_event event, void *self);
	static void saveEvent(obs_data_t *data, bool saving, void *self);
	void suspend();
	void activate();
	void refreshScenes();
	void updateSelection();
	void watch();
	void refreshDock();
	void drain();
	void reconcileLinks(const EventBatch &batch, bool all);
	void process(Link &link, const std::array<Observation, 2> &events,
		     const std::array<Observation, 2> &visibilityEvents = {});
	void updateTimers();
	void syncBorderFilters();
	std::optional<Insets> frameOuterInsets(const LinkConfig &config) const;
	Bounds pairVisualBounds(const LinkConfig &config, const std::array<Pose, 2> &poses, Vec2 frameSourceSize) const;
	const SceneEntry *scene(const std::string &uuid) const;
	void logStats();

	struct OuterInsetsCache {
		qint64 mtimeMs{};
		qint64 fileSize{};
		std::optional<Insets> insets;
	};

	SceneObserver observer_;
	LinkManager links_;
	std::vector<SceneEntry> scenes_;
	std::optional<CollectionData> staged_;
	DataRef opaque_;
	mutable std::map<std::string, OuterInsetsCache> outerInsetsCache_;
	QPointer<SourceLinksDock> dock_;
	QTimer watchdog_, verification_;
	QElapsedTimer clock_;
	std::string selected_, manual_;
	bool registered_{}, ready_{}, paused_{}, diagnostics_{};
	uint64_t notifications_{}, coalesced_{}, writes_{}, echoes_{}, retries_{};
	qint64 slowestBatchUs_{}, slowestSolveUs_{};
};

} // namespace sl
