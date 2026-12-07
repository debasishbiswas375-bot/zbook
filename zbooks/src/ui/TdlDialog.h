#pragma once
#include <QDialog>
#include <QVector>
#include "core/TdlEngine.h"

namespace storage { class CompanySession; }
class QTableWidget;
class QTextEdit;

// TallyPrime F1 -> TDLs & Add-ons Manager: install .tdl / .txt add-ons, inspect parsed hooks,
// install sample add-on, toggle enable/disable, or remove.
class TdlDialog : public QDialog {
    Q_OBJECT
public:
    explicit TdlDialog(storage::CompanySession* session, QWidget* parent = nullptr);
    static QString registryPath(storage::CompanySession* session);

signals:
    void tdlsChanged();

private:
    void reloadTable();
    void installFile();
    void installSample();
    void toggleSelected();
    void removeSelected();
    void updateInspector();

    QString m_regPath;
    QVector<core::TdlAddon> m_addons;
    QTableWidget* m_table = nullptr;
    QTextEdit* m_inspector = nullptr;
};
