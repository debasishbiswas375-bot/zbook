#pragma once
#include "core/Repository.h"
#include "storage/CompanySession.h"

namespace storage {

class SqliteGroupRepository : public core::IGroupRepository {
public:
    explicit SqliteGroupRepository(CompanySession& s) : m_s(s) {}
    QVector<core::Group> list() override;
    bool find(const QString& id, core::Group* out) override;
private:
    CompanySession& m_s;
};

class SqliteLedgerRepository : public core::ILedgerRepository {
public:
    explicit SqliteLedgerRepository(CompanySession& s) : m_s(s) {}
    QVector<core::Ledger> list() override;
    bool find(const QString& id, core::Ledger* out) override;
    bool save(const core::Ledger& ledger, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteStockGroupRepository : public core::IStockGroupRepository {
public:
    explicit SqliteStockGroupRepository(CompanySession& s) : m_s(s) {}
    QVector<core::StockGroup> list() override;
    bool find(const QString& id, core::StockGroup* out) override;
    bool save(const core::StockGroup& group, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteUnitRepository : public core::IUnitRepository {
public:
    explicit SqliteUnitRepository(CompanySession& s) : m_s(s) {}
    QVector<core::Unit> list() override;
    bool find(const QString& id, core::Unit* out) override;
    bool save(const core::Unit& unit, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteStockItemRepository : public core::IStockItemRepository {
public:
    explicit SqliteStockItemRepository(CompanySession& s) : m_s(s) {}
    QVector<core::StockItem> list() override;
    bool find(const QString& id, core::StockItem* out) override;
    bool save(const core::StockItem& item, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteGodownRepository : public core::IGodownRepository {
public:
    explicit SqliteGodownRepository(CompanySession& s) : m_s(s) {}
    QVector<core::Godown> list() override;
    bool find(const QString& id, core::Godown* out) override;
    bool save(const core::Godown& g, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteCostCentreRepository : public core::ICostCentreRepository {
public:
    explicit SqliteCostCentreRepository(CompanySession& s) : m_s(s) {}
    QVector<core::CostCentre> list() override;
    bool find(const QString& id, core::CostCentre* out) override;
    bool save(const core::CostCentre& c, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteEmployeeRepository : public core::IEmployeeRepository {
public:
    explicit SqliteEmployeeRepository(CompanySession& s) : m_s(s) {}
    QVector<core::Employee> list() override;
    bool find(const QString& id, core::Employee* out) override;
    bool save(const core::Employee& e, QString* err) override;
    bool remove(const QString& id, QString* err) override;
private:
    CompanySession& m_s;
};

class SqliteVoucherRepository : public core::IVoucherRepository {
public:
    explicit SqliteVoucherRepository(CompanySession& s) : m_s(s) {}
    QVector<core::Voucher> findByDateRange(const QDate& from, const QDate& to) override;
    bool save(core::Voucher& voucher, QString* err) override;
    qint64 nextNumber(const QString& type, const QDate& date) override;
    bool update(const core::Voucher& voucher, const QDate& originalDate, QString* err) override;
    bool remove(const QString& id, const QDate& date, QString* err) override;
    bool updateBankDate(const QString& id, const QDate& voucherDate, const QDate& bankDate, QString* err) override;
    bool isLedgerUsed(const QString& ledgerId) override;
    bool isItemUsed(const QString& itemId) override;
private:
    CompanySession& m_s;
};

} // namespace storage
