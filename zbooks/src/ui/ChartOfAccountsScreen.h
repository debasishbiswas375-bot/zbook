#pragma once
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QTreeWidget;

// Read-only tree: groups, with their ledgers underneath. Alt+C creates a ledger.
class ChartOfAccountsScreen : public Screen {
    Q_OBJECT
public:
    explicit ChartOfAccountsScreen(storage::CompanySession* session, QWidget* parent = nullptr);
    QString title() const override { return tr("Chart of Accounts"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;   // reloads, so a ledger just created appears immediately

private:
    void reload();
    storage::CompanySession* m_session;
    QTreeWidget* m_tree;
};
