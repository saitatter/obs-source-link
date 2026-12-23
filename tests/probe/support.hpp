// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/geometry.hpp"
#include "obs/collection-storage.hpp"
#include "obs/scene-adapter.hpp"

#include <QImage>
#include <QObject>
#include <QTextStream>

#include <functional>
#include <stdexcept>
#include <vector>

class QComboBox;
class QDialog;
class QMainWindow;
class QWidget;

extern QTextStream *results;

void require(bool value, const char *text);
void report(const QString &message);
void settle(int milliseconds = 30);
bool wait(const std::function<bool()> &condition, int timeout = 1000);

template<typename T> T *find(QObject *object, const char *name)
{
	auto *child = object->template findChild<T *>(QString::fromLatin1(name));
	require(child != nullptr, name);
	return child;
}

// A new scene collection with its current scene.
struct TestScene {
	explicit TestScene(const char *purpose);
	std::vector<sl::SceneEntry> scenes;
	const sl::SceneEntry *entry{};
	obs_scene_t *scene{};
};

obs_sceneitem_t *image(obs_scene_t *scene, const QString &name, const QString &filename);
obs_sceneitem_t *image(obs_scene_t *scene, const char *name, const QImage &artwork);
obs_sceneitem_t *solid(obs_scene_t *scene, const char *name, uint32_t color, int width, int height);
void transform(obs_sceneitem_t *item, float x, float y, float sx, float sy, float angle, uint32_t align);
sl::LinkConfig config(const sl::SceneEntry &scene, obs_sceneitem_t *content, obs_sceneitem_t *frame);

void choose(QComboBox *combo, const QString &name);
QDialog *editor(QWidget *panel, const char *button);
void applyEditor(QDialog *dialog);
void addLink(QWidget *panel, const QString &content, const QString &frame, bool capture = false);

QString resultDirectory();
QImage renderScene(obs_source_t *source);

void storageTests();
void runSeam(QWidget *panel);
void runPlacement(QWidget *panel);
void runCorners(QWidget *panel);
void runGallery(QWidget *panel);
