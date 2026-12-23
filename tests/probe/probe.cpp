// SPDX-License-Identifier: AGPL-3.0-or-later
#include "core/geometry.hpp"
#include "obs/collection-storage.hpp"
#include "obs/scene-adapter.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <graphics/matrix4.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QDockWidget>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QImage>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <numbers>
#include <stdexcept>

OBS_DECLARE_MODULE()

using namespace sl;
void storageTests();

namespace {

constexpr auto dockName = "obs-source-link.dock";
constexpr std::array aperturePixels{100., 120., 50., 60.};
QTextStream *results;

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

template<typename T> T *find(QObject *object, const char *name)
{
	auto *child = object->findChild<T *>(QString::fromLatin1(name));
	require(child != nullptr, name);
	return child;
}

void settle(int milliseconds = 30)
{
	QEventLoop loop;
	QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
	loop.exec();
}

bool wait(const std::function<bool()> &condition, int timeout = 1000)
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

double cornerError(const Pose &a, const Pose &b)
{
	double largest = 0;
	const auto expected = corners(a);
	const auto actual = corners(b);
	for (std::size_t i = 0; i < expected.size(); ++i)
		largest = std::max(largest, std::hypot(expected[i].x - actual[i].x, expected[i].y - actual[i].y));
	return largest;
}

void nativeGeometry(const SceneEntry &scene, const LinkConfig &link, obs_sceneitem_t *content)
{
	obs_sceneitem_crop crop{160, 60, 160, 60};
	obs_sceneitem_set_crop(content, &crop);
	settle();
	double maxError = 0;
	double maxDrawError = 0;
	unsigned count = 0;
	for (auto h : {OBS_ALIGN_LEFT, 0, OBS_ALIGN_RIGHT})
		for (auto v : {OBS_ALIGN_TOP, 0, OBS_ALIGN_BOTTOM})
			for (float angle : {0, 30, 90, 180}) {
				transform(content, 441, 355, .45f, .29f, angle, h | v);
				const auto baseline = inspect(&scene, link);
				require(baseline[0].matrixCurrent, "current cropped box");
				const double r = angle * std::numbers::pi / 180;
				const Pose desired{{221.17, 199.19},
						   {std::cos(r), std::sin(r)},
						   {-std::sin(r), std::cos(r)},
						   503.35,
						   366.23};
				const auto result = apply(&scene, link, baseline, {Endpoint::Content, desired});
				require(result.result == ApplyResult::Applied && result.observed->matrixCurrent,
					"synchronous setter and current native matrix");
				const auto error = cornerError(desired, result.observed->pose);
				maxError = std::max(maxError, error);
				require(error <= 1, "all alignments stay within one canvas pixel");
				require(result.observed->alignment == (h | v) && result.observed->crop[0] == 160,
					"native crop and alignment preserved");
				matrix4 draw;
				obs_sceneitem_get_draw_transform(content, &draw);
				const auto box = corners(result.observed->pose);
				for (std::size_t i = 0; i < box.size(); ++i) {
					vec3 point;
					vec3_set(&point, (i % 2) ? 1600.f : 0.f, (i / 2) ? 960.f : 0.f, 0.f);
					vec3_transform(&point, &point, &draw);
					const auto errorDraw = std::hypot(point.x - box[i].x, point.y - box[i].y);
					maxDrawError = std::max(maxDrawError, errorDraw);
					require(errorDraw <= .01, "draw corners match editor box");
				}
				++count;
			}
	report(QString("Native alignment cases=%1 maxCornerError=%2 maxDrawBoxError=%3")
		       .arg(count)
		       .arg(maxError, 0, 'f', 5)
		       .arg(maxDrawError, 0, 'f', 5));
	const obs_sceneitem_crop noCrop{};
	obs_sceneitem_set_crop(content, &noCrop);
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

void addLink(QWidget *panel, const QString &content, const QString &frame, bool capture = false)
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

void drive(const SceneEntry &scene, const LinkConfig &link, Endpoint driver, obs_sceneitem_t *item, int step)
{
	const auto before = inspect(&scene, link);
	const auto i = index(driver);
	transform(item, 520.f + static_cast<float>(step) * 8, 400.f, .56f, .31f, 17.f + static_cast<float>(step),
		  OBS_ALIGN_RIGHT | OBS_ALIGN_BOTTOM);
	const auto intended = inspect(&scene, link)[i];
	require(!samePose(before[i].pose, intended.pose), "test fixture driver moved");
	require(wait([&] {
			const auto pair = inspect(&scene, link);
			const auto desired = solve(link, Endpoint::Frame, pair[1].pose);
			return desired && samePose(pair[0].pose, *desired, 1.0);
		}),
		"native edit settled within one canvas pixel");
	require(samePose(inspect(&scene, link)[i].pose, intended.pose, .05), "driver stayed where edited");
}

void previewGestures(QMainWindow *window, const SceneEntry &scene, const LinkConfig &link, obs_sceneitem_t *content,
		     obs_sceneitem_t *frame)
{
	window->resize(1200, 840);
	window->show();
	auto *preview = find<QWidget>(window, "preview");
	transform(content, 420, 285, .25f, .25f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_locked(frame, true);
	obs_sceneitem_select(frame, false);
	obs_sceneitem_select(content, true);
	settle(100);
	require(preview->isVisible(), "native preview visible");
	obs_video_info video{};
	require(obs_get_video_info(&video), "canvas video info");
	const auto scale =
		std::min((preview->width() - 20.) / video.base_width, (preview->height() - 20.) / video.base_height);
	const auto topLeft = QPointF((preview->width() - video.base_width * scale) / 2,
				     (preview->height() - video.base_height * scale) / 2);
	const auto send = [preview](QEvent::Type type, QPointF point, Qt::MouseButton button,
				    Qt::MouseButtons buttons) {
		QMouseEvent event(type, point, preview->mapToGlobal(point), button, buttons, Qt::NoModifier);
		QCoreApplication::sendEvent(preview, &event);
	};
	const auto aligned = [&] {
		const auto pair = inspect(&scene, link);
		const auto expected = solve(link, Endpoint::Frame, pair[1].pose);
		return expected && samePose(pair[0].pose, *expected, 1.0);
	};
	const auto drag = [&](Vec2 start, QPointF shift) {
		const auto point = topLeft + QPointF(start.x * scale, start.y * scale);
		send(QEvent::MouseButtonPress, point, Qt::LeftButton, Qt::LeftButton);
		send(QEvent::MouseMove, point + shift / 2, Qt::NoButton, Qt::LeftButton);
		settle();
		send(QEvent::MouseMove, point + shift, Qt::NoButton, Qt::LeftButton);
		send(QEvent::MouseButtonRelease, point + shift, Qt::LeftButton, Qt::NoButton);
		require(wait(aligned), "preview gesture aligned the rendered pair");
	};

	const auto before = inspect(&scene, link)[0].pose;
	drag(before.origin + Vec2{before.width / 2, before.height / 2}, {30, 17});
	const auto moved = inspect(&scene, link)[0].pose;
	require(!samePose(before, moved) && std::abs(before.width - moved.width) < .1,
		"native preview drag moved the original content");
	drag(corners(moved)[3], {26, 15});
	const auto resized = inspect(&scene, link)[0].pose;
	require(std::abs(moved.width - resized.width) > 3, "native preview resize handle resized content");
	obs_sceneitem_set_locked(frame, false);
	obs_sceneitem_select(frame, true);
	settle();
	const auto bothBefore = inspect(&scene, link);
	const auto &contentBox = bothBefore[0].pose;
	drag(contentBox.origin + Vec2{contentBox.width / 2, contentBox.height / 2}, {21, 19});
	const auto bothAfter = inspect(&scene, link);
	const auto deltaA = bothAfter[0].pose.origin - bothBefore[0].pose.origin;
	const auto deltaB = bothAfter[1].pose.origin - bothBefore[1].pose.origin;
	require(std::hypot(deltaA.x, deltaA.y) > 10 && std::hypot(deltaA.x - deltaB.x, deltaA.y - deltaB.y) < .5,
		"native multi-selection moved both endpoints together");
	auto *undo = find<QAction>(window, "actionMainUndo");
	auto *redo = find<QAction>(window, "actionMainRedo");
	require(undo->isEnabled(), "native drag created an undo action");
	undo->trigger();
	require(wait(aligned), "link converges after native undo");
	require(redo->isEnabled(), "native undo enabled redo");
	redo->trigger();
	require(wait(aligned), "link converges after native redo");
	obs_sceneitem_select(frame, false);
	obs_sceneitem_select(content, false);
	report("Native preview drag, resize, multi-selection and undo/redo convergence passed");
}

void recordFixture(const SceneEntry &scene, const LinkConfig &link, obs_sceneitem_t *content)
{
	const auto directory = qEnvironmentVariable("OBS_SOURCE_LINK_PROBE_RECORD");
	if (directory.isEmpty())
		return;
	auto *profile = obs_frontend_get_profile_config();
	config_set_string(profile, "Output", "Mode", "Simple");
	config_set_string(profile, "SimpleOutput", "FilePath", directory.toUtf8().constData());
	config_set_string(profile, "SimpleOutput", "RecQuality", "Small");
	config_set_string(profile, "SimpleOutput", "RecEncoder", "x264");
	config_set_string(profile, "SimpleOutput", "RecFormat2", "mkv");
	for (uint32_t channel = 1; channel <= 5; ++channel)
		obs_set_output_source(channel, nullptr);

	obs_frontend_recording_start();
	require(wait(obs_frontend_recording_active, 4000), "synthetic local recording started");
	for (int i = 0; i < 7; ++i) {
		transform(content, 430.f + i * 24.f, 350, .28f + i * .008f, .31f, -10.f + i * 3.f,
			  OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		require(wait([&] {
				const auto pair = inspect(&scene, link);
				const auto expected = solve(link, Endpoint::Frame, pair[1].pose);
				return expected && samePose(pair[0].pose, *expected, 1.0);
			}),
			"linked geometry stays aligned while recording");
		settle(180);
	}
	obs_frontend_recording_stop();
	require(wait([] { return !obs_frontend_recording_active(); }, 5000), "synthetic local recording stopped");
	const auto file = [] {
		auto *path = obs_frontend_get_last_recording();
		const auto saved = QString::fromUtf8(path);
		bfree(path);
		return saved;
	}();
	require(!file.isEmpty() && QFileInfo(file).size() > 20000, "synthetic local recording written");
	report("Local synthetic recording verified: " + file);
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

// Renders a dark frame with antialiased opening edges over white. Any bright pixel inside
// the frame is background showing between the content and the border.
void runSeam(QWidget *panel)
{
	const auto name = ("Source Link Seam " + QString::number(QDateTime::currentMSecsSinceEpoch())).toUtf8();
	require(obs_frontend_add_scene_collection(name.constData()), "fresh seam collection created");
	settle();
	auto scenes = frontendScenes();
	const auto at = std::ranges::find(scenes, editedScene(), &SceneEntry::uuid);
	require(at != scenes.end(), "seam scene resolves");
	auto *scene = obs_scene_from_source(at->source.get());

	DataRef white{obs_data_create()};
	obs_data_set_int(white.get(), "color", 0xFFFFFFFF);
	obs_data_set_int(white.get(), "width", 1920);
	obs_data_set_int(white.get(), "height", 1080);
	SourceRef background{obs_source_create("color_source", "Seam Background", white.get(), nullptr)};
	require(background && obs_scene_add(scene, background.get()), "white background added");

	QImage artwork(1000, 600, QImage::Format_ARGB32);
	for (int y = 0; y < artwork.height(); ++y)
		for (int x = 0; x < artwork.width(); ++x) {
			const int inside = std::min({x - 100, 949 - x, y - 120, 539 - y});
			artwork.setPixel(x, y, qRgba(20, 20, 20, inside > 0 ? 0 : inside == 0 ? 150 : 255));
		}
	const auto artworkPath = resultDirectory() + "/seam-frame.png";
	require(artwork.save(artworkPath), "antialiased frame written");
	auto *content = image(scene, "Seam Content", "solid-640x480.png");
	auto *frame = image(scene, "Seam Frame", "frame-1000x600.png");
	auto *frameSource = obs_sceneitem_get_source(frame);
	DataRef artworkSettings{obs_data_create()};
	obs_data_set_string(artworkSettings.get(), "file", artworkPath.toUtf8().constData());
	obs_source_update(frameSource, artworkSettings.get());
	settle(150);

	auto *dialog = editor(panel, "addLink");
	choose(find<QComboBox>(dialog, "contentEndpoint"), "Seam Content");
	choose(find<QComboBox>(dialog, "frameEndpoint"), "Seam Frame");
	find<QPushButton>(dialog, "detectAperture")->click();
	applyEditor(dialog);

	const auto link = config(*at, content, frame);
	const auto brightPixels = [&](double overlap, double thickness) {
		auto *edit = editor(panel, "editLink");
		find<QDoubleSpinBox>(edit, "contentOverlap")->setValue(overlap);
		find<QDoubleSpinBox>(edit, "borderScale")->setValue(thickness);
		applyEditor(edit);
		int bright = 0;
		int step = 0;
		for (const float scale : {.37f, .5284f, .79f}) {
			transform(content, 500.5f + static_cast<float>(step), 300.25f, scale, scale * 1.1f,
				  step == 2 ? 9.f : 0.f, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
			++step;
			settle(120);
			const auto rendered = renderScene(at->source.get());
			const auto outer = inspect(&*at, link)[1].pose;
			for (int y = 0; y < rendered.height(); ++y)
				for (int x = 0; x < rendered.width(); ++x) {
					const Vec2 local = Vec2{x + .5, y + .5} - outer.origin;
					const double u = local.x * outer.xAxis.x + local.y * outer.xAxis.y;
					const double v = local.x * outer.yAxis.x + local.y * outer.yAxis.y;
					if (std::min({u, v, outer.width - u, outer.height - v}) < 3)
						continue;
					const auto pixel = rendered.pixel(x, y);
					bright += std::min({qRed(pixel), qGreen(pixel), qBlue(pixel)}) > 70;
				}
		}
		report(QString("Seam overlap=%1 thickness=%2% brightPixels=%3").arg(overlap).arg(thickness).arg(bright));
		return bright;
	};
	require(brightPixels(0, 100) > 0, "exact fit exposes the background, so the check can fail");
	require(brightPixels(defaultOverlap, 100) == 0, "default overlap hides the background");
	require(brightPixels(defaultOverlap, 60) == 0, "default overlap hides the background with a managed border");

	SourceRef filter{obs_source_get_filter_by_name(frameSource, "Source Link Border")};
	require(filter != nullptr, "managed border filter attached");
	std::atomic<int> updates{};
	const auto counted = [](void *opaque, calldata_t *) {
		++*static_cast<std::atomic<int> *>(opaque);
	};
	auto *signals_ = obs_source_get_signal_handler(filter.get());
	signal_handler_connect(signals_, "update", counted, &updates);
	settle(800);
	signal_handler_disconnect(signals_, "update", counted, &updates);
	report(QString("Idle border filter updates in 800 ms: %1").arg(updates.load()));
	require(updates == 0, "idle links leave the border filter alone");
}

// Drives the Quick placement controls. The fixture frame is opaque to its outer edge, so
// the visible pair bounds equal the frame box.
void runPlacement(QWidget *panel)
{
	const auto name = ("Source Link Placement " + QString::number(QDateTime::currentMSecsSinceEpoch())).toUtf8();
	require(obs_frontend_add_scene_collection(name.constData()), "fresh placement collection created");
	settle();
	auto scenes = frontendScenes();
	const auto at = std::ranges::find(scenes, editedScene(), &SceneEntry::uuid);
	require(at != scenes.end(), "placement scene resolves");
	auto *scene = obs_scene_from_source(at->source.get());
	auto *content = image(scene, "Placed Content", "content-1920x1080.png");
	auto *frame = image(scene, "Placed Frame", "frame-1000x600.png");
	transform(content, 700, 400, .25f, .25f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	settle();
	addLink(panel, "Placed Content", "Placed Frame");

	auto *pad = find<QWidget>(panel, "placementPad");
	auto *width = find<QSpinBox>(panel, "placementWidthSpin");
	auto *height = find<QSpinBox>(panel, "placementHeightSpin");
	auto *lock = find<QCheckBox>(panel, "placementLockRatio");
	auto *margin = find<QSpinBox>(panel, "placementMargin");
	auto link = config(*at, content, frame);
	const Vec2 frameSource{1000, 600};
	const auto press = [pad](Qt::Key key) {
		QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
		QCoreApplication::sendEvent(pad, &event);
	};
	const auto check = [&](Vec2 corner, bool farCorner, const char *text) {
		settle(320);
		const auto pair = inspect(&*at, link);
		const auto at3 = corners(pair[1].pose)[farCorner ? 3 : 0];
		require(std::hypot(at3.x - corner.x, at3.y - corner.y) < 1, text);
		const auto expected = solve(link, Endpoint::Frame, pair[1].pose, frameSource);
		require(expected && samePose(pair[0].pose, *expected, 1.0), "placed pair stays aligned");
		require(find<QTreeWidget>(panel, "sourceLinkTable")->topLevelItem(0)->text(4) == "Active",
			"placed link stays active");
		return pair[1].pose;
	};
	for (const int direction : {0, 1, 2}) {
		auto *dialog = editor(panel, "editLink");
		find<QComboBox>(dialog, "linkDirection")->setCurrentIndex(direction);
		applyEditor(dialog);
		margin->setValue(0);
		lock->setChecked(true);
		press(Qt::Key_Home);
		const auto before = check({0, 0}, false, "Home places the pair top-left");
		press(Qt::Key_End);
		check({1920, 1080}, true, "End places the pair bottom-right");
		width->setValue(50);
		const auto uniform = check({1920, 1080}, true, "uniform resize stays pinned");
		// Fit targets the limiting axis exactly. The constant overlap leaves the other axis
		// slightly off proportion, well below the control's 1% (19 px) step.
		require(std::abs(uniform.width - 960) < 5 && width->value() == 50,
			"uniform resize reaches the requested width");
		if (!link.preserveCorners)
			require(std::abs(uniform.width / uniform.height - before.width / before.height) < .05,
				"uniform resize keeps the ratio");
		lock->setChecked(false);
		link.preserveCorners = true;
		height->setValue(70);
		const auto free = check({1920, 1080}, true, "independent resize stays pinned");
		require(std::abs(free.height - 756) < 1.5 && std::abs(free.width - 960) < 10,
			"independent resize reaches the requested size");
		margin->setValue(40);
		press(Qt::Key_Home);
		check({40, 40}, false, "margin offsets the pair");
	}
	report("Quick placement, uniform and independent resize and margin passed in all directions");

	// A padded frame with a soft outer edge must still cover the canvas sides it is docked to.
	DataRef white{obs_data_create()};
	obs_data_set_int(white.get(), "color", 0xFFFFFFFF);
	obs_data_set_int(white.get(), "width", 1920);
	obs_data_set_int(white.get(), "height", 1080);
	SourceRef background{obs_source_create("color_source", "Edge Background", white.get(), nullptr)};
	auto *backgroundItem = background ? obs_scene_add(scene, background.get()) : nullptr;
	require(backgroundItem != nullptr, "white background added");
	obs_sceneitem_set_order(backgroundItem, OBS_ORDER_MOVE_BOTTOM);
	QImage artwork(1000, 600, QImage::Format_ARGB32);
	for (int y = 0; y < artwork.height(); ++y)
		for (int x = 0; x < artwork.width(); ++x) {
			const int dx = std::max({64 - x, x - 935, 0}), dy = std::max({64 - y, y - 535, 0});
			const int outer = std::min({x - 40, 959 - x, y - 40, 559 - y,
						    static_cast<int>(std::floor(24 - std::hypot(dx, dy)))});
			const int inside = std::min({x - 100, 899 - x, y - 100, 499 - y});
			artwork.setPixel(x, y, qRgba(20, 20, 20, outer < 0 || inside >= 0 ? 0 : outer == 0 ? 64 : 255));
		}
	const auto artworkPath = resultDirectory() + "/edge-frame.png";
	require(artwork.save(artworkPath), "padded frame written");
	DataRef artworkSettings{obs_data_create()};
	obs_data_set_string(artworkSettings.get(), "file", artworkPath.toUtf8().constData());
	obs_source_update(obs_sceneitem_get_source(frame), artworkSettings.get());
	settle(150);
	auto *dialog = editor(panel, "editLink");
	find<QComboBox>(dialog, "linkDirection")->setCurrentIndex(0);
	find<QPushButton>(dialog, "detectAperture")->click();
	applyEditor(dialog);
	margin->setValue(0);
	lock->setChecked(true);
	settle(2200); // The frame image is rechecked at most every two seconds.
	for (const int size : {23, 31, 42, 57}) {
		width->setValue(size);
		for (const bool end : {false, true}) {
			press(end ? Qt::Key_End : Qt::Key_Home);
			settle(320);
			const auto rendered = renderScene(at->source.get());
			const int x = end ? rendered.width() - 1 : 0;
			const int y = end ? rendered.height() - 1 : 0;
			int bright = 0;
			for (int i = 40; i < 200; ++i) { // Past the rounded corner.
				bright += qRed(rendered.pixel(x, end ? y - i : i)) > 70;
				bright += qRed(rendered.pixel(end ? x - i : i, y)) > 70;
			}
			report(QString("Edge size=%1% end=%2 brightPixels=%3").arg(size).arg(end).arg(bright));
			require(bright == 0, "docked frame covers the canvas sides it touches");
		}
	}

	// A second scene shows the same frame source in the opposite corner.
	const std::unique_ptr<obs_scene_t, decltype(&obs_scene_release)> other{
		obs_scene_create_private("Opposite Corner"), &obs_scene_release};
	require(other && obs_scene_add(other.get(), background.get()), "second scene created");
	auto *opposite = obs_scene_add(other.get(), obs_sceneitem_get_source(frame));
	require(opposite != nullptr, "shared frame added to the second scene");
	lock->setChecked(true);
	width->setValue(31);
	const auto style = [&](int radius, bool fill) {
		auto *edit = editor(panel, "editLink");
		find<QDoubleSpinBox>(edit, "cornerRadius")->setValue(radius);
		find<QCheckBox>(edit, "fillEdgeCorners")->setChecked(fill);
		applyEditor(edit);
		settle(320);
	};
	// Counts background pixels in a 12 pixel square inside each corner of the visible frame.
	const auto exposed = [&](obs_source_t *target) {
		const auto rendered = renderScene(target);
		int x0 = rendered.width(), x1 = -1, y0 = rendered.height(), y1 = -1;
		for (int y = 0; y < rendered.height(); ++y)
			for (int x = 0; x < rendered.width(); ++x)
				if (qRed(rendered.pixel(x, y)) < 40) {
					x0 = std::min(x0, x);
					x1 = std::max(x1, x);
					y0 = std::min(y0, y);
					y1 = std::max(y1, y);
				}
		require(x1 > x0 && y1 > y0, "rendered frame found");
		std::array<int, 4> counts{};
		for (int i = 0; i < 4; ++i)
			for (int v = 0; v < 12; ++v)
				for (int u = 0; u < 12; ++u) {
					const int x = i % 2 ? x1 - u : x0 + u;
					const int y = i / 2 ? y1 - v : y0 + v;
					counts[i] += qRed(rendered.pixel(x, y)) > 70;
				}
		report(QString("Corner background pixels: %1 %2 %3 %4")
			       .arg(counts[0])
			       .arg(counts[1])
			       .arg(counts[2])
			       .arg(counts[3]));
		return counts;
	};
	auto *mainScene = at->source.get();
	style(-1, false);
	press(Qt::Key_Home);
	settle(320);
	const auto original = exposed(mainScene);
	require(std::ranges::all_of(original, [](int count) { return count > 0; }),
		"rounded artwork exposes the background, so the check can fail");
	obs_transform_info placed{};
	obs_sceneitem_get_info2(frame, &placed);
	style(-1, true);
	const auto filled = exposed(mainScene);
	require(!filled[0] && !filled[1] && !filled[2] && filled[3] == original[3],
		"only corners at a canvas edge are filled");
	obs_transform_info after{};
	obs_sceneitem_get_info2(frame, &after);
	require(after.pos.x == placed.pos.x && after.pos.y == placed.pos.y && after.scale.x == placed.scale.x &&
			after.scale.y == placed.scale.y,
		"filling corners does not move or resize the frame");
	after.pos.x = 1920 - 959 * after.scale.x + .5f;
	after.pos.y = 1080 - 559 * after.scale.y + .5f;
	obs_sceneitem_set_info2(opposite, &after);
	settle();
	const auto mirrored = exposed(obs_scene_get_source(other.get()));
	require(mirrored[0] > 0 && !mirrored[1] && !mirrored[2] && !mirrored[3],
		"a shared frame gets its own corners in every scene");
	style(0, false);
	require(exposed(mainScene) == std::array<int, 4>{}, "radius 0 straightens every corner");
	style(20, false);
	const auto round = exposed(mainScene);
	require(std::ranges::all_of(round, [&](int count) { return count > original[0]; }),
		"a larger radius rounds every corner further");
	style(20, true);
	const auto mixed = exposed(mainScene);
	require(!mixed[0] && !mixed[1] && !mixed[2] && mixed[3] == round[3], "filling overrides the radius at edges");
	style(-1, false);
	require(exposed(mainScene) == original, "original corners return");
}

void dockSizes(QDockWidget *dock)
{
	const auto screenshot = qEnvironmentVariable("OBS_SOURCE_LINK_PROBE_SCREENSHOT");
	dock->setFloating(true);
	dock->show();
	for (const QSize size : {QSize(250, 260), QSize(330, 620), QSize(760, 900), QSize(474, 620)}) {
		dock->resize(size);
		settle(80);
		require(dock->size() == size, "dock accepts compact and large sizes");
		if (!screenshot.isEmpty())
			require(dock->grab().save(
					QString(screenshot)
						.replace(".png",
							 QString("-%1x%2.png").arg(size.width()).arg(size.height()))),
				"dock screenshot saved");
	}
	report("Dock resized between 250x260 and 760x900");
}

void runFull(QMainWindow *window, QDockWidget *dock, QWidget *panel)
{
	const auto runId = QString::number(QDateTime::currentMSecsSinceEpoch());
	const auto collectionName = ("Source Link QA " + runId).toUtf8();
	require(obs_frontend_add_scene_collection(collectionName.constData()), "fresh test collection created");
	settle();
	storageTests();
	report("Storage round-trip, malformed and opaque tests passed");
	auto scenes = frontendScenes();
	const auto selected = editedScene();
	const auto at = std::ranges::find(scenes, selected, &SceneEntry::uuid);
	require(at != scenes.end(), "current scene resolves");
	auto *scene = obs_scene_from_source(at->source.get());
	auto *content = image(scene, "Probe Content", "content-1920x1080.png");
	auto *frame = image(scene, "Probe Frame", "frame-1000x600.png");
	auto link = config(*at, content, frame);
	link.overlap = 0; // Capture keeps the placement exactly as it is.
	transform(frame, 370, 300, .6f, .65f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	nativeGeometry(*at, link, content);
	settle();

	const auto base = inspect(&*at, link);
	const auto desired = solve(link, Endpoint::Frame, base[1].pose).value();
	require(apply(&*at, link, base, {Endpoint::Content, desired}).result == ApplyResult::Applied,
		"prepare capture");
	settle();
	auto *table = find<QTreeWidget>(panel, "sourceLinkTable");
	addLink(panel, "Probe Content", "Probe Frame", true);
	require(table->topLevelItemCount() == 1, "capture link created in native dock");
	require(samePose(base[1].pose, inspect(&*at, link)[1].pose, .01), "capture does not disturb aligned frame");
	if (qEnvironmentVariableIntValue("OBS_SOURCE_LINK_PROBE_PREVIEW") == 1)
		previewGestures(window, *at, link, content, frame);
	drive(*at, link, Endpoint::Content, content, 0);
	obs_sceneitem_set_locked(frame, true);
	const auto driverBefore = inspect(&*at, link)[0].pose;
	drive(*at, link, Endpoint::Content, content, 1);
	require(obs_sceneitem_locked(frame), "native follower lock preserved");
	obs_sceneitem_set_locked(frame, false);
	require(!samePose(driverBefore, inspect(&*at, link)[0].pose), "locked follower case exercised");

	const auto recorded = qEnvironmentVariable("OBS_SOURCE_LINK_PROBE_RENDER");
	if (!recorded.isEmpty()) {
		transform(content, 600, 408, .33f, .35f, -12, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		require(wait([&] {
				const auto pair = inspect(&*at, link);
				const auto expected = solve(link, Endpoint::Frame, pair[1].pose);
				return expected && samePose(pair[0].pose, *expected, 1.0);
			}),
			"render fixture aligned");
		const auto rendered = renderScene(at->source.get());
		require(rendered.save(recorded), "rendered scene captured");
		report(QString("Rendered preview fixture %1 Ã— %2").arg(rendered.width()).arg(rendered.height()));
	}

	recordFixture(*at, link, content);
	auto *dialog = editor(panel, "editLink");
	find<QComboBox>(dialog, "linkDirection")->setCurrentIndex(1);
	applyEditor(dialog);
	drive(*at, link, Endpoint::Frame, frame, 2);

	auto *source = obs_sceneitem_get_source(content);
	const auto changeImage = [&](const auto *filename, uint32_t size) {
		DataRef settings{obs_source_get_settings(source)};
		const auto path = (qEnvironmentVariable("OBS_SOURCE_LINK_FIXTURES") + "/" + filename).toUtf8();
		obs_data_set_string(settings.get(), "file", path.constData());
		obs_source_update(source, settings.get());
		require(wait([&] {
				const auto pair = inspect(&*at, link);
				const auto expected = solve(link, Endpoint::Frame, pair[1].pose);
				return pair[0].width == size && expected && samePose(pair[0].pose, *expected, 1.0);
			}),
			"follower kept aligned during source resolution change");
	};
	changeImage("solid-640x480.png", 640);
	changeImage("content-1920x1080.png", 1920);

	table->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Paused"; }), "per-link pause");
	const auto paused = inspect(&*at, link);
	transform(frame, 280, 220, .45f, .42f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	settle(275);
	require(samePose(inspect(&*at, link)[0].pose, paused[0].pose, .01), "pause prevents writes");
	table->topLevelItem(0)->setCheckState(0, Qt::Checked);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Active"; }), "per-link resume");
	dialog = editor(panel, "editLink");
	find<QComboBox>(dialog, "linkDirection")->setCurrentIndex(2);
	applyEditor(dialog);
	for (int n = 0; n < 4; ++n)
		drive(*at, link, n % 2 ? Endpoint::Frame : Endpoint::Content, n % 2 ? frame : content, n + 3);

	obs_transform_info bounded{};
	obs_sceneitem_get_info2(frame, &bounded);
	const auto normal = bounded;
	bounded.bounds_type = OBS_BOUNDS_STRETCH;
	bounded.bounds = {460, 350};
	obs_sceneitem_set_info2(frame, &bounded);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Unsupported transform"; }), "bounds suspension");
	obs_sceneitem_set_info2(frame, &normal);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Active"; }), "bounds recovery");
	auto flipped = normal;
	flipped.scale.x = -normal.scale.x;
	obs_sceneitem_set_info2(frame, &flipped);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Unsupported transform"; }), "flip suspension");
	obs_sceneitem_set_info2(frame, &normal);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Active"; }), "flip recovery");
	const obs_sceneitem_crop frameCrop{10, 0, 0, 0};
	const obs_sceneitem_crop clearCrop{};
	obs_sceneitem_set_crop(frame, &frameCrop);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Unsupported transform"; }),
		"frame crop suspension");
	obs_sceneitem_set_crop(frame, &clearCrop);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Active"; }), "frame crop recovery");

	dialog = editor(panel, "editLink");
	find<QComboBox>(dialog, "linkGeometry")->setCurrentIndex(1);
	find<QDoubleSpinBox>(dialog, "Editor.Left")->setValue(10);
	find<QDoubleSpinBox>(dialog, "Editor.Top")->setValue(20);
	find<QDoubleSpinBox>(dialog, "Editor.Right")->setValue(30);
	find<QDoubleSpinBox>(dialog, "Editor.Bottom")->setValue(40);
	applyEditor(dialog);
	link.mode = Mode::FixedMargins;
	link.margins = {10, 20, 30, 40};
	drive(*at, link, Endpoint::Frame, frame, 9);

	obs_source_set_name(obs_sceneitem_get_source(content), "Probe Renamed Content");
	require(wait([&] { return table->topLevelItem(0)->text(1) == "Probe Renamed Content"; }),
		"rename refreshes UI");
	dockSizes(dock);
	report("Dock create/capture/edit, all directions, fixed margins, lock, bounds recovery and rename passed");

	std::unique_ptr<obs_scene_t, decltype(&obs_scene_release)> secondary{obs_scene_create("Probe Secondary Scene"),
									     obs_scene_release};
	require(secondary != nullptr, "second scene created");
	auto *program = obs_scene_get_source(secondary.get());
	auto *group = obs_scene_add_group(scene, "Probe Group");
	auto *nested = obs_scene_add(scene, program);
	require(group && nested, "group and nested scene fixture placed");
	settle();
	auto *selection = editor(panel, "editLink");
	auto *choices = find<QComboBox>(selection, "contentEndpoint");
	for (int i = 0; i < choices->count(); ++i)
		require(!choices->itemText(i).startsWith("Probe Group") &&
				!choices->itemText(i).startsWith("Probe Secondary Scene"),
			"group and nested items excluded");
	selection->reject();
	obs_sceneitem_remove(nested);
	obs_sceneitem_remove(group);

	obs_frontend_set_current_scene(program);
	require(wait([&] { return editedScene() == obs_source_get_uuid(program); }), "secondary scene displayed");
	require(table->topLevelItemCount() == 0, "dock filters links for edited scene");
	drive(*at, link, Endpoint::Frame, frame, 11);

	obs_frontend_set_preview_program_mode(true);
	require(wait([] { return obs_frontend_preview_program_mode_active(); }), "Studio Mode enabled");
	obs_frontend_set_current_preview_scene(at->source.get());
	require(wait([&] { return editedScene() == at->uuid && table->topLevelItemCount() == 1; }),
		"dock follows Studio Mode preview");
	SourceRef programCheck{obs_frontend_get_current_scene()};
	require(programCheck.get() == program, "program unaffected by preview selection");
	programCheck.reset();
	obs_frontend_set_preview_program_mode(false);
	settle();
	obs_frontend_set_current_scene(at->source.get());
	settle();
	secondary.reset();
	report("Inactive link, group and nested exclusions, and different preview/program scenes passed");

	auto *otherPlacement = obs_scene_add(scene, obs_sceneitem_get_source(content));
	require(otherPlacement != nullptr, "repeated-source placement added");
	const auto oldMove = inspect(&*at, config(*at, otherPlacement, frame))[0].pose;
	drive(*at, link, Endpoint::Frame, frame, 12);
	require(samePose(oldMove, inspect(&*at, config(*at, otherPlacement, frame))[0].pose, .01),
		"same-source placement left unchanged");

	obs_sceneitem_remove(content);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Missing endpoint"; }),
		"removal invalidates item");
	dialog = editor(panel, "editLink");
	choose(find<QComboBox>(dialog, "contentEndpoint"), "Probe Renamed Content");
	applyEditor(dialog);
	require(wait([&] { return table->topLevelItem(0)->text(4) == "Active"; }), "explicit rebind");

	obs_frontend_save();
	// Release the probe's references before OBS clears the old collection.
	scenes.clear();
	char *collection = obs_frontend_get_current_scene_collection();
	const std::string oldCollection(collection);
	bfree(collection);
	const auto emptyName = ("Source Link Empty " + runId).toUtf8();
	require(obs_frontend_add_scene_collection(emptyName.constData()), "second collection created");
	require(wait([&] { return table->topLevelItemCount() == 0; }), "second collection is isolated");
	obs_frontend_set_current_scene_collection(oldCollection.c_str());
	require(wait([&] { return table->topLevelItemCount() == 1; }), "old collection link restored");
	report("Studio Mode, placement identity, deletion/rebind and collection isolation passed");
}

struct TransformCounter {
	std::atomic<uint64_t> count{};
	signal_handler_t *handler;
	explicit TransformCounter(obs_source_t *scene) : handler(obs_source_get_signal_handler(scene))
	{
		signal_handler_connect(handler, "item_transform", received, this);
	}
	~TransformCounter() { signal_handler_disconnect(handler, "item_transform", received, this); }
	static void received(void *opaque, calldata_t *) { ++static_cast<TransformCounter *>(opaque)->count; }
};

void runStress(QWidget *panel)
{
	const auto name = ("Source Link Stress " + QString::number(QDateTime::currentMSecsSinceEpoch())).toUtf8();
	require(obs_frontend_add_scene_collection(name.constData()), "fresh stress collection created");
	settle();
	auto scenes = frontendScenes();
	const auto current = std::ranges::find(scenes, editedScene(), &SceneEntry::uuid);
	require(current != scenes.end(), "stress scene resolves");
	auto *scene = obs_scene_from_source(current->source.get());
	std::vector<std::pair<LinkConfig, obs_sceneitem_t *>> pairs;
	for (int i = 0; i < 20; ++i) {
		const auto n = QString::number(i);
		const auto a = "Content " + n;
		const auto b = "Frame " + n;
		auto *content = image(scene, a, "solid-640x480.png");
		auto *frame = image(scene, b, "frame-1000x600.png");
		const float x = static_cast<float>(i % 5) * 325 + 130;
		const float y = static_cast<float>(i / 5) * 230 + 105;
		transform(content, x, y, .35f, .30f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		transform(frame, x, y, .2f, .2f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		settle(5);
		addLink(panel, a, b);
		pairs.emplace_back(config(*current, content, frame), content);
	}
	require(find<QTreeWidget>(panel, "sourceLinkTable")->topLevelItemCount() == 20, "20 links installed");
	const auto aligned = [&] {
		return std::ranges::all_of(pairs, [&](const auto &entry) {
			const auto pose = inspect(&*current, entry.first);
			const auto expected = solve(entry.first, Endpoint::Frame, pose[1].pose);
			return expected && samePose(pose[0].pose, *expected, 1.0);
		});
	};
	require(wait(aligned), "initial stress alignment");
	settle(250);
	TransformCounter notifications(current->source.get());
	settle(500);
	require(notifications.count == 0, "no idle transform writes before stress");

	auto *first = pairs.front().second;
	vec2 burst{};
	for (int i = 0; i < 1000; ++i) {
		burst = {130.f + static_cast<float>(i % 20), 105.f};
		obs_sceneitem_set_pos(first, &burst);
	}
	require(wait(aligned), "1,000 notifications coalesced to latest pose");
	require(notifications.count == 1001, "burst generated exactly one follower write");

	std::vector<qint64> latencies;
	QElapsedTimer duration;
	duration.start();
	while (duration.elapsed() < 60'000) {
		QElapsedTimer sample;
		sample.start();
		for (std::size_t i = 0; i < pairs.size(); ++i) {
			const auto n = static_cast<float>(latencies.size() % 20);
			const auto x = static_cast<float>(i % 5) * 325 + 130 + n;
			const auto y = static_cast<float>(i / 5) * 230 + 105;
			transform(pairs[i].second, x, y, .30f + n * .005f, .29f, n, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		}
		require(wait(aligned, 250), "stress batch settles without feedback");
		latencies.push_back(sample.nsecsElapsed() / 1000);
		settle(12);
	}
	auto observed = notifications.count.load();
	settle(500);
	require(notifications.count == observed, "no idle transform writes after stress");
	std::ranges::sort(latencies);
	report(QString("20 links, 60 s, %1 batches. Settle p95=%2 us, max=%3 us. Transform events=%4. Idle writes=0.")
		       .arg(latencies.size())
		       .arg(latencies[latencies.size() * 95 / 100])
		       .arg(latencies.back())
		       .arg(observed));
}

void verifyUninstalled(QMainWindow *window)
{
	require(!window->findChild<QDockWidget *>(dockName), "dock absent after uninstall");
	auto scenes = frontendScenes();
	const auto scene = std::ranges::find(scenes, editedScene(), &SceneEntry::uuid);
	require(scene != scenes.end(), "saved scene still present");
	const auto items = sceneItems(*scene);
	const auto camera = std::ranges::find(items, "Probe Renamed Content", &ItemEntry::label);
	const auto frame = std::ranges::find(items, "Probe Frame", &ItemEntry::label);
	require(camera != items.end() && frame != items.end(), "stock linked items still loaded after uninstall");
	LinkConfig link;
	link.items = {camera->key, frame->key};
	link.mode = Mode::FixedMargins;
	link.margins = {10, 20, 30, 40};
	const auto pair = inspect(&*scene, link);
	const auto expected = solve(link, Endpoint::Frame, pair[1].pose);
	require(pair[0].status == Status::Active && pair[1].status == Status::Active && expected &&
			samePose(pair[0].pose, *expected, 1.0),
		"saved camera and frame retain their last transforms after uninstall");
	report("Saved ordinary sources resolve and remain aligned with application files removed");
}

void run()
{
	const auto output = qEnvironmentVariable("OBS_SOURCE_LINK_PROBE_RESULTS");
	QFile file(output);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
		return;
	QTextStream stream(&file);
	results = &stream;
	auto *window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	try {
		require(window != nullptr, "native OBS main window");
		const auto mode = qEnvironmentVariable("OBS_SOURCE_LINK_PROBE");
		if (mode == "uninstalled") {
			verifyUninstalled(window);
			report("PASS");
			window->close();
			return;
		}
		auto *dock = find<QDockWidget>(window, dockName);
		dock->show();
		settle();
		require(dock->isVisible(), "dock opened");
		config_set_bool(obs_frontend_get_user_config(), "General", "WarnedAboutClosingDocks", true);
		dock->close();
		require(!dock->isVisible(), "dock closed");
		dock->toggleViewAction()->trigger();
		require(dock->isVisible(), "dock reopened from OBS action");
		auto *panel = dock->widget();
		if (mode == "full")
			runFull(window, dock, panel);
		if (mode == "placement")
			runPlacement(panel);
		if (mode == "seam")
			runSeam(panel);
		if (mode == "stress")
			runStress(panel);
		if (mode == "restore") {
			auto *table = find<QTreeWidget>(panel, "sourceLinkTable");
			require(table->topLevelItemCount() == 1 && table->topLevelItem(0)->text(4) == "Active",
				"link resolves on native process restart");
			report("Restart persisted and activated the rebound link");
		}
		report("PASS");
	} catch (const std::exception &error) {
		report(QString("FAIL: %1").arg(error.what()));
	}
	window->close();
}

void onEvent(obs_frontend_event event, void *)
{
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
		QTimer::singleShot(250, run);
	if (event == OBS_FRONTEND_EVENT_EXIT)
		obs_frontend_remove_event_callback(onEvent, nullptr);
}

} // namespace

bool obs_module_load()
{
	if (!qEnvironmentVariableIsEmpty("OBS_SOURCE_LINK_PROBE") &&
	    !qEnvironmentVariableIsEmpty("OBS_SOURCE_LINK_PROBE_RESULTS"))
		obs_frontend_add_event_callback(onEvent, nullptr);
	return true;
}
