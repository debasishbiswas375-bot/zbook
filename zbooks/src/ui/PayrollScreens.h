#pragma once
#include "core/Models.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QLabel;
class QLineEdit;
class QListWidget;
class QTableWidget;

// Create / Alter Employee under Payroll Masters.
class EmployeeScreen : public Screen {
    Q_OBJECT
public:
    EmployeeScreen(storage::CompanySession* session, const core::Employee* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Employee Alteration") : tr("Employee Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

private:
    void accept();
    void remove();
    storage::CompanySession* m_session;
    bool m_editing = false;
    QString m_editId;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_desig = nullptr;
    QLineEdit* m_dept = nullptr;
    QLineEdit* m_basic = nullptr;
    QLineEdit* m_pan = nullptr;
    QLineEdit* m_uan = nullptr;
    QLineEdit* m_bank = nullptr;
};

// Filterable list of Employees for Alter.
class EmployeeListScreen : public Screen {
    Q_OBJECT
public:
    explicit EmployeeListScreen(storage::CompanySession* session, QWidget* parent = nullptr);
    QString title() const override { return tr("List of Employees"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void applyFilter(const QString& text);
    void openCurrent();
    storage::CompanySession* m_session;
    QLineEdit* m_filter = nullptr;
    QListWidget* m_list = nullptr;
    QVector<core::Employee> m_all;
    QVector<core::Employee> m_visible;
};

// Monthly Payroll Pay Sheet: edit Days Worked / Allowances / TDS -> Ctrl+A Save, F5 Post Payment Voucher, Alt+P Print Payslip PDF.
class PaySheetScreen : public Screen {
    Q_OBJECT
public:
    explicit PaySheetScreen(storage::CompanySession* session, QWidget* parent = nullptr);
    QString title() const override { return tr("Payroll Pay Sheet"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;
    bool canPrint() const override { return true; }
    void triggerPrint() override { printSelectedPayslip(); }

private:
    void reload();
    void recalcRow(int row);
    void saveAll();
    void postPaymentVoucher();
    void printSelectedPayslip();

    storage::CompanySession* m_session;
    QLineEdit* m_monthEdit = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_summary = nullptr;
    QVector<core::Employee> m_employees;
};
