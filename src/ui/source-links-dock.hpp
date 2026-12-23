// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/types.hpp"
#include <QWidget>
#include <array>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QGridLayout;
class QPushButton;
class QScrollArea;
class QSlider;
class QSpinBox;
class QToolButton;
class QTreeWidget;

namespace sl {

class FrontendController;
class PlacementPad;

class SourceLinksDock final : public QWidget {
public:
	explicit SourceLinksDock(FrontendController &controller);
	void refresh();
	void refreshPlacement();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void showEvent(QShowEvent *event) override;

private:
	void arrangeButtons();
	std::string selectedLink() const;
	void selectionChanged();
	void openEditor(bool add, bool duplicate = false);
	void openEditorFromSelection();
	void command(const std::string &id, bool enable, bool sync);
	void placeSelected(Vec2 anchor);
	void resizeSelectedFit(double fitPercent);
	void resizeSelectedAxis(bool widthAxis, int percent);
	void updatePlacementReadout(std::optional<Vec2> hovered);
	void feedback(const QString &message);

	FrontendController &controller_;
	QScrollArea *scroll_;
	QGridLayout *buttons_;
	int buttonColumns_{};
	QComboBox *scenes_;
	QTreeWidget *table_;
	QLabel *help_, *detail_, *feedback_, *placementPos_;
	QPushButton *add_, *addSelection_, *edit_, *duplicate_, *remove_, *pause_, *sync_;
	QToolButton *placementToggle_;
	QWidget *placementPanel_;
	PlacementPad *placementPad_;
	QSlider *widthSlider_, *heightSlider_;
	QSpinBox *widthSpin_, *heightSpin_;
	QCheckBox *lockRatio_;
	QSpinBox *margin_;
	std::optional<Vec2> resizeAnchor_;
};

} // namespace sl
