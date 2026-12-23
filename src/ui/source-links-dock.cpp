// SPDX-License-Identifier: AGPL-3.0-or-later
#include "source-links-dock.hpp"
#include "core/geometry.hpp"
#include "link-editor-dialog.hpp"
#include "obs/frontend-controller.hpp"
#include "placement-pad.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace sl {
namespace {

constexpr int idRole = Qt::UserRole;
constexpr int detailRole = Qt::UserRole + 1;

QString anchorText(Vec2 anchor)
{
	auto match = [](double value, double target) {
		return std::abs(value - target) <= 0.015;
	};
	if (match(anchor.x, 0.0) && match(anchor.y, 0.0))
		return label("Placement.TopLeft");
	if (match(anchor.x, 0.5) && match(anchor.y, 0.0))
		return label("Placement.TopCenter");
	if (match(anchor.x, 1.0) && match(anchor.y, 0.0))
		return label("Placement.TopRight");
	if (match(anchor.x, 0.0) && match(anchor.y, 0.5))
		return label("Placement.MiddleLeft");
	if (match(anchor.x, 0.5) && match(anchor.y, 0.5))
		return label("Placement.Center");
	if (match(anchor.x, 1.0) && match(anchor.y, 0.5))
		return label("Placement.MiddleRight");
	if (match(anchor.x, 0.0) && match(anchor.y, 1.0))
		return label("Placement.BottomLeft");
	if (match(anchor.x, 0.5) && match(anchor.y, 1.0))
		return label("Placement.BottomCenter");
	if (match(anchor.x, 1.0) && match(anchor.y, 1.0))
		return label("Placement.BottomRight");
	return label("Placement.Custom")
		.arg(static_cast<int>(std::round(anchor.x * 100.0)))
		.arg(static_cast<int>(std::round(anchor.y * 100.0)));
}

QString itemName(const LinkConfig &config, std::size_t index, const std::vector<ItemEntry> &items)
{
	const auto &key = config.items[index];
	const auto found = std::ranges::find(items, key, &ItemEntry::key);
	if (config.removed[index] || found == items.end())
		return label("Editor.Missing").arg(key.placement.itemId);
	return QString::fromStdString(found->label);
}

} // namespace

SourceLinksDock::SourceLinksDock(FrontendController &controller) : controller_(controller)
{
	setObjectName("sourceLinksPanel");
	// Scrolling lets the dock shrink below the height of its controls.
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	scroll_ = new QScrollArea;
	scroll_->setObjectName("sourceLinkScroll");
	scroll_->setFrameShape(QFrame::NoFrame);
	scroll_->setWidgetResizable(true);
	auto *contents = new QWidget;
	auto *layout = new QVBoxLayout(contents);
	auto *sceneRow = new QHBoxLayout;
	auto *sceneLabel = new QLabel(label("Dock.Scene"));
	scenes_ = new QComboBox;
	scenes_->setObjectName("sourceLinkScenes");
	scenes_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	scenes_->setMinimumContentsLength(6);
	sceneLabel->setBuddy(scenes_);
	sceneRow->addWidget(sceneLabel);
	sceneRow->addWidget(scenes_, 1);
	auto *helpButton = new QToolButton;
	helpButton->setText(label("Dock.HelpButton"));
	helpButton->setAccessibleName(label("Dock.HelpTitle"));
	helpButton->setCheckable(true);
	sceneRow->addWidget(helpButton);
	layout->addLayout(sceneRow);
	help_ = new QLabel(label("Dock.Help"));
	help_->setWordWrap(true);
	help_->hide();
	layout->addWidget(help_);
	connect(helpButton, &QToolButton::toggled, help_, &QWidget::setVisible);

	table_ = new QTreeWidget;
	table_->setObjectName("sourceLinkTable");
	table_->setAccessibleName(label("Dock.Title"));
	table_->setRootIsDecorated(false);
	table_->setUniformRowHeights(true);
	table_->setSelectionMode(QAbstractItemView::SingleSelection);
	table_->setHeaderLabels({label("Column.Enabled"), label("Column.Content"), label("Column.Frame"),
				 label("Column.Mode"), label("Column.Status")});
	auto *header = table_->header();
	header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	header->setStyleSheet("QHeaderView::section { padding: 4px 8px; }");
	header->setMinimumSectionSize(36);
	header->setSectionResizeMode(QHeaderView::Interactive);
	header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	header->setSectionResizeMode(1, QHeaderView::Stretch);
	header->setSectionResizeMode(2, QHeaderView::Stretch);
	header->setSectionResizeMode(3, QHeaderView::ResizeToContents);
	header->setStretchLastSection(false);
	header->resizeSection(4, 110);
	table_->headerItem()->setTextAlignment(0, Qt::AlignCenter);
	table_->headerItem()->setTextAlignment(3, Qt::AlignCenter);
	table_->setMinimumHeight(76);
	table_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
	layout->addWidget(table_, 1);
	detail_ = new QLabel;
	detail_->setWordWrap(true);
	detail_->setTextFormat(Qt::PlainText);
	layout->addWidget(detail_);
	feedback_ = new QLabel;
	feedback_->setWordWrap(true);
	feedback_->hide();
	layout->addWidget(feedback_);

	buttons_ = new QGridLayout;
	add_ = new QPushButton(label("Dock.Add"));
	add_->setObjectName("addLink");
	addSelection_ = new QPushButton(label("Dock.AddFromSelection"));
	addSelection_->setObjectName("addFromSelection");
	edit_ = new QPushButton(label("Dock.Edit"));
	edit_->setObjectName("editLink");
	duplicate_ = new QPushButton(label("Dock.Duplicate"));
	remove_ = new QPushButton(label("Dock.Remove"));
	remove_->setObjectName("removeLink");
	pause_ = new QPushButton(label("Dock.PauseAll"));
	pause_->setToolTip(label("Dock.PauseTooltip"));
	sync_ = new QPushButton(label("Dock.Sync"));
	layout->addLayout(buttons_);

	placementToggle_ = new QToolButton;
	placementToggle_->setObjectName("placementToggle");
	placementToggle_->setText(label("Placement.Title"));
	placementToggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	placementToggle_->setArrowType(Qt::DownArrow);
	placementToggle_->setCheckable(true);
	placementToggle_->setChecked(true);
	placementToggle_->setAutoRaise(true);
	lockRatio_ = new QCheckBox(label("Placement.LockRatio"));
	lockRatio_->setObjectName("placementLockRatio");
	lockRatio_->setChecked(true);
	lockRatio_->setToolTip(label("Placement.LockRatioTooltip"));
	auto *placementHeader = new QHBoxLayout;
	placementHeader->addWidget(placementToggle_);
	placementHeader->addStretch(1);
	placementHeader->addWidget(lockRatio_);
	layout->addLayout(placementHeader);

	placementPanel_ = new QWidget;
	auto *placementLayout = new QVBoxLayout(placementPanel_);
	placementLayout->setContentsMargins(0, 0, 0, 0);
	placementLayout->setSpacing(4);
	placementPad_ = new PlacementPad([this](Vec2 anchor) { placeSelected(anchor); },
					 [this](std::optional<Vec2> hovered) { updatePlacementReadout(hovered); },
					 [this](int deltaPercent) {
						 const auto info = controller_.placementInfo(selectedLink());
						 if (!info)
							 return;
						 const double cur =
							 fitPercent(info->bounds, info->canvas, margin_->value());
						 resizeSelectedFit(std::clamp(cur + deltaPercent, 5.0, 100.0));
					 });
	placementPad_->setObjectName("placementPad");
	placementPad_->setAccessibleName(label("Placement.Title"));
	placementPad_->setToolTip(label("Placement.Tooltip"));
	placementLayout->addWidget(placementPad_, 1);

	auto *sizeGrid = new QGridLayout;
	sizeGrid->setContentsMargins(0, 0, 0, 0);
	sizeGrid->setHorizontalSpacing(6);
	sizeGrid->setVerticalSpacing(2);
	auto *widthLabel = new QLabel(label("Placement.Width"));
	widthSlider_ = new QSlider(Qt::Horizontal);
	widthSlider_->setObjectName("placementWidthSlider");
	widthSlider_->setRange(5, 100);
	widthSlider_->setToolTip(label("Placement.SizeTooltip"));
	widthSpin_ = new QSpinBox;
	widthSpin_->setObjectName("placementWidthSpin");
	widthSpin_->setRange(5, 100);
	widthSpin_->setSingleStep(1);
	widthSpin_->setSuffix(label("Placement.PercentSuffix"));
	widthSpin_->setToolTip(label("Placement.SizeTooltip"));
	widthLabel->setBuddy(widthSpin_);

	auto *heightLabel = new QLabel(label("Placement.Height"));
	heightSlider_ = new QSlider(Qt::Horizontal);
	heightSlider_->setObjectName("placementHeightSlider");
	heightSlider_->setRange(5, 100);
	heightSlider_->setToolTip(label("Placement.SizeTooltip"));
	heightSpin_ = new QSpinBox;
	heightSpin_->setObjectName("placementHeightSpin");
	heightSpin_->setRange(5, 100);
	heightSpin_->setSingleStep(1);
	heightSpin_->setSuffix(label("Placement.PercentSuffix"));
	heightSpin_->setToolTip(label("Placement.SizeTooltip"));
	heightLabel->setBuddy(heightSpin_);

	sizeGrid->addWidget(widthLabel, 0, 0);
	sizeGrid->addWidget(widthSlider_, 0, 1);
	sizeGrid->addWidget(widthSpin_, 0, 2);
	sizeGrid->addWidget(heightLabel, 1, 0);
	sizeGrid->addWidget(heightSlider_, 1, 1);
	sizeGrid->addWidget(heightSpin_, 1, 2);
	sizeGrid->setColumnStretch(1, 1);
	placementLayout->addLayout(sizeGrid);

	auto *placementRow = new QHBoxLayout;
	auto *marginLabel = new QLabel(label("Placement.Margin"));
	margin_ = new QSpinBox;
	margin_->setObjectName("placementMargin");
	margin_->setRange(0, 500);
	margin_->setSingleStep(4);
	margin_->setSuffix(label("Placement.PxSuffix"));
	margin_->setToolTip(label("Placement.MarginTooltip"));
	marginLabel->setBuddy(margin_);
	placementPos_ = new QLabel;
	placementPos_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	placementPos_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	placementRow->addWidget(marginLabel);
	placementRow->addWidget(margin_);
	placementRow->addWidget(placementPos_, 1);
	placementLayout->addLayout(placementRow);
	layout->addWidget(placementPanel_, 1);
	scroll_->setWidget(contents);
	contents->setAutoFillBackground(false);
	scroll_->viewport()->setAutoFillBackground(false);
	outer->addWidget(scroll_);

	for (auto *control : std::initializer_list<QWidget *>{scenes_, placementPad_, widthSlider_, widthSpin_,
							      heightSlider_, heightSpin_, margin_}) {
		control->setFocusPolicy(Qt::StrongFocus);
		control->installEventFilter(this);
	}
	scroll_->viewport()->installEventFilter(this);
	arrangeButtons();

	connect(placementToggle_, &QToolButton::toggled, this, [this](bool expanded) {
		placementToggle_->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
		placementPanel_->setVisible(expanded);
		lockRatio_->setVisible(expanded);
		refreshPlacement();
	});
	auto beginDrag = [this] {
		resizeAnchor_ = placementPad_->currentAnchor().value_or(Vec2{0.5, 0.5});
	};
	auto endDrag = [this] {
		resizeAnchor_.reset();
	};
	connect(widthSlider_, &QSlider::sliderPressed, this, beginDrag);
	connect(widthSlider_, &QSlider::sliderReleased, this, endDrag);
	connect(heightSlider_, &QSlider::sliderPressed, this, beginDrag);
	connect(heightSlider_, &QSlider::sliderReleased, this, endDrag);
	connect(widthSlider_, &QSlider::valueChanged, this, [this](int value) { resizeSelectedAxis(true, value); });
	connect(widthSpin_, &QSpinBox::valueChanged, this, [this](int value) { resizeSelectedAxis(true, value); });
	connect(heightSlider_, &QSlider::valueChanged, this, [this](int value) { resizeSelectedAxis(false, value); });
	connect(heightSpin_, &QSpinBox::valueChanged, this, [this](int value) { resizeSelectedAxis(false, value); });
	connect(margin_, &QSpinBox::valueChanged, this, [this](int value) {
		placementPad_->setMargin(static_cast<double>(value));
		refreshPlacement();
	});

	connect(scenes_, &QComboBox::currentIndexChanged, this, [this] {
		feedback({});
		controller_.selectScene(scenes_->currentData().toString().toStdString());
	});
	connect(table_, &QTreeWidget::itemSelectionChanged, this, [this] { selectionChanged(); });
	connect(table_, &QTreeWidget::itemDoubleClicked, this, [this] { openEditor(false); });
	connect(table_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
		if (column != 0)
			return;
		const bool enabled = item->checkState(0) == Qt::Checked;
		const auto id = item->data(0, idRole).toString().toStdString();
		const auto generation = controller_.generation();
		QTimer::singleShot(0, this, [this, id, enabled, generation] {
			if (generation == controller_.generation())
				command(id, enabled, false);
		});
	});
	connect(add_, &QPushButton::clicked, this, [this] { openEditor(true); });
	connect(addSelection_, &QPushButton::clicked, this, [this] { openEditorFromSelection(); });
	connect(edit_, &QPushButton::clicked, this, [this] { openEditor(false); });
	connect(duplicate_, &QPushButton::clicked, this, [this] { openEditor(false, true); });
	connect(remove_, &QPushButton::clicked, this, [this] {
		controller_.removeLink(selectedLink());
		feedback({});
	});
	connect(pause_, &QPushButton::clicked, this, [this] {
		controller_.pauseAll();
		feedback({});
	});
	connect(sync_, &QPushButton::clicked, this, [this] { command(selectedLink(), true, true); });
}

bool SourceLinksDock::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == scroll_->viewport()) {
		if (event->type() == QEvent::Resize)
			arrangeButtons();
		return false;
	}
	// Scrolling the dock must not resize the pair or switch scenes under the cursor.
	if (event->type() == QEvent::Wheel && scroll_->verticalScrollBar()->maximum() > 0 &&
	    !static_cast<QWidget *>(watched)->hasFocus()) {
		event->ignore();
		return true;
	}
	return QWidget::eventFilter(watched, event);
}

void SourceLinksDock::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	refreshPlacement();
}

void SourceLinksDock::arrangeButtons()
{
	const std::array buttons{add_, addSelection_, edit_, duplicate_, remove_, sync_, pause_};
	int widest = 1;
	for (const auto *button : buttons)
		widest = std::max(widest, button->sizeHint().width());
	const int spacing = std::max(0, buttons_->horizontalSpacing());
	const auto margins = scroll_->widget()->layout()->contentsMargins();
	const int available = scroll_->viewport()->width() - margins.left() - margins.right();
	const int columns = std::clamp((available + spacing) / (widest + spacing), 1, 4);
	if (columns == buttonColumns_)
		return;
	buttonColumns_ = columns;
	const int count = static_cast<int>(buttons.size());
	for (int i = 0; i < count; ++i) {
		const int column = i % columns;
		buttons_->addWidget(buttons[i], i / columns, column, 1, i + 1 == count ? columns - column : 1);
	}
	for (int column = 0; column < 4; ++column)
		buttons_->setColumnStretch(column, column < columns ? 1 : 0);
}

std::string SourceLinksDock::selectedLink() const
{
	const auto *row = table_->currentItem();
	return row ? row->data(0, idRole).toString().toStdString() : "";
}

void SourceLinksDock::refresh()
{
	const auto selectedId = selectedLink();
	const QSignalBlocker scenesBlocked(scenes_);
	const QSignalBlocker tableBlocked(table_);
	scenes_->clear();
	QString edited = label("Dock.Edited");
	int manualIndex = 0;
	for (const auto &entry : controller_.scenes()) {
		if (entry.uuid == controller_.selected() && controller_.manualScene().empty())
			edited = label("Dock.Follow").arg(QString::fromStdString(entry.label));
	}
	scenes_->addItem(edited, QString{});
	for (const auto &entry : controller_.scenes()) {
		scenes_->addItem(QString::fromStdString(entry.label), QString::fromStdString(entry.uuid));
		if (entry.uuid == controller_.manualScene())
			manualIndex = scenes_->count() - 1;
	}
	scenes_->setCurrentIndex(manualIndex);
	scenes_->setEnabled(controller_.ready());
	table_->clear();

	const auto items = controller_.items();
	for (const auto &[id, link] : controller_.links().links()) {
		const auto &config = link.config;
		const auto &parent = config.items[0].placement.sceneUuid;
		const bool missingScene = std::ranges::find(controller_.scenes(), parent, &SceneEntry::uuid) ==
					  controller_.scenes().end();
		if (!controller_.ready() || (parent != controller_.selected() && !missingScene))
			continue;
		auto *row = new QTreeWidgetItem(table_);
		row->setData(0, idRole, QString::fromStdString(id));
		row->setCheckState(0, config.enabled ? Qt::Checked : Qt::Unchecked);
		row->setText(1, itemName(config, 0, items));
		row->setText(2, itemName(config, 1, items));
		row->setToolTip(1, row->text(1));
		row->setToolTip(2, row->text(2));
		row->setText(3, label(config.direction == Direction::Bidirectional    ? "Short.Both"
				      : config.direction == Direction::FrameToContent ? "Short.Frame"
										      : "Short.Content"));
		row->setTextAlignment(3, Qt::AlignCenter);
		row->setToolTip(3, directionText(config.direction));
		const auto status = link.runtime.status;
		row->setText(4, statusText(status));
		auto explanation = statusDetail(status);
		if (missingScene)
			explanation = label("Detail.SceneMissing");
		if (status == Status::Active && config.direction != Direction::Bidirectional)
			explanation = label(config.direction == Direction::ContentToFrame ? "Detail.FrameFollows"
											  : "Detail.ContentFollows");
		row->setToolTip(4, explanation);
		row->setData(0, detailRole, explanation);
		if (id == selectedId)
			table_->setCurrentItem(row);
	}
	if (!table_->currentItem() && table_->topLevelItemCount())
		table_->setCurrentItem(table_->topLevelItem(0));
	pause_->setText(label(controller_.paused() ? "Dock.ResumeAll" : "Dock.PauseAll"));
	pause_->setEnabled(controller_.editable());
	add_->setEnabled(controller_.editable() && items.size() >= 2);
	addSelection_->setEnabled(add_->isEnabled());
	selectionChanged();
}

void SourceLinksDock::selectionChanged()
{
	const bool selected = !selectedLink().empty();
	const bool usable = selected && controller_.editable();
	edit_->setEnabled(usable);
	duplicate_->setEnabled(usable);
	remove_->setEnabled(usable);
	sync_->setEnabled(usable && !controller_.paused() && table_->currentItem()->checkState(0) == Qt::Checked);
	detail_->setText(!controller_.ready()      ? label("Status.Loading")
			 : !controller_.editable() ? label("Error.ReadOnly")
			 : selected                ? table_->currentItem()->data(0, detailRole).toString()
			 : add_->isEnabled()       ? QString{}
						   : label("Dock.NeedItems"));
	detail_->setVisible(!detail_->text().isEmpty());
	refreshPlacement();
}

void SourceLinksDock::refreshPlacement()
{
	// The watchdog calls this several times per second. Skip the geometry work while unseen.
	if (!isVisible() || placementPanel_->isHidden())
		return;
	const auto id = selectedLink();
	const auto info = !id.empty() && controller_.editable() ? controller_.placementInfo(id) : std::nullopt;
	placementPad_->setPlacement(info);
	const bool usable = info.has_value();
	widthSlider_->setEnabled(usable);
	widthSpin_->setEnabled(usable);
	heightSlider_->setEnabled(usable);
	heightSpin_->setEnabled(usable);
	lockRatio_->setEnabled(usable);
	if (info && info->canvas.x > 0.0 && info->canvas.y > 0.0) {
		const double availW = std::max(1.0, info->canvas.x - 2.0 * margin_->value());
		const double availH = std::max(1.0, info->canvas.y - 2.0 * margin_->value());
		const int wPct = std::clamp(static_cast<int>(std::round((info->bounds.width() / availW) * 100.0)),
					    widthSpin_->minimum(), widthSpin_->maximum());
		const int hPct = std::clamp(static_cast<int>(std::round((info->bounds.height() / availH) * 100.0)),
					    heightSpin_->minimum(), heightSpin_->maximum());
		const QSignalBlocker b1(widthSlider_), b2(widthSpin_), b3(heightSlider_), b4(heightSpin_);
		widthSlider_->setValue(wPct);
		widthSpin_->setValue(wPct);
		heightSlider_->setValue(hPct);
		heightSpin_->setValue(hPct);
	}
	margin_->setEnabled(controller_.editable());
	updatePlacementReadout(std::nullopt);
}

void SourceLinksDock::placeSelected(Vec2 anchor)
{
	const auto id = selectedLink();
	if (id.empty())
		return;
	const auto error = controller_.placeLink(id, anchor, static_cast<double>(margin_->value()));
	feedback(error);
	refreshPlacement();
}

void SourceLinksDock::resizeSelectedFit(double fitPct)
{
	const auto id = selectedLink();
	if (id.empty())
		return;
	const auto anchor = resizeAnchor_.value_or(placementPad_->currentAnchor().value_or(Vec2{0.5, 0.5}));
	const auto error = controller_.resizeLink(id, fitPct, anchor, static_cast<double>(margin_->value()));
	feedback(error);
	refreshPlacement();
}

void SourceLinksDock::resizeSelectedAxis(bool widthAxis, int percent)
{
	const auto id = selectedLink();
	if (id.empty())
		return;
	const auto info = controller_.placementInfo(id);
	if (!info)
		return;
	const double margin = static_cast<double>(margin_->value());
	const auto anchor = resizeAnchor_.value_or(placementPad_->currentAnchor().value_or(Vec2{0.5, 0.5}));
	if (lockRatio_->isChecked()) {
		const double availW = std::max(1.0, info->canvas.x - 2.0 * margin);
		const double availH = std::max(1.0, info->canvas.y - 2.0 * margin);
		const double curAxisPct = widthAxis ? (info->bounds.width() / availW) * 100.0
						    : (info->bounds.height() / availH) * 100.0;
		const double curFit = fitPercent(info->bounds, info->canvas, margin);
		const double targetFit = curAxisPct > 1e-4 ? std::clamp(curFit * (percent / curAxisPct), 5.0, 100.0)
							   : static_cast<double>(percent);
		resizeSelectedFit(targetFit);
		return;
	}
	const double wPct = widthAxis ? static_cast<double>(percent) : static_cast<double>(widthSpin_->value());
	const double hPct = widthAxis ? static_cast<double>(heightSpin_->value()) : static_cast<double>(percent);
	const auto error = controller_.resizeLinkNonUniform(id, wPct, hPct, anchor, margin);
	feedback(error);
	refreshPlacement();
}

void SourceLinksDock::updatePlacementReadout(std::optional<Vec2> hovered)
{
	if (hovered) {
		placementPos_->setText(anchorText(*hovered));
		return;
	}
	if (const auto current = placementPad_->currentAnchor()) {
		placementPos_->setText(anchorText(*current));
		return;
	}
	placementPos_->setText({});
}

void SourceLinksDock::openEditor(bool add, bool duplicate)
{
	if (!controller_.editable())
		return;
	std::optional<LinkConfig> existing;
	if (!add) {
		const auto at = controller_.links().links().find(selectedLink());
		if (at == controller_.links().links().end())
			return;
		existing = at->second.config;
	}
	feedback({});
	(new LinkEditorDialog(controller_, std::move(existing), duplicate, this))->open();
}

void SourceLinksDock::openEditorFromSelection()
{
	if (!controller_.editable())
		return;
	auto draft = controller_.draftFromSelection();
	if (!draft) {
		feedback(label("Error.Selection"));
		return;
	}
	feedback({});
	(new LinkEditorDialog(controller_, std::move(draft), true, this))->open();
}

void SourceLinksDock::command(const std::string &id, bool enable, bool sync)
{
	const auto at = controller_.links().links().find(id);
	if (at == controller_.links().links().end() || !controller_.editable())
		return;
	const auto &config = at->second.config;
	const auto epoch = controller_.generation();
	auto run = [this, id, enable, sync, epoch](Endpoint endpoint) {
		if (epoch == controller_.generation())
			feedback(sync ? controller_.syncLink(id, endpoint)
				      : controller_.setEnabled(id, enable, endpoint));
		refresh();
	};
	if (config.direction != Direction::Bidirectional || (!enable && !sync)) {
		run(initialAuthority(config));
		return;
	}
	refresh();
	auto *dialog = new QDialog(this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(label(sync ? "Dock.Sync" : "Dock.ResumeLink"));
	auto *form = new QFormLayout(dialog);
	auto *driver = new QComboBox;
	driver->addItems({label("Editor.Content"), label("Editor.Frame")});
	driver->setCurrentIndex(static_cast<int>(config.initialDriver));
	form->addRow(label("Editor.Driver"), driver);
	auto *buttons = new QDialogButtonBox;
	auto *apply = buttons->addButton(label("Editor.Apply"), QDialogButtonBox::AcceptRole);
	auto *cancel = buttons->addButton(label("Editor.Cancel"), QDialogButtonBox::RejectRole);
	form->addRow(buttons);
	connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
	connect(apply, &QPushButton::clicked, dialog, [dialog, driver, run] {
		run(static_cast<Endpoint>(driver->currentIndex()));
		dialog->accept();
	});
	dialog->open();
}

void SourceLinksDock::feedback(const QString &message)
{
	feedback_->setText(message);
	feedback_->setVisible(!message.isEmpty());
}

} // namespace sl
