// SPDX-License-Identifier: AGPL-3.0-or-later
#include "update-policy.hpp"
#include "geometry.hpp"

#include <algorithm>
#include <cmath>

namespace sl {
namespace {

constexpr int64_t verificationMs = 40;

bool nearScale(double a, double b)
{
	return std::abs(a - b) <= std::max(std::abs(a), std::abs(b)) * 1e-5;
}

bool sameDimensions(const Snapshot &a, const Snapshot &b)
{
	return a.width == b.width && a.height == b.height && a.crop == b.crop;
}

std::optional<Endpoint> externalDriver(const Snapshots &last, const Snapshots &current,
				       const std::array<Observation, 2> &events)
{
	const bool content = !sameRaw(last[0], current[0]);
	const bool frame = !sameRaw(last[1], current[1]);
	if (!content && !frame)
		return {};
	return frame && (!content || events[1].sequence > events[0].sequence) ? Endpoint::Frame : Endpoint::Content;
}

} // namespace

Endpoint initialAuthority(const LinkConfig &config)
{
	if (config.direction == Direction::Bidirectional)
		return config.initialDriver;
	return config.direction == Direction::ContentToFrame ? Endpoint::Content : Endpoint::Frame;
}

bool sameRaw(const Snapshot &a, const Snapshot &b)
{
	return std::hypot(a.position.x - b.position.x, a.position.y - b.position.y) <= 0.002 &&
	       nearScale(a.scale.x, b.scale.x) && nearScale(a.scale.y, b.scale.y) &&
	       std::abs(std::remainder(a.angle - b.angle, 360.0)) <= 0.0001 && a.alignment == b.alignment &&
	       a.crop == b.crop;
}

bool sameInput(const Snapshot &a, const Snapshot &b)
{
	return a.status == b.status && sameRaw(a, b) && sameDimensions(a, b);
}

Status usable(const LinkConfig &config, const Snapshots &current)
{
	for (const auto error : {Status::Missing, Status::Unsupported, Status::Waiting})
		if (current[0].status == error || current[1].status == error)
			return error;
	if (config.mode == Mode::Aperture &&
	    (!validBorderScale(config.borderScale) ||
	     !apertureFitsSource(effectiveAperture(config.aperture, config.borderScale), current[1].width,
				 current[1].height)))
		return Status::Unsupported;
	return Status::Active;
}

std::optional<Write> reconcile(const LinkConfig &config, Runtime &state, const Snapshots &current,
			       const std::array<Observation, 2> &events, int64_t now)
{
	const auto readiness = config.enabled ? usable(config, current) : Status::Paused;
	if (readiness != Status::Active) {
		state.status = readiness;
		state.pending.reset();
		return {};
	}

	auto prior = state.last;
	auto &pending = state.pending;
	state.last = current;
	if (pending) {
		const auto follower = index(pending->write.follower);
		const auto driver = index(other(pending->write.follower));
		const auto &actual = current[follower];
		const bool matches = sameDimensions(actual, pending->before[follower]) &&
				     actual.alignment == pending->before[follower].alignment &&
				     samePose(actual.pose, pending->write.desired);
		const bool fresh = !sameInput(current[driver], pending->before[driver]) ||
				   (!matches && !sameInput(actual, pending->before[follower]) &&
				    !(pending->applied && sameInput(actual, *pending->applied)) &&
				    !events[follower].synchronousWrite);
		if (matches && prior)
			(*prior)[follower] = actual;
		const bool confirmed = matches && actual.matrixCurrent;
		if (confirmed)
			++state.confirmedWrites;
		if (fresh || confirmed) {
			pending.reset();
			state.status = Status::Active;
		} else if (now < pending->deadline) {
			return {};
		} else if (pending->retried) {
			pending.reset();
			state.status = Status::Failed;
			return {};
		} else {
			pending->deadline = now + verificationMs;
			pending->retried = true;
			return pending->write;
		}
	}

	const auto external = prior ? externalDriver(*prior, current, events) : std::nullopt;
	const bool changed = !prior || !sameInput((*prior)[0], current[0]) || !sameInput((*prior)[1], current[1]);
	if (!state.forced && (state.status == Status::Conflict || (state.status == Status::Failed && !changed)))
		return {};

	const auto forced = state.forced;
	state.forced.reset();
	auto authority = initialAuthority(config);
	if (config.direction == Direction::Bidirectional)
		authority = forced.value_or(external.value_or(state.authority.value_or(authority)));

	const Vec2 frameSrc{static_cast<double>(current[1].width), static_cast<double>(current[1].height)};
	const auto aperture = solve(config, Endpoint::Frame, current[1].pose, frameSrc);
	if (aperture && samePose(*aperture, current[0].pose)) {
		state.authority = authority;
		state.status = Status::Active;
		return {};
	}

	const auto desired = solve(config, authority, current[index(authority)].pose, frameSrc);
	if (!desired) {
		state.status = Status::Unsupported;
		return {};
	}
	const auto follower = other(authority);
	if (samePose(*desired, current[index(follower)].pose)) {
		state.authority = authority;
		state.status = Status::Active;
		return {};
	}

	if (now - state.reversalStart >= 300) {
		state.reversalStart = now;
		state.reversals = 0;
	}
	if (external && !forced && state.authority && *state.authority != authority && ++state.reversals >= 12) {
		state.status = Status::Conflict;
		return {};
	}

	state.authority = authority;
	state.status = Status::Active;
	const Write write{follower, *desired};
	pending = PendingWrite{write, current, now + verificationMs, false, {}};
	return write;
}

std::optional<VisibilityWrite> reconcileVisibility(const LinkConfig &config, VisibilityRuntime &state,
						   const Snapshots &current, const std::array<Observation, 2> &events,
						   std::optional<Endpoint> forced)
{
	if (!config.enabled || !config.syncVisibility || current[0].status == Status::Missing ||
	    current[1].status == Status::Missing) {
		state.pending.reset();
		state.last.reset();
		return {};
	}

	const std::array<bool, 2> nowVis{current[0].visible, current[1].visible};
	auto prior = state.last;
	state.last = nowVis;
	if (state.pending) {
		const auto follower = index(state.pending->follower);
		if (nowVis[follower] == state.pending->visible) {
			if (prior)
				(*prior)[follower] = nowVis[follower];
			state.pending.reset();
		} else if (events[follower].synchronousWrite) {
			return {};
		} else {
			state.pending.reset();
		}
	}

	if (nowVis[0] == nowVis[1])
		return {};

	auto authority = initialAuthority(config);
	if (config.direction == Direction::Bidirectional) {
		if (forced) {
			authority = *forced;
		} else if (prior) {
			const bool contentChanged = (*prior)[0] != nowVis[0];
			const bool frameChanged = (*prior)[1] != nowVis[1];
			if (frameChanged && (!contentChanged || events[1].sequence > events[0].sequence))
				authority = Endpoint::Frame;
			else if (contentChanged)
				authority = Endpoint::Content;
			else if (events[1].sequence > events[0].sequence)
				authority = Endpoint::Frame;
			else if (events[0].sequence > events[1].sequence)
				authority = Endpoint::Content;
		}
	}

	const auto follower = other(authority);
	const VisibilityWrite write{follower, nowVis[index(authority)]};
	state.pending = write;
	return write;
}

} // namespace sl
