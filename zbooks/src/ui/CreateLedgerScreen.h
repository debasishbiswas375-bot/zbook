#pragma once
#include "core/Models.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QComboBox;
class QFormLayout;
class QLineEdit;

// Ledger Creation: Name -> Under (group) -> Opening Balance -> Dr/Cr.
// Enter = next field, Ctrl+A (or Enter on the last field) = accept, Esc = cancel.
class CreateLedgerScreen : public Screen {
    Q_OBJECT
public:
    // existing != nullptr -> alteration mode (rename, regroup, change opening balance, delete)
    explicit CreateLedgerScreen(storage::CompanySession* session, const core::Ledger* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Ledger Alteration") : tr("Ledger Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

private:
    void accept();
    void updateTaxFields();
    QFormLayout* m_form;
    QLineEdit* m_rate;
    QComboBox* m_taxKind;
    QComboBox* m_taxDir;
    QLineEdit* m_section;
    QLineEdit* m_gstin;
    QLineEdit* m_pan;
    void deleteLedger();
    bool m_editing = false;
    QString m_editId;
    storage::CompanySession* m_session;
    QLineEdit* m_name;
    QComboBox* m_group;
    QLineEdit* m_opening;
    QComboBox* m_drcr;
};
