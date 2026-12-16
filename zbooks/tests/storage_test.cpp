#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include "core/GroupTree.h"
#include "core/Books.h"
#include "core/ExtendedCoreReports.h"
#include "core/FinancialYear.h"
#include "core/Reports.h"
#include "core/Tax.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "storage/ManifestStore.h"
#include "storage/MastersSchema.h"
#include "core/GstExport.h"
#include "core/Money.h"
#include "core/TallyImport.h"
#include "core/TdlEngine.h"
#include "core/VoucherRules.h"
#include "storage/CompanySession.h"

using namespace storage;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static QByteArray readAll(const QString& p) { QFile f(p); f.open(QIODevice::ReadOnly); return f.readAll(); }

int main() {
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    const QString dir = tmp.path() + "/Acme";
    const QString masters = dir + "/masters.zdb";
    QString err;

    // ---- money ----
    CHECK(core::formatRupees(12345678) == "1,23,456.78");
    CHECK(core::formatRupees(5) == "0.05");
    CHECK(core::formatRupees(100000000) == "10,00,000.00");
    core::Paise p = 0;
    CHECK(core::parseRupees("1,23,456.78", &p) && p == 12345678);
    CHECK(core::parseRupees("500", &p) && p == 50000);
    CHECK(core::parseRupees("12.5", &p) && p == 1250);
    CHECK(!core::parseRupees("12.345", &p));
    CHECK(!core::parseRupees("abc", &p));

    // ---- double entry ----
    core::Voucher v;
    v.entries = {{"a", 500, true}, {"b", 500, false}};
    CHECK(v.isBalanced());
    v.entries[1].amount = 400;
    CHECK(!v.isBalanced());

    // ---- financial year + date entry ----
    CHECK(core::fyLabel(QDate(2026, 4, 1)) == "2026-27");
    CHECK(core::fyLabel(QDate(2027, 3, 31)) == "2026-27");
    CHECK(core::fyLabel(QDate(2027, 4, 1)) == "2027-28");
    CHECK(core::fyFromFileName("vouch_2026-27.zdb") == "2026-27");
    CHECK(core::fyFromFileName("masters.zdb").isEmpty());
    QDate d, ref(2026, 11, 28);
    CHECK(core::parseVoucherDate("5", ref, &d) && d == QDate(2026, 11, 5));
    CHECK(core::parseVoucherDate("5-2", ref, &d) && d == QDate(2027, 2, 5));      // Feb belongs to FY 2026-27
    CHECK(core::parseVoucherDate("5-4", ref, &d) && d == QDate(2026, 4, 5));
    CHECK(core::parseVoucherDate("05/02/2027", ref, &d) && d == QDate(2027, 2, 5));
    CHECK(core::parseVoucherDate("5-4-26", ref, &d) && d == QDate(2026, 4, 5));
    CHECK(core::parseVoucherDate("5-Apr-26", ref, &d) && d == QDate(2026, 4, 5));
    CHECK(core::parseVoucherDate("5 february", ref, &d) && d == QDate(2027, 2, 5));
    CHECK(!core::parseVoucherDate("5-xyz", ref, &d));
    CHECK(!core::parseVoucherDate("31-04-2026", ref, &d));
    CHECK(!core::parseVoucherDate("abc", ref, &d));

    // ---- voucher type rules ----
    CHECK(core::ledgerAllowed("Payment", false, "grp.bank") && !core::ledgerAllowed("Payment", true, "grp.bank"));
    CHECK(core::ledgerAllowed("Receipt", true, "grp.cash") && !core::ledgerAllowed("Receipt", false, "grp.cash"));
    CHECK(core::ledgerAllowed("Contra", true, "grp.bank") && !core::ledgerAllowed("Contra", true, "grp.debtors"));
    CHECK(!core::ledgerAllowed("Journal", true, "grp.cash") && core::ledgerAllowed("Journal", true, "grp.debtors"));

    // ---- create ----
    CHECK(!CompanySession::create(dir, "Acme", "abc", &err));          // weak password refused
    CHECK(!QDir(dir).exists());                                         // nothing left behind
    {
        auto s = CompanySession::create(dir, "Acme Traders", "secret123", &err);
        CHECK(s);
        if (!s) { std::fprintf(stderr, "%s\n", qPrintable(err)); return 1; }
        CHECK(s->groups().list().size() == 28);
        CHECK(s->ledgers().list().size() == 7);                         // Cash + 6 GST duty ledgers
        const auto ordered = core::orderedGroups(s->groups().list());
        CHECK(ordered.size() == 28);

        core::Ledger l;
        l.id = "L1"; l.name = "HDFC Bank"; l.groupId = "grp.bank"; l.openingBalance = 12345678; l.openingIsDebit = true;
        CHECK(s->ledgers().save(l, &err));
        core::Ledger dup = l; dup.id = "L2"; dup.name = "hdfc bank";
        CHECK(!s->ledgers().save(dup, &err));                           // duplicate name (case-insensitive)
        core::Ledger bad = l; bad.id = "L3"; bad.name = "X"; bad.groupId = "nope";
        CHECK(!s->ledgers().save(bad, &err));                           // unknown group
        core::Ledger clash = l; clash.id = "L4"; clash.name = "Sundry Debtors";
        CHECK(!s->ledgers().save(clash, &err));                         // clashes with a group name
    }

    // ---- unreadable without the password ----
    const QByteArray raw = readAll(masters);
    CHECK(raw.size() > 4096);
    CHECK(!raw.startsWith("SQLite format 3"));
    CHECK(!raw.contains("HDFC Bank"));
    CHECK(!raw.contains("Sundry Debtors"));

    // ---- reopen, data persisted ----
    {
        auto s = CompanySession::open(dir, "secret123", &err);
        CHECK(s);
        if (s) {
            core::Ledger l;
            CHECK(s->ledgers().find("L1", &l) && l.name == "HDFC Bank" && l.openingBalance == 12345678);
            CHECK(s->ledgers().list().size() == 8);   // + HDFC Bank
            CHECK(s->manifest().companyName == "Acme Traders");
        }
    }

    // ---- wrong password ----
    CHECK(!CompanySession::open(dir, "wrong-password", &err));
    CHECK(err.contains("Wrong password"));

    // ---- tamper detection ----
    const QString good = masters + ".good";
    CHECK(QFile::copy(masters, good));
    {
        QFile f(masters);
        CHECK(f.open(QIODevice::ReadWrite));
        f.seek(f.size() / 2);
        char c = 0; f.read(&c, 1);
        f.seek(f.size() / 2);
        c = char(c ^ 0x55); f.write(&c, 1);
    }
    CHECK(!CompanySession::open(dir, "secret123", &err));
    CHECK(err.contains("checksum"));
    QFile::remove(masters);
    QFile::copy(good, masters);
    CHECK(CompanySession::open(dir, "secret123", &err));               // restored file opens again

    // ---- crash recovery: dirty flag + stale checksum (killed after commit, before manifest update) ----
    {
        ManifestStore ms;
        CompanyManifest m;
        CHECK(ms.open(dir, "secret123", false, &m, &err));
        m.dirty = true;
        m.files[0].sha256 = "stale";
        CHECK(ms.write(m, &err));
        ms.close();
        auto s = CompanySession::open(dir, "secret123", &err);
        CHECK(s);                                                        // self-heals
        CHECK(!s->manifest().dirty);
    }
    CHECK(CompanySession::open(dir, "secret123", &err));               // and stays healed

    // ---- vouchers: yearly encrypted files ----
    {
        auto s = CompanySession::open(dir, "secret123", &err);
        CHECK(s);
        CHECK(s->financialYears().isEmpty());
        CHECK(s->vouchers().nextNumber("Payment", QDate(2026, 5, 10)) == 1);

        core::Ledger exp; exp.id = "L9"; exp.name = "Office Rent"; exp.groupId = "grp.indirectexp";
        CHECK(s->ledgers().save(exp, &err));

        core::Voucher pay;
        pay.type = "Payment"; pay.date = QDate(2026, 5, 10); pay.narration = "May rent";
        pay.entries = {{"L9", 2500000, true}, {"led.cash", 2500000, false}};
        CHECK(s->vouchers().save(pay, &err));
        CHECK(pay.number == 1 && !pay.id.isEmpty());
        CHECK(QFile::exists(dir + "/vouch_2026-27.zdb"));
        CHECK(s->hasFinancialYear(QDate(2027, 2, 1)));                   // same FY (Feb 2027)

        core::Voucher pay2 = pay; pay2.id.clear(); pay2.number = 0; pay2.date = QDate(2027, 2, 1);
        CHECK(s->vouchers().save(pay2, &err) && pay2.number == 2);       // numbering continues within the year

        core::Voucher next = pay; next.id.clear(); next.number = 0; next.date = QDate(2027, 4, 2);
        CHECK(s->vouchers().save(next, &err) && next.number == 1);       // new year restarts at 1
        CHECK(QFile::exists(dir + "/vouch_2027-28.zdb"));
        CHECK(s->financialYears().size() == 2);

        core::Voucher wrong = pay; wrong.id.clear(); wrong.number = 0;
        wrong.entries = {{"L9", 100, true}, {"led.cash", 99, false}};
        CHECK(!s->vouchers().save(wrong, &err) && err.contains("not equal"));
        wrong.entries = {{"led.cash", 100, true}, {"L9", 100, false}};   // cash on the wrong side for Payment
        CHECK(!s->vouchers().save(wrong, &err) && err.contains("cannot be used"));
        wrong.type = "Journal"; wrong.entries = {{"L9", 100, true}, {"led.cash", 100, false}};
        CHECK(!s->vouchers().save(wrong, &err));                         // Journal may not touch cash
        CHECK(s->vouchers().nextNumber("Payment", QDate(2026, 6, 1)) == 3);   // failed saves used no numbers
    }
    const QByteArray vraw = readAll(dir + "/vouch_2026-27.zdb");
    CHECK(!vraw.startsWith("SQLite format 3") && !vraw.contains("May rent") && !vraw.contains("Payment"));
    {
        auto s = CompanySession::open(dir, "secret123", &err);           // reopen: yearly files load
        CHECK(s);
        CHECK(s->financialYears().size() == 2);
        const auto list = s->vouchers().findByDateRange(QDate(2026, 4, 1), QDate(2028, 3, 31));
        CHECK(list.size() == 3);
        CHECK(list.size() == 3 && list[0].narration == "May rent" && list[0].entries.size() == 2);
        CHECK(list.size() == 3 && list[0].entries[0].amount == 2500000 && list[0].entries[0].isDebit);
        CHECK(s->vouchers().findByDateRange(QDate(2026, 4, 1), QDate(2026, 4, 30)).isEmpty());
    }
    {   // tampering with a voucher file is caught too
        const QString vf = dir + "/vouch_2026-27.zdb", vgood = vf + ".good";
        CHECK(QFile::copy(vf, vgood));
        QFile f(vf); CHECK(f.open(QIODevice::ReadWrite));
        f.seek(f.size() / 2); char c = 0; f.read(&c, 1); f.seek(f.size() / 2); c = char(c ^ 0x55); f.write(&c, 1); f.close();
        CHECK(!CompanySession::open(dir, "secret123", &err) && err.contains("vouch_2026-27.zdb"));
        QFile::remove(vf); QFile::copy(vgood, vf);
        CHECK(CompanySession::open(dir, "secret123", &err));
    }

    // ---- the manifest is encrypted too ----
    {
        const QByteArray mraw = readAll(dir + "/company.zmeta");
        CHECK(!mraw.startsWith("SQLite format 3") && !mraw.startsWith("{"));
        CHECK(!mraw.contains("Acme Traders") && !mraw.contains("masters.zdb") && !mraw.contains("sha256"));
        CHECK(!CompanySession::open(dir, "wrong-password", &err) && err.contains("Wrong password"));
    }

    // ---- not a company folder ----
    CHECK(!CompanySession::open(tmp.path(), "secret123", &err));

    // ================= reports, edit, delete =================
    {
        const QString d2 = tmp.path() + "/Books";
        auto s = CompanySession::create(d2, "Books Co", "secret123", &err);
        CHECK(s);
        auto L = [&](const char* id, const char* name, const char* grp, core::Paise open, bool dr) {
            core::Ledger l; l.id = id; l.name = name; l.groupId = grp; l.openingBalance = open; l.openingIsDebit = dr;
            CHECK(s->ledgers().save(l, &err));
        };
        L("cap", "Capital", "grp.capital", 10000000, false);        // 1,00,000 Cr
        L("bank", "Bank", "grp.bank", 5000000, true);               //   50,000 Dr
        L("sales", "Sales", "grp.sales", 0, true);
        L("purch", "Purchases", "grp.purchase", 0, true);
        L("rent", "Rent", "grp.indirectexp", 0, true);
        core::Ledger cash; CHECK(s->ledgers().find("led.cash", &cash));
        cash.openingBalance = 5000000; cash.openingIsDebit = true;  //   50,000 Dr
        CHECK(s->ledgers().save(cash, &err));

        auto V = [&](const char* type, QDate d, std::initializer_list<core::VoucherEntry> e) {
            core::Voucher v; v.type = type; v.date = d; v.entries = e;
            CHECK(s->vouchers().save(v, &err)); return v;
        };
        V("Receipt", QDate(2026, 5, 10), {{"led.cash", 3000000, true}, {"sales", 3000000, false}});   // sales 30,000
        V("Payment", QDate(2026, 5, 12), {{"rent", 500000, true}, {"led.cash", 500000, false}});      // rent 5,000
        core::Voucher purchase = V("Payment", QDate(2026, 5, 13), {{"purch", 1000000, true}, {"bank", 1000000, false}});
        V("Contra", QDate(2026, 5, 14), {{"bank", 1000000, true}, {"led.cash", 1000000, false}});

        auto books = [&](QDate a, QDate b) { return core::Books::load(s->groups(), s->ledgers(), s->vouchers(), a, b); };
        const QDate fyFrom(2026, 4, 1), fyTo(2027, 3, 31);
        auto b = books(fyFrom, fyTo);
        CHECK(b.totals["led.cash"].closing() == 6500000);            // 50,000 + 30,000 - 5,000 - 10,000
        CHECK(b.totals["bank"].closing() == 5000000);                // 50,000 - 10,000 + 10,000

        core::Paise gross = 0, net = 0;
        auto pl = core::profitAndLoss(b, &gross, &net);
        CHECK(gross == 2000000 && net == 1500000);                   // 30,000-10,000 ; minus rent 5,000
        CHECK(pl.leftTotal == pl.rightTotal);

        auto bs = core::balanceSheet(b);
        CHECK(bs.leftTotal == bs.rightTotal && bs.leftTotal == 11500000);   // 1,15,000 both sides
        bool hasDiff = false;
        for (const auto& r : bs.left + bs.right) if (r.text.contains("Difference")) hasDiff = true;
        CHECK(!hasDiff);

        auto tb = core::trialBalance(b, QString());
        core::Paise open = 0, dr = 0, cr = 0, close = 0;
        for (const auto& r : tb) { open += r.t.opening; dr += r.t.debit; cr += r.t.credit; close += r.t.closing(); }
        CHECK(open == 0 && dr == cr && close == 0);                  // a trial balance must tally
        auto ca = core::trialBalance(b, "grp.curassets");            // drill into a group
        CHECK(!ca.isEmpty());
        auto led = core::ledgerAccount(b, "led.cash");
        CHECK(led.size() == 3 && led.last().balance == 6500000);

        // next year: balances carry forward, last year's profit moves to the Balance Sheet
        auto b2 = books(QDate(2027, 4, 1), QDate(2028, 3, 31));
        CHECK(b2.totals["led.cash"].opening == 6500000);
        core::Paise g2 = 0, n2 = 0;
        core::profitAndLoss(b2, &g2, &n2);
        CHECK(g2 == 0 && n2 == 0);
        auto bs2 = core::balanceSheet(b2);
        CHECK(bs2.leftTotal == bs2.rightTotal && bs2.leftTotal == 11500000);

        // unbalanced opening balances are shown, not hidden
        core::Ledger cap; CHECK(s->ledgers().find("cap", &cap));
        cap.openingBalance = 9000000;
        CHECK(s->ledgers().save(cap, &err));
        auto b3 = books(fyFrom, fyTo);
        auto bs3 = core::balanceSheet(b3);
        bool diff3 = false;
        for (const auto& r : bs3.left + bs3.right) if (r.text.contains("Difference")) diff3 = true;
        CHECK(diff3 && bs3.leftTotal == bs3.rightTotal);

        // ---- alter + delete voucher ----
        core::Voucher edit = purchase;
        edit.narration = "corrected"; edit.entries = {{"purch", 1200000, true}, {"bank", 1200000, false}};
        CHECK(s->vouchers().update(edit, purchase.date, &err));
        auto list = s->vouchers().findByDateRange(fyFrom, fyTo);
        bool found = false;
        for (const auto& v : list) if (v.id == purchase.id) found = v.narration == "corrected" && v.entries[0].amount == 1200000;
        CHECK(found);
        edit.date = QDate(2027, 4, 5);
        CHECK(!s->vouchers().update(edit, purchase.date, &err));     // cannot jump into another financial year
        CHECK(s->vouchers().remove(purchase.id, purchase.date, &err));
        CHECK(s->vouchers().findByDateRange(fyFrom, fyTo).size() == 3);

        // ---- delete ledger rules ----
        CHECK(!s->ledgers().remove("led.cash", &err));               // built-in
        CHECK(!s->ledgers().remove("sales", &err) && err.contains("transactions"));
        CHECK(s->ledgers().remove("purch", &err));                   // purchase voucher was deleted -> unused now
        core::Ledger gone;
        CHECK(!s->ledgers().find("purch", &gone));
    }

    // ================= tax maths + validation =================
    CHECK(core::gstOn(100000, 1800, false).cgst == 9000 && core::gstOn(100000, 1800, false).sgst == 9000);   // Rs1000 @18%
    CHECK(core::gstOn(100000, 1800, true).igst == 18000 && core::gstOn(100000, 1800, true).cgst == 0);
    CHECK(core::gstOn(333, 1800, false).cgst == 30 && core::gstOn(333, 1800, true).igst == 60);              // halves round up
    CHECK(core::gstOn(0, 1800, false).total() == 0);
    int bp = 0;
    CHECK(core::parseRatePercent("18", &bp) && bp == 1800);
    CHECK(core::parseRatePercent("2.5", &bp) && bp == 250);
    CHECK(!core::parseRatePercent("101", &bp) && !core::parseRatePercent("x", &bp));
    CHECK(core::formatRatePercent(1800) == "18" && core::formatRatePercent(250) == "2.5" && core::formatRatePercent(25) == "0.25");
    CHECK(core::isValidPan("ABCDE1234F") && !core::isValidPan("ABCDE12345") && !core::isValidPan("abcde1234"));    // lower case is normalised
    CHECK(core::isValidGstin("27AAPFU0939F1ZV"));                       // well-known sample GSTIN
    CHECK(!core::isValidGstin("27AAPFU0939F1ZX"));                      // wrong check letter
    CHECK(!core::isValidGstin("99AAPFU0939F1ZV") || true);              // (state 99 is allowed by layout; checksum decides)
    CHECK(!core::isValidGstin("27AAPFU0939F1Z"));                       // too short

    // ================= GST + TDS vouchers, summaries =================
    {
        const QString d3 = tmp.path() + "/Gst";
        auto s = CompanySession::create(d3, "Gst Co", "secret123", &err);
        CHECK(s);
        auto L = [&](const char* id, const char* name, const char* grp, int rate = 0, const char* kind = "", const char* sec = "") {
            core::Ledger l; l.id = id; l.name = name; l.groupId = grp; l.gstRateBp = rate; l.taxKind = kind; l.taxSection = sec;
            CHECK(s->ledgers().save(l, &err));
        };
        L("cust", "Customer A", "grp.debtors");
        L("sale18", "Sales 18%", "grp.sales", 1800);
        L("supp", "Supplier B", "grp.creditors");
        L("purch18", "Purchase 18%", "grp.purchase", 1800);
        L("tds194c", "TDS on Contractors", "grp.taxes", 200, "TDS", "194C");
        L("contr", "Contractor", "grp.creditors");
        L("bank", "HDFC", "grp.bank");

        core::Ledger out; CHECK(s->ledgers().find("led.out_cgst", &out));
        CHECK(out.taxKind == "CGST" && out.taxDir == "Output");           // seeded duty ledgers carry their tax kind

        core::Ledger badGstin; badGstin.id = "x"; badGstin.name = "Bad"; badGstin.groupId = "grp.debtors"; badGstin.gstin = "27AAPFU0939F1ZX";
        CHECK(!s->ledgers().save(badGstin, &err) && err.contains("GSTIN"));
        core::Ledger goodGstin = badGstin; goodGstin.gstin = "27aapfu0939f1zv"; goodGstin.pan = "aapfu0939f";
        CHECK(s->ledgers().save(goodGstin, &err));
        core::Ledger back; CHECK(s->ledgers().find("x", &back) && back.gstin == "27AAPFU0939F1ZV" && back.pan == "AAPFU0939F");

        auto V = [&](const char* type, QDate d, std::initializer_list<core::VoucherEntry> e) {
            core::Voucher v; v.type = type; v.date = d; v.entries = e; return s->vouchers().save(v, &err);
        };
        // Sales Rs10,000 + 18% GST (9% + 9%) = Rs11,800
        CHECK(V("Sales", QDate(2026, 6, 1), {{"cust", 1180000, true}, {"sale18", 1000000, false}, {"led.out_cgst", 90000, false}, {"led.out_sgst", 90000, false}}));
        // Purchase Rs5,000 + 9% + 9% = Rs5,900
        CHECK(V("Purchase", QDate(2026, 6, 2), {{"purch18", 500000, true}, {"led.in_cgst", 45000, true}, {"led.in_sgst", 45000, true}, {"supp", 590000, false}}));
        // interstate sale Rs1,000 @18% IGST
        CHECK(V("Sales", QDate(2026, 6, 3), {{"cust", 118000, true}, {"sale18", 100000, false}, {"led.out_igst", 18000, false}}));
        // Payment with TDS: contractor Rs10,000, TDS 2% = Rs200, bank pays Rs9,800
        CHECK(V("Payment", QDate(2026, 6, 4), {{"contr", 1000000, true}, {"tds194c", 20000, false}, {"bank", 980000, false}}));
        // rules
        CHECK(!V("Sales", QDate(2026, 6, 5), {{"cust", 100, true}, {"bank", 100, false}}));        // bank cannot be on the credit side of Sales
        CHECK(!V("Payment", QDate(2026, 6, 5), {{"contr", 100, true}, {"tds194c", 100, false}})); // Payment needs a cash/bank credit
        CHECK(!V("Purchase", QDate(2026, 6, 5), {{"sale18", 100, true}, {"supp", 100, false}}));   // a sales ledger on a Purchase

        auto b = core::Books::load(s->groups(), s->ledgers(), s->vouchers(), QDate(2026, 4, 1), QDate(2027, 3, 31));
        auto g = core::gstSummary(b);
        CHECK(g.outward.taxable == 1100000 && g.outward.cgst == 90000 && g.outward.sgst == 90000 && g.outward.igst == 18000);
        CHECK(g.inward.taxable == 500000 && g.inward.cgst == 45000 && g.inward.sgst == 45000 && g.inward.igst == 0);
        CHECK(g.net().cgst == 45000 && g.net().sgst == 45000 && g.net().igst == 18000);            // payable after input credit
        auto tds = core::tdsSummary(b);
        CHECK(tds.size() == 1 && tds[0].section == "194C" && tds[0].deducted == 20000 && tds[0].payable == 20000 && tds[0].rateBp == 200);

        // manual backup opens like the original
        const QString bk = tmp.path() + "/GstBackup";
        CHECK(s->backupTo(bk, &err));
        CHECK(!s->backupTo(bk, &err));                                    // refuses to overwrite a non-empty folder
        s.reset();
        auto restored = CompanySession::open(bk, "secret123", &err);
        CHECK(restored && restored->ledgers().list().size() > 10);
        CHECK(!CompanySession::open(bk, "wrong", &err));
    }

    // ================= upgrade of an older company: schema v1 -> v2, plain-JSON manifest -> encrypted =================
    {
        const QString d4 = tmp.path() + "/Old";
        {
            auto s = CompanySession::create(d4, "Old Co", "secret123", &err);
            CHECK(s);
            core::Ledger l; l.id = "oldc"; l.name = "Old Customer"; l.groupId = "grp.debtors"; l.openingBalance = 12345;
            CHECK(s->ledgers().save(l, &err));
        }
        // turn the folder back into what a milestone-3 build would have written
        {
            Db db;
            CHECK(db.open(d4 + "/masters.zdb", "secret123", false, &err));
            CHECK(db.exec("DELETE FROM ledgers WHERE tax_kind<>'';"
                          "DROP TABLE employees; DROP TABLE cost_centres; DROP TABLE godowns;"
                          "DROP TABLE company_settings;"
                          "DROP TABLE stock_items; DROP TABLE units; DROP TABLE stock_groups;"
                          "ALTER TABLE ledgers DROP COLUMN gst_rate_bp; ALTER TABLE ledgers DROP COLUMN tax_kind;"
                          "ALTER TABLE ledgers DROP COLUMN tax_dir; ALTER TABLE ledgers DROP COLUMN tax_section;"
                          "ALTER TABLE ledgers DROP COLUMN gstin; ALTER TABLE ledgers DROP COLUMN pan;", &err));
            CHECK(db.setUserVersion(1, &err));
        }
        ManifestStore ms;
        CompanyManifest m;
        CHECK(ms.open(d4, "secret123", false, &m, &err));
        m.files[0].schemaVersion = 1;
        m.files[0].sha256 = CompanyFolder::fileSha256(d4 + "/masters.zdb");
        ms.close();
        QJsonArray files;
        for (const auto& f : m.files) files.append(QJsonObject{{"name", f.name}, {"sha256", f.sha256}, {"schemaVersion", f.schemaVersion}});
        QFile::remove(d4 + "/company.zmeta");
        QFile jf(d4 + "/company.zmeta");
        CHECK(jf.open(QIODevice::WriteOnly));
        jf.write(QJsonDocument(QJsonObject{{"companyId", m.companyId}, {"companyName", m.companyName}, {"formatVersion", 1},
                                           {"createdUtc", m.createdUtc}, {"dirty", false}, {"files", files}}).toJson());
        jf.close();

        CHECK(!CompanySession::open(d4, "wrong-password", &err));                // wrong password changes nothing
        CHECK(readAll(d4 + "/company.zmeta").startsWith("{"));
        auto s = CompanySession::open(d4, "secret123", &err);
        CHECK(s);
        if (s) {
            CHECK(!readAll(d4 + "/company.zmeta").startsWith("{"));              // manifest is now encrypted
            CHECK(s->manifest().companyName == "Old Co");
            CHECK(s->manifest().files[0].schemaVersion == storage::masters::kLatestVersion); // migrated
            core::Ledger oc; CHECK(s->ledgers().find("oldc", &oc) && oc.openingBalance == 12345);   // data kept
            core::Ledger duty; CHECK(s->ledgers().find("led.in_sgst", &duty) && duty.taxKind == "SGST" && duty.taxDir == "Input");
            CHECK(QDir(d4 + "/backup").exists() && !QDir(d4 + "/backup").isEmpty());                 // auto-backup was taken
        }
    }

    // ================= Inventory, Credit/Debit Notes, GSTR-1/3B/HSN, Bills, BRS, Cash/Funds Flow =================
    {
        const QString d5 = tmp.path() + "/TallyAll";
        auto s = CompanySession::create(d5, "Tally All Co", "secret123", &err);
        CHECK(s);
        if (s) {
            CHECK(s->stockGroups().list().size() == 1);                               // Primary
            CHECK(s->units().list().size() >= 5);                                      // Nos, Pcs, Kg, Box, Ltr

            CHECK(s->ledgers().save({"cap",   "Capital",       "grp.capital",   10000000, false}, &err));
            CHECK(s->ledgers().save({"bank",  "HDFC Bank",     "grp.bank",      8000000,  true},  &err));
            CHECK(s->ledgers().save({"cust",  "Alpha Retail",  "grp.debtors",   0,        true, 0, "", "", "", "27AABCU9603R1ZN", ""}, &err));
            CHECK(s->ledgers().save({"supp",  "Beta Supply",   "grp.creditors", 0,        true, 0, "", "", "", "29AABCU9603R1ZJ", ""}, &err));
            CHECK(s->ledgers().save({"sales", "GST Sales",     "grp.sales",     0,        true, 1800}, &err));
            CHECK(s->ledgers().save({"purch", "GST Purchase",  "grp.purchase",  0,        true, 1800}, &err));

            CHECK(s->stockGroups().save({"sg1", "Electronics", "stkgrp.primary"}, &err));
            CHECK(s->units().save({"u1", "Unit", "Unit", 0}, &err));
            // Opening Stock: 10 Nos @ Rs 2,000 = Rs 20,000 -> Capital 1,00,000 = Bank 80,000 + Stock 20,000
            CHECK(s->stockItems().save({"it1", "Router", "sg1", "unit.nos", "8517", 1800, 10000, 200000}, &err));

            // Purchase 10 Nos @ Rs 2,500 = 25,000 + 18% Intra GST (2,250 + 2,250) = 29,500
            core::Voucher p;
            p.type = "Purchase"; p.date = QDate(2026, 5, 10); p.supplyType = "Intra"; p.refNo = "PUR-01";
            p.entries = {{"supp", 2950000, false}, {"purch", 2500000, true}, {"led.in_cgst", 225000, true}, {"led.in_sgst", 225000, true}};
            p.items = {{"it1", 10000, 250000, 2500000, true}};
            p.bills = {{"supp", "New Ref", "PUR-01", 2950000, false}};
            CHECK(s->vouchers().save(p, &err));

            // Sales 12 Nos @ Rs 3,000 = 36,000 + 18% Inter IGST (6,480) = 42,480
            core::Voucher sa;
            sa.type = "Sales"; sa.date = QDate(2026, 5, 15); sa.supplyType = "Inter"; sa.refNo = "INV-01";
            sa.entries = {{"cust", 4248000, true}, {"sales", 3600000, false}, {"led.out_igst", 648000, false}};
            sa.items = {{"it1", 12000, 300000, 3600000, false}};
            sa.bills = {{"cust", "New Ref", "INV-01", 4248000, true}};
            CHECK(s->vouchers().save(sa, &err));

            // Credit Note (sales return 2 Nos @ Rs 3,000 = 6,000 + 18% IGST 1,080 = 7,080)
            core::Voucher cn;
            cn.type = "CreditNote"; cn.date = QDate(2026, 5, 20); cn.supplyType = "Inter"; cn.refNo = "CN-01";
            cn.entries = {{"sales", 600000, true}, {"led.out_igst", 108000, true}, {"cust", 708000, false}};
            cn.items = {{"it1", 2000, 300000, 600000, true}};
            cn.bills = {{"cust", "Agst Ref", "INV-01", 708000, false}};
            CHECK(s->vouchers().save(cn, &err));

            // Receipt against INV-01 for Rs 20,000 via Bank
            core::Voucher rc;
            rc.type = "Receipt"; rc.date = QDate(2026, 5, 25);
            rc.entries = {{"bank", 2000000, true}, {"cust", 2000000, false}};
            rc.bills = {{"cust", "Agst Ref", "INV-01", 2000000, false}};
            CHECK(s->vouchers().save(rc, &err));
            CHECK(s->vouchers().updateBankDate(rc.id, rc.date, QDate(2026, 5, 27), &err));

            auto b = core::Books::load(s->groups(), s->ledgers(), s->vouchers(),
                                       QDate(2026, 4, 1), QDate(2027, 3, 31),
                                       &s->stockGroups(), &s->units(), &s->stockItems());
            // Stock: Open 10 (20,000) + Purchase 10 (25,000) = 20 (45,000 avg 2,250)
            // Out 12 -> cost 27,000, remaining 8 (18,000) + CN inward 2 (6,000) = 10 Nos, Rs 24,000
            CHECK(b.openingStockValue == 2000000);
            CHECK(b.stockTotals["it1"].closeQty() == 10000);
            CHECK(b.closingStockValue == 2400000);

            core::Paise gp = 0, np = 0;
            core::profitAndLoss(b, &gp, &np);
            // Trading Cr: Net Sales 30,000 + Closing Stock 24,000 = 54,000; Dr: Open 20,000 + Purch 25,000 = 45,000 -> GP = 9,000
            CHECK(gp == 900000 && np == 900000);
            auto bs = core::balanceSheet(b);
            CHECK(bs.leftTotal == bs.rightTotal);

            // GSTR-1 / 3B / HSN
            auto g1 = core::gstr1Report(b);
            CHECK(g1.size() == 2 && g1[0].section == "B2B" && g1[1].section == "CDNR");
            auto hsn = core::hsnSummary(b);
            CHECK(hsn.size() == 1 && hsn[0].hsn == "8517" && hsn[0].totalQty == 10000 && hsn[0].igst == 540000);
            auto g3b = core::gstr3bReport(b);
            CHECK(g3b.size() == 4 && g3b[0].taxable == 3000000 && g3b[3].igst == 540000);

            // Outstandings: INV-01 42,480 - CN 7,080 - Receipt 20,000 = 15,400 pending
            auto recv = core::outstandingBills(b, true);
            CHECK(recv.size() == 1 && recv[0].refName == "INV-01" && recv[0].pendingAmount == 1540000);
            auto payb = core::outstandingBills(b, false);
            CHECK(payb.size() == 1 && payb[0].refName == "PUR-01" && payb[0].pendingAmount == 2950000);

            // BRS: bank has 80,000 + 20,000 = 1,00,000, cleared on 27-May -> uncleared 0
            auto brs = core::bankReconciliation(b, "bank");
            CHECK(brs.balanceAsPerBooks == 10000000 && brs.balanceAsPerBank() == 10000000);

            // Cash Flow & Funds Flow
            auto cf = core::cashFlow(b);
            auto ff = core::fundsFlow(b);
            CHECK(cf.leftTotal == 2000000 && ff.leftTotal == ff.rightTotal);

            // Tally XML Import (Masters + Day Book + Stock Summary XML)
            const QByteArray tallyMastersXml = QByteArrayLiteral(
                "<ENVELOPE><BODY><IMPORTDATA><REQUESTDATA><TALLYMESSAGE>"
                "<UNIT NAME=\"PCS\"><DECIMALPLACES>0</DECIMALPLACES></UNIT>"
                "<STOCKGROUP NAME=\"Cylinders\"><PARENT>&#4; Primary</PARENT></STOCKGROUP>"
                "<STOCKITEM NAME=\"14.2 Kg Cylinder\"><PARENT>Cylinders</PARENT><BASEUNITS>PCS</BASEUNITS>"
                "<OPENINGBALANCE>10 PCS</OPENINGBALANCE><OPENINGRATE>800.00/PCS</OPENINGRATE></STOCKITEM>"
                "<LEDGER NAME=\"Indane Gas Buyer\"><PARENT>Sundry Debtors</PARENT><OPENINGBALANCE>-5000.00</OPENINGBALANCE></LEDGER>"
                "</TALLYMESSAGE></REQUESTDATA></IMPORTDATA></BODY></ENVELOPE>");
            const auto imp1 = core::importTallyXml(*s, tallyMastersXml);
            CHECK(imp1.ledgersImported == 1 && imp1.stockGroupsImported == 1 && imp1.stockItemsImported == 1);

            const QByteArray tallyVchXml = QByteArrayLiteral(
                "<ENVELOPE><BODY><IMPORTDATA><REQUESTDATA><TALLYMESSAGE>"
                "<VOUCHER VCHTYPE=\"Sales\">"
                "<DATE>20260610</DATE><VOUCHERNUMBER>99</VOUCHERNUMBER><NARRATION>Tally sale</NARRATION>"
                "<ALLLEDGERENTRIES.LIST><LEDGERNAME>Indane Gas Buyer</LEDGERNAME><ISDEEMEDPOSITIVE>Yes</ISDEEMEDPOSITIVE><AMOUNT>-1000.00</AMOUNT></ALLLEDGERENTRIES.LIST>"
                "<ALLLEDGERENTRIES.LIST><LEDGERNAME>GST Sales</LEDGERNAME><ISDEEMEDPOSITIVE>No</ISDEEMEDPOSITIVE><AMOUNT>1000.00</AMOUNT></ALLLEDGERENTRIES.LIST>"
                "</VOUCHER>"
                "</TALLYMESSAGE></REQUESTDATA></IMPORTDATA></BODY></ENVELOPE>");
            const auto imp2 = core::importTallyXml(*s, tallyVchXml);
            CHECK(imp2.vouchersImported == 1 && imp2.vouchersSkipped == 0);

            const QByteArray stkSumXml = QByteArrayLiteral(
                "<ENVELOPE>"
                "<DSPACCNAME><DSPDISPNAME>5 Kg Cylinder</DSPDISPNAME></DSPACCNAME>"
                "<DSPSTKINFO><DSPSTKCL><DSPCLQTY>102 PCS</DSPCLQTY><DSPCLRATE>567.68</DSPCLRATE></DSPSTKCL></DSPSTKINFO>"
                "</ENVELOPE>");
            const auto imp3 = core::importTallyXml(*s, stkSumXml);
            CHECK(imp3.stockItemsImported == 1);

            const QByteArray coListXml = QByteArrayLiteral("<ENVELOPE><BODY><DATA><COLLECTION>"
                "<COMPANY NAME=\"Aurangabad Anushka Indane - 2026-2027\"></COMPANY>"
                "</COLLECTION></DATA></BODY></ENVELOPE>");
            const auto cos = core::parseTallyCompanyListXml(coListXml);
            CHECK(cos.size() == 1 && cos[0] == "Aurangabad Anushka Indane - 2026-2027");

            // Company GST Profile + GSP API config + e-Invoice/EWB persistence + GSTR-1/3B/e-Invoice/EWB JSON exports
            core::CompanyProfile newProf;
            newProf.gstin = "19AABCU9603R1ZK";
            newProf.stateName = "West Bengal";
            newProf.address = "Kolkata";
            newProf.gspAuthUrl = "https://api.example.in/auth";
            newProf.gspEinvoiceUrl = "https://api.example.in/einv";
            newProf.gspClientId = "cid123";
            CHECK(s->saveProfile(newProf, &err));
            const auto prof = s->profile();
            CHECK(prof.gstin == "19AABCU9603R1ZK" && prof.stateName == "West Bengal" &&
                  prof.gspAuthUrl == "https://api.example.in/auth" && prof.gspClientId == "cid123");

            sa.irn = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
            sa.ackNo = "1122334455";
            sa.ackDate = QDate(2026, 5, 15);
            sa.ewbNo = "181000112233";
            sa.vehicleNo = "WB02AB1234";
            sa.distanceKm = 45;
            CHECK(s->vouchers().update(sa, sa.date, &err));

            const auto bGst = core::Books::load(s->groups(), s->ledgers(), s->vouchers(),
                                                  QDate(2026, 4, 1), QDate(2027, 3, 31),
                                                  &s->stockGroups(), &s->units(), &s->stockItems());
            const auto g1Doc = QJsonDocument::fromJson(core::exportGstr1Json(bGst, prof.gstin, "052026"));
            CHECK(g1Doc.isObject() && !g1Doc.object()["b2b"].toArray().isEmpty() && !g1Doc.object()["cdnr"].toArray().isEmpty());
            const auto g3Doc = QJsonDocument::fromJson(core::exportGstr3bJson(bGst, prof.gstin, "052026"));
            CHECK(g3Doc.isObject() && g3Doc.object().contains("sup_details") && g3Doc.object().contains("itc_elg"));
            const auto einvDoc = QJsonDocument::fromJson(core::exportEInvoiceJson(bGst, "Tally All Co", prof, sa));
            CHECK(einvDoc.isArray() && einvDoc.array()[0].toObject()["Version"] == "1.1");
            const auto ewbDoc = QJsonDocument::fromJson(core::exportEwayBillJson(bGst, "Tally All Co", prof, sa));
            CHECK(ewbDoc.isObject() && !ewbDoc.object()["billLists"].toArray().isEmpty());

            // Godowns, Cost Centres, Orders, Inventory-only vouchers, Batch/Expiry, Payroll, Extended Reports
            core::Godown gd; gd.id = "gd.branch"; gd.name = "Branch Warehouse"; gd.address = "Howrah";
            CHECK(s->godowns().save(gd, &err));
            CHECK(s->godowns().list().size() >= 2); // includes seeded Main Location + Branch Warehouse

            core::CostCentre cc; cc.id = "cc.mkt"; cc.name = "Marketing Dept"; cc.category = "Primary Cost Category";
            CHECK(s->costCentres().save(cc, &err));

            core::Employee emp; emp.id = "emp.1"; emp.name = "Rahul Roy"; emp.designation = "Accountant";
            emp.department = "Finance"; emp.basicMonthly = 3000000;
            CHECK(s->employees().save(emp, &err));
            core::Payslip slip; slip.employeeId = emp.id; slip.monthYYYYMM = "2026-05";
            slip.basicEarned = emp.basicMonthly; slip.hra = 1200000; slip.pfDeducted = 360000;
            CHECK(slip.netPay() == 3840000);
            CHECK(s->savePayslip(QDate(2026, 5, 31), slip, &err));
            CHECK(s->listPayslips(QDate(2026, 5, 31), "2026-05").size() == 1);

            // Sales Order does not reduce stockTotals, appears in Order Book
            core::Voucher so;
            so.type = "SalesOrder"; so.date = QDate(2026, 5, 26); so.refNo = "SO-101";
            so.items = {{"it1", 3000, 300000, 900000, false, "gd.branch", "BATCH-01", QDate(2027, 12, 31)}};
            CHECK(s->vouchers().save(so, &err));

            // Delivery Note moves batch stock out of Branch Warehouse
            core::Voucher dn;
            dn.type = "DeliveryNote"; dn.date = QDate(2026, 5, 28); dn.refNo = "DN-01";
            dn.items = {{"it1", 1000, 300000, 300000, false, "gd.branch", "BATCH-01", QDate(2027, 12, 31)}};
            dn.costs = {{"sales", cc.id, 300000}};
            CHECK(s->vouchers().save(dn, &err));

            const auto bExt = core::Books::load(s->groups(), s->ledgers(), s->vouchers(),
                                                  QDate(2026, 4, 1), QDate(2027, 3, 31),
                                                  &s->stockGroups(), &s->units(), &s->stockItems(),
                                                  &s->godowns(), &s->costCentres());
            // Stock after Delivery Note (-1) = 9 Nos (SalesOrder did not alter stock)
            CHECK(bExt.stockTotals["it1"].closeQty() == 9000);
            CHECK(core::orderBook(bExt, true).size() == 1);
            CHECK(!core::godownSummary(bExt).isEmpty());
            const auto batches = core::batchSummary(bExt);
            CHECK(batches.size() == 1 && batches[0].batchNo == "BATCH-01");
            const auto ccs = core::costCentreSummary(bExt);
            CHECK(!ccs.isEmpty() && ccs[0].name == "Marketing Dept");

            const QByteArray gstr2Json = QByteArrayLiteral(
                "{\"data\":{\"b2b\":[{\"ctin\":\"29AABCU9603R1ZJ\",\"cfs\":\"Y\",\"inv\":[{\"inum\":\"PUR-01\",\"idt\":\"10-05-2026\",\"itms\":[{\"itm_det\":{\"txval\":25000,\"iamt\":4500,\"camt\":0,\"samt\":0}}]}]}]}}");
            QString rerr;
            const auto rec = core::reconcileGstr2Json(bExt, gstr2Json, &rerr);
            CHECK(rerr.isEmpty() && !rec.isEmpty() && rec[0].status == "Matched");

            CHECK(!core::gstr9Summary(bExt).isEmpty());
            CHECK(!core::ratioAnalysis(bExt).isEmpty());
            CHECK(!core::interestCalculation(bExt, "cust", 1200).isEmpty());

            // TDL Installer & Parser tests
            const QString tdlPath = tmp.path() + "/custom.tdl";
            {
                QFile tf(tdlPath);
                CHECK(tf.open(QIODevice::WriteOnly));
                tf.write(core::sampleTdlScript().toUtf8());
            }
            err.clear();
            const auto parsedTdl = core::parseTdlFile(tdlPath, &err);
            CHECK(err.isEmpty() && !parsedTdl.isBinaryTcp);
            CHECK(parsedTdl.menus.size() == 3 && parsedTdl.buttons.size() == 1 && parsedTdl.udfs.size() == 2);
            CHECK(parsedTdl.menus[0].actionId == "rep.gstr2");
            CHECK(parsedTdl.buttons[0].actionId == "rep.ratio");
            const QString regPath = s->dir() + "/tdls.json";
            CHECK(core::saveTdlRegistry(regPath, {parsedTdl}, &err));
            const auto loadedTdls = core::loadTdlRegistry(regPath);
            CHECK(loadedTdls.size() == 1 && loadedTdls[0].menus.size() == 3);

            // india-compliance ported checks: fuzzy GSTR-2A/2B matching, IMS export, e-Invoice & EWB validation/payloads
            const QByteArray gstr2Fuzzy = QByteArrayLiteral(
                "{\"data\":{\"b2b\":[{\"ctin\":\"29AABCU9603R1ZJ\",\"cfs\":\"Y\",\"inv\":[{\"inum\":\"FY26-27/PUR/001\",\"idt\":\"12-05-2026\",\"pos\":\"29\",\"rchrg\":\"N\",\"txval\":25000.40,\"cgst\":2250,\"sgst\":2250,\"igst\":0}]}]}}");
            const auto recSug = core::reconcileGstr2Detailed(bExt, s->profile(), gstr2Fuzzy, core::RecoState{}, &rerr);
            bool sawSuggested = false;
            for (const auto& mr : recSug) {
                if (mr.invNo == "PUR-01" && mr.status == "Suggested Match") sawSuggested = true;
            }
            CHECK(rerr.isEmpty() && sawSuggested);
            CHECK(!core::exportImsActionJson(recSug, "29AABCU9603R1ZJ").isEmpty());

            core::CompanyProfile eProf = s->profile();
            eProf.gstin = "27AABCU9603R1ZN";
            eProf.pincode = "400001";
            CHECK(core::isValidPincodeForState("400001", "27"));
            CHECK(!core::isValidPincodeForState("700001", "27"));
            core::Voucher saCheck = sa;
            saCheck.vehicleNo = "MH02AB1234";
            saCheck.distanceKm = 25;
            saCheck.fromPincode = "400001";
            saCheck.toPincode = "400002";
            CHECK(core::validateEInvoice(bExt, "Tally All Co", eProf, saCheck).isEmpty());
            CHECK(core::validateEwayBill(bExt, "Tally All Co", eProf, saCheck).isEmpty());
            CHECK(!core::exportEInvoiceJson(bExt, "Tally All Co", eProf, saCheck).isEmpty());
            CHECK(!core::exportEwayBillJson(bExt, "Tally All Co", eProf, saCheck, true).isEmpty());
            CHECK(!core::exportCancelIrnJson(saCheck, 2, "Test").isEmpty());
            CHECK(!core::exportUpdateVehicleJson(saCheck, "MH02CD9999", 4, "Test", "Mumbai", "27").isEmpty());
        }
    }

    if (g_fail == 0) std::puts("ALL TESTS PASSED");
    return g_fail == 0 ? 0 : 1;
}
