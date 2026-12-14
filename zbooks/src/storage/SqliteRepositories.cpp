#include "storage/SqliteRepositories.h"
#include <QHash>
#include <QUuid>
#include "core/FinancialYear.h"
#include "core/Tax.h"
#include "core/VoucherRules.h"

namespace storage {

using core::CostCentre;
using core::Employee;
using core::Godown;
using core::Group;
using core::Ledger;
using core::StockGroup;
using core::StockItem;
using core::Unit;

static Group readGroup(Stmt& st) { return Group{st.text(0), st.text(1), st.text(2), st.text(3)}; }

static Ledger readLedger(Stmt& st) {
    Ledger l;
    l.id = st.text(0);
    l.name = st.text(1);
    l.groupId = st.text(2);
    l.openingBalance = st.int64(3);
    l.openingIsDebit = st.int64(4) != 0;
    l.gstRateBp = int(st.int64(5));
    l.taxKind = st.text(6);
    l.taxDir = st.text(7);
    l.taxSection = st.text(8);
    l.gstin = st.text(9);
    l.pan = st.text(10);
    return l;
}

static StockGroup readStockGroup(Stmt& st) { return StockGroup{st.text(0), st.text(1), st.text(2)}; }
static Unit readUnit(Stmt& st) { return Unit{st.text(0), st.text(1), st.text(2), int(st.int64(3))}; }
static StockItem readStockItem(Stmt& st) {
    return StockItem{st.text(0), st.text(1), st.text(2), st.text(3), st.text(4),
                     int(st.int64(5)), st.int64(6), st.int64(7)};
}

QVector<Group> SqliteGroupRepository::list() {
    QVector<Group> out;
    Stmt st(m_s.masters(), "SELECT id,name,parent_id,nature FROM groups ORDER BY name");
    while (st.step()) out.push_back(readGroup(st));
    return out;
}

bool SqliteGroupRepository::find(const QString& id, Group* out) {
    Stmt st(m_s.masters(), "SELECT id,name,parent_id,nature FROM groups WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = readGroup(st);
    return true;
}

QVector<Ledger> SqliteLedgerRepository::list() {
    QVector<Ledger> out;
    Stmt st(m_s.masters(), "SELECT id,name,group_id,opening_paise,opening_is_debit,gst_rate_bp,tax_kind,tax_dir,tax_section,gstin,pan FROM ledgers ORDER BY name");
    while (st.step()) out.push_back(readLedger(st));
    return out;
}

bool SqliteLedgerRepository::find(const QString& id, Ledger* out) {
    Stmt st(m_s.masters(), "SELECT id,name,group_id,opening_paise,opening_is_debit,gst_rate_bp,tax_kind,tax_dir,tax_section,gstin,pan FROM ledgers WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = readLedger(st);
    return true;
}

bool SqliteLedgerRepository::save(const Ledger& l, QString* err) {
    const QString name = l.name.trimmed();
    if (name.isEmpty()) { if (err) *err = QStringLiteral("Ledger name cannot be empty."); return false; }
    if (!l.gstin.trimmed().isEmpty() && !core::isValidGstin(l.gstin)) { if (err) *err = QStringLiteral("The GSTIN is not valid (15 characters, with a correct check letter)."); return false; }
    if (!l.pan.trimmed().isEmpty() && !core::isValidPan(l.pan)) { if (err) *err = QStringLiteral("The PAN is not valid (format AAAAA9999A)."); return false; }
    if (l.gstRateBp < 0 || l.gstRateBp > 10000) { if (err) *err = QStringLiteral("The rate must be between 0 and 100 percent."); return false; }
    if (l.openingBalance < 0) { if (err) *err = QStringLiteral("Opening balance cannot be negative."); return false; }

    Db& db = m_s.masters();
    {   // The name must be unique across ledgers AND groups (same rule as Tally).
        Stmt dup(db, "SELECT 1 FROM ledgers WHERE name=?1 COLLATE NOCASE AND id<>?2 "
                     "UNION ALL SELECT 1 FROM groups WHERE name=?1 COLLATE NOCASE");
        dup.bind(1, name).bind(2, l.id);
        if (dup.step()) { if (err) *err = QStringLiteral("A ledger or group named \"%1\" already exists.").arg(name); return false; }
    }
    {
        Stmt g(db, "SELECT 1 FROM groups WHERE id=?1");
        g.bind(1, l.groupId);
        if (!g.step()) { if (err) *err = QStringLiteral("Please choose a valid group."); return false; }
    }

    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO ledgers(id,name,group_id,opening_paise,opening_is_debit,gst_rate_bp,tax_kind,tax_dir,tax_section,gstin,pan) "
                    "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11) "
                    "ON CONFLICT(id) DO UPDATE SET name=excluded.name, group_id=excluded.group_id, "
                    "opening_paise=excluded.opening_paise, opening_is_debit=excluded.opening_is_debit, "
                    "gst_rate_bp=excluded.gst_rate_bp, tax_kind=excluded.tax_kind, tax_dir=excluded.tax_dir, "
                    "tax_section=excluded.tax_section, gstin=excluded.gstin, pan=excluded.pan");
        up.bind(1, l.id).bind(2, name).bind(3, l.groupId)
          .bind(4, qint64(l.openingBalance)).bind(5, qint64(l.openingIsDebit ? 1 : 0))
          .bind(6, qint64(l.gstRateBp)).bind(7, l.taxKind).bind(8, l.taxDir)
          .bind(9, l.taxSection.trimmed()).bind(10, l.gstin.trimmed().toUpper()).bind(11, l.pan.trimmed().toUpper());
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteLedgerRepository::remove(const QString& id, QString* err) {
    Db& db = m_s.masters();
    {
        Stmt st(db, "SELECT reserved FROM ledgers WHERE id=?1");
        st.bind(1, id);
        if (!st.step()) { if (err) *err = QStringLiteral("Ledger not found."); return false; }
        if (st.int64(0) != 0) { if (err) *err = QStringLiteral("Built-in ledgers cannot be deleted."); return false; }
    }
    if (m_s.vouchers().isLedgerUsed(id)) {
        if (err) *err = QStringLiteral("This ledger has transactions, so it cannot be deleted.");
        return false;
    }
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(db, "DELETE FROM ledgers WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- stock groups ----------------
QVector<StockGroup> SqliteStockGroupRepository::list() {
    QVector<StockGroup> out;
    Stmt st(m_s.masters(), "SELECT id,name,parent_id FROM stock_groups ORDER BY name");
    while (st.step()) out.push_back(readStockGroup(st));
    return out;
}

bool SqliteStockGroupRepository::find(const QString& id, StockGroup* out) {
    Stmt st(m_s.masters(), "SELECT id,name,parent_id FROM stock_groups WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = readStockGroup(st);
    return true;
}

bool SqliteStockGroupRepository::save(const StockGroup& g, QString* err) {
    const QString name = g.name.trimmed();
    if (name.isEmpty()) { if (err) *err = QStringLiteral("Stock group name cannot be empty."); return false; }
    if (!g.id.isEmpty() && g.id == g.parentId) { if (err) *err = QStringLiteral("A stock group cannot be its own parent."); return false; }
    Db& db = m_s.masters();
    {
        Stmt dup(db, "SELECT 1 FROM stock_groups WHERE name=?1 COLLATE NOCASE AND id<>?2");
        dup.bind(1, name).bind(2, g.id);
        if (dup.step()) { if (err) *err = QStringLiteral("A stock group named \"%1\" already exists.").arg(name); return false; }
    }
    const QString id = g.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : g.id;
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO stock_groups(id,name,parent_id) VALUES(?1,?2,?3) "
                    "ON CONFLICT(id) DO UPDATE SET name=excluded.name, parent_id=excluded.parent_id");
        up.bind(1, id).bind(2, name);
        if (g.parentId.isEmpty()) up.bindNull(3); else up.bind(3, g.parentId);
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteStockGroupRepository::remove(const QString& id, QString* err) {
    if (id == "stkgrp.primary") { if (err) *err = QStringLiteral("Primary stock group cannot be deleted."); return false; }
    Db& db = m_s.masters();
    {
        Stmt ch(db, "SELECT 1 FROM stock_groups WHERE parent_id=?1 UNION ALL SELECT 1 FROM stock_items WHERE group_id=?1 LIMIT 1");
        ch.bind(1, id);
        if (ch.step()) { if (err) *err = QStringLiteral("This stock group is in use and cannot be deleted."); return false; }
    }
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(db, "DELETE FROM stock_groups WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- units ----------------
QVector<Unit> SqliteUnitRepository::list() {
    QVector<Unit> out;
    Stmt st(m_s.masters(), "SELECT id,symbol,formal_name,decimals FROM units ORDER BY symbol");
    while (st.step()) out.push_back(readUnit(st));
    return out;
}

bool SqliteUnitRepository::find(const QString& id, Unit* out) {
    Stmt st(m_s.masters(), "SELECT id,symbol,formal_name,decimals FROM units WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = readUnit(st);
    return true;
}

bool SqliteUnitRepository::save(const Unit& u, QString* err) {
    const QString sym = u.symbol.trimmed();
    if (sym.isEmpty()) { if (err) *err = QStringLiteral("Unit symbol cannot be empty."); return false; }
    if (u.decimals < 0 || u.decimals > 3) { if (err) *err = QStringLiteral("Decimal places must be 0 to 3."); return false; }
    Db& db = m_s.masters();
    {
        Stmt dup(db, "SELECT 1 FROM units WHERE symbol=?1 COLLATE NOCASE AND id<>?2");
        dup.bind(1, sym).bind(2, u.id);
        if (dup.step()) { if (err) *err = QStringLiteral("A unit with symbol \"%1\" already exists.").arg(sym); return false; }
    }
    const QString id = u.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : u.id;
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO units(id,symbol,formal_name,decimals) VALUES(?1,?2,?3,?4) "
                    "ON CONFLICT(id) DO UPDATE SET symbol=excluded.symbol, formal_name=excluded.formal_name, decimals=excluded.decimals");
        up.bind(1, id).bind(2, sym).bind(3, u.formalName.trimmed()).bind(4, qint64(u.decimals));
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteUnitRepository::remove(const QString& id, QString* err) {
    Db& db = m_s.masters();
    {
        Stmt ch(db, "SELECT 1 FROM stock_items WHERE unit_id=?1 LIMIT 1");
        ch.bind(1, id);
        if (ch.step()) { if (err) *err = QStringLiteral("This unit is used by a stock item and cannot be deleted."); return false; }
    }
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(db, "DELETE FROM units WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- stock items ----------------
QVector<StockItem> SqliteStockItemRepository::list() {
    QVector<StockItem> out;
    Stmt st(m_s.masters(), "SELECT id,name,group_id,unit_id,hsn,gst_rate_bp,opening_qty_milli,opening_rate_paise FROM stock_items ORDER BY name");
    while (st.step()) out.push_back(readStockItem(st));
    return out;
}

bool SqliteStockItemRepository::find(const QString& id, StockItem* out) {
    Stmt st(m_s.masters(), "SELECT id,name,group_id,unit_id,hsn,gst_rate_bp,opening_qty_milli,opening_rate_paise FROM stock_items WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = readStockItem(st);
    return true;
}

bool SqliteStockItemRepository::save(const StockItem& it, QString* err) {
    const QString name = it.name.trimmed();
    if (name.isEmpty()) { if (err) *err = QStringLiteral("Stock item name cannot be empty."); return false; }
    if (it.gstRateBp < 0 || it.gstRateBp > 10000) { if (err) *err = QStringLiteral("GST rate must be between 0 and 100 percent."); return false; }
    if (it.openingQtyMilli < 0 || it.openingRate < 0) { if (err) *err = QStringLiteral("Opening quantity and rate cannot be negative."); return false; }

    Db& db = m_s.masters();
    {
        Stmt dup(db, "SELECT 1 FROM stock_items WHERE name=?1 COLLATE NOCASE AND id<>?2");
        dup.bind(1, name).bind(2, it.id);
        if (dup.step()) { if (err) *err = QStringLiteral("A stock item named \"%1\" already exists.").arg(name); return false; }
    }
    {
        Stmt g(db, "SELECT 1 FROM stock_groups WHERE id=?1");
        g.bind(1, it.groupId);
        if (!g.step()) { if (err) *err = QStringLiteral("Choose a valid stock group."); return false; }
    }
    {
        Stmt u(db, "SELECT 1 FROM units WHERE id=?1");
        u.bind(1, it.unitId);
        if (!u.step()) { if (err) *err = QStringLiteral("Choose a valid unit of measure."); return false; }
    }
    const QString id = it.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : it.id;
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO stock_items(id,name,group_id,unit_id,hsn,gst_rate_bp,opening_qty_milli,opening_rate_paise) "
                    "VALUES(?1,?2,?3,?4,?5,?6,?7,?8) "
                    "ON CONFLICT(id) DO UPDATE SET name=excluded.name, group_id=excluded.group_id, "
                    "unit_id=excluded.unit_id, hsn=excluded.hsn, gst_rate_bp=excluded.gst_rate_bp, "
                    "opening_qty_milli=excluded.opening_qty_milli, opening_rate_paise=excluded.opening_rate_paise");
        up.bind(1, id).bind(2, name).bind(3, it.groupId).bind(4, it.unitId)
          .bind(5, it.hsn.trimmed()).bind(6, qint64(it.gstRateBp))
          .bind(7, qint64(it.openingQtyMilli)).bind(8, qint64(it.openingRate));
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteStockItemRepository::remove(const QString& id, QString* err) {
    if (m_s.vouchers().isItemUsed(id)) {
        if (err) *err = QStringLiteral("This stock item has transactions, so it cannot be deleted.");
        return false;
    }
    return m_s.transact(m_s.masters(), QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(m_s.masters(), "DELETE FROM stock_items WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- godowns ----------------
QVector<Godown> SqliteGodownRepository::list() {
    QVector<Godown> out;
    Stmt st(m_s.masters(), "SELECT id,name,address FROM godowns ORDER BY name");
    while (st.step()) out.push_back({st.text(0), st.text(1), st.text(2)});
    return out;
}

bool SqliteGodownRepository::find(const QString& id, Godown* out) {
    Stmt st(m_s.masters(), "SELECT id,name,address FROM godowns WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = {st.text(0), st.text(1), st.text(2)};
    return true;
}

bool SqliteGodownRepository::save(const Godown& g, QString* err) {
    const QString name = g.name.trimmed();
    if (name.isEmpty()) { if (err) *err = QStringLiteral("Godown name cannot be empty."); return false; }
    Db& db = m_s.masters();
    {
        Stmt dup(db, "SELECT 1 FROM godowns WHERE name=?1 COLLATE NOCASE AND id<>?2");
        dup.bind(1, name).bind(2, g.id);
        if (dup.step()) { if (err) *err = QStringLiteral("A godown named \"%1\" already exists.").arg(name); return false; }
    }
    const QString id = g.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : g.id;
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO godowns(id,name,address) VALUES(?1,?2,?3) "
                    "ON CONFLICT(id) DO UPDATE SET name=excluded.name, address=excluded.address");
        up.bind(1, id).bind(2, name).bind(3, g.address.trimmed());
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteGodownRepository::remove(const QString& id, QString* err) {
    if (id == "godown.main") { if (err) *err = QStringLiteral("Default Main Location cannot be deleted."); return false; }
    return m_s.transact(m_s.masters(), QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(m_s.masters(), "DELETE FROM godowns WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- cost centres ----------------
QVector<CostCentre> SqliteCostCentreRepository::list() {
    QVector<CostCentre> out;
    Stmt st(m_s.masters(), "SELECT id,name,category FROM cost_centres ORDER BY name");
    while (st.step()) out.push_back({st.text(0), st.text(1), st.text(2)});
    return out;
}

bool SqliteCostCentreRepository::find(const QString& id, CostCentre* out) {
    Stmt st(m_s.masters(), "SELECT id,name,category FROM cost_centres WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = {st.text(0), st.text(1), st.text(2)};
    return true;
}

bool SqliteCostCentreRepository::save(const CostCentre& c, QString* err) {
    const QString name = c.name.trimmed();
    if (name.isEmpty()) { if (err) *err = QStringLiteral("Cost centre name cannot be empty."); return false; }
    Db& db = m_s.masters();
    {
        Stmt dup(db, "SELECT 1 FROM cost_centres WHERE name=?1 COLLATE NOCASE AND id<>?2");
        dup.bind(1, name).bind(2, c.id);
        if (dup.step()) { if (err) *err = QStringLiteral("A cost centre named \"%1\" already exists.").arg(name); return false; }
    }
    const QString id = c.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : c.id;
    const QString cat = c.category.trimmed().isEmpty() ? QStringLiteral("Primary Cost Category") : c.category.trimmed();
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO cost_centres(id,name,category) VALUES(?1,?2,?3) "
                    "ON CONFLICT(id) DO UPDATE SET name=excluded.name, category=excluded.category");
        up.bind(1, id).bind(2, name).bind(3, cat);
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteCostCentreRepository::remove(const QString& id, QString* err) {
    return m_s.transact(m_s.masters(), QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(m_s.masters(), "DELETE FROM cost_centres WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- employees ----------------
QVector<Employee> SqliteEmployeeRepository::list() {
    QVector<Employee> out;
    Stmt st(m_s.masters(), "SELECT id,name,designation,department,basic_paise,pan,uan,bank_account FROM employees ORDER BY name");
    while (st.step()) out.push_back({st.text(0), st.text(1), st.text(2), st.text(3), st.int64(4), st.text(5), st.text(6), st.text(7)});
    return out;
}

bool SqliteEmployeeRepository::find(const QString& id, Employee* out) {
    Stmt st(m_s.masters(), "SELECT id,name,designation,department,basic_paise,pan,uan,bank_account FROM employees WHERE id=?1");
    st.bind(1, id);
    if (!st.step()) return false;
    if (out) *out = {st.text(0), st.text(1), st.text(2), st.text(3), st.int64(4), st.text(5), st.text(6), st.text(7)};
    return true;
}

bool SqliteEmployeeRepository::save(const Employee& em, QString* err) {
    const QString name = em.name.trimmed();
    if (name.isEmpty()) { if (err) *err = QStringLiteral("Employee name cannot be empty."); return false; }
    if (!em.pan.trimmed().isEmpty() && !core::isValidPan(em.pan)) { if (err) *err = QStringLiteral("Invalid PAN format."); return false; }
    if (em.basicMonthly < 0) { if (err) *err = QStringLiteral("Basic salary cannot be negative."); return false; }
    Db& db = m_s.masters();
    {
        Stmt dup(db, "SELECT 1 FROM employees WHERE name=?1 COLLATE NOCASE AND id<>?2");
        dup.bind(1, name).bind(2, em.id);
        if (dup.step()) { if (err) *err = QStringLiteral("An employee named \"%1\" already exists.").arg(name); return false; }
    }
    const QString id = em.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : em.id;
    return m_s.transact(db, QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt up(db, "INSERT INTO employees(id,name,designation,department,basic_paise,pan,uan,bank_account) "
                    "VALUES(?1,?2,?3,?4,?5,?6,?7,?8) "
                    "ON CONFLICT(id) DO UPDATE SET name=excluded.name, designation=excluded.designation, department=excluded.department, "
                    "basic_paise=excluded.basic_paise, pan=excluded.pan, uan=excluded.uan, bank_account=excluded.bank_account");
        up.bind(1, id).bind(2, name).bind(3, em.designation.trimmed()).bind(4, em.department.trimmed())
          .bind(5, qint64(em.basicMonthly)).bind(6, em.pan.trimmed().toUpper())
          .bind(7, em.uan.trimmed()).bind(8, em.bankAccount.trimmed());
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteEmployeeRepository::remove(const QString& id, QString* err) {
    return m_s.transact(m_s.masters(), QStringLiteral("masters.zdb"), [&](QString* e) {
        Stmt del(m_s.masters(), "DELETE FROM employees WHERE id=?1");
        del.bind(1, id);
        if (!del.run()) { if (e) *e = del.error(); return false; }
        return true;
    }, err);
}

// ---------------- vouchers ----------------
qint64 SqliteVoucherRepository::nextNumber(const QString& type, const QDate& date) {
    Db* db = m_s.voucherDb(date, false, nullptr);
    if (!db) return 1;
    Stmt st(*db, "SELECT COALESCE(MAX(number),0)+1 FROM vouchers WHERE type=?1");
    st.bind(1, type);
    return st.step() ? st.int64(0) : 1;
}

static bool insertVoucherChildren(Db& db, const core::Voucher& v, QString* e) {
    int line = 0;
    for (const core::VoucherEntry& en : v.entries) {
        Stmt row(db, "INSERT INTO entries(voucher_id,line_no,ledger_id,amount_paise,is_debit) VALUES(?1,?2,?3,?4,?5)");
        row.bind(1, v.id).bind(2, qint64(++line)).bind(3, en.ledgerId)
           .bind(4, qint64(en.amount)).bind(5, qint64(en.isDebit ? 1 : 0));
        if (!row.run()) { if (e) *e = QStringLiteral("Could not save a voucher line: ") + row.error(); return false; }
    }
    int iline = 0;
    for (const core::InventoryEntry& it : v.items) {
        const QString gid = it.godownId.isEmpty() ? QStringLiteral("godown.main") : it.godownId;
        Stmt row(db, "INSERT INTO inventory_entries(voucher_id,line_no,item_id,qty_milli,rate_paise,amount_paise,is_inward,godown_id,batch_no,expiry_date) "
                     "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10)");
        row.bind(1, v.id).bind(2, qint64(++iline)).bind(3, it.itemId)
           .bind(4, qint64(it.qtyMilli)).bind(5, qint64(it.rate))
           .bind(6, qint64(it.amount)).bind(7, qint64(it.isInward ? 1 : 0))
           .bind(8, gid).bind(9, it.batchNo.trimmed())
           .bind(10, it.expiryDate.isValid() ? it.expiryDate.toString(Qt::ISODate) : QString());
        if (!row.run()) { if (e) *e = QStringLiteral("Could not save an inventory line: ") + row.error(); return false; }
    }
    int bline = 0;
    for (const core::BillAllocation& b : v.bills) {
        Stmt row(db, "INSERT INTO bill_allocs(voucher_id,line_no,ledger_id,ref_type,ref_name,amount_paise,is_debit) VALUES(?1,?2,?3,?4,?5,?6,?7)");
        row.bind(1, v.id).bind(2, qint64(++bline)).bind(3, b.ledgerId)
           .bind(4, b.refType).bind(5, b.refName.trimmed())
           .bind(6, qint64(b.amount)).bind(7, qint64(b.isDebit ? 1 : 0));
        if (!row.run()) { if (e) *e = QStringLiteral("Could not save a bill allocation: ") + row.error(); return false; }
    }
    int cline = 0;
    for (const core::CostAllocation& c : v.costs) {
        Stmt row(db, "INSERT INTO cost_allocs(voucher_id,line_no,ledger_id,cost_centre_id,amount_paise,is_debit) VALUES(?1,?2,?3,?4,?5,?6)");
        row.bind(1, v.id).bind(2, qint64(++cline)).bind(3, c.ledgerId)
           .bind(4, c.costCentreId).bind(5, qint64(c.amount)).bind(6, qint64(c.isDebit ? 1 : 0));
        if (!row.run()) { if (e) *e = QStringLiteral("Could not save a cost allocation: ") + row.error(); return false; }
    }
    return true;
}

bool SqliteVoucherRepository::save(core::Voucher& v, QString* err) {
    QHash<QString, Ledger> byId;
    for (const Ledger& l : m_s.ledgers().list()) byId.insert(l.id, l);
    const QString problem = core::validateVoucher(v, byId);
    if (!problem.isEmpty()) { if (err) *err = problem; return false; }

    Db* db = m_s.voucherDb(v.date, true, err);
    if (!db) return false;
    const QString file = core::vouchersFileName(core::fyLabel(v.date));

    const QString oldId = v.id;
    const qint64 oldNumber = v.number;
    if (v.id.isEmpty()) v.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

    const bool ok = m_s.transact(*db, file, [&](QString* e) {
        if (v.number == 0) {
            Stmt n(*db, "SELECT COALESCE(MAX(number),0)+1 FROM vouchers WHERE type=?1");
            n.bind(1, v.type);
            if (!n.step()) { if (e) *e = n.error(); return false; }
            v.number = n.int64(0);
        }
        Stmt head(*db, "INSERT INTO vouchers(id,type,number,date,narration,supply_type,ref_no,ref_date,bank_date,"
                       "place_of_supply,irn,ack_no,ack_date,ewb_no,ewb_date,vehicle_no,transporter,distance_km,"
                       "sub_supply_type,trans_mode,vehicle_type,transporter_id,trans_doc_no,trans_doc_date,"
                       "ewb_valid_upto,from_pincode,to_pincode,signed_qr_code,einv_status,ewb_status,"
                       "is_reverse_charge,itc_eligibility,itc_claim_period) "
                       "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,"
                       "?19,?20,?21,?22,?23,?24,?25,?26,?27,?28,?29,?30,?31,?32,?33)");
        head.bind(1, v.id).bind(2, v.type).bind(3, v.number)
            .bind(4, v.date.toString(Qt::ISODate)).bind(5, v.narration)
            .bind(6, v.supplyType).bind(7, v.refNo.trimmed())
            .bind(8, v.refDate.isValid() ? v.refDate.toString(Qt::ISODate) : QString())
            .bind(9, v.bankDate.isValid() ? v.bankDate.toString(Qt::ISODate) : QString())
            .bind(10, v.placeOfSupply.trimmed()).bind(11, v.irn.trimmed()).bind(12, v.ackNo.trimmed())
            .bind(13, v.ackDate.isValid() ? v.ackDate.toString(Qt::ISODate) : QString())
            .bind(14, v.ewbNo.trimmed())
            .bind(15, v.ewbDate.isValid() ? v.ewbDate.toString(Qt::ISODate) : QString())
            .bind(16, v.vehicleNo.trimmed().toUpper()).bind(17, v.transporter.trimmed())
            .bind(18, qint64(v.distanceKm))
            .bind(19, qint64(v.subSupplyType))
            .bind(20, v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode)
            .bind(21, v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType)
            .bind(22, v.transporterId.trimmed().toUpper())
            .bind(23, v.transDocNo.trimmed())
            .bind(24, v.transDocDate.isValid() ? v.transDocDate.toString(Qt::ISODate) : QString())
            .bind(25, v.ewbValidUpto.isValid() ? v.ewbValidUpto.toString(Qt::ISODate) : QString())
            .bind(26, v.fromPincode.trimmed())
            .bind(27, v.toPincode.trimmed())
            .bind(28, v.signedQrCode.trimmed())
            .bind(29, v.einvStatus.trimmed())
            .bind(30, v.ewbStatus.trimmed())
            .bind(31, qint64(v.isReverseCharge ? 1 : 0))
            .bind(32, v.itcEligibility.isEmpty() ? QStringLiteral("Eligible") : v.itcEligibility)
            .bind(33, v.itcClaimPeriod.trimmed());
        if (!head.run()) { if (e) *e = QStringLiteral("Could not save the voucher: ") + head.error(); return false; }

        return insertVoucherChildren(*db, v, e);
    }, err);
    if (!ok) { v.id = oldId; v.number = oldNumber; }
    return ok;
}

bool SqliteVoucherRepository::update(const core::Voucher& v, const QDate& originalDate, QString* err) {
    if (core::fyLabel(v.date) != core::fyLabel(originalDate)) {
        if (err) *err = QStringLiteral("The new date is in a different financial year. Delete this voucher and enter it again there.");
        return false;
    }
    QHash<QString, Ledger> byId;
    for (const Ledger& l : m_s.ledgers().list()) byId.insert(l.id, l);
    const QString problem = core::validateVoucher(v, byId);
    if (!problem.isEmpty()) { if (err) *err = problem; return false; }

    Db* db = m_s.voucherDb(originalDate, false, err);
    if (!db) { if (err && err->isEmpty()) *err = QStringLiteral("Voucher file for that year was not found."); return false; }
    {
        Stmt chk(*db, "SELECT 1 FROM vouchers WHERE id=?1");
        chk.bind(1, v.id);
        if (!chk.step()) { if (err) *err = QStringLiteral("This voucher no longer exists."); return false; }
    }
    return m_s.transact(*db, core::vouchersFileName(core::fyLabel(originalDate)), [&](QString* e) {
        Stmt head(*db, "UPDATE vouchers SET date=?2, narration=?3, supply_type=?4, ref_no=?5, ref_date=?6, bank_date=?7,"
                       " place_of_supply=?8, irn=?9, ack_no=?10, ack_date=?11, ewb_no=?12, ewb_date=?13,"
                       " vehicle_no=?14, transporter=?15, distance_km=?16, sub_supply_type=?17, trans_mode=?18,"
                       " vehicle_type=?19, transporter_id=?20, trans_doc_no=?21, trans_doc_date=?22,"
                       " ewb_valid_upto=?23, from_pincode=?24, to_pincode=?25, signed_qr_code=?26,"
                       " einv_status=?27, ewb_status=?28, is_reverse_charge=?29, itc_eligibility=?30,"
                       " itc_claim_period=?31 WHERE id=?1");
        head.bind(1, v.id).bind(2, v.date.toString(Qt::ISODate)).bind(3, v.narration)
            .bind(4, v.supplyType).bind(5, v.refNo.trimmed())
            .bind(6, v.refDate.isValid() ? v.refDate.toString(Qt::ISODate) : QString())
            .bind(7, v.bankDate.isValid() ? v.bankDate.toString(Qt::ISODate) : QString())
            .bind(8, v.placeOfSupply.trimmed()).bind(9, v.irn.trimmed()).bind(10, v.ackNo.trimmed())
            .bind(11, v.ackDate.isValid() ? v.ackDate.toString(Qt::ISODate) : QString())
            .bind(12, v.ewbNo.trimmed())
            .bind(13, v.ewbDate.isValid() ? v.ewbDate.toString(Qt::ISODate) : QString())
            .bind(14, v.vehicleNo.trimmed().toUpper()).bind(15, v.transporter.trimmed())
            .bind(16, qint64(v.distanceKm))
            .bind(17, qint64(v.subSupplyType))
            .bind(18, v.transMode.isEmpty() ? QStringLiteral("1") : v.transMode)
            .bind(19, v.vehicleType.isEmpty() ? QStringLiteral("R") : v.vehicleType)
            .bind(20, v.transporterId.trimmed().toUpper())
            .bind(21, v.transDocNo.trimmed())
            .bind(22, v.transDocDate.isValid() ? v.transDocDate.toString(Qt::ISODate) : QString())
            .bind(23, v.ewbValidUpto.isValid() ? v.ewbValidUpto.toString(Qt::ISODate) : QString())
            .bind(24, v.fromPincode.trimmed())
            .bind(25, v.toPincode.trimmed())
            .bind(26, v.signedQrCode.trimmed())
            .bind(27, v.einvStatus.trimmed())
            .bind(28, v.ewbStatus.trimmed())
            .bind(29, qint64(v.isReverseCharge ? 1 : 0))
            .bind(30, v.itcEligibility.isEmpty() ? QStringLiteral("Eligible") : v.itcEligibility)
            .bind(31, v.itcClaimPeriod.trimmed());
        if (!head.run()) { if (e) *e = head.error(); return false; }

        for (const char* tbl : {"entries", "inventory_entries", "bill_allocs", "cost_allocs"}) {
            Stmt del(*db, QString("DELETE FROM %1 WHERE voucher_id=?1").arg(tbl).toUtf8().constData());
            del.bind(1, v.id);
            if (!del.run()) { if (e) *e = del.error(); return false; }
        }
        return insertVoucherChildren(*db, v, e);
    }, err);
}

bool SqliteVoucherRepository::remove(const QString& id, const QDate& date, QString* err) {
    Db* db = m_s.voucherDb(date, false, err);
    if (!db) { if (err && err->isEmpty()) *err = QStringLiteral("Voucher file for that year was not found."); return false; }
    return m_s.transact(*db, core::vouchersFileName(core::fyLabel(date)), [&](QString* e) {
        for (const char* tbl : {"entries", "inventory_entries", "bill_allocs", "cost_allocs"}) {
            Stmt a(*db, QString("DELETE FROM %1 WHERE voucher_id=?1").arg(tbl).toUtf8().constData());
            a.bind(1, id);
            if (!a.run()) { if (e) *e = a.error(); return false; }
        }
        Stmt b(*db, "DELETE FROM vouchers WHERE id=?1");
        b.bind(1, id);
        if (!b.run()) { if (e) *e = b.error(); return false; }
        return true;
    }, err);
}

bool SqliteVoucherRepository::updateBankDate(const QString& id, const QDate& voucherDate, const QDate& bankDate, QString* err) {
    Db* db = m_s.voucherDb(voucherDate, false, err);
    if (!db) { if (err && err->isEmpty()) *err = QStringLiteral("Voucher file for that year was not found."); return false; }
    return m_s.transact(*db, core::vouchersFileName(core::fyLabel(voucherDate)), [&](QString* e) {
        Stmt up(*db, "UPDATE vouchers SET bank_date=?2 WHERE id=?1");
        up.bind(1, id).bind(2, bankDate.isValid() ? bankDate.toString(Qt::ISODate) : QString());
        if (!up.run()) { if (e) *e = up.error(); return false; }
        return true;
    }, err);
}

bool SqliteVoucherRepository::isLedgerUsed(const QString& ledgerId) {
    for (const QString& fy : m_s.financialYears()) {
        Db* db = m_s.voucherDb(QDate(fy.left(4).toInt(), 4, 1), false, nullptr);
        if (!db) continue;
        Stmt st(*db, "SELECT 1 FROM entries WHERE ledger_id=?1 LIMIT 1");
        st.bind(1, ledgerId);
        if (st.step()) return true;
    }
    return false;
}

bool SqliteVoucherRepository::isItemUsed(const QString& itemId) {
    for (const QString& fy : m_s.financialYears()) {
        Db* db = m_s.voucherDb(QDate(fy.left(4).toInt(), 4, 1), false, nullptr);
        if (!db) continue;
        Stmt st(*db, "SELECT 1 FROM inventory_entries WHERE item_id=?1 LIMIT 1");
        st.bind(1, itemId);
        if (st.step()) return true;
    }
    return false;
}

QVector<core::Voucher> SqliteVoucherRepository::findByDateRange(const QDate& from, const QDate& to) {
    QVector<core::Voucher> out;
    for (int fy = core::fyStartYear(from); fy <= core::fyStartYear(to); ++fy) {
        Db* db = m_s.voucherDb(QDate(fy, 4, 1), false, nullptr);
        if (!db) continue;
        Stmt st(*db, "SELECT id,type,number,date,narration,supply_type,ref_no,ref_date,bank_date,"
                     "place_of_supply,irn,ack_no,ack_date,ewb_no,ewb_date,vehicle_no,transporter,distance_km,"
                     "sub_supply_type,trans_mode,vehicle_type,transporter_id,trans_doc_no,trans_doc_date,"
                     "ewb_valid_upto,from_pincode,to_pincode,signed_qr_code,einv_status,ewb_status,"
                     "is_reverse_charge,itc_eligibility,itc_claim_period "
                     "FROM vouchers WHERE date>=?1 AND date<=?2 ORDER BY date,rowid");
        st.bind(1, from.toString(Qt::ISODate)).bind(2, to.toString(Qt::ISODate));
        while (st.step()) {
            core::Voucher v;
            v.id = st.text(0);
            v.type = st.text(1);
            v.number = st.int64(2);
            v.date = QDate::fromString(st.text(3), Qt::ISODate);
            v.narration = st.text(4);
            v.supplyType = st.text(5);
            v.refNo = st.text(6);
            v.refDate = QDate::fromString(st.text(7), Qt::ISODate);
            v.bankDate = QDate::fromString(st.text(8), Qt::ISODate);
            v.placeOfSupply = st.text(9);
            v.irn = st.text(10);
            v.ackNo = st.text(11);
            v.ackDate = QDate::fromString(st.text(12), Qt::ISODate);
            v.ewbNo = st.text(13);
            v.ewbDate = QDate::fromString(st.text(14), Qt::ISODate);
            v.vehicleNo = st.text(15);
            v.transporter = st.text(16);
            v.distanceKm = int(st.int64(17));
            v.subSupplyType = int(st.int64(18));
            v.transMode = st.text(19).isEmpty() ? QStringLiteral("1") : st.text(19);
            v.vehicleType = st.text(20).isEmpty() ? QStringLiteral("R") : st.text(20);
            v.transporterId = st.text(21);
            v.transDocNo = st.text(22);
            v.transDocDate = QDate::fromString(st.text(23), Qt::ISODate);
            v.ewbValidUpto = QDate::fromString(st.text(24), Qt::ISODate);
            v.fromPincode = st.text(25);
            v.toPincode = st.text(26);
            v.signedQrCode = st.text(27);
            v.einvStatus = st.text(28);
            v.ewbStatus = st.text(29);
            v.isReverseCharge = st.int64(30) != 0;
            v.itcEligibility = st.text(31).isEmpty() ? QStringLiteral("Eligible") : st.text(31);
            v.itcClaimPeriod = st.text(32);

            Stmt en(*db, "SELECT ledger_id,amount_paise,is_debit FROM entries WHERE voucher_id=?1 ORDER BY line_no");
            en.bind(1, v.id);
            while (en.step()) v.entries.push_back({en.text(0), en.int64(1), en.int64(2) != 0});

            Stmt inv(*db, "SELECT item_id,qty_milli,rate_paise,amount_paise,is_inward,godown_id,batch_no,expiry_date FROM inventory_entries WHERE voucher_id=?1 ORDER BY line_no");
            inv.bind(1, v.id);
            while (inv.step()) v.items.push_back({inv.text(0), inv.int64(1), inv.int64(2), inv.int64(3), inv.int64(4) != 0,
                                                  inv.text(5), inv.text(6), QDate::fromString(inv.text(7), Qt::ISODate)});

            Stmt bl(*db, "SELECT ledger_id,ref_type,ref_name,amount_paise,is_debit FROM bill_allocs WHERE voucher_id=?1 ORDER BY line_no");
            bl.bind(1, v.id);
            while (bl.step()) v.bills.push_back({bl.text(0), bl.text(1), bl.text(2), bl.int64(3), bl.int64(4) != 0});

            Stmt cs(*db, "SELECT ledger_id,cost_centre_id,amount_paise,is_debit FROM cost_allocs WHERE voucher_id=?1 ORDER BY line_no");
            cs.bind(1, v.id);
            while (cs.step()) v.costs.push_back({cs.text(0), cs.text(1), cs.int64(2), cs.int64(3) != 0});

            out.push_back(v);
        }
    }
    return out;
}

} // namespace storage
