// SPDX-License-Identifier: AGPL-3.0-or-later

#include "obs/border-filter.hpp"
#include "obs/frontend-controller.hpp"

#include <obs-module.h>
#include <plugin-support.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {
std::unique_ptr<sl::FrontendController> controller;
}

bool obs_module_load()
{
	sl::registerBorderFilter();
	controller = std::make_unique<sl::FrontendController>();
	if (!controller->start()) {
		controller.reset();
		return false;
	}
	obs_log(LOG_INFO, "Loaded version %s", PLUGIN_VERSION);
	return true;
}

void obs_module_unload()
{
	controller.reset();
	obs_log(LOG_INFO, "Module unloaded");
}
