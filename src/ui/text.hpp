// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/types.hpp"
#include <obs-module.h>
#include <QString>

namespace sl {

inline QString label(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

inline QString statusText(Status status)
{
	switch (status) {
	case Status::Active:
		return label("Status.Active");
	case Status::Paused:
		return label("Status.Paused");
	case Status::Waiting:
		return label("Status.Waiting");
	case Status::Missing:
		return label("Status.Missing");
	case Status::Unsupported:
		return label("Status.Unsupported");
	case Status::Conflict:
		return label("Status.Conflict");
	case Status::Failed:
		return label("Status.Failed");
	case Status::Loading:
		return label("Status.Loading");
	}
	return {};
}

inline QString statusDetail(Status status)
{
	switch (status) {
	case Status::Waiting:
		return label("Detail.Waiting");
	case Status::Missing:
		return label("Detail.Missing");
	case Status::Unsupported:
		return label("Detail.Unsupported");
	case Status::Conflict:
		return label("Detail.Conflict");
	case Status::Failed:
		return label("Detail.Failed");
	default:
		return {};
	}
}

inline QString directionText(Direction direction)
{
	switch (direction) {
	case Direction::ContentToFrame:
		return label("Direction.Content");
	case Direction::FrameToContent:
		return label("Direction.Frame");
	case Direction::Bidirectional:
		return label("Direction.Both");
	}
	return {};
}

} // namespace sl
