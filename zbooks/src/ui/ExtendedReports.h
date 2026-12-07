#pragma once
#include <QHash>
#include "core/Models.h"
#include "ui/ReportScreen.h"

class QComboBox;
class QLabel;
class QTableWidget;

// Stock Summary (Stock Groups -> Stock Items -> Item Vouchers).
class StockSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    StockSummaryScreen(storage::CompanySession* s, const QString& groupId = QString(), QWidget* parent = nullptr);
    QString title() const override;
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    QString m_group;
};

// Chronological Inward / Outward / Closing register for one Stock Item.
class StockItemVouchersScreen : public ReportScreen {
    Q_OBJECT
public:
    StockItemVouchersScreen(storage::CompanySession* s, const QString& itemId, QWidget* parent = nullptr);
    QString title() const override;
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    QString m_itemId;
    QHash<QString, core::Voucher> m_vouchers;
};

// GSTR-1 Outward Supplies (B2B, B2C, CDNR).
class Gstr1Screen : public ReportScreen {
    Q_OBJECT
public:
    explicit Gstr1Screen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("GSTR-1 (Outward Supplies)"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    QHash<QString, core::Voucher> m_vouchers;
};

// GSTR-3B Monthly/Period Return Summary.
class Gstr3bScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit Gstr3bScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("GSTR-3B Summary"); }
protected:
    void reload() override;
};

// HSN / SAC Summary for outward supplies.
class HsnSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit HsnSummaryScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("HSN / SAC Summary"); }
protected:
    void reload() override;
};

// Bill-by-Bill Outstandings (Receivables or Payables).
class OutstandingScreen : public ReportScreen {
    Q_OBJECT
public:
    OutstandingScreen(storage::CompanySession* s, bool receivables, QWidget* parent = nullptr);
    QString title() const override { return m_receivables ? tr("Bills Receivable") : tr("Bills Payable"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
    QList<ButtonSpec> extraButtons() override;
private:
    bool m_receivables = true;
};

// Cash Flow & Funds Flow two-sided statements.
class FlowStatementScreen : public ReportScreen {
    Q_OBJECT
public:
    FlowStatementScreen(storage::CompanySession* s, bool fundsFlowMode, QWidget* parent = nullptr);
    QString title() const override { return m_fundsFlow ? tr("Funds Flow") : tr("Cash Flow"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    bool m_fundsFlow = false;
};

// Interactive Bank Reconciliation (F5 / Bank selector + editable Bank Date + Ctrl+A save).
class BankReconScreen : public Screen {
    Q_OBJECT
public:
    explicit BankReconScreen(storage::CompanySession* s, QWidget* parent = nullptr);
    QString title() const override { return tr("Bank Reconciliation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

private:
    void loadBanks();
    void reload();
    void saveBankDates();
    void changePeriod();

    storage::CompanySession* m_session;
    QComboBox* m_bankCombo = nullptr;
    QLabel* m_subtitle = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_summary = nullptr;
    QVector<core::Ledger> m_banks;
    QVector<QDate> m_voucherDates;
    QVector<QString> m_voucherIds;
};
