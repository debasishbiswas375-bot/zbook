#include "storage/VouchersSchema.h"

namespace storage::vouchers {

namespace {
struct Step { int version; const char* sql; };

// Same rule as masters: add new steps at the end, never edit an old one.
const Step kSteps[] = {
    {1, R"(
        CREATE TABLE vouchers(
            id        TEXT PRIMARY KEY,
            type      TEXT NOT NULL CHECK(type IN ('Contra','Payment','Receipt','Journal','Sales','Purchase')),
            number    INTEGER NOT NULL CHECK(number > 0),
            date      TEXT NOT NULL,
            narration TEXT NOT NULL DEFAULT '',
            UNIQUE(type, number)
        );
        CREATE TABLE entries(
            voucher_id   TEXT NOT NULL REFERENCES vouchers(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            ledger_id    TEXT NOT NULL,          -- points into masters.zdb (a different file, so no FK)
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_debit     INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        CREATE INDEX idx_vouchers_date ON vouchers(date);
        CREATE INDEX idx_entries_ledger ON entries(ledger_id);
    )"},
    {2, R"(
        CREATE TABLE vouchers_new(
            id          TEXT PRIMARY KEY,
            type        TEXT NOT NULL CHECK(type IN ('Contra','Payment','Receipt','Journal','Sales','Purchase','CreditNote','DebitNote')),
            number      INTEGER NOT NULL CHECK(number > 0),
            date        TEXT NOT NULL,
            narration   TEXT NOT NULL DEFAULT '',
            supply_type TEXT NOT NULL DEFAULT '',
            ref_no      TEXT NOT NULL DEFAULT '',
            ref_date    TEXT NOT NULL DEFAULT '',
            bank_date   TEXT NOT NULL DEFAULT '',
            UNIQUE(type, number)
        );
        INSERT INTO vouchers_new(id,type,number,date,narration)
            SELECT id,type,number,date,narration FROM vouchers;
        CREATE TABLE entries_new(
            voucher_id   TEXT NOT NULL REFERENCES vouchers_new(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            ledger_id    TEXT NOT NULL,
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_debit     INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        INSERT INTO entries_new(voucher_id,line_no,ledger_id,amount_paise,is_debit)
            SELECT voucher_id,line_no,ledger_id,amount_paise,is_debit FROM entries;
        DROP TABLE entries;
        DROP TABLE vouchers;
        ALTER TABLE vouchers_new RENAME TO vouchers;
        ALTER TABLE entries_new RENAME TO entries;
        CREATE INDEX idx_vouchers_date ON vouchers(date);
        CREATE INDEX idx_entries_ledger ON entries(ledger_id);

        CREATE TABLE inventory_entries(
            voucher_id   TEXT NOT NULL REFERENCES vouchers(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            item_id      TEXT NOT NULL,
            qty_milli    INTEGER NOT NULL CHECK(qty_milli > 0),
            rate_paise   INTEGER NOT NULL CHECK(rate_paise >= 0),
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_inward    INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        CREATE INDEX idx_inv_item ON inventory_entries(item_id);

        CREATE TABLE bill_allocs(
            voucher_id   TEXT NOT NULL REFERENCES vouchers(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            ledger_id    TEXT NOT NULL,
            ref_type     TEXT NOT NULL,
            ref_name     TEXT NOT NULL,
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_debit     INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        CREATE INDEX idx_bill_ledger ON bill_allocs(ledger_id, ref_name);
    )"},
};
}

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

} // namespace storage::vouchers
