#include "ui/ChartOfAccountsScreen.h"
#include <QFont>
#include <QHash>
#include <QHeaderView>
#include <QTreeWidget>
#include <QVBoxLayout>
#include "core/GroupTree.h"
#include "core/Money.h"
#include "storage/CompanySession.h"
#include "ui/CreateLedgerScreen.h"

ChartOfAccountsScreen::ChartOfAccountsScreen(storage::CompanySession* session, QWidget* parent)
    : Screen(parent), m_session(session) {
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    m_tree = new QTreeWidget;
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Particulars"), tr("Opening Balance")});
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->setFrameShape(QFrame::NoFrame);
    l->addWidget(m_tree);
}

QList<ButtonSpec> ChartOfAccountsScreen::buttons() {
    return {ButtonSpec{"Alt+C", tr("Create Ledger"), QKeySequence("Alt+C"),
                       [this] { emit openScreen(new CreateLedgerScreen(m_session)); }}};
}

void ChartOfAccountsScreen::onShown() { reload(); m_tree->setFocus(); }

void ChartOfAccountsScreen::reload() {
    m_tree->clear();
    QFont bold = m_tree->font();
    bold.setBold(true);

    QHash<QString, QTreeWidgetItem*> items;
    for (const core::Group& g : core::orderedGroups(m_session->groups().list())) {
        auto* it = g.parentId.isEmpty() ? new QTreeWidgetItem(m_tree) : new QTreeWidgetItem(items.value(g.parentId));
        it->setText(0, g.name);
        it->setFont(0, bold);
        items.insert(g.id, it);
    }
    for (const core::Ledger& led : m_session->ledgers().list()) {
        auto* parent = items.value(led.groupId);
        if (!parent) continue;
        auto* it = new QTreeWidgetItem(parent);
        it->setText(0, led.name);
        if (led.openingBalance != 0)
            it->setText(1, core::formatRupees(led.openingBalance) + (led.openingIsDebit ? " Dr" : " Cr"));
        it->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    m_tree->expandAll();
    if (m_tree->topLevelItemCount() > 0) m_tree->setCurrentItem(m_tree->topLevelItem(0));
}
