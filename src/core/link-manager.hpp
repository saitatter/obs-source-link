// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "update-policy.hpp"
#include <map>
#include <set>
#include <string_view>

namespace sl {

enum class ConfigError { None, Invalid, Duplicate, Occupied };

struct Link {
	LinkConfig config;
	Runtime runtime;
};

class LinkManager {
public:
	ConfigError validate(const LinkConfig &config) const;
	ConfigError put(LinkConfig config);
	void erase(const std::string &id);
	void clear();
	void markRemoved(const Placement &placement);
	void reset(Link &link, Endpoint driver);
	Link *find(const std::string &id);
	const std::map<std::string, Link> &links() const { return links_; }
	std::set<std::string> affected(const Placement &placement) const;

private:
	std::map<std::string, Link> links_;
	std::multimap<Placement, std::string> endpoints_;
};

} // namespace sl
