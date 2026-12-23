// SPDX-License-Identifier: AGPL-3.0-or-later
#include "link-manager.hpp"
#include "geometry.hpp"

#include <algorithm>

namespace sl {

ConfigError LinkManager::validate(const LinkConfig &config) const
{
	const auto &a = config.items[0].placement;
	const auto &b = config.items[1].placement;
	if (config.id.empty() || a.sceneUuid.empty() || a.sceneUuid != b.sceneUuid || a.itemId <= 0 || b.itemId <= 0 ||
	    a == b || config.items[0].sourceUuid.empty() || config.items[1].sourceUuid.empty() ||
	    !validInsets(config.aperture, Mode::Aperture) || !validInsets(config.margins, Mode::FixedMargins) ||
	    !validBorderScale(config.borderScale) || !validOverlap(config.overlap) ||
	    !validCornerRadius(config.cornerRadius) ||
	    (config.direction != Direction::Bidirectional && config.initialDriver != initialAuthority(config)))
		return ConfigError::Invalid;

	auto candidates = affected(a);
	const auto others = affected(b);
	candidates.insert(others.begin(), others.end());
	for (const auto &id : candidates) {
		if (id == config.id)
			continue;
		const auto &existing = links_.at(id).config;
		const auto &x = existing.items[0].placement;
		const auto &y = existing.items[1].placement;
		if ((a == x && b == y) || (a == y && b == x))
			return ConfigError::Duplicate;
		if (config.enabled && existing.enabled)
			return ConfigError::Occupied;
	}
	return ConfigError::None;
}

ConfigError LinkManager::put(LinkConfig config)
{
	const auto error = validate(config);
	if (error != ConfigError::None)
		return error;
	const auto id = config.id;
	erase(id);
	for (const auto &item : config.items)
		endpoints_.emplace(item.placement, id);
	links_.emplace(id, Link{std::move(config), {}});
	return ConfigError::None;
}

void LinkManager::erase(const std::string &id)
{
	const auto found = links_.find(id);
	if (found == links_.end())
		return;
	for (const auto &item : found->second.config.items) {
		const auto [first, last] = endpoints_.equal_range(item.placement);
		const auto at = std::find_if(first, last, [&id](const auto &entry) { return entry.second == id; });
		if (at != last)
			endpoints_.erase(at);
	}
	links_.erase(found);
}

void LinkManager::clear()
{
	endpoints_.clear();
	links_.clear();
}

std::set<std::string> LinkManager::affected(const Placement &placement) const
{
	const auto [first, last] = endpoints_.equal_range(placement);
	std::set<std::string> result;
	for (auto at = first; at != last; ++at)
		result.insert(at->second);
	return result;
}

void LinkManager::markRemoved(const Placement &placement)
{
	for (const auto &id : affected(placement)) {
		auto &link = links_.at(id);
		for (std::size_t i = 0; i < 2; ++i)
			if (link.config.items[i].placement == placement)
				link.config.removed[i] = true;
		link.runtime.pending.reset();
		link.runtime.status = link.config.enabled ? Status::Missing : Status::Paused;
	}
}

void LinkManager::reset(Link &link, Endpoint driver)
{
	link.runtime = {};
	link.runtime.forced = driver;
}

Link *LinkManager::find(const std::string &id)
{
	const auto found = links_.find(id);
	return found != links_.end() ? &found->second : nullptr;
}

} // namespace sl
