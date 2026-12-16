#pragma once
#include <QByteArray>
#include <QHash>
#include "core/ExtendedCoreReports.h"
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

// GSTR-1 Outward Supplies (B2B, B2C, CDNR) + GSTR-1 JSON Export.
class Gstr1Screen : public ReportScreen {
    Q_OBJECT
public:
    explicit Gstr1Screen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("GSTR-1 (Outward Supplies)"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
    QList<ButtonSpec> extraButtons() override;
private:
    void exportJson();
    QHash<QString, core::Voucher> m_vouchers;
};

// GSTR-3B Monthly/Period Return Summary + GSTR-3B JSON Export.
class Gstr3bScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit Gstr3bScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("GSTR-3B Summary"); }
protected:
    void reload() override;
    QList<ButtonSpec> extraButtons() override;
private:
    void exportJson();
};

// e-Invoice (IRN) & e-Way Bill Register + NIC JSON Export + Lifecycle & PDF.
class EInvoiceWayBillScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit EInvoiceWayBillScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("e-Invoice & e-Way Bill Register"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
    QList<ButtonSpec> extraButtons() override;
private:
    void exportSelectedJson(bool ewb);
    void printSelectedEwb();
    void validateSelected();
    QHash<QString, core::Voucher> m_vouchers;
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

// GSTR-2A / GSTR-2B / IMS Purchase Reconciliation Workbench (ported from india-compliance).
class Gstr2ReconcileScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit Gstr2ReconcileScreen(storage::CompanySession* s, QWidget* parent = nullptr);
    QString title() const override;
protected:
    void reload() override;
    void drill(const QString& target) override;
    QList<ButtonSpec> extraButtons() override;
private:
    void loadPortalJson();
    void acceptSuggested();
    void exportIms();
    void openMatchDetailDialog(int rowIdx);
    void saveState();
    QByteArray m_lastJson;
    core::RecoState m_state;
    QVector<core::Gstr2MatchRow> m_rows;
    QVector<core::Gstr2MatchRow> m_visibleRows;
    QHash<QString, core::Voucher> m_vouchers;
    int m_viewMode = 0;      // 0 = Document View, 1 = Supplier View, 2 = Match Summary
    int m_filterMode = 0;    // 0 = All, 1 = Mismatch/Missing, 2 = Suggested, 3 = Matched, 4 = Only in Books, 5 = Only in 2A/2B
    QString m_filterGstin;
};

// GSTR-9 Annual Return Summary.
class Gstr9Screen : public ReportScreen {
    Q_OBJECT
public:
    explicit Gstr9Screen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("GSTR-9 Annual Summary"); }
protected:
    void reload() override;
};

// Godown-wise Stock Summary.
class GodownSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit GodownSummaryScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("Godown Summary"); }
protected:
    void reload() override;
};

// Batch & Expiry Register.
class BatchSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit BatchSummaryScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("Batch & Expiry Report"); }
protected:
    void reload() override;
};

// Sales Orders & Purchase Orders Outstandings.
class OrderBookScreen : public ReportScreen {
    Q_OBJECT
public:
    OrderBookScreen(storage::CompanySession* s, bool salesOrders, QWidget* parent = nullptr)
        : ReportScreen(s, parent), m_sales(salesOrders) {}
    QString title() const override { return m_sales ? tr("Sales Orders") : tr("Purchase Orders"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
    QList<ButtonSpec> extraButtons() override;
private:
    bool m_sales = true;
    QHash<QString, core::Voucher> m_vouchers;
};

// Cost Centre Summary.
class CostCentreSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit CostCentreSummaryScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("Cost Centre Summary"); }
protected:
    void reload() override;
};

// TallyPrime Ratio Analysis.
class RatioAnalysisScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit RatioAnalysisScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("Ratio Analysis"); }
protected:
    void reload() override;
};

// Interest Calculation for any selected Ledger (F4 selects ledger & annual rate %).
class InterestScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit InterestScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("Interest Calculation"); }
protected:
    void reload() override;
    QList<ButtonSpec> extraButtons() override;
private:
    void chooseLedgerAndRate();
    QString m_ledgerId;
    int m_rateBp = 1200; // default 12% p.a.
};

// Sales Register (D -> A -> S), Purchase Register (D -> A -> P), Journal Register, Payment Register, etc.
class VoucherRegisterScreen : public ReportScreen {
    Q_OBJECT
public:
    VoucherRegisterScreen(storage::CompanySession* s, const QString& vchType, QWidget* parent = nullptr,
                          const QDate& monthStart = QDate());
    QString title() const override;
protected:
    void reload() override;
    void drill(const QString& target) override;
    QList<ButtonSpec> extraButtons() override;
private:
    void reloadMonthly(const core::Books& b, const QVector<core::Voucher>& rows, bool isGstType);
    QString m_vchType;
    QDate m_monthStart;
    QHash<QString, core::Voucher> m_vouchers;
};
