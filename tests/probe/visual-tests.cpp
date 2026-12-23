// SPDX-License-Identifier: AGPL-3.0-or-later
#include "support.hpp"

#include <obs-frontend-api.h>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>

using namespace sl;

// Renders a dark frame with antialiased opening edges over white. Any bright pixel inside
// the frame is background showing between the content and the border.
void runSeam(QWidget *panel)
{
	const TestScene test("Seam");
	auto *scene = test.scene;
	solid(scene, "Seam Background", 0xFFFFFFFF, 1920, 1080);

	QImage artwork(1000, 600, QImage::Format_ARGB32);
	for (int y = 0; y < artwork.height(); ++y)
		for (int x = 0; x < artwork.width(); ++x) {
			const int inside = std::min({x - 100, 949 - x, y - 120, 539 - y});
			artwork.setPixel(x, y, qRgba(20, 20, 20, inside > 0 ? 0 : inside == 0 ? 150 : 255));
		}
	auto *content = image(scene, "Seam Content", "solid-640x480.png");
	auto *frame = image(scene, "Seam Frame", artwork);
	auto *frameSource = obs_sceneitem_get_source(frame);
	settle(150);

	auto *dialog = editor(panel, "addLink");
	choose(find<QComboBox>(dialog, "contentEndpoint"), "Seam Content");
	choose(find<QComboBox>(dialog, "frameEndpoint"), "Seam Frame");
	find<QPushButton>(dialog, "detectAperture")->click();
	applyEditor(dialog);

	const auto link = config(*test.entry, content, frame);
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
			const auto rendered = renderScene(test.entry->source.get());
			const auto outer = inspect(test.entry, link)[1].pose;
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
	const TestScene test("Placement");
	auto *scene = test.scene;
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
	auto link = config(*test.entry, content, frame);
	const Vec2 frameSource{1000, 600};
	const auto press = [pad](Qt::Key key) {
		QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
		QCoreApplication::sendEvent(pad, &event);
	};
	const auto check = [&](Vec2 corner, bool farCorner, const char *text) {
		settle(320);
		const auto pair = inspect(test.entry, link);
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
}

namespace {

// A dark frame with transparent padding, a soft outer edge and corners rounded by 24 pixels.
QImage roundedFrame()
{
	QImage artwork(1000, 600, QImage::Format_ARGB32);
	for (int y = 0; y < artwork.height(); ++y)
		for (int x = 0; x < artwork.width(); ++x) {
			const int dx = std::max({64 - x, x - 935, 0}), dy = std::max({64 - y, y - 535, 0});
			const int outer = std::min({x - 40, 959 - x, y - 40, 559 - y,
						    static_cast<int>(std::floor(24 - std::hypot(dx, dy)))});
			const int inside = std::min({x - 100, 899 - x, y - 100, 499 - y});
			artwork.setPixel(x, y, qRgba(20, 20, 20, outer < 0 || inside >= 0 ? 0 : outer == 0 ? 64 : 255));
		}
	return artwork;
}

bool bright(QRgb pixel)
{
	return std::min({qRed(pixel), qGreen(pixel), qBlue(pixel)}) > 70;
}

// Counts background pixels in a 12 pixel square inside each corner of the visible frame.
std::array<int, 4> exposedCorners(const QImage &rendered)
{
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
			for (int u = 0; u < 12; ++u)
				counts[i] += bright(rendered.pixel(i % 2 ? x1 - u : x0 + u, i / 2 ? y1 - v : y0 + v));
	report(QString("Corner background pixels: %1 %2 %3 %4")
		       .arg(counts[0])
		       .arg(counts[1])
		       .arg(counts[2])
		       .arg(counts[3]));
	return counts;
}

} // namespace

// Renders a rounded frame over white, docked to canvas corners and restyled in the editor.
void runCorners(QWidget *panel)
{
	const TestScene test("Corners");
	auto *background = solid(test.scene, "Corner Background", 0xFFFFFFFF, 1920, 1080);
	auto *content = image(test.scene, "Corner Content", "solid-640x480.png");
	auto *frame = image(test.scene, "Corner Frame", roundedFrame());
	auto *frameSource = obs_sceneitem_get_source(frame);
	transform(content, 700, 400, .9f, .8f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	settle();
	auto *dialog = editor(panel, "addLink");
	choose(find<QComboBox>(dialog, "contentEndpoint"), "Corner Content");
	choose(find<QComboBox>(dialog, "frameEndpoint"), "Corner Frame");
	find<QPushButton>(dialog, "detectAperture")->click();
	applyEditor(dialog);

	auto *mainScene = test.entry->source.get();
	auto *width = find<QSpinBox>(panel, "placementWidthSpin");
	const auto dock = [&](Qt::Key key) {
		QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
		QCoreApplication::sendEvent(find<QWidget>(panel, "placementPad"), &event);
		settle(320);
	};
	const auto style = [&](int radius, bool fill, int thickness = 100) {
		auto *edit = editor(panel, "editLink");
		find<QDoubleSpinBox>(edit, "cornerRadius")->setValue(radius);
		find<QCheckBox>(edit, "fillEdgeCorners")->setChecked(fill);
		find<QDoubleSpinBox>(edit, "borderScale")->setValue(thickness);
		applyEditor(edit);
		settle(320);
	};
	const auto exposed = [&] {
		return exposedCorners(renderScene(mainScene));
	};

	for (const int size : {23, 31, 42, 57}) {
		width->setValue(size);
		for (const bool end : {false, true}) {
			dock(end ? Qt::Key_End : Qt::Key_Home);
			const auto rendered = renderScene(mainScene);
			const int x = end ? rendered.width() - 1 : 0;
			const int y = end ? rendered.height() - 1 : 0;
			int gaps = 0;
			for (int i = 40; i < 200; ++i) { // Past the rounded corner.
				gaps += bright(rendered.pixel(x, end ? y - i : i));
				gaps += bright(rendered.pixel(end ? x - i : i, y));
			}
			report(QString("Edge size=%1% end=%2 brightPixels=%3").arg(size).arg(end).arg(gaps));
			require(gaps == 0, "docked frame covers the canvas sides it touches");
		}
	}

	width->setValue(31);
	dock(Qt::Key_Home);
	const auto unfiltered = renderScene(mainScene);
	const auto original = exposedCorners(unfiltered);
	require(std::ranges::all_of(original, [](int count) { return count > 0; }),
		"rounded artwork exposes the background, so the check can fail");
	obs_transform_info placed{}, after{};
	obs_sceneitem_get_info2(frame, &placed);
	style(-1, true);
	const auto filtered = renderScene(mainScene);
	const auto filled = exposedCorners(filtered);
	require(!filled[0] && !filled[1] && !filled[2] && filled[3] == original[3],
		"only corners at a canvas edge are filled");
	// The soft edge around the untouched corner must not change its blending.
	const auto visible = inspect(test.entry, config(*test.entry, content, frame))[1].pose;
	int difference = 0;
	for (int y = static_cast<int>(visible.height * .7); y < visible.height; ++y)
		for (int x = static_cast<int>(visible.width * .7); x < visible.width; ++x)
			difference = std::max(difference,
					      std::abs(qRed(filtered.pixel(x, y)) - qRed(unfiltered.pixel(x, y))));
	report(QString("Largest color difference with the border filter: %1").arg(difference));
	require(difference <= 2, "the border filter keeps untouched pixels");
	obs_sceneitem_get_info2(frame, &after);
	require(after.pos.x == placed.pos.x && after.pos.y == placed.pos.y && after.scale.x == placed.scale.x &&
			after.scale.y == placed.scale.y,
		"filling corners does not move or resize the frame");

	// A second scene shows the same frame source in the opposite corner.
	{
		const std::unique_ptr<obs_scene_t, decltype(&obs_scene_release)> other{
			obs_scene_create_private("Opposite Corner"), &obs_scene_release};
		require(other && obs_scene_add(other.get(), obs_sceneitem_get_source(background)),
			"second scene created");
		auto *opposite = obs_scene_add(other.get(), frameSource);
		require(opposite != nullptr, "shared frame added to the second scene");
		after.pos.x = 1920 - 959 * after.scale.x + .5f;
		after.pos.y = 1080 - 559 * after.scale.y + .5f;
		obs_sceneitem_set_info2(opposite, &after);
		settle();
		const auto mirrored = exposedCorners(renderScene(obs_scene_get_source(other.get())));
		require(mirrored[0] > 0 && !mirrored[1] && !mirrored[2] && !mirrored[3],
			"a shared frame gets its own corners in every scene");
	}

	for (const int thickness : {60, 200}) {
		style(-1, true, thickness);
		dock(Qt::Key_End);
		const auto scaled = exposed();
		require(scaled[0] > 0 && !scaled[1] && !scaled[2] && !scaled[3],
			"filling follows the border thickness");
	}
	style(-1, false);
	dock(Qt::Key_Home);

	style(0, false);
	require(exposed() == std::array<int, 4>{}, "radius 0 straightens every corner");
	obs_sceneitem_set_scale_filter(frame, OBS_SCALE_BICUBIC);
	settle(120);
	require(exposed() == std::array<int, 4>{}, "straight corners work with an OBS scale filter");
	obs_sceneitem_set_scale_filter(frame, OBS_SCALE_DISABLE);
	style(20, false);
	const auto round = exposed();
	require(std::ranges::all_of(round, [&](int count) { return count > original[0]; }),
		"a larger radius rounds every corner further");
	style(20, true);
	const auto mixed = exposed();
	require(!mixed[0] && !mixed[1] && !mixed[2] && mixed[3] == round[3], "filling overrides the radius at edges");

	// Even the largest radius keeps the content inside the border.
	style(500, false);
	dock(Qt::Key_5);
	transform(content, 900, 500, .7f, .6f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	settle(320);
	const auto largest = renderScene(mainScene);
	const auto isContent = [](QRgb pixel) {
		return qRed(pixel) > 150 && qBlue(pixel) < 90;
	};
	int contentPixels = 0, leaks = 0;
	for (int y = 2; y < largest.height() - 2; ++y)
		for (int x = 2; x < largest.width() - 2; ++x) {
			if (!isContent(largest.pixel(x, y)))
				continue;
			++contentPixels;
			leaks += qBlue(largest.pixel(x - 2, y)) > 200 || qBlue(largest.pixel(x + 2, y)) > 200 ||
				 qBlue(largest.pixel(x, y - 2)) > 200 || qBlue(largest.pixel(x, y + 2)) > 200;
		}
	report(QString("Largest radius: contentPixels=%1 leaks=%2").arg(contentPixels).arg(leaks));
	require(contentPixels > 1000 && leaks == 0, "the largest radius keeps the content covered");

	// Corners are redrawn in the frame's own axes, so rotation keeps them straight.
	const auto link = config(*test.entry, content, frame);
	const auto rotatedCorners = [&](int radius) {
		style(radius, false);
		transform(content, 900, 400, .7f, .6f, 24, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		settle(320);
		const auto rendered = renderScene(mainScene);
		const auto pose = inspect(test.entry, link)[1].pose;
		int gaps = 0;
		for (int i = 0; i < 4; ++i) {
			const double x = (i % 2 ? .960 : .041) * pose.width + (i % 2 ? -2 : 2);
			const double y = (i / 2 ? 560. / 600 : 41. / 600) * pose.height + (i / 2 ? -2 : 2);
			const auto at = pose.origin + pose.xAxis * x + pose.yAxis * y;
			gaps += bright(rendered.pixel(static_cast<int>(at.x), static_cast<int>(at.y)));
		}
		return gaps;
	};
	require(rotatedCorners(-1) == 4 && rotatedCorners(0) == 0, "straight corners follow the rotation");

	transform(content, 900, 500, .7f, .6f, 0, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	settle(320);
	const auto hasFilter = [&] {
		const SourceRef filter{obs_source_get_filter_by_name(frameSource, "Source Link Border")};
		return filter != nullptr;
	};
	require(hasFilter(), "straight corners use the managed border filter");
	auto *row = find<QTreeWidget>(panel, "sourceLinkTable")->topLevelItem(0);
	row->setCheckState(0, Qt::Unchecked);
	settle(320);
	require(!hasFilter(), "pausing the link removes the border filter");
	find<QTreeWidget>(panel, "sourceLinkTable")->topLevelItem(0)->setCheckState(0, Qt::Checked);
	settle(320);
	require(hasFilter(), "resuming the link restores the border filter");
	style(-1, false);
	require(!hasFilter(), "original corners need no border filter");
	report("Corner radius, canvas edge filling, thickness, rotation, scale filter and pause passed");
}
