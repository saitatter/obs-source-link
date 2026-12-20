// SPDX-License-Identifier: AGPL-3.0-or-later
#include "source-links-dock.hpp"
#include "link-editor-dialog.hpp"
#include "obs/frontend-controller.hpp"
#include "text.hpp"

#include <algorithm>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace sl {
namespace {

constexpr int idRole = Qt::UserRole;
constexpr int detailRole = Qt::UserRole + 1;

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
	auto *layout = new QVBoxLayout(this);
	auto *sceneRow = new QHBoxLayout;
	auto *sceneLabel = new QLabel(label("Dock.Scene"));
	scenes_ = new QComboBox;
	scenes_->setObjectName("sourceLinkScenes");
	scenes_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	scenes_->setMinimumContentsLength(10);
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
	table_->setMinimumHeight(105);
	layout->addWidget(table_, 1);
	detail_ = new QLabel;
	detail_->setWordWrap(true);
	detail_->setTextFormat(Qt::PlainText);
	layout->addWidget(detail_);
	feedback_ = new QLabel;
	feedback_->setWordWrap(true);
	feedback_->hide();
	layout->addWidget(feedback_);

	auto *buttons = new QGridLayout;
	add_ = new QPushButton(label("Dock.Add"));
	add_->setObjectName("addLink");
	addSelection_ = new QPushButton(label("Dock.AddFromSelection"));
	addSelection_->setObjectName("addFromSelection");
	edit_ = new QPushButton(label("Dock.Edit"));
	edit_->setObjectName("editLink");
	duplicate_ = new QPushButton(label("Dock.Duplicate"));
	remove_ = new QPushButton(label("Dock.Remove"));
	pause_ = new QPushButton(label("Dock.PauseAll"));
	pause_->setToolTip(label("Dock.PauseTooltip"));
	sync_ = new QPushButton(label("Dock.Sync"));
	buttons->addWidget(add_, 0, 0);
	buttons->addWidget(addSelection_, 0, 1);
	buttons->addWidget(edit_, 1, 0);
	buttons->addWidget(duplicate_, 1, 1);
	buttons->addWidget(remove_, 2, 0);
	buttons->addWidget(sync_, 2, 1);
	buttons->addWidget(pause_, 3, 0, 1, 2);
	layout->addLayout(buttons);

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
