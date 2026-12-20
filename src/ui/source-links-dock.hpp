// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/types.hpp"
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;
class QTreeWidget;

namespace sl {

class FrontendController;

class SourceLinksDock final : public QWidget {
public:
	explicit SourceLinksDock(FrontendController &controller);
	void refresh();

private:
	std::string selectedLink() const;
	void selectionChanged();
	void openEditor(bool add, bool duplicate = false);
	void openEditorFromSelection();
	void command(const std::string &id, bool enable, bool sync);
	void feedback(const QString &message);

	FrontendController &controller_;
	QComboBox *scenes_;
	QTreeWidget *table_;
	QLabel *help_, *detail_, *feedback_;
	QPushButton *add_, *addSelection_, *edit_, *duplicate_, *remove_, *pause_, *sync_;
};

} // namespace sl
