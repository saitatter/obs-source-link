// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/types.hpp"
#include "obs/frontend-controller.hpp"

#include <QWidget>

#include <functional>
#include <optional>

namespace sl {

class PlacementPad final : public QWidget {
public:
	explicit PlacementPad(std::function<void(Vec2)> onPlace, std::function<void(std::optional<Vec2>)> onHover = {},
			      std::function<void(int)> onWheelScale = {}, QWidget *parent = nullptr);

	void setPlacement(std::optional<PlacementInfo> info);
	void setMargin(double margin);
	std::optional<Vec2> currentAnchor() const;

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void resizeEvent(QResizeEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;

private:
	double canvasAspect() const;
	void limitHeight();
	QRectF canvasRect() const;
	QRectF safeRect(const QRectF &canvas) const;
	Vec2 anchorForPoint(const QPointF &point, bool disableSnap) const;
	void triggerAt(const QPointF &point, Qt::KeyboardModifiers modifiers);

	std::function<void(Vec2)> onPlace_;
	std::function<void(std::optional<Vec2>)> onHover_;
	std::function<void(int)> onWheelScale_;
	std::optional<PlacementInfo> info_;
	std::optional<Vec2> hovered_;
	double margin_{0.0};
	bool dragging_{false};
};

} // namespace sl
