#pragma once
#include <QHash>
#include "core/Models.h"
#include "ui/ReportScreen.h"

// Trial Balance (top level) and Group Summary (inside one group): Enter drills group -> ledger -> vouchers.
class TrialBalanceScreen : public ReportScreen {
    Q_OBJECT
public:
    TrialBalanceScreen(storage::CompanySession* s, const QString& groupId = QString(), QWidget* parent = nullptr);
    QString title() const override;
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    QString m_group;
};

// One ledger's vouchers with opening / closing balance. Enter opens the voucher for alteration.
class LedgerAccountScreen : public ReportScreen {
    Q_OBJECT
public:
    LedgerAccountScreen(storage::CompanySession* s, const QString& ledgerId, QWidget* parent = nullptr);
    QString title() const override;
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    QString m_ledger;
    QHash<QString, core::Voucher> m_vouchers;
};

class DayBookScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit DayBookScreen(storage::CompanySession* s, QWidget* parent = nullptr);
    QString title() const override { return tr("Day Book"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    QHash<QString, core::Voucher> m_vouchers;
};

// Profit & Loss A/c and Balance Sheet (two-sided, like Tally).
class TwoSidedScreen : public ReportScreen {
    Q_OBJECT
public:
    TwoSidedScreen(storage::CompanySession* s, bool balanceSheet, QWidget* parent = nullptr);
    QString title() const override { return m_bs ? tr("Balance Sheet") : tr("Profit & Loss A/c"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
private:
    bool m_bs;
};

// GST collected on sales vs GST paid on purchases (input credit) = GST payable, for the period.
class GstSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit GstSummaryScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("GST Summary"); }
protected:
    void reload() override;
};

// TDS ledgers: deducted, deposited and still payable. Enter opens the ledger account.
class TdsSummaryScreen : public ReportScreen {
    Q_OBJECT
public:
    explicit TdsSummaryScreen(storage::CompanySession* s, QWidget* parent = nullptr) : ReportScreen(s, parent) {}
    QString title() const override { return tr("TDS Summary"); }
protected:
    void reload() override;
    void drill(const QString& target) override;
};
