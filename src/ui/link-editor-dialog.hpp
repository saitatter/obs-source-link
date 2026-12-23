// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "obs/scene-adapter.hpp"
#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;

namespace sl {

class FrontendController;

class LinkEditorDialog final : public QDialog {
public:
	LinkEditorDialog(FrontendController &controller, std::optional<LinkConfig> existing, bool duplicate,
			 QWidget *parent);

private:
	void fillEndpoint(std::size_t endpoint);
	void refreshFields();
	void updatePreview();
	void capturePlacement();
	void detectOpening();
	void useAperture(Insets insets, double overlap);
	void submit();
	LinkConfig draft() const;
	Vec2 units() const;

	FrontendController &controller_;
	uint64_t generation_;
	LinkConfig config_;
	std::vector<ItemEntry> items_;
	std::array<std::vector<ItemKey>, 2> options_;
	std::array<QComboBox *, 2> endpoints_;
	QComboBox *direction_, *geometry_, *units_, *driver_;
	QCheckBox *syncVisibility_, *fillEdgeCorners_;
	std::array<QDoubleSpinBox *, 4> insets_;
	QDoubleSpinBox *borderScale_, *overlap_, *cornerRadius_;
	QWidget *unitRow_, *borderRow_;
	QLabel *computed_, *preview_;
	QPushButton *capture_, *detect_, *apply_;
};

} // namespace sl
