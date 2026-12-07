#pragma once
#include "core/Models.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QLineEdit;
class QListWidget;

// Pick a ledger with instant incremental filter.
// Mode::Alter opens CreateLedgerScreen for alteration; Mode::ViewAccount opens LedgerAccountScreen.
class LedgerListScreen : public Screen {
    Q_OBJECT
public:
    enum class Mode { Alter, ViewAccount };

    explicit LedgerListScreen(storage::CompanySession* session, Mode mode = Mode::Alter, QWidget* parent = nullptr);
    QString title() const override;
    QList<ButtonSpec> buttons() override;
    void onShown() override;

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void applyFilter(const QString& text);
    void openCurrent();

    storage::CompanySession* m_session;
    Mode m_mode;
    QLineEdit* m_filter = nullptr;
    QListWidget* m_list = nullptr;
    QVector<core::Ledger> m_allLedgers;
    QVector<core::Ledger> m_visibleLedgers;
};
