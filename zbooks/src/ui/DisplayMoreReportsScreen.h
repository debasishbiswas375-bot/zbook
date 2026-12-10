#pragma once
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QListWidget;

// TallyPrime nested report menus matching classic Tally key sequences:
//   D -> A -> S  (Sales Register)       D -> A -> P  (Purchase Register)
//   D -> O -> G  (GST Reports)          D -> O -> T  (TDS Reports)
//   D -> I       (Inventory Books)      D -> S       (Statements of Accounts)
class DisplayMoreReportsScreen : public Screen {
    Q_OBJECT
public:
    enum class MenuKind {
        DisplayMore,
        AccountBooks,
        StatementsOfAccounts,
        InventoryBooks,
        StatutoryReports,
        GstReports,
        TdsReports,
        Banking,
        PayrollReports
    };

    explicit DisplayMoreReportsScreen(storage::CompanySession* session = nullptr,
                                      MenuKind kind = MenuKind::DisplayMore,
                                      QWidget* parent = nullptr);
    QString title() const override;
    QList<ButtonSpec> buttons() override;
    void onShown() override;

signals:
    void activated(const QString& actionId);

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    MenuKind m_kind = MenuKind::DisplayMore;
    QListWidget* m_list = nullptr;
};
