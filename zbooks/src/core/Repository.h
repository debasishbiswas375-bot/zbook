#pragma once
#include <QDate>
#include <QString>
#include <QVector>
#include "core/Models.h"

namespace core {

// The rest of the app talks ONLY to these interfaces. Today they are backed by
// encrypted SQLite (SQLCipher); later they can be swapped for anything else
// without touching screens or reports.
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
    // Fails for built-in ledgers and for ledgers that already have transactions.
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

class IVoucherRepository {
public:
    virtual ~IVoucherRepository() = default;
    virtual QVector<Voucher> findByDateRange(const QDate& from, const QDate& to) = 0;
    // Validates, then saves the voucher and all its lines atomically (all or nothing).
    // Assigns voucher.id when empty and voucher.number when 0 (next number for that type in that year).
    virtual bool save(Voucher& voucher, QString* err) = 0;
    virtual qint64 nextNumber(const QString& type, const QDate& date) = 0;
    // Replaces date/narration/lines of an existing voucher (type and number never change).
    // The new date must stay inside the same financial year as `originalDate`.
    virtual bool update(const Voucher& voucher, const QDate& originalDate, QString* err) = 0;
    virtual bool remove(const QString& id, const QDate& date, QString* err) = 0;
    virtual bool updateBankDate(const QString& id, const QDate& voucherDate, const QDate& bankDate, QString* err) = 0;
    virtual bool isLedgerUsed(const QString& ledgerId) = 0;
    virtual bool isItemUsed(const QString& itemId) = 0;
};

} // namespace core
