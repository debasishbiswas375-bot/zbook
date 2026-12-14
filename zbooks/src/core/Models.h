#pragma once
#include <QDate>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace core {

// Money is ALWAYS stored as whole paise (integer). Never use float/double for accounts.
using Paise = qint64;
// Quantities are stored in milli-units (1.000 = 1000) to avoid floating-point drift.
using MilliQty = qint64;

struct Group  { QString id; QString name; QString parentId; QString nature; };  // nature: Asset/Liability/Income/Expense

struct CompanyProfile {
    QString gstin;
    QString stateName;
    QString address;
    QString pincode;
    // GSP / IRP Online Upload API configuration (encrypted inside company_settings)
    QString gspAuthUrl;
    QString gspEinvoiceUrl;
    QString gspEinvCancelUrl;
    QString gspEwbUrl;
    QString gspEwbByIrnUrl;
    QString gspEwbVehUrl;
    QString gspEwbExtUrl;
    QString gspEwbCancelUrl;
    QString gspGstr1Url;
    QString gspGstr2Url;
    QString gspGstr3bUrl;
    QString gspClientId;
    QString gspClientSecret;
    QString gspUsername;
    QString gspPassword;
    // F11: Company Features
    bool featAccounts = true;
    bool featBillWise = true;
    bool featCostCentres = true;
    bool featInterest = true;
    bool featInventory = true;
    bool featIntegrateAccInv = true;
    bool featGodowns = true;
    bool featBatches = true;
    bool featOrders = true;
    bool featDiscountCol = true;
    bool featGst = true;
    QString gstRegType = QStringLiteral("Regular");
    bool featEinvoice = true;
    bool featEwb = true;
    bool featTds = true;
    bool featPayroll = true;
    // F12: Voucher & Report Configurations
    bool cfgShowBalances = true;
    bool cfgShowDiscount = true;
    bool cfgShowRef = true;
    bool cfgShowSupply = true;
    bool cfgShowNarration = true;
    bool cfgSkipDate = false;
    bool cfgShowSideList = true;
    bool cfgWarnNegCash = true;
    bool cfgAutoGst = true;
    bool repShowOpening = true;
    bool repShowTxns = true;
    bool repShowClosing = true;
    bool repShowZero = false;
    int  repScale = 0; // 0 = Actuals, 1 = Thousands, 2 = Lakhs
};

struct Ledger {
    QString id;                // stable ID (never the name - names can be renamed)
    QString name;
    QString groupId;
    Paise   openingBalance = 0;
    bool    openingIsDebit = true;
    // --- tax set-up ---
    int     gstRateBp = 0;     // rate in basis points: 18% = 1800
    QString taxKind;           // Duties & Taxes ledgers: "CGST", "SGST", "IGST" or "TDS"; otherwise ""
    QString taxDir;            // "Output" (collected on sales) or "Input" (paid on purchases)
    QString taxSection;        // TDS section, e.g. "194C"
    QString gstin;             // party ledgers
    QString pan;
};

struct StockGroup { QString id; QString name; QString parentId; };

struct Unit { QString id; QString symbol; QString formalName; int decimals = 2; };

struct Godown { QString id; QString name; QString address; };

struct CostCentre { QString id; QString name; QString category; };

struct Employee {
    QString id;
    QString name;
    QString designation;
    QString department;
    Paise   basicMonthly = 0;
    QString pan;
    QString uan;
    QString bankAccount;
};

struct Payslip {
    QString id;
    QString employeeId;
    QString monthYYYYMM;       // e.g. "2026-05"
    int     daysWorked = 30;
    int     totalDays = 30;
    Paise   basicEarned = 0;
    Paise   hra = 0;
    Paise   allowances = 0;
    Paise   pfDeducted = 0;
    Paise   ptDeducted = 0;
    Paise   tdsDeducted = 0;
    Paise   netPay() const { return basicEarned + hra + allowances - pfDeducted - ptDeducted - tdsDeducted; }
};

struct StockItem {
    QString  id;
    QString  name;
    QString  groupId;
    QString  unitId;
    QString  hsn;
    int      gstRateBp = 0;
    MilliQty openingQtyMilli = 0;
    Paise    openingRate = 0;  // per whole unit, in paise
};

struct VoucherEntry { QString ledgerId; Paise amount = 0; bool isDebit = true; };

struct InventoryEntry {
    QString  itemId;
    MilliQty qtyMilli = 0;
    Paise    rate = 0;         // per whole unit, in paise
    Paise    amount = 0;
    bool     isInward = false; // true for Purchase / CreditNote / ReceiptNote
    QString  godownId = QStringLiteral("godown.main");
    QString  batchNo;
    QDate    expiryDate;
};

struct BillAllocation {
    QString ledgerId;          // Sundry Debtor or Sundry Creditor ledger
    QString refType;           // "New Ref", "Agst Ref", "Advance", "On Account"
    QString refName;           // invoice / bill reference
    Paise   amount = 0;
    bool    isDebit = true;
};

struct CostAllocation {
    QString ledgerId;
    QString costCentreId;
    Paise   amount = 0;
    bool    isDebit = true;
};

struct Voucher {
    QString id;
    // Types:
    //  Accounting: Contra, Payment, Receipt, Journal, Sales, Purchase, CreditNote, DebitNote
    //  Orders (non-accounting/non-stock): SalesOrder, PurchaseOrder
    //  Inventory-only: DeliveryNote, ReceiptNote, StockJournal, PhysicalStock
    QString type;
    qint64  number = 0;
    QDate   date;
    QString narration;
    QString supplyType;        // "Intra", "Inter", or ""
    QString refNo;             // supplier invoice / original invoice / order no.
    QDate   refDate;
    QDate   bankDate;          // Bank Reconciliation date (invalid = unreconciled)
    // --- e-Invoice & e-Way Bill details ---
    QString placeOfSupply;     // e.g. "19-West Bengal"
    QString irn;               // 64-char e-Invoice IRN
    QString ackNo;
    QDate   ackDate;
    QString ewbNo;             // 12-digit e-Way Bill No.
    QDate   ewbDate;
    QString vehicleNo;
    QString transporter;
    int     distanceKm = 0;
    // --- Extended india-compliance e-Invoice / e-Way Bill / ITC fields ---
    int     subSupplyType = 1;                  // 1=Supply, 2=Import, 3=Export, 4=Job Work, ...
    QString transMode = QStringLiteral("1");    // "1"=Road, "2"=Rail, "3"=Air, "4"=Ship, "5"=In Transit
    QString vehicleType = QStringLiteral("R");  // "R"=Regular, "O"=ODC
    QString transporterId;                      // 15-char GSTIN / Transporter ID
    QString transDocNo;                         // LR / RR / Airway / BL No.
    QDate   transDocDate;
    QDate   ewbValidUpto;
    QString fromPincode;
    QString toPincode;
    QString signedQrCode;                       // SignedQRCode JWT / string from IRP
    QString einvStatus;                         // "", "Generated", "Cancelled"
    QString ewbStatus;                          // "", "Generated", "Cancelled", "Extended"
    bool    isReverseCharge = false;
    QString itcEligibility = QStringLiteral("Eligible"); // "Eligible", "Ineligible 17(5)", "PoS Restricted"
    QString itcClaimPeriod;                     // "MMYYYY" or "Deferred"
    QVector<VoucherEntry> entries;
    QVector<InventoryEntry> items;
    QVector<BillAllocation> bills;
    QVector<CostAllocation> costs;

    static bool isOrderType(const QString& t) {
        return t == "SalesOrder" || t == "PurchaseOrder";
    }
    static bool isInventoryOnlyType(const QString& t) {
        return t == "DeliveryNote" || t == "ReceiptNote" || t == "StockJournal" || t == "PhysicalStock";
    }

    // Double-entry rule: total debits must equal total credits (for accounting vouchers).
    bool isBalanced() const {
        if (isOrderType(type) || isInventoryOnlyType(type)) return !items.isEmpty();
        if (entries.size() < 2) return false;
        Paise dr = 0, cr = 0;
        for (const auto& e : entries) (e.isDebit ? dr : cr) += e.amount;
        return dr == cr && dr > 0;
    }
};

} // namespace core
