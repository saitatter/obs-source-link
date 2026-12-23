// SPDX-License-Identifier: AGPL-3.0-or-later
#include "link-editor-dialog.hpp"
#include "core/geometry.hpp"
#include "obs/frontend-controller.hpp"
#include "text.hpp"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUuid>
#include <QVBoxLayout>

namespace sl {
namespace {

constexpr auto sides = std::array{&Insets::left, &Insets::top, &Insets::right, &Insets::bottom};
constexpr auto sideKeys = std::array{"Editor.Left", "Editor.Top", "Editor.Right", "Editor.Bottom"};

} // namespace

LinkEditorDialog::LinkEditorDialog(FrontendController &controller, std::optional<LinkConfig> existing, bool duplicate,
				   QWidget *parent)
	: QDialog(parent),
	  controller_(controller),
	  generation_(controller.generation()),
	  config_(existing.value_or(LinkConfig{})),
	  items_(controller.items())
{
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowTitle(label(existing && !duplicate ? "Editor.Edit" : "Editor.Add"));
	setMinimumWidth(350);
	if (!existing || duplicate)
		config_.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();

	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout;
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	layout->addLayout(form);
	for (const auto endpoint : {Endpoint::Content, Endpoint::Frame}) {
		const auto i = index(endpoint);
		endpoints_[i] = new QComboBox;
		endpoints_[i]->setObjectName(endpoint == Endpoint::Content ? "contentEndpoint" : "frameEndpoint");
		fillEndpoint(i);
		form->addRow(label(endpoint == Endpoint::Content ? "Editor.Content" : "Editor.Frame"), endpoints_[i]);
	}

	direction_ = new QComboBox;
	direction_->setObjectName("linkDirection");
	for (const auto direction : {Direction::ContentToFrame, Direction::FrameToContent, Direction::Bidirectional})
		direction_->addItem(directionText(direction));
	direction_->setCurrentIndex(static_cast<int>(config_.direction));
	form->addRow(label("Editor.Direction"), direction_);

	geometry_ = new QComboBox;
	geometry_->setObjectName("linkGeometry");
	geometry_->addItems({label("Mode.Aperture"), label("Mode.Margins")});
	geometry_->setCurrentIndex(static_cast<int>(config_.mode));
	form->addRow(label("Editor.Geometry"), geometry_);

	unitRow_ = new QWidget;
	auto *unitLayout = new QFormLayout(unitRow_);
	unitLayout->setContentsMargins(0, 0, 0, 0);
	units_ = new QComboBox;
	units_->setObjectName("linkUnits");
	units_->addItems({label("Units.Normalized"), label("Units.SourcePixels")});
	unitLayout->addRow(label("Editor.Units"), units_);
	form->addRow(unitRow_);

	for (std::size_t i = 0; i < insets_.size(); ++i) {
		auto *spin = new QDoubleSpinBox;
		spin->setObjectName(QString::fromLatin1(sideKeys[i]));
		spin->setKeyboardTracking(false);
		insets_[i] = spin;
		form->addRow(label(sideKeys[i]), spin);
		connect(spin, &QDoubleSpinBox::valueChanged, this, [this, i](double value) {
			const auto scale = units();
			const auto multiplier = i % 2 ? scale.y : scale.x;
			auto &insets = geometry_->currentIndex() ? config_.margins : config_.aperture;
			if (multiplier > 0)
				insets.*sides[i] = value / multiplier;
			updatePreview();
		});
	}
	borderRow_ = new QWidget;
	auto *borderLayout = new QFormLayout(borderRow_);
	borderLayout->setContentsMargins(0, 0, 0, 0);
	borderScale_ = new QDoubleSpinBox;
	borderScale_->setObjectName("borderScale");
	borderScale_->setKeyboardTracking(false);
	borderScale_->setRange(10, 400);
	borderScale_->setDecimals(0);
	borderScale_->setSingleStep(10);
	borderScale_->setSuffix(QStringLiteral("%"));
	borderScale_->setValue(config_.borderScale * 100.0);
	borderLayout->addRow(label("Editor.BorderScale"), borderScale_);
	overlap_ = new QDoubleSpinBox;
	overlap_->setObjectName("contentOverlap");
	overlap_->setKeyboardTracking(false);
	overlap_->setRange(0, maximumOverlap);
	overlap_->setDecimals(1);
	overlap_->setSingleStep(.5);
	overlap_->setSuffix(label("Units.CanvasSuffix"));
	overlap_->setToolTip(label("Editor.OverlapTooltip"));
	borderLayout->addRow(label("Editor.Overlap"), overlap_);
	connect(overlap_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
		config_.overlap = value;
		updatePreview();
	});
	cornerRadius_ = new QDoubleSpinBox;
	cornerRadius_->setObjectName("cornerRadius");
	cornerRadius_->setKeyboardTracking(false);
	cornerRadius_->setRange(-1, maximumCornerRadius);
	cornerRadius_->setDecimals(0);
	cornerRadius_->setSpecialValueText(label("Editor.CornerOriginal"));
	cornerRadius_->setSuffix(label("Units.CanvasSuffix"));
	cornerRadius_->setToolTip(label("Editor.CornerRadiusTooltip"));
	cornerRadius_->setValue(config_.cornerRadius.value_or(-1));
	borderLayout->addRow(label("Editor.CornerRadius"), cornerRadius_);
	fillEdgeCorners_ = new QCheckBox(label("Editor.FillEdgeCorners"));
	fillEdgeCorners_->setObjectName("fillEdgeCorners");
	fillEdgeCorners_->setToolTip(label("Editor.FillEdgeCornersTooltip"));
	fillEdgeCorners_->setChecked(config_.fillEdgeCorners);
	borderLayout->addRow(QString{}, fillEdgeCorners_);
	form->addRow(borderRow_);
	connect(borderScale_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
		config_.borderScale = value / 100.0;
		updatePreview();
	});

	auto *actions = new QHBoxLayout;
	capture_ = new QPushButton(label("Editor.Capture"));
	capture_->setObjectName("captureAperture");
	detect_ = new QPushButton(label("Editor.Detect"));
	detect_->setObjectName("detectAperture");
	auto *reset = new QPushButton(label("Editor.Reset"));
	actions->addWidget(capture_);
	actions->addWidget(detect_);
	actions->addWidget(reset);
	layout->addLayout(actions);

	driver_ = new QComboBox;
	driver_->setObjectName("linkDriver");
	driver_->addItems({label("Editor.Content"), label("Editor.Frame")});
	driver_->setCurrentIndex(static_cast<int>(config_.initialDriver));
	form->addRow(label("Editor.Driver"), driver_);

	syncVisibility_ = new QCheckBox(label("Editor.SyncVisibility"));
	syncVisibility_->setObjectName("syncVisibility");
	syncVisibility_->setChecked(config_.syncVisibility);
	form->addRow(QString{}, syncVisibility_);

	computed_ = new QLabel;
	computed_->setWordWrap(true);
	layout->addWidget(computed_);
	preview_ = new QLabel;
	preview_->setObjectName("geometryPreview");
	preview_->setWordWrap(true);
	preview_->setTextFormat(Qt::PlainText);
	preview_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(preview_);

	auto *buttons = new QDialogButtonBox;
	apply_ = buttons->addButton(label("Editor.Apply"), QDialogButtonBox::AcceptRole);
	apply_->setObjectName("applyLink");
	auto *cancel = buttons->addButton(label("Editor.Cancel"), QDialogButtonBox::RejectRole);
	layout->addWidget(buttons);
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(apply_, &QPushButton::clicked, this, [this] { submit(); });
	connect(capture_, &QPushButton::clicked, this, [this] { capturePlacement(); });
	connect(detect_, &QPushButton::clicked, this, [this] { detectOpening(); });
	connect(reset, &QPushButton::clicked, this, [this] {
		if (geometry_->currentIndex())
			config_.margins = {};
		else
			useAperture({}, defaultOverlap);
		refreshFields();
	});
	for (auto *combo : {endpoints_[0], endpoints_[1], geometry_, units_})
		connect(combo, &QComboBox::currentIndexChanged, this, [this] { refreshFields(); });
	connect(direction_, &QComboBox::currentIndexChanged, this, [this] {
		if (direction_->currentIndex() < 2)
			driver_->setCurrentIndex(direction_->currentIndex());
		updatePreview();
	});
	connect(driver_, &QComboBox::currentIndexChanged, this, [this] { updatePreview(); });
	refreshFields();
}

void LinkEditorDialog::fillEndpoint(std::size_t endpoint)
{
	auto *combo = endpoints_[endpoint];
	auto &options = options_[endpoint];
	const auto &stored = config_.items[endpoint];
	combo->addItem(label("Editor.Select"));
	options.emplace_back();
	int preferred = 0;
	for (const auto &item : items_) {
		options.push_back(item.key);
		combo->addItem(
			label("Editor.Item").arg(QString::fromStdString(item.label)).arg(item.key.placement.itemId));
		if (item.key == stored && !config_.removed[endpoint])
			preferred = combo->count() - 1;
	}
	if (!preferred && stored.placement.itemId) {
		options.push_back(stored);
		preferred = combo->count();
		combo->addItem(label("Editor.Missing").arg(stored.placement.itemId));
	}
	combo->setCurrentIndex(preferred);
}

LinkConfig LinkEditorDialog::draft() const
{
	auto result = config_;
	for (std::size_t i = 0; i < endpoints_.size(); ++i) {
		const auto choice = static_cast<std::size_t>(endpoints_[i]->currentIndex());
		result.items[i] = options_[i][choice];
		result.removed[i] = choice > items_.size();
	}
	result.mode = static_cast<Mode>(geometry_->currentIndex());
	result.direction = static_cast<Direction>(direction_->currentIndex());
	result.syncVisibility = syncVisibility_->isChecked();
	result.cornerRadius = cornerRadius_->value() < 0 ? std::nullopt : std::optional{cornerRadius_->value()};
	result.fillEdgeCorners = fillEdgeCorners_->isChecked();
	result.initialDriver = result.direction == Direction::Bidirectional
				       ? static_cast<Endpoint>(driver_->currentIndex())
				       : initialAuthority(result);
	return result;
}

Vec2 LinkEditorDialog::units() const
{
	if (geometry_->currentIndex() || !units_->currentIndex())
		return {1, 1};
	const auto frame = controller_.snapshots(draft())[1];
	return {static_cast<double>(frame.width), static_cast<double>(frame.height)};
}

void LinkEditorDialog::refreshFields()
{
	const auto current = draft();
	const bool fixed = current.mode == Mode::FixedMargins;
	unitRow_->setVisible(!fixed);
	borderRow_->setVisible(!fixed);
	capture_->setVisible(!fixed);
	detect_->setVisible(!fixed);
	{
		const QSignalBlocker blockScale(borderScale_), blockOverlap(overlap_);
		borderScale_->setValue(current.borderScale * 100.0);
		overlap_->setValue(current.overlap);
	}
	const auto scale = units();
	const auto insets = fixed ? current.margins : current.aperture;
	for (std::size_t i = 0; i < insets_.size(); ++i) {
		auto *spin = insets_[i];
		const QSignalBlocker block(spin);
		const auto multiplier = i % 2 ? scale.y : scale.x;
		spin->setEnabled(multiplier > 0);
		spin->setDecimals(fixed ? 3 : units_->currentIndex() ? 6 : 9);
		spin->setRange(0, fixed ? canvasLimit : multiplier);
		spin->setSingleStep(fixed || units_->currentIndex() ? 1 : .01);
		spin->setSuffix(fixed ? label("Units.CanvasSuffix") : QString{});
		spin->setValue(insets.*sides[i] * multiplier);
	}
	updatePreview();
}

void LinkEditorDialog::updatePreview()
{
	const auto current = draft();
	driver_->setEnabled(current.direction == Direction::Bidirectional);
	const auto pair = controller_.snapshots(current);
	capture_->setEnabled(pair[0].status == Status::Active && pair[1].status == Status::Active);
	detect_->setEnabled(!controller_.frameImagePath(current).empty());
	QString detail;
	if (current.mode == Mode::FixedMargins)
		detail = label("Preview.Margins");
	else if (pair[1].width && pair[1].height && validInsets(current.aperture, Mode::Aperture)) {
		const auto width = pair[1].width * (1 - current.aperture.left - current.aperture.right);
		const auto height = pair[1].height * (1 - current.aperture.top - current.aperture.bottom);
		detail = label("Preview.Aperture").arg(width, 0, 'f', 2).arg(height, 0, 'f', 2);
	}
	if (!current.items[0].sourceUuid.empty() && current.items[0].sourceUuid == current.items[1].sourceUuid)
		detail += QStringLiteral(" ") + label("Preview.Shared");
	computed_->setText(detail.trimmed());
	computed_->setVisible(!detail.isEmpty());
	bool acceptable = false;
	preview_->setText(generation_ == controller_.generation() ? controller_.describe(current, acceptable)
								  : label("Error.CollectionChanged"));
	apply_->setEnabled(acceptable);
}

void LinkEditorDialog::capturePlacement()
{
	const auto pair = controller_.snapshots(draft());
	const auto insets = capture(pair[0].pose, pair[1].pose);
	if (!insets || !apertureFitsSource(*insets, pair[1].width, pair[1].height)) {
		preview_->setText(label("Error.Capture"));
		return;
	}
	// Keep the captured placement exactly as it is.
	useAperture(*insets, 0);
	refreshFields();
}

void LinkEditorDialog::detectOpening()
{
	const auto insets = controller_.detectOpening(draft());
	if (!insets) {
		preview_->setText(label("Error.Detect"));
		return;
	}
	useAperture(*insets, defaultOverlap);
	refreshFields();
}

void LinkEditorDialog::useAperture(Insets insets, double overlap)
{
	config_.aperture = insets;
	config_.borderScale = 1.0;
	config_.overlap = overlap;
}

void LinkEditorDialog::submit()
{
	if (generation_ != controller_.generation()) {
		preview_->setText(label("Error.CollectionChanged"));
		return;
	}
	const auto error = controller_.saveLink(draft());
	if (error.isEmpty())
		accept();
	else
		preview_->setText(error);
}

} // namespace sl
