#pragma once
#include <QDialog>
#include <QVector>

namespace storage { class CompanySession; }
class QLineEdit;
class QListWidget;

// TallyPrime "Go To" (Alt+G): instant fuzzy/substring jump to any report, voucher, master, or ledger account.
class GoToDialog : public QDialog {
    Q_OBJECT
public:
    struct Entry {
        QString category;
        QString label;
        QString actionId;   // e.g. "rep.bs", "voucher.sales", "ledger:<id>", "features"
    };

    explicit GoToDialog(storage::CompanySession* session, QWidget* parent = nullptr);
    QString selectedAction() const { return m_selected; }

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void populate(storage::CompanySession* session);
    void applyFilter(const QString& text);
    void acceptCurrent();

    QLineEdit* m_search = nullptr;
    QListWidget* m_list = nullptr;
    QVector<Entry> m_entries;
    QString m_selected;
};
