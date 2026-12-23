// SPDX-License-Identifier: AGPL-3.0-or-later
#include "support.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

#include <algorithm>
#include <array>

using namespace sl;

QTextStream *results;

namespace {
constexpr std::array aperturePixels{100., 120., 50., 60.};
}

void require(bool value, const char *text)
{
	if (!value)
		throw std::runtime_error(text);
}

void report(const QString &message)
{
	*results << message << Qt::endl;
	blog(LOG_INFO, "[source-link-probe] %s", message.toUtf8().constData());
}

void settle(int milliseconds)
{
	QEventLoop loop;
	QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
	loop.exec();
}

bool wait(const std::function<bool()> &condition, int timeout)
{
	QElapsedTimer clock;
	clock.start();
	while (!condition() && clock.elapsed() < timeout)
		settle(5);
	return condition();
}

obs_sceneitem_t *image(obs_scene_t *scene, const QString &name, const QString &filename)
{
	DataRef settings{obs_data_create()};
	obs_data_set_string(settings.get(), "file",
			    (qEnvironmentVariable("OBS_SOURCE_LINK_FIXTURES") + "/" + filename).toUtf8().constData());
	SourceRef source{obs_source_create("image_source", name.toUtf8().constData(), settings.get(), nullptr)};
	require(source != nullptr, "image source created");
	auto *item = obs_scene_add(scene, source.get());
	require(item != nullptr, "image scene item created");
	require(wait([&] { return obs_source_get_width(source.get()) > 0; }), "fixture image decoded");
	return item;
}

void transform(obs_sceneitem_t *item, float x, float y, float sx, float sy, float angle, uint32_t align)
{
	obs_transform_info info{};
	obs_sceneitem_get_info2(item, &info);
	info.pos = {x, y};
	info.scale = {sx, sy};
	info.rot = angle;
	info.alignment = align;
	obs_sceneitem_set_info2(item, &info);
}

LinkConfig config(const SceneEntry &scene, obs_sceneitem_t *content, obs_sceneitem_t *frame)
{
	LinkConfig link;
	std::array items{content, frame};
	for (std::size_t i = 0; i < items.size(); ++i)
		link.items[i] = {{scene.uuid, obs_sceneitem_get_id(items[i])},
				 obs_source_get_uuid(obs_sceneitem_get_source(items[i]))};
	link.aperture = {.1, .2, .05, .1};
	return link;
}

void choose(QComboBox *combo, const QString &name)
{
	for (int i = 1; i < combo->count(); ++i)
		if (combo->itemText(i).startsWith(name + " (#")) {
			combo->setCurrentIndex(i);
			return;
		}
	throw std::runtime_error(("Missing selector item: " + name).toStdString());
}

QDialog *editor(QWidget *panel, const char *button)
{
	find<QPushButton>(panel, button)->click();
	auto dialogs = panel->findChildren<QDialog *>();
	for (auto *dialog : dialogs)
		if (dialog->isVisible() && dialog->findChild<QPushButton *>("applyLink"))
			return dialog;
	throw std::runtime_error("Link editor did not open");
}

void applyEditor(QDialog *dialog)
{
	auto *applyButton = find<QPushButton>(dialog, "applyLink");
	const auto preview = find<QLabel>(dialog, "geometryPreview")->text();
	if (!applyButton->isEnabled())
		throw std::runtime_error(("Editor blocked: " + preview).toStdString());
	applyButton->click();
	settle();
}

void addLink(QWidget *panel, const QString &content, const QString &frame, bool capture)
{
	auto *dialog = editor(panel, "addLink");
	choose(find<QComboBox>(dialog, "contentEndpoint"), content);
	choose(find<QComboBox>(dialog, "frameEndpoint"), frame);
	find<QComboBox>(dialog, "linkUnits")->setCurrentIndex(1);
	if (capture) {
		find<QPushButton>(dialog, "captureAperture")->click();
	} else {
		for (std::size_t i = 0; i < aperturePixels.size(); ++i) {
			const std::array names{"Editor.Left", "Editor.Top", "Editor.Right", "Editor.Bottom"};
			find<QDoubleSpinBox>(dialog, names[i])->setValue(aperturePixels[i]);
		}
	}
	applyEditor(dialog);
}

QString resultDirectory()
{
	return QFileInfo(qEnvironmentVariable("OBS_SOURCE_LINK_PROBE_RESULTS")).absolutePath();
}

QImage renderScene(obs_source_t *source)
{
	const auto latest = [] {
		auto *path = obs_frontend_get_last_screenshot();
		const auto result = QString::fromUtf8(path);
		bfree(path);
		return result;
	};
	const auto previous = latest();
	config_set_string(obs_frontend_get_profile_config(), "SimpleOutput", "FilePath",
			  resultDirectory().toUtf8().constData());
	obs_frontend_take_source_screenshot(source);
	QImage rendered;
	require(wait([&] { return latest() != previous && rendered.load(latest()); }, 2500),
		"OBS rendered screenshot received");
	return rendered;
}

TestScene::TestScene(const char *purpose)
{
	const auto name = QString("Source Link %1 %2").arg(purpose).arg(QDateTime::currentMSecsSinceEpoch()).toUtf8();
	require(obs_frontend_add_scene_collection(name.constData()), "fresh test collection created");
	settle();
	scenes = frontendScenes();
	const auto at = std::ranges::find(scenes, editedScene(), &SceneEntry::uuid);
	require(at != scenes.end(), "test scene resolves");
	entry = &*at;
	scene = obs_scene_from_source(entry->source.get());
}

obs_sceneitem_t *solid(obs_scene_t *scene, const char *name, uint32_t color, int width, int height)
{
	DataRef settings{obs_data_create()};
	obs_data_set_int(settings.get(), "color", color);
	obs_data_set_int(settings.get(), "width", width);
	obs_data_set_int(settings.get(), "height", height);
	SourceRef source{obs_source_create("color_source", name, settings.get(), nullptr)};
	auto *item = source ? obs_scene_add(scene, source.get()) : nullptr;
	require(item != nullptr, "color source item created");
	return item;
}

obs_sceneitem_t *image(obs_scene_t *scene, const char *name, const QImage &artwork)
{
	const auto path = resultDirectory() + "/" + QString(name).toLower().replace(' ', '-') + ".png";
	require(artwork.save(path), "generated artwork written");
	DataRef settings{obs_data_create()};
	obs_data_set_string(settings.get(), "file", path.toUtf8().constData());
	SourceRef source{obs_source_create("image_source", name, settings.get(), nullptr)};
	auto *item = source ? obs_scene_add(scene, source.get()) : nullptr;
	require(item != nullptr, "generated image item created");
	require(wait([&] { return obs_source_get_width(source.get()) > 0; }), "generated image decoded");
	return item;
}
