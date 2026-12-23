// SPDX-License-Identifier: AGPL-3.0-or-later
#include "placement-pad.hpp"
#include "core/geometry.hpp"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>

namespace sl {
namespace {

constexpr double snapThreshold = 0.07;
constexpr double padInset = 8.0;
constexpr std::array<double, 3> stops{0.0, 0.5, 1.0};

bool nearAnchor(Vec2 a, Vec2 b, double eps = 0.015)
{
	return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps;
}

} // namespace

PlacementPad::PlacementPad(std::function<void(Vec2)> onPlace, std::function<void(std::optional<Vec2>)> onHover,
			   std::function<void(int)> onWheelScale, QWidget *parent)
	: QWidget(parent),
	  onPlace_(std::move(onPlace)),
	  onHover_(std::move(onHover)),
	  onWheelScale_(std::move(onWheelScale))
{
	setMouseTracking(true);
	setEnabled(false);
	setFocusPolicy(Qt::StrongFocus);
	// Start at the minimum height and grow with the dock, up to the canvas aspect ratio.
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
	setMinimumHeight(minimumSizeHint().height());
}

void PlacementPad::setPlacement(std::optional<PlacementInfo> info)
{
	if (info_ == info)
		return;
	info_ = info;
	setEnabled(info_.has_value());
	setCursor(info_ ? Qt::PointingHandCursor : Qt::ArrowCursor);
	limitHeight();
	update();
}

void PlacementPad::setMargin(double margin)
{
	margin_ = std::max(0.0, margin);
	update();
}

std::optional<Vec2> PlacementPad::currentAnchor() const
{
	if (!info_)
		return {};
	return normalizedPlacement(info_->bounds, info_->canvas, margin_);
}

QSize PlacementPad::sizeHint() const
{
	return {192, 108};
}

QSize PlacementPad::minimumSizeHint() const
{
	return {96, 84};
}

double PlacementPad::canvasAspect() const
{
	return info_ && info_->canvas.y > 0.0 ? std::clamp(info_->canvas.x / info_->canvas.y, 0.5, 2.4) : 16.0 / 9.0;
}

void PlacementPad::limitHeight()
{
	const auto fitted = static_cast<int>(std::ceil((width() - 2.0 * padInset) / canvasAspect() + 2.0 * padInset));
	setMaximumHeight(std::max(minimumHeight(), fitted));
}

void PlacementPad::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	limitHeight();
}

QRectF PlacementPad::canvasRect() const
{
	const double aspect = canvasAspect();
	const double availW = std::max(16.0, width() - 2.0 * padInset);
	const double availH = std::max(16.0, height() - 2.0 * padInset);
	double w = availW;
	double h = w / aspect;
	if (h > availH) {
		h = availH;
		w = h * aspect;
	}
	return QRectF((width() - w) * 0.5, (height() - h) * 0.5, w, h);
}

QRectF PlacementPad::safeRect(const QRectF &canvas) const
{
	if (!info_ || margin_ <= 0.0 || info_->canvas.x <= 0.0 || info_->canvas.y <= 0.0)
		return canvas;
	const double dx = std::clamp((margin_ / info_->canvas.x) * canvas.width(), 0.0, canvas.width() * 0.45);
	const double dy = std::clamp((margin_ / info_->canvas.y) * canvas.height(), 0.0, canvas.height() * 0.45);
	return canvas.adjusted(dx, dy, -dx, -dy);
}

Vec2 PlacementPad::anchorForPoint(const QPointF &point, bool disableSnap) const
{
	const auto inner = safeRect(canvasRect());
	const double u = inner.width() > 0.0 ? (point.x() - inner.left()) / inner.width() : 0.5;
	const double v = inner.height() > 0.0 ? (point.y() - inner.top()) / inner.height() : 0.5;
	return snapNormalizedAnchor({u, v}, disableSnap ? 0.0 : snapThreshold);
}

void PlacementPad::triggerAt(const QPointF &point, Qt::KeyboardModifiers modifiers)
{
	if (!isEnabled() || !info_ || !onPlace_)
		return;
	const auto anchor = anchorForPoint(point, modifiers.testFlag(Qt::ShiftModifier));
	hovered_ = anchor;
	if (onHover_)
		onHover_(hovered_);
	onPlace_(anchor);
}

void PlacementPad::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const auto pal = palette();
	const auto group = isEnabled() ? QPalette::Active : QPalette::Disabled;
	const auto bg = pal.color(group, QPalette::Base);
	const auto mid = pal.color(group, QPalette::Mid);
	const auto text = pal.color(group, QPalette::Text);
	const auto accent = pal.color(group, QPalette::Highlight);
	const auto onAccent = pal.color(group, QPalette::HighlightedText);

	const auto canvas = canvasRect();
	const auto inner = safeRect(canvas);

	// Canvas frame.
	painter.setPen(QPen(mid, 1.2));
	painter.setBrush(bg);
	painter.drawRoundedRect(canvas, 3.0, 3.0);

	// Optional margin guide.
	if (inner != canvas) {
		QColor guide = mid;
		guide.setAlpha(130);
		painter.setPen(QPen(guide, 1.0, Qt::DashLine));
		painter.setBrush(Qt::NoBrush);
		painter.drawRect(inner);
	}

	// Subtle cardinal centerlines.
	QColor lines = mid;
	lines.setAlpha(95);
	painter.setPen(QPen(lines, 1.0));
	painter.drawLine(QPointF(inner.center().x(), inner.top()), QPointF(inner.center().x(), inner.bottom()));
	painter.drawLine(QPointF(inner.left(), inner.center().y()), QPointF(inner.right(), inner.center().y()));

	// Current pair rectangle preview.
	if (info_ && info_->canvas.x > 0.0 && info_->canvas.y > 0.0) {
		const double rx = canvas.left() + (info_->bounds.minX / info_->canvas.x) * canvas.width();
		const double ry = canvas.top() + (info_->bounds.minY / info_->canvas.y) * canvas.height();
		const double rw = std::max(4.0, (info_->bounds.width() / info_->canvas.x) * canvas.width());
		const double rh = std::max(4.0, (info_->bounds.height() / info_->canvas.y) * canvas.height());
		QRectF pairRect(rx, ry, rw, rh);
		painter.save();
		painter.setClipRect(canvas.adjusted(1.0, 1.0, -1.0, -1.0));
		QColor fill = accent;
		fill.setAlpha(isEnabled() ? 64 : 32);
		painter.setBrush(fill);
		painter.setPen(QPen(accent, 1.4));
		painter.drawRect(pairRect);
		painter.restore();
	}

	// 8 cardinal points + center.
	const auto current = currentAnchor();
	for (const double ay : stops) {
		for (const double ax : stops) {
			const QPointF pt(inner.left() + ax * inner.width(), inner.top() + ay * inner.height());
			const bool isHovered = hovered_ && nearAnchor(*hovered_, {ax, ay});
			const bool isCurrent = current && nearAnchor(*current, {ax, ay});
			const double radius = isHovered ? 5.0 : (isCurrent ? 4.2 : 3.2);
			if (isHovered || isCurrent) {
				painter.setBrush(accent);
				painter.setPen(QPen(onAccent, 1.2));
			} else {
				QColor dot = text;
				dot.setAlpha(isEnabled() ? 165 : 70);
				painter.setBrush(bg);
				painter.setPen(QPen(dot, 1.4));
			}
			painter.drawEllipse(pt, radius, radius);
		}
	}

	// Free-placement cursor indicator when hovering/dragging between the 9 snap points.
	if (hovered_ && isEnabled()) {
		bool onStop = false;
		for (const double ay : stops)
			for (const double ax : stops)
				onStop |= nearAnchor(*hovered_, {ax, ay});
		if (!onStop) {
			const QPointF pt(inner.left() + hovered_->x * inner.width(),
					 inner.top() + hovered_->y * inner.height());
			painter.setBrush(accent);
			painter.setPen(QPen(onAccent, 1.2));
			painter.drawEllipse(pt, 4.2, 4.2);
		}
	}

	if (hasFocus()) {
		QColor focusColor = accent;
		focusColor.setAlpha(180);
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(focusColor, 1.2, Qt::DotLine));
		painter.drawRoundedRect(rect().adjusted(1, 1, -2, -2), 4.0, 4.0);
	}
}

void PlacementPad::mousePressEvent(QMouseEvent *event)
{
	if (event->button() != Qt::LeftButton || !isEnabled() || !info_) {
		QWidget::mousePressEvent(event);
		return;
	}
	dragging_ = true;
	setFocus(Qt::MouseFocusReason);
	triggerAt(event->position(), event->modifiers());
}

void PlacementPad::mouseMoveEvent(QMouseEvent *event)
{
	if (!isEnabled() || !info_) {
		QWidget::mouseMoveEvent(event);
		return;
	}
	const bool noSnap = event->modifiers().testFlag(Qt::ShiftModifier);
	hovered_ = anchorForPoint(event->position(), noSnap);
	if (onHover_)
		onHover_(hovered_);
	if (dragging_ && event->buttons().testFlag(Qt::LeftButton) && onPlace_)
		onPlace_(*hovered_);
	update();
}

void PlacementPad::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton)
		dragging_ = false;
	QWidget::mouseReleaseEvent(event);
}

void PlacementPad::leaveEvent(QEvent *event)
{
	if (!dragging_) {
		hovered_.reset();
		if (onHover_)
			onHover_(std::nullopt);
		update();
	}
	QWidget::leaveEvent(event);
}

void PlacementPad::keyPressEvent(QKeyEvent *event)
{
	if (!isEnabled() || !info_ || !onPlace_) {
		QWidget::keyPressEvent(event);
		return;
	}
	const double step = event->modifiers().testFlag(Qt::ShiftModifier) ? 0.01 : 0.05;
	auto anchor = currentAnchor().value_or(Vec2{0.5, 0.5});
	switch (event->key()) {
	case Qt::Key_Left:
		anchor.x = std::clamp(anchor.x - step, 0.0, 1.0);
		break;
	case Qt::Key_Right:
		anchor.x = std::clamp(anchor.x + step, 0.0, 1.0);
		break;
	case Qt::Key_Up:
		anchor.y = std::clamp(anchor.y - step, 0.0, 1.0);
		break;
	case Qt::Key_Down:
		anchor.y = std::clamp(anchor.y + step, 0.0, 1.0);
		break;
	case Qt::Key_Home:
		anchor = {0.0, 0.0};
		break;
	case Qt::Key_End:
		anchor = {1.0, 1.0};
		break;
	default:
		QWidget::keyPressEvent(event);
		return;
	}
	onPlace_(anchor);
	event->accept();
}

void PlacementPad::wheelEvent(QWheelEvent *event)
{
	if (!isEnabled() || !info_ || !onWheelScale_) {
		QWidget::wheelEvent(event);
		return;
	}
	const int deltaY = event->angleDelta().y();
	if (deltaY == 0) {
		QWidget::wheelEvent(event);
		return;
	}
	const int step = event->modifiers().testFlag(Qt::ShiftModifier) ? 1 : 2;
	onWheelScale_(deltaY > 0 ? step : -step);
	event->accept();
}

} // namespace sl
