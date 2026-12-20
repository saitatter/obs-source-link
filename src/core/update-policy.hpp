// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "types.hpp"
#include <optional>

namespace sl {

struct Observation {
	uint64_t sequence{};
	bool synchronousWrite{};
};

struct Write {
	Endpoint follower;
	Pose desired;
};

struct PendingWrite {
	Write write;
	Snapshots before;
	int64_t deadline{};
	bool retried{};
	std::optional<Snapshot> applied;
};

struct Runtime {
	std::optional<Snapshots> last;
	std::optional<PendingWrite> pending;
	std::optional<Endpoint> forced;
	std::optional<Endpoint> authority;
	Status status{Status::Loading};
	int64_t reversalStart{};
	unsigned reversals{};
	uint64_t confirmedWrites{};
};

Endpoint initialAuthority(const LinkConfig &config);
bool sameRaw(const Snapshot &a, const Snapshot &b);
bool sameInput(const Snapshot &a, const Snapshot &b);
Status usable(const LinkConfig &config, const Snapshots &current);
std::optional<Write> reconcile(const LinkConfig &config, Runtime &state, const Snapshots &current,
			       const std::array<Observation, 2> &events, int64_t now);

} // namespace sl
