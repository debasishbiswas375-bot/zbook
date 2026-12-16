#pragma once
#include <QVector>
#include "core/Books.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QLabel;
class QTableWidget;
class QTableWidgetItem;

// Base class for every report: a table, a period (F2), Enter = drill down, Alt+E = export (PDF / CSV).
class ReportScreen : public Screen {
    Q_OBJECT
public:
    ReportScreen(storage::CompanySession* session, QWidget* parent = nullptr);
    QList<ButtonSpec> buttons() override;
    void onShown() override;                    // reloads, so edits made one level down show up immediately
    bool canExport() const override { return true; }
    void triggerExport() override { exportReport(); }
    bool canPrint() const override { return true; }
    void triggerPrint() override { exportReport(); }

protected:
    virtual void reload() = 0;
    virtual void drill(const QString& /*target*/) {}
    virtual QList<ButtonSpec> extraButtons() { return {}; }
    bool eventFilter(QObject* obj, QEvent* ev) override;
    // Two-sided statements: a filler row that keeps the Total line at the bottom of the screen, as Tally does.
    void setSpacerRow(int row);

    core::Books loadBooks();                    // for the current period; also refreshes the subtitle
    void setHeaders(const QStringList& labels, const QVector<int>& stretchColumns);
    QTableWidgetItem* put(int row, int col, const QString& text, bool bold = false, bool right = false,
                          const QString& target = QString());
    QString amountText(core::Paise p) const;    // "" for zero

    storage::CompanySession* m_session;
    QTableWidget* m_table;

private:
    void choosePeriod();
    void exportReport();
    void openConfigure();
    void applyReportConfig();
    void fitSpacerRow();
    int m_spacerRow = -1;
    QLabel* m_subtitle;
};
