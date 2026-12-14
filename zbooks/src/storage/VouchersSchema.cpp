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
    {3, R"(
        ALTER TABLE vouchers ADD COLUMN place_of_supply TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN irn             TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN ack_no          TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN ack_date        TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN ewb_no          TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN ewb_date        TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN vehicle_no      TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN transporter     TEXT NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN distance_km     INTEGER NOT NULL DEFAULT 0;
    )"},
    {4, R"(
        CREATE TABLE vouchers_v4(
            id              TEXT PRIMARY KEY,
            type            TEXT NOT NULL CHECK(type IN ('Contra','Payment','Receipt','Journal','Sales','Purchase','CreditNote','DebitNote','SalesOrder','PurchaseOrder','DeliveryNote','ReceiptNote','StockJournal','PhysicalStock')),
            number          INTEGER NOT NULL CHECK(number > 0),
            date            TEXT NOT NULL,
            narration       TEXT NOT NULL DEFAULT '',
            supply_type     TEXT NOT NULL DEFAULT '',
            ref_no          TEXT NOT NULL DEFAULT '',
            ref_date        TEXT NOT NULL DEFAULT '',
            bank_date       TEXT NOT NULL DEFAULT '',
            place_of_supply TEXT NOT NULL DEFAULT '',
            irn             TEXT NOT NULL DEFAULT '',
            ack_no          TEXT NOT NULL DEFAULT '',
            ack_date        TEXT NOT NULL DEFAULT '',
            ewb_no          TEXT NOT NULL DEFAULT '',
            ewb_date        TEXT NOT NULL DEFAULT '',
            vehicle_no      TEXT NOT NULL DEFAULT '',
            transporter     TEXT NOT NULL DEFAULT '',
            distance_km     INTEGER NOT NULL DEFAULT 0,
            UNIQUE(type, number)
        );
        INSERT INTO vouchers_v4 SELECT * FROM vouchers;

        CREATE TABLE entries_v4(
            voucher_id   TEXT NOT NULL REFERENCES vouchers_v4(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            ledger_id    TEXT NOT NULL,
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_debit     INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        INSERT INTO entries_v4 SELECT * FROM entries;

        CREATE TABLE inv_v4(
            voucher_id   TEXT NOT NULL REFERENCES vouchers_v4(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            item_id      TEXT NOT NULL,
            qty_milli    INTEGER NOT NULL CHECK(qty_milli > 0),
            rate_paise   INTEGER NOT NULL CHECK(rate_paise >= 0),
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_inward    INTEGER NOT NULL,
            godown_id    TEXT NOT NULL DEFAULT 'godown.main',
            batch_no     TEXT NOT NULL DEFAULT '',
            expiry_date  TEXT NOT NULL DEFAULT '',
            PRIMARY KEY(voucher_id, line_no)
        );
        INSERT INTO inv_v4(voucher_id,line_no,item_id,qty_milli,rate_paise,amount_paise,is_inward)
            SELECT voucher_id,line_no,item_id,qty_milli,rate_paise,amount_paise,is_inward FROM inventory_entries;

        CREATE TABLE bills_v4(
            voucher_id   TEXT NOT NULL REFERENCES vouchers_v4(id) ON DELETE CASCADE,
            line_no      INTEGER NOT NULL,
            ledger_id    TEXT NOT NULL,
            ref_type     TEXT NOT NULL,
            ref_name     TEXT NOT NULL,
            amount_paise INTEGER NOT NULL CHECK(amount_paise > 0),
            is_debit     INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        INSERT INTO bills_v4 SELECT * FROM bill_allocs;

        DROP TABLE bill_allocs;
        DROP TABLE inventory_entries;
        DROP TABLE entries;
        DROP TABLE vouchers;

        ALTER TABLE vouchers_v4 RENAME TO vouchers;
        ALTER TABLE entries_v4 RENAME TO entries;
        ALTER TABLE inv_v4 RENAME TO inventory_entries;
        ALTER TABLE bills_v4 RENAME TO bill_allocs;

        CREATE INDEX idx_vouchers_date ON vouchers(date);
        CREATE INDEX idx_entries_ledger ON entries(ledger_id);
        CREATE INDEX idx_inv_item ON inventory_entries(item_id);
        CREATE INDEX idx_bill_ledger ON bill_allocs(ledger_id, ref_name);

        CREATE TABLE cost_allocs(
            voucher_id     TEXT NOT NULL REFERENCES vouchers(id) ON DELETE CASCADE,
            line_no        INTEGER NOT NULL,
            ledger_id      TEXT NOT NULL,
            cost_centre_id TEXT NOT NULL,
            amount_paise   INTEGER NOT NULL CHECK(amount_paise > 0),
            is_debit       INTEGER NOT NULL,
            PRIMARY KEY(voucher_id, line_no)
        );
        CREATE INDEX idx_cost_centre ON cost_allocs(cost_centre_id);

        CREATE TABLE payslips(
            id           TEXT PRIMARY KEY,
            employee_id  TEXT NOT NULL,
            month_ym     TEXT NOT NULL,
            days_worked  INTEGER NOT NULL,
            total_days   INTEGER NOT NULL,
            basic_paise  INTEGER NOT NULL,
            hra_paise    INTEGER NOT NULL,
            allow_paise  INTEGER NOT NULL,
            pf_paise     INTEGER NOT NULL,
            pt_paise     INTEGER NOT NULL,
            tds_paise    INTEGER NOT NULL,
            UNIQUE(employee_id, month_ym)
        );
    )"},
    {5, R"(
        ALTER TABLE vouchers ADD COLUMN sub_supply_type  INTEGER NOT NULL DEFAULT 1;
        ALTER TABLE vouchers ADD COLUMN trans_mode       TEXT    NOT NULL DEFAULT '1';
        ALTER TABLE vouchers ADD COLUMN vehicle_type     TEXT    NOT NULL DEFAULT 'R';
        ALTER TABLE vouchers ADD COLUMN transporter_id   TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN trans_doc_no     TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN trans_doc_date   TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN ewb_valid_upto   TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN from_pincode     TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN to_pincode       TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN signed_qr_code   TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN einv_status      TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN ewb_status       TEXT    NOT NULL DEFAULT '';
        ALTER TABLE vouchers ADD COLUMN is_reverse_charge INTEGER NOT NULL DEFAULT 0;
        ALTER TABLE vouchers ADD COLUMN itc_eligibility  TEXT    NOT NULL DEFAULT 'Eligible';
        ALTER TABLE vouchers ADD COLUMN itc_claim_period TEXT    NOT NULL DEFAULT '';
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
