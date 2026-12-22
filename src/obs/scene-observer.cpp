// SPDX-License-Identifier: AGPL-3.0-or-later
#include "scene-observer.hpp"

#include <utility>

namespace sl {

struct SceneObserver::Watch {
	SceneObserver &owner;
	std::string scene;
	SourceRef source;
	signal_handler_t *notifications;

	Watch(SceneObserver &observer, const SceneEntry &entry)
		: owner(observer),
		  scene(entry.uuid),
		  source(obs_source_get_ref(entry.source.get())),
		  notifications(obs_source_get_signal_handler(source.get()))
	{
		signal_handler_connect(notifications, "item_transform", transformed, this);
		signal_handler_connect(notifications, "item_visible", visibilityChanged, this);
		signal_handler_connect(notifications, "item_remove", removed, this);
		signal_handler_connect(notifications, "item_add", added, this);
	}

	~Watch()
	{
		signal_handler_disconnect(notifications, "item_transform", transformed, this);
		signal_handler_disconnect(notifications, "item_visible", visibilityChanged, this);
		signal_handler_disconnect(notifications, "item_remove", removed, this);
		signal_handler_disconnect(notifications, "item_add", added, this);
	}
};

SceneObserver::SceneObserver(QObject &context, std::function<void()> dispatch)
	: context_(context),
	  dispatch_(std::move(dispatch)),
	  uiThread_(context.thread())
{
}

SceneObserver::~SceneObserver()
{
	stop();
}

void SceneObserver::start()
{
	if (accepting_)
		return;
	{
		std::lock_guard lock(mutex_);
		accepting_ = true;
	}
	signal_handler_connect(obs_get_signal_handler(), "source_rename", renamed, this);
}

void SceneObserver::stop()
{
	{
		std::lock_guard lock(mutex_);
		if (!accepting_)
			return;
		accepting_ = false;
		++generation_;
		batch_ = {};
		endpoints_.clear();
		scheduled_ = false;
	}
	watches_.clear();
	signal_handler_disconnect(obs_get_signal_handler(), "source_rename", renamed, this);
}

void SceneObserver::watch(const std::vector<SceneEntry> &scenes, const std::set<std::string> &sceneIds,
			  std::set<Placement> endpoints)
{
	{
		std::lock_guard lock(mutex_);
		endpoints_ = std::move(endpoints);
		std::erase_if(batch_.items, [this](const auto &event) { return !endpoints_.contains(event.first); });
	}
	std::erase_if(watches_, [&sceneIds](const auto &entry) {
		return !sceneIds.contains(entry.first) || obs_source_removed(entry.second->source.get());
	});
	for (const auto &scene : scenes)
		if (sceneIds.contains(scene.uuid) && !watches_.contains(scene.uuid))
			watches_.emplace(scene.uuid, std::make_unique<Watch>(*this, scene));
}

void SceneObserver::submit(const Watch *watch, obs_sceneitem_t *item, SignalKind kind, bool topology)
{
	std::lock_guard lock(mutex_);
	if (!accepting_)
		return;
	if (item) {
		const Placement key{watch->scene, obs_sceneitem_get_id(item)};
		if (endpoints_.contains(key)) {
			auto &event = batch_.items[key];
			if (kind == SignalKind::Removed)
				event.removed = true;
			else if (kind == SignalKind::Visibility)
				event.visibility = {++sequence_,
						    QThread::currentThread() == uiThread_ && writingVisibility_ == key};
			else if (kind == SignalKind::Transform)
				event.transform = {++sequence_, QThread::currentThread() == uiThread_ &&
									(writing_[0] == key || writing_[1] == key)};
			++batch_.notifications;
		}
	}
	batch_.topology |= topology;
	if (!scheduled_ && (batch_.topology || !batch_.items.empty())) {
		scheduled_ = true;
		const auto epoch = generation_;
		QMetaObject::invokeMethod(
			&context_,
			[this, epoch] {
				if (epoch == generation())
					dispatch_();
			},
			Qt::QueuedConnection);
	}
}

EventBatch SceneObserver::take()
{
	std::lock_guard lock(mutex_);
	scheduled_ = false;
	batch_.generation = generation_;
	return std::exchange(batch_, {});
}

WriteResult SceneObserver::write(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline,
				 const Write &write)
{
	// Only the UI thread reads writing_. A synchronous libobs callback can observe it
	// while render-thread callbacks only enqueue their immutable identities.
	writing_ = {config.items[index(write.follower)].placement, std::nullopt};
	const auto result = apply(entry, config, baseline, write);
	writing_ = {};
	return result;
}

PairWriteResult SceneObserver::writePair(const SceneEntry *entry, const LinkConfig &config, const Snapshots &baseline,
					 const std::array<Pose, 2> &desired,
					 std::optional<std::array<int, 4>> contentCrop)
{
	writing_ = {config.items[0].placement, config.items[1].placement};
	const auto result = applyPair(entry, config, baseline, desired, contentCrop);
	writing_ = {};
	return result;
}

bool SceneObserver::writeVisibility(const SceneEntry *entry, const LinkConfig &config, const VisibilityWrite &write)
{
	writingVisibility_ = config.items[index(write.follower)].placement;
	const auto result = applyVisibility(entry, config, write);
	writingVisibility_.reset();
	return result;
}

void SceneObserver::transformed(void *opaque, calldata_t *params)
{
	auto *watch = static_cast<Watch *>(opaque);
	watch->owner.submit(watch, static_cast<obs_sceneitem_t *>(calldata_ptr(params, "item")), SignalKind::Transform,
			    false);
}

void SceneObserver::visibilityChanged(void *opaque, calldata_t *params)
{
	auto *watch = static_cast<Watch *>(opaque);
	watch->owner.submit(watch, static_cast<obs_sceneitem_t *>(calldata_ptr(params, "item")), SignalKind::Visibility,
			    false);
}

void SceneObserver::removed(void *opaque, calldata_t *params)
{
	auto *watch = static_cast<Watch *>(opaque);
	watch->owner.submit(watch, static_cast<obs_sceneitem_t *>(calldata_ptr(params, "item")), SignalKind::Removed,
			    true);
}

void SceneObserver::added(void *opaque, calldata_t *)
{
	auto *watch = static_cast<Watch *>(opaque);
	watch->owner.submit(watch, nullptr, SignalKind::Topology, true);
}

void SceneObserver::renamed(void *opaque, calldata_t *)
{
	static_cast<SceneObserver *>(opaque)->submit(nullptr, nullptr, SignalKind::Topology, true);
}

} // namespace sl
