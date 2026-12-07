#pragma once
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QLabel;
class QListWidget;

// TallyPrime-style two-pane Gateway:
// Left: Current Period, Current Date, Company Name & Date of Last Entry.
// Right: Gateway of ZBooks menu with arrow navigation and single-key hotkeys.
class GatewayScreen : public Screen {
    Q_OBJECT
public:
    explicit GatewayScreen(QWidget* parent = nullptr);
    QString title() const override { return tr("Gateway of ZBooks"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

    void setSession(storage::CompanySession* session);
    void refreshInfo();
    void rebuildMenu();

signals:
    void activated(const QString& actionId);
    void dateChangeRequested();
    void periodChangeRequested();
    void companyMenuRequested();
    void featuresRequested();

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    storage::CompanySession* m_session = nullptr;
    QListWidget* m_list = nullptr;
    QLabel* m_periodLabel = nullptr;
    QLabel* m_dateLabel = nullptr;
    QLabel* m_companyNameLabel = nullptr;
    QLabel* m_lastEntryLabel = nullptr;
    QLabel* m_statsLabel = nullptr;
};
