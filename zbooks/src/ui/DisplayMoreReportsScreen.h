#pragma once
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QListWidget;

// TallyPrime "Display More Reports" submenu: Account Books, Day Book, Trial Balance, GST & TDS.
class DisplayMoreReportsScreen : public Screen {
    Q_OBJECT
public:
    explicit DisplayMoreReportsScreen(storage::CompanySession* session = nullptr, QWidget* parent = nullptr);
    QString title() const override { return tr("Display More Reports"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

signals:
    void activated(const QString& actionId);

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    QListWidget* m_list = nullptr;
};
