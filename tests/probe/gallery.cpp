// SPDX-License-Identifier: AGPL-3.0-or-later
// Renders the README images from real OBS canvases and the native plugin UI.
#include "support.hpp"

#include <obs-frontend-api.h>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QSpinBox>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace sl;

namespace {

constexpr uint32_t topLeft = OBS_ALIGN_LEFT | OBS_ALIGN_TOP;
constexpr int sheetWidth = 1280;
constexpr int gap = 16;
constexpr int captionHeight = 52;

struct Painter : QPainter {
	explicit Painter(QImage &image) : QPainter(&image)
	{
		setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
		setPen(Qt::NoPen);
	}
};

// An illustrated person in a room, in place of a webcam.
QImage camera()
{
	QImage result(1920, 1080, QImage::Format_RGB32);
	Painter p(result);
	QLinearGradient wall(0, 0, 1920, 1080);
	wall.setColorAt(0, QColor("#3b3363"));
	wall.setColorAt(1, QColor("#8a4f7d"));
	p.fillRect(result.rect(), wall);
	QRadialGradient lamp(QPointF(1560, 260), 620);
	lamp.setColorAt(0, QColor(255, 205, 140, 230));
	lamp.setColorAt(1, QColor(255, 205, 140, 0));
	p.fillRect(result.rect(), lamp);
	p.setBrush(QColor("#ffe2b0"));
	p.drawEllipse(QPointF(1560, 260), 70, 70);
	p.setBrush(QColor("#2a2447"));
	p.drawRoundedRect(130, 300, 480, 26, 8, 8);
	p.drawRoundedRect(130, 600, 480, 26, 8, 8);
	const std::array books{"#f2a65a", "#58c4b6", "#e4572e", "#f4d35e", "#7d83ff", "#58c4b6", "#f2a65a"};
	for (std::size_t i = 0; i < books.size(); ++i) {
		const int x = 160 + static_cast<int>(i) * 58, height = 130 + static_cast<int>(i * 37 % 60);
		p.setBrush(QColor(books[i]));
		p.drawRoundedRect(x, 300 - height, 44, height, 6, 6);
		p.drawRoundedRect(x, 600 - (330 - height), 44, 330 - height, 6, 6);
	}
	p.setBrush(QColor("#1f6f78"));
	p.drawRoundedRect(QRectF(520, 800, 880, 520), 230, 230);
	p.setBrush(QColor("#d99a78"));
	p.drawRoundedRect(QRectF(870, 660, 180, 210), 80, 80);
	p.setBrush(QColor("#f0b792"));
	p.drawEllipse(QPointF(960, 500), 190, 235);
	p.setBrush(QColor("#2d1e2f"));
	QPainterPath hair;
	hair.moveTo(765, 520);
	hair.cubicTo(730, 180, 1190, 180, 1155, 520);
	hair.cubicTo(1130, 380, 1050, 350, 960, 360);
	hair.cubicTo(880, 350, 790, 390, 765, 520);
	p.drawPath(hair);
	p.drawEllipse(QPointF(885, 500), 17, 21);
	p.drawEllipse(QPointF(1035, 500), 17, 21);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor("#2d1e2f"), 11, Qt::SolidLine, Qt::RoundCap));
	p.drawArc(QRectF(890, 545, 140, 90), 200 * 16, 140 * 16);
	p.setPen(QPen(QColor("#11131f"), 34));
	p.drawArc(QRectF(740, 240, 440, 520), 12 * 16, 156 * 16);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor("#11131f"));
	p.drawRoundedRect(715, 440, 76, 150, 34, 34);
	p.drawRoundedRect(1129, 440, 76, 150, 34, 34);
	return result;
}

// A landscape in place of gameplay.
QImage gameplay()
{
	QImage result(1920, 1080, QImage::Format_RGB32);
	Painter p(result);
	QLinearGradient sky(0, 0, 0, 800);
	sky.setColorAt(0, QColor("#7cc6e8"));
	sky.setColorAt(1, QColor("#fbe7c6"));
	p.fillRect(result.rect(), sky);
	p.setBrush(QColor("#fff4d6"));
	p.drawEllipse(QPointF(1330, 300), 90, 90);
	const std::array colors{"#a3c4c9", "#6f9fa8", "#3f7a7c", "#24565a"};
	for (std::size_t layer = 0; layer < colors.size(); ++layer) {
		QPainterPath hills;
		hills.moveTo(0, 1080);
		const double depth = static_cast<double>(layer);
		for (int x = 0; x <= 1920; x += 12)
			hills.lineTo(x, 560 + depth * 120 - 90 * std::sin(x / (310. - depth * 45) + depth * 1.7) -
						34 * std::sin(x / (97. - depth * 9) + depth));
		hills.lineTo(1920, 1080);
		p.setBrush(QColor(colors[layer]));
		p.drawPath(hills);
	}
	return result;
}

// A rounded border with transparent padding and a 960 x 540 opening.
QImage overlay()
{
	QImage result(1140, 720, QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	Painter p(result);
	QLinearGradient body(0, 0, 1140, 720);
	body.setColorAt(0, QColor("#232a4d"));
	body.setColorAt(1, QColor("#3a2350"));
	p.setBrush(body);
	p.drawRoundedRect(QRectF(30, 30, 1080, 660), 52, 52);
	QLinearGradient accent(0, 0, 1140, 720);
	accent.setColorAt(0, QColor("#2de2c5"));
	accent.setColorAt(1, QColor("#ff5fa2"));
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(accent, 9));
	p.drawRoundedRect(QRectF(50, 50, 1040, 620), 34, 34);
	p.setPen(Qt::NoPen);
	p.setCompositionMode(QPainter::CompositionMode_Clear);
	p.setBrush(Qt::black);
	// A soft edge, as in most exported artwork.
	p.drawRect(QRectF(89.6, 89.6, 960.8, 540.8));
	return result;
}

struct Panel {
	QImage image;
	QString caption;
};

// Panels side by side with captions below. Every panel must have the same size.
void sheet(const QString &name, const std::vector<Panel> &panels, int columns)
{
	const int width = (sheetWidth - gap * (columns - 1)) / columns;
	const auto &first = panels.front().image;
	const int height = static_cast<int>(std::lround(static_cast<double>(width) * first.height() / first.width()));
	const int rows = (static_cast<int>(panels.size()) + columns - 1) / columns;
	QImage result(sheetWidth, rows * (height + captionHeight) + gap * (rows - 1),
		      QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	Painter p(result);
	auto font = p.font();
	font.setPixelSize(22);
	font.setWeight(QFont::DemiBold);
	p.setFont(font);
	for (std::size_t i = 0; i < panels.size(); ++i) {
		const int x = static_cast<int>(i) % columns * (width + gap);
		const int y = static_cast<int>(i) / columns * (height + captionHeight + gap);
		QPainterPath card;
		card.addRoundedRect(QRectF(x, y, width, height + captionHeight), 12, 12);
		p.setClipPath(card);
		p.fillRect(x, y, width, height + captionHeight, QColor("#1b1e2b"));
		// Enlarged details keep their pixels, reduced canvases are smoothed.
		const bool enlarged = panels[i].image.width() * 2 < width;
		p.drawImage(x, y,
			    panels[i].image.scaled(width, height, Qt::IgnoreAspectRatio,
						   enlarged ? Qt::FastTransformation : Qt::SmoothTransformation));
		p.setPen(QColor("#eef0f8"));
		p.drawText(QRect(x + 8, y + height, width - 16, captionHeight), Qt::AlignCenter, panels[i].caption);
		p.setPen(Qt::NoPen);
	}
	p.end();
	require(result.save(resultDirectory() + "/" + name + ".png"), "gallery image written");
	report("Wrote " + name);
}

void save(QWidget *widget, const QString &name)
{
	settle(200);
	require(widget->grab().save(resultDirectory() + "/" + name + ".png"), "interface image written");
	report("Wrote " + name);
}

class Gallery {
public:
	explicit Gallery(QWidget *panel) : panel_(panel)
	{
		background_ = image(test_.scene, "Gameplay", gameplay());
		solid_ = solid(test_.scene, "Plain Background", 0xFFFFFFFF, 1920, 1080);
		obs_sceneitem_set_visible(solid_, false);
		plate_ = solid(test_.scene, "Backplate", 0xFF7D3AF2, 640, 360);
		obs_sceneitem_set_visible(plate_, false);
		camera_ = image(test_.scene, "Camera", camera());
		overlay_ = image(test_.scene, "Overlay", overlay());
		transform(overlay_, 960, 130, .8f, .8f, 0, topLeft);
		transform(camera_, 150, 420, .3f, .3f, 0, topLeft);
		settle(200);
	}

	void run()
	{
		const auto separate = canvas();
		auto *dialog = editor(panel_, "addLink");
		choose(find<QComboBox>(dialog, "contentEndpoint"), "Camera");
		choose(find<QComboBox>(dialog, "frameEndpoint"), "Overlay");
		find<QPushButton>(dialog, "detectAperture")->click();
		dialog->adjustSize();
		save(dialog, "editor");
		applyEditor(dialog);
		settle(320);
		sheet("link",
		      {{separate, "Before: two separate sources"}, {canvas(), "After: Detect opening, then Apply"}}, 2);

		directions();
		borders();
		corners();
		placement();
		visibility();
		margins();
	}

private:
	QImage canvas(std::optional<QRect> area = {}) const
	{
		const auto rendered = renderScene(test_.entry->source.get());
		require(rendered.width() == 1920 && rendered.height() == 1080, "gallery uses a 1920 x 1080 canvas");
		return area ? rendered.copy(*area) : rendered;
	}

	void edit(const std::function<void(QDialog *)> &change)
	{
		auto *dialog = editor(panel_, "editLink");
		change(dialog);
		applyEditor(dialog);
		settle(320);
	}

	void number(const char *control, double value)
	{
		edit([&](QDialog *dialog) { find<QDoubleSpinBox>(dialog, control)->setValue(value); });
	}

	void place(obs_sceneitem_t *item, float x, float y, float scale, float angle = 0)
	{
		transform(item, x, y, scale, scale, angle, topLeft);
		settle(320);
	}

	void dock(Qt::Key key, int margin)
	{
		find<QSpinBox>(panel_, "placementMargin")->setValue(margin);
		QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
		QCoreApplication::sendEvent(find<QWidget>(panel_, "placementPad"), &event);
		settle(320);
	}

	void size(int width, std::optional<int> height = {})
	{
		find<QCheckBox>(panel_, "placementLockRatio")->setChecked(!height);
		find<QSpinBox>(panel_, "placementWidthSpin")->setValue(width);
		if (height)
			find<QSpinBox>(panel_, "placementHeightSpin")->setValue(*height);
		settle(320);
	}

	void directions()
	{
		const auto direction = [&](int index) {
			edit([&](QDialog *dialog) {
				find<QComboBox>(dialog, "linkDirection")->setCurrentIndex(index);
			});
		};
		std::vector<Panel> panels;
		place(camera_, 250, 260, .33f);
		panels.push_back({canvas(), "Start"});
		place(camera_, 980, 500, .42f);
		panels.push_back({canvas(), "Camera moved, overlay followed"});
		direction(1);
		place(overlay_, 120, 90, 1.15f);
		panels.push_back({canvas(), "Overlay moved, camera followed"});
		direction(0);
		place(camera_, 760, 220, .5f, 12);
		panels.push_back({canvas(), "Camera rotated, overlay followed"});
		sheet("follow", panels, 2);
		place(camera_, 624, 290, .35f);
	}

	void borders()
	{
		const QRect area(480, 160, 960, 600);
		std::vector<Panel> panels;
		for (const int thickness : {50, 100, 200}) {
			number("borderScale", thickness);
			panels.push_back({canvas(area), QString("Border thickness %1%").arg(thickness)});
		}
		sheet("border-thickness", panels, 3);
		number("borderScale", 100);

		// The soft opening edge lets the white background through when the camera ends exactly there.
		obs_sceneitem_set_visible(solid_, true);
		place(camera_, 624, 290, .3337f);
		panels.clear();
		for (const double overlap : {0., 1.5}) {
			number("contentOverlap", overlap);
			const auto opening = inspect(test_.entry, config(*test_.entry, camera_, overlay_))[0].pose;
			const QRect detail(static_cast<int>(opening.origin.x) - 14,
					   static_cast<int>(opening.origin.y) - 9, 48, 27);
			panels.push_back({canvas(detail),
					  overlap ? "Edge overlap 1.5 px (enlarged)" : "Edge overlap 0 px (enlarged)"});
		}
		sheet("edge-overlap", panels, 2);
		obs_sceneitem_set_visible(solid_, false);
		place(camera_, 624, 290, .35f);
	}

	void corners()
	{
		const QRect area(480, 160, 960, 600);
		std::vector<Panel> panels;
		for (const int radius : {-1, 0, 70}) {
			number("cornerRadius", radius);
			panels.push_back({canvas(area), radius < 0 ? QString("Corner radius Original")
								   : QString("Corner radius %1 px").arg(radius)});
		}
		sheet("corner-radius", panels, 3);
		number("cornerRadius", -1);

		size(24);
		dock(Qt::Key_Home, 0);
		panels.clear();
		std::vector<Panel> details;
		for (const bool fill : {false, true}) {
			edit([&](QDialog *dialog) { find<QCheckBox>(dialog, "fillEdgeCorners")->setChecked(fill); });
			const auto rendered = canvas();
			const auto state = QString(fill ? "on" : "off");
			panels.push_back({rendered.copy(0, 0, 560, 280), "Fill corners at canvas edges: " + state});
			details.push_back({rendered.copy(0, 0, 80, 40), "Canvas corner, enlarged: " + state});
		}
		panels.insert(panels.end(), details.begin(), details.end());
		sheet("fill-corners", panels, 2);
	}

	void placement()
	{
		std::vector<Panel> panels;
		size(28);
		dock(Qt::Key_Home, 0);
		panels.push_back({canvas(), "Top-left, margin 0"});
		dock(Qt::Key_End, 48);
		panels.push_back({canvas(), "Bottom-right, margin 48"});
		auto *dockWidget = panel_->window();
		for (QWidget *parent = panel_; parent; parent = parent->parentWidget())
			if (auto *candidate = qobject_cast<QDockWidget *>(parent)) {
				dockWidget = candidate;
				candidate->setFloating(true);
				candidate->resize(474, 640);
			}
		save(dockWidget, "dock");
		sheet("overview", {{canvas(), "Camera and overlay linked, docked with a 48 px margin"}}, 1);
		sheet("quick-placement", panels, 2);

		panels.clear();
		dock(Qt::Key_End, 0);
		find<QSpinBox>(panel_, "placementMargin")->setValue(0);
		size(45);
		panels.push_back({canvas(), "Lock ratio on"});
		size(28, 80);
		panels.push_back({canvas(), "Lock ratio off, tall"});
		size(70, 50);
		panels.push_back({canvas(), "Lock ratio off, wide"});
		sheet("resize", panels, 3);
	}

	void visibility()
	{
		edit([](QDialog *dialog) { find<QCheckBox>(dialog, "syncVisibility")->setChecked(true); });
		size(40, 45);
		std::vector<Panel> panels{{canvas(), "Both visible"}};
		obs_sceneitem_set_visible(camera_, false);
		settle(320);
		panels.push_back({canvas(), "Camera hidden, overlay hidden too"});
		sheet("sync-visibility", panels, 2);
		obs_sceneitem_set_visible(camera_, true);
		settle(320);
	}

	void margins()
	{
		const QRect area(160, 200, 1600, 680);
		std::vector<Panel> panels;
		find<QPushButton>(panel_, "removeLink")->click();
		const obs_sceneitem_crop whole{};
		obs_sceneitem_set_crop(camera_, &whole);
		// The same border around a small and a large camera.
		const auto compare = [&](const char *caption) {
			place(camera_, 300, 420, .16f);
			const auto small = canvas(area);
			place(camera_, 900, 300, .38f);
			auto both = canvas(area);
			Painter(both).drawImage(QRect(0, 0, 700, 680), small, QRect(0, 0, 700, 680));
			panels.push_back({both, caption});
		};
		auto *dialog = editor(panel_, "addLink");
		choose(find<QComboBox>(dialog, "contentEndpoint"), "Camera");
		choose(find<QComboBox>(dialog, "frameEndpoint"), "Overlay");
		find<QPushButton>(dialog, "detectAperture")->click();
		applyEditor(dialog);
		compare("Aperture: the border scales with the camera");
		find<QPushButton>(panel_, "removeLink")->click();

		obs_sceneitem_set_visible(overlay_, false);
		obs_sceneitem_set_visible(plate_, true);
		dialog = editor(panel_, "addLink");
		choose(find<QComboBox>(dialog, "contentEndpoint"), "Camera");
		choose(find<QComboBox>(dialog, "frameEndpoint"), "Backplate");
		find<QComboBox>(dialog, "linkGeometry")->setCurrentIndex(1);
		for (const auto *side : {"Editor.Left", "Editor.Top", "Editor.Right", "Editor.Bottom"})
			find<QDoubleSpinBox>(dialog, side)->setValue(16);
		applyEditor(dialog);
		compare("Fixed outer margins: always 16 px");
		sheet("geometry", panels, 2);
	}

	QWidget *panel_;
	TestScene test_{"Gallery"};
	obs_sceneitem_t *background_{}, *solid_{}, *plate_{}, *camera_{}, *overlay_{};
};

} // namespace

void runGallery(QWidget *panel)
{
	Gallery(panel).run();
}
