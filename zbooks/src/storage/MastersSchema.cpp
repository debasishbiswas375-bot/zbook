#include "storage/MastersSchema.h"

namespace storage::masters {

namespace {

struct Step { int version; const char* sql; };

// To change the schema in a future release: ADD a new Step with the next version number.
// Never edit an old step - old company files must keep migrating the same way.
const Step kSteps[] = {
    {1, R"(
        CREATE TABLE groups(
            id        TEXT PRIMARY KEY,
            name      TEXT NOT NULL UNIQUE COLLATE NOCASE,
            parent_id TEXT REFERENCES groups(id),
            nature    TEXT NOT NULL CHECK(nature IN ('Asset','Liability','Income','Expense')),
            reserved  INTEGER NOT NULL DEFAULT 0
        );
        CREATE TABLE ledgers(
            id               TEXT PRIMARY KEY,
            name             TEXT NOT NULL UNIQUE COLLATE NOCASE,
            group_id         TEXT NOT NULL REFERENCES groups(id),
            opening_paise    INTEGER NOT NULL DEFAULT 0 CHECK(opening_paise >= 0),
            opening_is_debit INTEGER NOT NULL DEFAULT 1,
            reserved         INTEGER NOT NULL DEFAULT 0
        );
        CREATE INDEX idx_ledgers_group ON ledgers(group_id);
    )"},
    {2, R"(
        ALTER TABLE ledgers ADD COLUMN gst_rate_bp INTEGER NOT NULL DEFAULT 0;
        ALTER TABLE ledgers ADD COLUMN tax_kind    TEXT NOT NULL DEFAULT '';
        ALTER TABLE ledgers ADD COLUMN tax_dir     TEXT NOT NULL DEFAULT '';
        ALTER TABLE ledgers ADD COLUMN tax_section TEXT NOT NULL DEFAULT '';
        ALTER TABLE ledgers ADD COLUMN gstin       TEXT NOT NULL DEFAULT '';
        ALTER TABLE ledgers ADD COLUMN pan         TEXT NOT NULL DEFAULT '';
        -- Companies made before GST support get the six standard duty ledgers (new companies get them in seedDefaults,
        -- because on a brand-new file the groups do not exist yet when this step runs).
        INSERT OR IGNORE INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir)
            SELECT 'led.out_cgst','Output CGST','grp.taxes',1,'CGST','Output' WHERE EXISTS(SELECT 1 FROM groups WHERE id='grp.taxes');
        INSERT OR IGNORE INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir)
            SELECT 'led.out_sgst','Output SGST','grp.taxes',1,'SGST','Output' WHERE EXISTS(SELECT 1 FROM groups WHERE id='grp.taxes');
        INSERT OR IGNORE INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir)
            SELECT 'led.out_igst','Output IGST','grp.taxes',1,'IGST','Output' WHERE EXISTS(SELECT 1 FROM groups WHERE id='grp.taxes');
        INSERT OR IGNORE INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir)
            SELECT 'led.in_cgst','Input CGST','grp.taxes',1,'CGST','Input' WHERE EXISTS(SELECT 1 FROM groups WHERE id='grp.taxes');
        INSERT OR IGNORE INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir)
            SELECT 'led.in_sgst','Input SGST','grp.taxes',1,'SGST','Input' WHERE EXISTS(SELECT 1 FROM groups WHERE id='grp.taxes');
        INSERT OR IGNORE INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir)
            SELECT 'led.in_igst','Input IGST','grp.taxes',1,'IGST','Input' WHERE EXISTS(SELECT 1 FROM groups WHERE id='grp.taxes');
        -- a ledger the user already made with one of those names is tagged instead
        UPDATE ledgers SET tax_kind='CGST', tax_dir='Output' WHERE tax_kind='' AND name='Output CGST' COLLATE NOCASE;
        UPDATE ledgers SET tax_kind='SGST', tax_dir='Output' WHERE tax_kind='' AND name='Output SGST' COLLATE NOCASE;
        UPDATE ledgers SET tax_kind='IGST', tax_dir='Output' WHERE tax_kind='' AND name='Output IGST' COLLATE NOCASE;
        UPDATE ledgers SET tax_kind='CGST', tax_dir='Input'  WHERE tax_kind='' AND name='Input CGST'  COLLATE NOCASE;
        UPDATE ledgers SET tax_kind='SGST', tax_dir='Input'  WHERE tax_kind='' AND name='Input SGST'  COLLATE NOCASE;
        UPDATE ledgers SET tax_kind='IGST', tax_dir='Input'  WHERE tax_kind='' AND name='Input IGST'  COLLATE NOCASE;
    )"},
    {3, R"(
        CREATE TABLE stock_groups(
            id        TEXT PRIMARY KEY,
            name      TEXT NOT NULL UNIQUE COLLATE NOCASE,
            parent_id TEXT REFERENCES stock_groups(id)
        );
        CREATE TABLE units(
            id          TEXT PRIMARY KEY,
            symbol      TEXT NOT NULL UNIQUE COLLATE NOCASE,
            formal_name TEXT NOT NULL DEFAULT '',
            decimals    INTEGER NOT NULL DEFAULT 2 CHECK(decimals >= 0 AND decimals <= 3)
        );
        CREATE TABLE stock_items(
            id                 TEXT PRIMARY KEY,
            name               TEXT NOT NULL UNIQUE COLLATE NOCASE,
            group_id           TEXT NOT NULL REFERENCES stock_groups(id),
            unit_id            TEXT NOT NULL REFERENCES units(id),
            hsn                TEXT NOT NULL DEFAULT '',
            gst_rate_bp        INTEGER NOT NULL DEFAULT 0,
            opening_qty_milli  INTEGER NOT NULL DEFAULT 0 CHECK(opening_qty_milli >= 0),
            opening_rate_paise INTEGER NOT NULL DEFAULT 0 CHECK(opening_rate_paise >= 0)
        );
        CREATE INDEX idx_stock_items_group ON stock_items(group_id);
        INSERT OR IGNORE INTO stock_groups(id,name,parent_id) VALUES('stkgrp.primary','Primary',NULL);
        INSERT OR IGNORE INTO units(id,symbol,formal_name,decimals) VALUES
            ('unit.nos','Nos','Numbers',0),
            ('unit.pcs','Pcs','Pieces',0),
            ('unit.kg','Kg','Kilograms',3),
            ('unit.box','Box','Boxes',0),
            ('unit.ltr','Ltr','Litres',3);
    )"},
    {4, R"(
        CREATE TABLE company_settings(
            key   TEXT PRIMARY KEY,
            value TEXT NOT NULL DEFAULT ''
        );
    )"},
    {5, R"(
        CREATE TABLE godowns(
            id      TEXT PRIMARY KEY,
            name    TEXT NOT NULL UNIQUE COLLATE NOCASE,
            address TEXT NOT NULL DEFAULT ''
        );
        INSERT OR IGNORE INTO godowns(id,name,address) VALUES('godown.main','Main Location','');

        CREATE TABLE cost_centres(
            id       TEXT PRIMARY KEY,
            name     TEXT NOT NULL UNIQUE COLLATE NOCASE,
            category TEXT NOT NULL DEFAULT 'Primary Cost Category'
        );

        CREATE TABLE employees(
            id            TEXT PRIMARY KEY,
            name          TEXT NOT NULL UNIQUE COLLATE NOCASE,
            designation   TEXT NOT NULL DEFAULT '',
            department    TEXT NOT NULL DEFAULT '',
            basic_paise   INTEGER NOT NULL DEFAULT 0 CHECK(basic_paise >= 0),
            pan           TEXT NOT NULL DEFAULT '',
            uan           TEXT NOT NULL DEFAULT '',
            bank_account  TEXT NOT NULL DEFAULT ''
        );
    )"},
};

struct G { const char* id; const char* name; const char* parent; const char* nature; };

// Tally's predefined groups (parents listed before their children).
const G kGroups[] = {
    {"grp.branch",       "Branch / Divisions",        nullptr,          "Liability"},
    {"grp.capital",      "Capital Account",           nullptr,          "Liability"},
    {"grp.reserves",     "Reserves & Surplus",        "grp.capital",    "Liability"},
    {"grp.curassets",    "Current Assets",            nullptr,          "Asset"},
    {"grp.bank",         "Bank Accounts",             "grp.curassets",  "Asset"},
    {"grp.cash",         "Cash-in-Hand",              "grp.curassets",  "Asset"},
    {"grp.deposits",     "Deposits (Asset)",          "grp.curassets",  "Asset"},
    {"grp.loansadv",     "Loans & Advances (Asset)",  "grp.curassets",  "Asset"},
    {"grp.stock",        "Stock-in-Hand",             "grp.curassets",  "Asset"},
    {"grp.debtors",      "Sundry Debtors",            "grp.curassets",  "Asset"},
    {"grp.curliab",      "Current Liabilities",       nullptr,          "Liability"},
    {"grp.taxes",        "Duties & Taxes",            "grp.curliab",    "Liability"},
    {"grp.provisions",   "Provisions",                "grp.curliab",    "Liability"},
    {"grp.creditors",    "Sundry Creditors",          "grp.curliab",    "Liability"},
    {"grp.directexp",    "Direct Expenses",           nullptr,          "Expense"},
    {"grp.directinc",    "Direct Incomes",            nullptr,          "Income"},
    {"grp.fixedassets",  "Fixed Assets",              nullptr,          "Asset"},
    {"grp.indirectexp",  "Indirect Expenses",         nullptr,          "Expense"},
    {"grp.indirectinc",  "Indirect Incomes",          nullptr,          "Income"},
    {"grp.investments",  "Investments",               nullptr,          "Asset"},
    {"grp.loans",        "Loans (Liability)",         nullptr,          "Liability"},
    {"grp.bankod",       "Bank OD A/c",               "grp.loans",      "Liability"},
    {"grp.secured",      "Secured Loans",             "grp.loans",      "Liability"},
    {"grp.unsecured",    "Unsecured Loans",           "grp.loans",      "Liability"},
    {"grp.miscexp",      "Misc. Expenses (ASSET)",    nullptr,          "Asset"},
    {"grp.purchase",     "Purchase Accounts",         nullptr,          "Expense"},
    {"grp.sales",        "Sales Accounts",            nullptr,          "Income"},
    {"grp.suspense",     "Suspense A/c",              nullptr,          "Liability"},
};

} // namespace

bool migrate(Db& db, QString* err) {
    const int current = db.userVersion();
    for (const Step& s : kSteps) {
        if (s.version <= current) continue;
        if (!db.begin(err)) return false;
        if (!db.exec(QString::fromUtf8(s.sql), err) || !db.setUserVersion(s.version, err)) { db.rollback(); return false; }
        if (!db.commit(err)) { db.rollback(); return false; }
    }
    return true;
}

bool seedDefaults(Db& db, QString* err) {
    if (!db.begin(err)) return false;
    bool ok = true;
    for (const G& g : kGroups) {
        Stmt st(db, "INSERT INTO groups(id,name,parent_id,nature,reserved) VALUES(?1,?2,?3,?4,1)");
        st.bind(1, QString::fromLatin1(g.id)).bind(2, QString::fromUtf8(g.name));
        if (g.parent) st.bind(3, QString::fromLatin1(g.parent)); else st.bindNull(3);
        st.bind(4, QString::fromLatin1(g.nature));
        if (!st.run()) { if (err) *err = st.error(); ok = false; break; }
    }
    if (ok) {
        Stmt st(db, "INSERT INTO ledgers(id,name,group_id,reserved) VALUES('led.cash','Cash','grp.cash',1)");
        if (!st.run()) { if (err) *err = st.error(); ok = false; }
    }
    struct Duty { const char* id; const char* name; const char* kind; const char* dir; };
    static const Duty kDuties[] = {
        {"led.out_cgst", "Output CGST", "CGST", "Output"}, {"led.out_sgst", "Output SGST", "SGST", "Output"},
        {"led.out_igst", "Output IGST", "IGST", "Output"}, {"led.in_cgst", "Input CGST", "CGST", "Input"},
        {"led.in_sgst", "Input SGST", "SGST", "Input"},    {"led.in_igst", "Input IGST", "IGST", "Input"},
    };
    for (const Duty& d : kDuties) {
        if (!ok) break;
        Stmt st(db, "INSERT INTO ledgers(id,name,group_id,reserved,tax_kind,tax_dir) VALUES(?1,?2,'grp.taxes',1,?3,?4)");
        st.bind(1, QString::fromLatin1(d.id)).bind(2, QString::fromLatin1(d.name))
          .bind(3, QString::fromLatin1(d.kind)).bind(4, QString::fromLatin1(d.dir));
        if (!st.run()) { if (err) *err = st.error(); ok = false; }
    }
    if (ok) return db.commit(err);
    db.rollback();
    return false;
}

} // namespace storage::masters
