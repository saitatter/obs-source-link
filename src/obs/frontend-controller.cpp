// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frontend-controller.hpp"
#include "border-filter.hpp"
#include "core/geometry.hpp"
#include "ui/source-links-dock.hpp"
#include "ui/text.hpp"

#include <plugin-support.h>
#include <QDateTime>
#include <QFileInfo>
#include <QImage>
#include <algorithm>
#include <cstdlib>
#include <numbers>
#include <cmath>
#include <vector>

namespace sl {
namespace {

constexpr auto dockId = "obs-source-link.dock";

QString configError(ConfigError error)
{
	switch (error) {
	case ConfigError::Invalid:
		return label("Error.Invalid");
	case ConfigError::Duplicate:
		return label("Error.Duplicate");
	case ConfigError::Occupied:
		return label("Error.Occupied");
	case ConfigError::None:
		return {};
	}
	return {};
}

QString decimal(double number)
{
	return QString::number(number, 'f', 2);
}

} // namespace

FrontendController::FrontendController() : observer_(*this, [this] { drain(); })
{
	clock_.start();
	diagnostics_ = qEnvironmentVariableIntValue("OBS_SOURCE_LINK_DIAGNOSTICS") == 1;
	watchdog_.setInterval(250);
	verification_.setInterval(40);
	verification_.setSingleShot(true);
	for (auto *timer : {&watchdog_, &verification_})
		connect(timer, &QTimer::timeout, this, [this] { reconcileLinks(observer_.take(), true); });
}

FrontendController::~FrontendController()
{
	shutdown();
}

bool FrontendController::start()
{
	auto *dock = new SourceLinksDock(*this);
	if (!obs_frontend_add_dock_by_id(dockId, obs_module_text("Dock.Title"), dock)) {
		delete dock;
		return false;
	}
	dock_ = dock;
	registered_ = true;
	obs_frontend_add_event_callback(frontendEvent, this);
	obs_frontend_add_save_callback(saveEvent, this);
	refreshDock();
	return true;
}

void FrontendController::shutdown()
{
	if (!registered_)
		return;
	suspend();
	obs_frontend_remove_save_callback(saveEvent, this);
	obs_frontend_remove_event_callback(frontendEvent, this);
	obs_frontend_remove_dock(dockId);
	registered_ = false;
}

void FrontendController::frontendEvent(obs_frontend_event event, void *self)
{
	auto &controller = *static_cast<FrontendController *>(self);
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		controller.suspend();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		controller.activate();
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		controller.refreshScenes();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		controller.updateSelection();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		controller.shutdown();
		break;
	default:
		break;
	}
}

void FrontendController::saveEvent(obs_data_t *data, bool saving, void *self)
{
	auto &controller = *static_cast<FrontendController *>(self);
	if (saving)
		saveCollection(data, controller.links_, controller.opaque_.get());
	else
		controller.staged_ = loadCollection(data);
}

void FrontendController::suspend()
{
	if (!ready_)
		return;
	ready_ = false;
	watchdog_.stop();
	verification_.stop();
	observer_.stop();
	for (const auto &[id, link] : links_.links())
		syncBorderFilter(scene(link.config.items[1].placement.sceneUuid), link.config, false);
	scenes_.clear();
	manual_.clear();
	selected_.clear();
	logStats();
	refreshDock();
	obs_log(LOG_INFO, "Suspended collection observation");
}

void FrontendController::activate()
{
	if (ready_)
		return;
	links_.clear();
	opaque_.reset();
	if (staged_) {
		for (auto &config : staged_->links)
			links_.put(std::move(config));
		opaque_ = std::move(staged_->opaque);
		staged_.reset();
	}
	paused_ = false;
	ready_ = true;
	observer_.start();
	refreshScenes();
	for (const auto &[id, link] : links_.links()) {
		if (!link.config.enabled)
			continue;
		const auto pair = snapshots(link.config);
		if (usable(link.config, pair) == Status::Active)
			links_.find(id)->runtime.last = pair;
	}
	const auto epoch = generation();
	QMetaObject::invokeMethod(
		this,
		[this, epoch] {
			if (epoch == generation())
				reconcileLinks(observer_.take(), true);
		},
		Qt::QueuedConnection);
	obs_log(LOG_INFO, "Collection ready with %zu link(s)", links_.links().size());
}

void FrontendController::refreshScenes()
{
	if (!ready_)
		return;
	scenes_ = frontendScenes();
	if (!scene(manual_))
		manual_.clear();
	updateSelection();
}

void FrontendController::updateSelection()
{
	if (!ready_)
		return;
	selected_ = manual_.empty() ? editedScene() : manual_;
	watch();
	syncBorderFilters();
	refreshDock();
}

void FrontendController::watch()
{
	std::set<std::string> sceneIds;
	if (!selected_.empty())
		sceneIds.insert(selected_);
	std::set<Placement> endpoints;
	for (const auto &entry : links_.links())
		for (const auto &item : entry.second.config.items) {
			sceneIds.insert(item.placement.sceneUuid);
			endpoints.insert(item.placement);
		}
	observer_.watch(scenes_, sceneIds, std::move(endpoints));
	updateTimers();
}

const SceneEntry *FrontendController::scene(const std::string &uuid) const
{
	const auto at = std::ranges::find(scenes_, uuid, &SceneEntry::uuid);
	return at == scenes_.end() ? nullptr : &*at;
}

std::vector<ItemEntry> FrontendController::items() const
{
	const auto *selected = scene(selected_);
	return selected ? sceneItems(*selected) : std::vector<ItemEntry>{};
}

std::optional<LinkConfig> FrontendController::draftFromSelection() const
{
	const auto *current = scene(selected_);
	if (!current)
		return std::nullopt;
	const auto picked = selectedSceneItems(*current);
	if (picked.size() != 2)
		return std::nullopt;

	LinkConfig config;
	config.items = {picked[0], picked[1]};
	const auto pair = inspect(current, config);
	if (pair[0].status == Status::Active && pair[1].status == Status::Active) {
		if (const auto insets = capture(pair[0].pose, pair[1].pose);
		    insets && apertureFitsSource(*insets, pair[1].width, pair[1].height)) {
			config.aperture = *insets;
			return config;
		}
		if (const auto insets = capture(pair[1].pose, pair[0].pose);
		    insets && apertureFitsSource(*insets, pair[0].width, pair[0].height)) {
			std::swap(config.items[0], config.items[1]);
			config.aperture = *insets;
			return config;
		}
	}
	return config;
}

std::string FrontendController::frameImagePath(const LinkConfig &config) const
{
	return itemImagePath(scene(config.items[1].placement.sceneUuid), config, Endpoint::Frame);
}

Snapshots FrontendController::snapshots(const LinkConfig &config) const
{
	return inspect(scene(config.items[0].placement.sceneUuid), config);
}

std::optional<Insets> FrontendController::frameOuterInsets(const LinkConfig &config) const
{
	const auto path = frameImagePath(config);
	if (path.empty())
		return {};
	const QFileInfo fi(QString::fromStdString(path));
	if (!fi.exists() || !fi.isFile())
		return {};
	const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
	const qint64 size = fi.size();
	if (const auto it = outerInsetsCache_.find(path);
	    it != outerInsetsCache_.end() && it->second.mtimeMs == mtime && it->second.fileSize == size)
		return it->second.insets;

	std::optional<Insets> detected;
	const QImage loaded(fi.filePath());
	if (!loaded.isNull() && loaded.width() > 0 && loaded.height() > 0 && loaded.hasAlphaChannel()) {
		const QImage alpha = loaded.convertToFormat(QImage::Format_Alpha8);
		std::vector<uint8_t> bytes(static_cast<std::size_t>(alpha.width()) * alpha.height());
		for (int y = 0; y < alpha.height(); ++y)
			std::copy_n(alpha.constScanLine(y), alpha.width(),
				    bytes.data() + static_cast<std::size_t>(y) * alpha.width());
		detected = detectOpaqueOuterInsets(bytes.data(), static_cast<uint32_t>(alpha.width()),
						   static_cast<uint32_t>(alpha.height()));
	}
	outerInsetsCache_[path] = {mtime, size, detected};
	return detected;
}

Bounds FrontendController::pairVisualBounds(const LinkConfig &config, const Pose &content, const Pose &frame,
					    Vec2 frameSourceSize) const
{
	Pose visibleFrame = frame;
	if (const auto outer = frameOuterInsets(config)) {
		Insets effective = *outer;
		if (config.mode == Mode::Aperture && !paused_ && config.enabled) {
			const auto dst = config.preserveCorners && frameSourceSize.x >= minimumExtent &&
							 frameSourceSize.y >= minimumExtent
						 ? aspectAperture(config.aperture, config.borderScale, frameSourceSize,
								  {content.width, content.height})
						 : effectiveAperture(config.aperture, config.borderScale);
			effective = mapOuterInsets(*outer, config.aperture, dst);
		}
		visibleFrame = insetPose(frame, effective);
	}
	return combinedBounds(content, visibleFrame);
}

std::optional<PlacementInfo> FrontendController::placementInfo(const std::string &id) const
{
	const auto at = links_.links().find(id);
	const auto canvas = canvasSize();
	if (at == links_.links().end() || !canvas)
		return {};
	const auto current = snapshots(at->second.config);
	if (current[0].status != Status::Active || current[1].status != Status::Active)
		return {};
	const Vec2 frameSrc{static_cast<double>(current[1].width), static_cast<double>(current[1].height)};
	return PlacementInfo{*canvas, pairVisualBounds(at->second.config, current[0].pose, current[1].pose, frameSrc)};
}

void FrontendController::selectScene(std::string sceneId)
{
	manual_ = std::move(sceneId);
	updateSelection();
}

void FrontendController::refreshDock()
{
	if (dock_)
		dock_->refresh();
}

void FrontendController::drain()
{
	const auto batch = observer_.take();
	if (!ready_ || batch.generation != generation())
		return;
	reconcileLinks(batch, batch.topology);
}

void FrontendController::reconcileLinks(const EventBatch &batch, bool all)
{
	if (!ready_)
		return;
	QElapsedTimer batchClock;
	if (diagnostics_)
		batchClock.start();

	std::set<std::string> dirty;
	bool removedItem = false;
	for (const auto &[placement, event] : batch.items) {
		const auto affected = links_.affected(placement);
		dirty.insert(affected.begin(), affected.end());
		if (event.removed && !affected.empty()) {
			links_.markRemoved(placement);
			removedItem = true;
		}
	}
	if (all)
		for (const auto &entry : links_.links())
			dirty.insert(entry.first);

	bool changed = removedItem;
	for (const auto &id : dirty) {
		auto &link = *links_.find(id);
		const auto priorStatus = link.runtime.status;
		std::array<Observation, 2> events{};
		std::array<Observation, 2> visibilityEvents{};
		for (std::size_t i = 0; i < events.size(); ++i) {
			const auto at = batch.items.find(link.config.items[i].placement);
			if (at != batch.items.end()) {
				events[i] = at->second.transform;
				visibilityEvents[i] = at->second.visibility;
			}
		}
		process(link, events, visibilityEvents);
		changed |= priorStatus != link.runtime.status;
	}
	if (removedItem)
		obs_frontend_save();
	if (batch.topology)
		refreshScenes();
	else if (changed)
		refreshDock();
	else if (!dirty.empty() && dock_)
		dock_->refreshPlacement();
	syncBorderFilters();
	updateTimers();

	if (diagnostics_) {
		notifications_ += batch.notifications;
		coalesced_ += batch.notifications - batch.items.size();
		slowestBatchUs_ = std::max(slowestBatchUs_, batchClock.nsecsElapsed() / 1000);
	}
}

void FrontendController::process(Link &link, const std::array<Observation, 2> &events,
				 const std::array<Observation, 2> &visibilityEvents)
{
	const auto *entry = scene(link.config.items[0].placement.sceneUuid);
	if (paused_ || !link.config.enabled) {
		link.runtime.status = Status::Paused;
		link.runtime.visibility.pending.reset();
		return;
	}
	const auto prior = link.runtime.status;
	const auto current = inspect(entry, link.config);
	const auto forced = link.runtime.forced;
	const auto confirmed = link.runtime.confirmedWrites;
	QElapsedTimer solveClock;
	if (diagnostics_)
		solveClock.start();
	const auto write = reconcile(link.config, link.runtime, current, events, clock_.elapsed());
	const auto visWrite =
		reconcileVisibility(link.config, link.runtime.visibility, current, visibilityEvents, forced);
	if (diagnostics_) {
		echoes_ += link.runtime.confirmedWrites - confirmed;
		slowestSolveUs_ = std::max(slowestSolveUs_, solveClock.nsecsElapsed() / 1000);
	}
	if (write) {
		const auto result = observer_.write(entry, link.config, current, *write);
		if (result.result == ApplyResult::Applied) {
			if (link.runtime.pending)
				link.runtime.pending->applied = result.observed;
			++writes_;
			if (link.runtime.pending && link.runtime.pending->retried)
				++retries_;
		} else {
			link.runtime.pending.reset();
			if (result.result == ApplyResult::Invalid)
				link.runtime.status = Status::Failed;
			else if (!verification_.isActive())
				verification_.start();
		}
	}
	if (visWrite && !observer_.writeVisibility(entry, link.config, *visWrite))
		link.runtime.visibility.pending.reset();
	if (prior != link.runtime.status &&
	    (link.runtime.status == Status::Failed || link.runtime.status == Status::Conflict))
		obs_log(LOG_WARNING, "Link %s suspended (%s)", link.config.id.c_str(),
			link.runtime.status == Status::Conflict ? "competing transforms" : "transform verification");
}

void FrontendController::syncBorderFilters()
{
	std::map<std::string, const Link *> winners;
	for (const auto &[id, link] : links_.links()) {
		const auto &frame = link.config.items[1];
		if (link.config.removed[1] || frame.sourceUuid.empty())
			continue;
		const bool inSelected = frame.placement.sceneUuid == selected_;
		const bool wantsFilter =
			!paused_ && link.config.enabled && link.config.mode == Mode::Aperture &&
			(std::abs(link.config.borderScale - 1.0) > 1e-4 || link.config.preserveCorners);
		auto [it, inserted] = winners.emplace(frame.sourceUuid, &link);
		if (inserted)
			continue;
		const bool prevInSelected = it->second->config.items[1].placement.sceneUuid == selected_;
		const bool prevWants =
			!paused_ && it->second->config.enabled && it->second->config.mode == Mode::Aperture &&
			(std::abs(it->second->config.borderScale - 1.0) > 1e-4 || it->second->config.preserveCorners);
		if (inSelected && !prevInSelected)
			it->second = &link;
		else if (inSelected == prevInSelected && wantsFilter && !prevWants)
			it->second = &link;
	}
	for (const auto &[sourceUuid, link] : winners) {
		const auto *entry = scene(link->config.items[1].placement.sceneUuid);
		std::optional<Insets> dstOverride;
		if (!paused_ && link->config.enabled && link->config.mode == Mode::Aperture &&
		    link->config.preserveCorners) {
			const auto current = inspect(entry, link->config);
			if (current[0].status == Status::Active && current[1].status == Status::Active) {
				const Vec2 frameSrc{static_cast<double>(current[1].width),
						    static_cast<double>(current[1].height)};
				dstOverride = aspectAperture(link->config.aperture, link->config.borderScale, frameSrc,
							     {current[0].pose.width, current[0].pose.height});
			}
		}
		syncBorderFilter(entry, link->config, !paused_, dstOverride);
	}
}

void FrontendController::updateTimers()
{
	const bool active = ready_ && !paused_ && std::ranges::any_of(links_.links(), [](const auto &entry) {
				    return entry.second.config.enabled;
			    });
	if (active && !watchdog_.isActive())
		watchdog_.start();
	else if (!active)
		watchdog_.stop();
	if (active && !verification_.isActive() && std::ranges::any_of(links_.links(), [](const auto &entry) {
		    return entry.second.runtime.pending.has_value();
	    }))
		verification_.start();
}

QString FrontendController::describe(const LinkConfig &config, bool &acceptable) const
{
	acceptable = false;
	if (!editable())
		return label("Error.ReadOnly");
	if (const auto error = links_.validate(config); error != ConfigError::None)
		return configError(error);
	if (!config.enabled) {
		acceptable = true;
		return label("Preview.Paused");
	}
	const auto current = snapshots(config);
	const auto status = usable(config, current);
	if (status != Status::Active) {
		acceptable = status == Status::Waiting;
		return statusDetail(status);
	}
	const Vec2 frameSrc{static_cast<double>(current[1].width), static_cast<double>(current[1].height)};
	const auto driver = initialAuthority(config);
	const auto follower = other(driver);
	const auto desired = solve(config, driver, current[index(driver)].pose, frameSrc);
	if (!desired)
		return label("Error.Geometry");
	acceptable = true;
	if (paused_)
		return label("Preview.Paused");
	const auto aperture = solve(config, Endpoint::Frame, current[1].pose, frameSrc);
	if (aperture && samePose(*aperture, current[0].pose))
		return label("Preview.Aligned");
	const auto &pose = *desired;
	const auto angle = std::atan2(pose.xAxis.y, pose.xAxis.x) * 180 / std::numbers::pi;
	return label("Preview.Result")
		.arg(label(follower == Endpoint::Content ? "Editor.Content" : "Editor.Frame"), decimal(pose.origin.x),
		     decimal(pose.origin.y), decimal(pose.width), decimal(pose.height), decimal(angle));
}

QString FrontendController::saveLink(LinkConfig config)
{
	bool acceptable = false;
	const auto diagnostic = describe(config, acceptable);
	if (!acceptable)
		return diagnostic;
	const auto id = config.id;
	std::optional<LinkConfig> previous;
	if (const auto *existing = links_.find(id))
		previous = existing->config;
	const auto driver = initialAuthority(config);
	if (const auto error = links_.put(std::move(config)); error != ConfigError::None)
		return configError(error);
	if (previous && previous->items[1] != links_.find(id)->config.items[1])
		syncBorderFilter(scene(previous->items[1].placement.sceneUuid), *previous, false);
	auto &link = *links_.find(id);
	links_.reset(link, driver);
	watch();
	process(link, {});
	syncBorderFilters();
	updateTimers();
	obs_frontend_save();
	refreshDock();
	return {};
}

QString FrontendController::setEnabled(const std::string &id, bool enabled, Endpoint driver)
{
	const auto *link = links_.find(id);
	if (!editable() || !link)
		return label("Error.ReadOnly");
	auto config = link->config;
	config.enabled = enabled;
	if (config.direction == Direction::Bidirectional)
		config.initialDriver = driver;
	return saveLink(std::move(config));
}

QString FrontendController::syncLink(const std::string &id, Endpoint driver)
{
	auto *link = links_.find(id);
	if (!editable() || paused_ || !link || !link->config.enabled)
		return label("Preview.Paused");
	auto draft = link->config;
	if (draft.direction == Direction::Bidirectional)
		draft.initialDriver = driver;
	bool acceptable = false;
	const auto diagnostic = describe(draft, acceptable);
	if (!acceptable)
		return diagnostic;
	links_.reset(*link, driver);
	process(*link, {});
	updateTimers();
	refreshDock();
	return {};
}

QString FrontendController::placeLink(const std::string &id, Vec2 normalizedAnchor, double margin)
{
	auto *link = links_.find(id);
	if (!editable() || !link)
		return label("Error.ReadOnly");
	const auto canvas = canvasSize();
	if (!canvas)
		return label("Error.Geometry");
	const auto *entry = scene(link->config.items[0].placement.sceneUuid);
	const auto current = inspect(entry, link->config);
	if (current[0].status != Status::Active || current[1].status != Status::Active)
		return statusDetail(usable(link->config, current));

	const bool active = !paused_ && link->config.enabled;
	const Vec2 frameSrc{static_cast<double>(current[1].width), static_cast<double>(current[1].height)};
	std::array<Pose, 2> basePoses{current[0].pose, current[1].pose};
	if (active) {
		const auto driver = link->config.direction == Direction::Bidirectional
					    ? link->runtime.authority.value_or(initialAuthority(link->config))
					    : initialAuthority(link->config);
		const auto solved = solve(link->config, driver, current[index(driver)].pose, frameSrc);
		if (!solved)
			return label("Error.Geometry");
		basePoses[index(driver)] = current[index(driver)].pose;
		basePoses[index(other(driver))] = *solved;
	}
	const auto bounds = pairVisualBounds(link->config, basePoses[0], basePoses[1], frameSrc);
	const auto delta = placementDelta(bounds, *canvas, normalizedAnchor, margin);
	if (!delta)
		return label("Error.Geometry");
	if (std::hypot(delta->x, delta->y) < 0.01)
		return {};

	std::array<Pose, 2> desired{translatePose(basePoses[0], *delta), translatePose(basePoses[1], *delta)};
	if (!validPose(desired[0]) || !validPose(desired[1]))
		return label("Error.Geometry");
	const auto result = observer_.writePair(entry, link->config, current, desired);
	if (result.result != ApplyResult::Applied || !result.observed)
		return label("Detail.Failed");

	link->runtime.last = *result.observed;
	link->runtime.pending.reset();
	link->runtime.reversals = 0;
	link->runtime.status = active ? Status::Active : Status::Paused;
	++writes_;
	return {};
}

QString FrontendController::resizeLink(const std::string &id, double widthPercent, Vec2 anchor, double margin)
{
	auto *link = links_.find(id);
	if (!editable() || !link)
		return label("Error.ReadOnly");
	const auto canvas = canvasSize();
	if (!canvas || !std::isfinite(widthPercent) || widthPercent < 1.0 || widthPercent > 200.0)
		return label("Error.Geometry");
	const auto *entry = scene(link->config.items[0].placement.sceneUuid);
	const auto current = inspect(entry, link->config);
	if (current[0].status != Status::Active || current[1].status != Status::Active)
		return statusDetail(usable(link->config, current));

	const bool active = !paused_ && link->config.enabled;
	const Vec2 frameSrc{static_cast<double>(current[1].width), static_cast<double>(current[1].height)};
	Endpoint driver = Endpoint::Content;
	std::array<Pose, 2> basePoses{current[0].pose, current[1].pose};
	if (active) {
		driver = link->config.direction == Direction::Bidirectional
				 ? link->runtime.authority.value_or(initialAuthority(link->config))
				 : initialAuthority(link->config);
		const auto solved = solve(link->config, driver, current[index(driver)].pose, frameSrc);
		if (!solved)
			return label("Error.Geometry");
		basePoses[index(driver)] = current[index(driver)].pose;
		basePoses[index(other(driver))] = *solved;
	}

	const auto currentBounds = pairVisualBounds(link->config, basePoses[0], basePoses[1], frameSrc);
	const auto factor = fitScaleFactor(currentBounds, *canvas, widthPercent, margin);
	if (!factor)
		return label("Error.Geometry");
	if (std::abs(*factor - 1.0) < 1e-4)
		return {};

	std::array<Pose, 2> scaled{};
	if (active) {
		scaled[index(driver)] = scalePose(basePoses[index(driver)], *factor);
		const auto solved = solve(link->config, driver, scaled[index(driver)], frameSrc);
		if (!solved)
			return label("Error.Geometry");
		scaled[index(other(driver))] = *solved;
	} else {
		scaled[0] = scalePose(basePoses[0], *factor);
		scaled[1] = scalePose(basePoses[1], *factor);
	}

	const auto scaledBounds = pairVisualBounds(link->config, scaled[0], scaled[1], frameSrc);
	const auto delta = placementDelta(scaledBounds, *canvas, anchor, margin);
	if (!delta)
		return label("Error.Geometry");

	std::array<Pose, 2> desired{translatePose(scaled[0], *delta), translatePose(scaled[1], *delta)};
	if (!validPose(desired[0]) || !validPose(desired[1]))
		return label("Error.Geometry");
	const auto result = observer_.writePair(entry, link->config, current, desired);
	if (result.result != ApplyResult::Applied || !result.observed)
		return label("Detail.Failed");

	link->runtime.last = *result.observed;
	link->runtime.pending.reset();
	link->runtime.reversals = 0;
	link->runtime.status = active ? Status::Active : Status::Paused;
	++writes_;
	syncBorderFilters();
	return {};
}

QString FrontendController::resizeLinkNonUniform(const std::string &id, double widthPercent, double heightPercent,
						 Vec2 anchor, double margin)
{
	auto *link = links_.find(id);
	if (!editable() || !link)
		return label("Error.ReadOnly");
	const auto canvas = canvasSize();
	if (!canvas || !std::isfinite(widthPercent) || !std::isfinite(heightPercent) || widthPercent < 1.0 ||
	    widthPercent > 200.0 || heightPercent < 1.0 || heightPercent > 200.0)
		return label("Error.Geometry");
	const double availW = canvas->x - 2.0 * margin;
	const double availH = canvas->y - 2.0 * margin;
	if (availW < minimumExtent || availH < minimumExtent)
		return label("Error.Geometry");

	const auto *entry = scene(link->config.items[0].placement.sceneUuid);
	const auto current = inspect(entry, link->config);
	if (current[0].status != Status::Active || current[1].status != Status::Active)
		return statusDetail(usable(link->config, current));

	const bool active = !paused_ && link->config.enabled;
	const Vec2 frameSrc{static_cast<double>(current[1].width), static_cast<double>(current[1].height)};
	LinkConfig effectiveConfig = link->config;
	const bool enablePreserve = active && effectiveConfig.mode == Mode::Aperture &&
				    !effectiveConfig.preserveCorners;
	if (enablePreserve)
		effectiveConfig.preserveCorners = true;

	std::array<Pose, 2> poses{current[0].pose, current[1].pose};
	if (active) {
		const auto solved = solve(effectiveConfig, Endpoint::Content, poses[0], frameSrc);
		if (!solved)
			return label("Error.Geometry");
		poses[1] = *solved;
	}

	const double targetW = (widthPercent / 100.0) * availW;
	const double targetH = (heightPercent / 100.0) * availH;
	for (int iter = 0; iter < 3; ++iter) {
		const auto bounds = pairVisualBounds(effectiveConfig, poses[0], poses[1], frameSrc);
		if (bounds.width() < minimumExtent || bounds.height() < minimumExtent)
			return label("Error.Geometry");
		const double fx = targetW / bounds.width();
		const double fy = targetH / bounds.height();
		if (std::abs(fx - 1.0) < 1e-4 && std::abs(fy - 1.0) < 1e-4)
			break;
		poses[0] = scalePoseXY(poses[0], fx, fy);
		if (active) {
			const auto solved = solve(effectiveConfig, Endpoint::Content, poses[0], frameSrc);
			if (!solved)
				return label("Error.Geometry");
			poses[1] = *solved;
		} else {
			poses[1] = scalePoseXY(poses[1], fx, fy);
		}
	}

	const auto finalBounds = pairVisualBounds(effectiveConfig, poses[0], poses[1], frameSrc);
	const auto delta = placementDelta(finalBounds, *canvas, anchor, margin);
	if (!delta)
		return label("Error.Geometry");
	std::array<Pose, 2> desired{translatePose(poses[0], *delta), translatePose(poses[1], *delta)};
	if (!validPose(desired[0]) || !validPose(desired[1]))
		return label("Error.Geometry");

	const auto crop = coverCrop(current[0].width, current[0].height, desired[0].width, desired[0].height);
	const auto result = observer_.writePair(entry, effectiveConfig, current, desired, crop);
	if (result.result != ApplyResult::Applied || !result.observed)
		return label("Detail.Failed");

	if (enablePreserve) {
		link->config.preserveCorners = true;
		obs_frontend_save();
	}
	link->runtime.last = *result.observed;
	link->runtime.pending.reset();
	link->runtime.reversals = 0;
	link->runtime.status = active ? Status::Active : Status::Paused;
	++writes_;
	syncBorderFilters();
	return {};
}

void FrontendController::removeLink(const std::string &id)
{
	if (!editable())
		return;
	if (const auto *existing = links_.find(id))
		syncBorderFilter(scene(existing->config.items[1].placement.sceneUuid), existing->config, false);
	links_.erase(id);
	syncBorderFilters();
	watch();
	obs_frontend_save();
	refreshDock();
}

void FrontendController::pauseAll()
{
	if (!editable())
		return;
	paused_ = !paused_;
	if (!paused_)
		for (const auto &entry : links_.links())
			links_.reset(*links_.find(entry.first), initialAuthority(entry.second.config));
	reconcileLinks({}, true);
	refreshDock();
}

void FrontendController::logStats()
{
	if (!diagnostics_)
		return;
	obs_log(LOG_INFO,
		"Collection stats: notifications=%llu coalesced=%llu writes=%llu echoes=%llu retries=%llu "
		"slowestBatchUs=%lld slowestSolveUs=%lld",
		static_cast<unsigned long long>(notifications_), static_cast<unsigned long long>(coalesced_),
		static_cast<unsigned long long>(writes_), static_cast<unsigned long long>(echoes_),
		static_cast<unsigned long long>(retries_), static_cast<long long>(slowestBatchUs_),
		static_cast<long long>(slowestSolveUs_));
	notifications_ = coalesced_ = writes_ = echoes_ = retries_ = 0;
	slowestBatchUs_ = slowestSolveUs_ = 0;
}

} // namespace sl
