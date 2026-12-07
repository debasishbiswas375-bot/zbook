#pragma once
#include <QDate>
#include <QString>
#include <QVector>
#include "core/Models.h"

namespace core {

class IGroupRepository {
public:
    virtual ~IGroupRepository() = default;
    virtual QVector<Group> list() = 0;
    virtual bool find(const QString& id, Group* out) = 0;
};

class ILedgerRepository {
public:
    virtual ~ILedgerRepository() = default;
    virtual QVector<Ledger> list() = 0;
    virtual bool find(const QString& id, Ledger* out) = 0;
    virtual bool save(const Ledger& ledger, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class IStockGroupRepository {
public:
    virtual ~IStockGroupRepository() = default;
    virtual QVector<StockGroup> list() = 0;
    virtual bool find(const QString& id, StockGroup* out) = 0;
    virtual bool save(const StockGroup& group, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class IUnitRepository {
public:
    virtual ~IUnitRepository() = default;
    virtual QVector<Unit> list() = 0;
    virtual bool find(const QString& id, Unit* out) = 0;
    virtual bool save(const Unit& unit, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class IStockItemRepository {
public:
    virtual ~IStockItemRepository() = default;
    virtual QVector<StockItem> list() = 0;
    virtual bool find(const QString& id, StockItem* out) = 0;
    virtual bool save(const StockItem& item, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class IGodownRepository {
public:
    virtual ~IGodownRepository() = default;
    virtual QVector<Godown> list() = 0;
    virtual bool find(const QString& id, Godown* out) = 0;
    virtual bool save(const Godown& g, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class ICostCentreRepository {
public:
    virtual ~ICostCentreRepository() = default;
    virtual QVector<CostCentre> list() = 0;
    virtual bool find(const QString& id, CostCentre* out) = 0;
    virtual bool save(const CostCentre& c, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class IEmployeeRepository {
public:
    virtual ~IEmployeeRepository() = default;
    virtual QVector<Employee> list() = 0;
    virtual bool find(const QString& id, Employee* out) = 0;
    virtual bool save(const Employee& e, QString* err) = 0;
    virtual bool remove(const QString& id, QString* err) = 0;
};

class IVoucherRepository {
public:
    virtual ~IVoucherRepository() = default;
    virtual QVector<Voucher> findByDateRange(const QDate& from, const QDate& to) = 0;
    virtual bool save(Voucher& voucher, QString* err) = 0;
    virtual qint64 nextNumber(const QString& type, const QDate& date) = 0;
    virtual bool update(const Voucher& voucher, const QDate& originalDate, QString* err) = 0;
    virtual bool remove(const QString& id, const QDate& date, QString* err) = 0;
    virtual bool updateBankDate(const QString& id, const QDate& voucherDate, const QDate& bankDate, QString* err) = 0;
    virtual bool isLedgerUsed(const QString& ledgerId) = 0;
    virtual bool isItemUsed(const QString& itemId) = 0;
};

} // namespace core
