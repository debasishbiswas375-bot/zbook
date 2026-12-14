#pragma once
#include <QHash>
#include <QPointer>
#include <QVector>
#include "core/Books.h"
#include "core/Models.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QComboBox;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStringListModel;

// TallyPrime-style Voucher entry & alteration for Contra, Payment, Receipt, Journal,
// Sales, Purchase, CreditNote (Alt+F6), and DebitNote (Alt+F5).
// Supports 3 modes via Ctrl+H (Item Invoice, Accounting Invoice, As Voucher),
// F10 Other Vouchers, F12 Configure, Alt+B Bill-wise Ref, and Alt+P Print PDF.
class VoucherScreen : public Screen {
    Q_OBJECT
public:
    enum class InvoiceMode { ItemInvoice, AccountingInvoice, AsVoucher };

    VoucherScreen(storage::CompanySession* session, const QString& type, QWidget* parent = nullptr);
    VoucherScreen(storage::CompanySession* session, const core::Voucher& existing, QWidget* parent = nullptr);
    QString title() const override;
    QList<ButtonSpec> buttons() override;
    void onShown() override;
    bool confirmClose() override;
    bool canPrint() const override {
        return (isInvoiceType() || m_type == "Payment" || m_type == "Contra") && (m_editing || m_hasLastSaved);
    }
    void triggerPrint() override { printCurrentOrLast(); }

protected:
    bool eventFilter(QObject* w, QEvent* e) override;

private:
    struct Row {
        QComboBox* side = nullptr;
        QLineEdit* ledger = nullptr;
        QLineEdit* amount = nullptr;
        QStringListModel* model = nullptr;
    };
    struct ItemRow {
        QLineEdit* item = nullptr;
        QLineEdit* qty = nullptr;
        QLineEdit* rate = nullptr;
        QLabel*    unit = nullptr;
        QLineEdit* disc = nullptr;
        QLineEdit* amount = nullptr;
        QStringListModel* model = nullptr;
        QString godownId = QStringLiteral("godown.main");
        QString batchNo;
        QDate expiryDate;
        int inwardOverride = -1; // -1 = default for voucher type, 1 = inward, 0 = outward
    };
    struct ItemLedgerRow {
        QLineEdit* ledger = nullptr;
        QLineEdit* amount = nullptr;
        bool autoAmount = true;
    };
    struct Invoice {
        QVector<core::VoucherEntry> entries;
        QVector<core::InventoryEntry> items;
        core::Paise taxable = 0, cgst = 0, sgst = 0, igst = 0, total = 0;
        QString error;
    };

    void buildUi();
    void populate(const core::Voucher& v);
    void deleteVoucher();
    void printCurrentOrLast();
    void editBillAllocations();
    void editEInvoiceDetails();
    void editGodownBatchOrCost();
    void openChangeMode();
    void openOtherVouchers();
    void openConfigure();
    QString signature() const;

    bool isInvoiceType() const {
        return m_type == "Sales" || m_type == "Purchase" || m_type == "CreditNote" || m_type == "DebitNote";
    }
    bool isOrderType() const { return core::Voucher::isOrderType(m_type); }
    bool isInventoryOnlyType() const { return core::Voucher::isInventoryOnlyType(m_type); }
    bool isOrderOrInvType() const { return isOrderType() || isInventoryOnlyType(); }
    bool usesItemGrid() const { return (isInvoiceType() && m_mode == InvoiceMode::ItemInvoice) || isOrderOrInvType(); }
    bool partyIsDebit() const { return m_type == "Sales" || m_type == "DebitNote"; }
    bool firstRowIsDebit() const { return m_type == "Receipt" || m_type == "Journal" || partyIsDebit(); }
    bool interState() const;
    Invoice computeAccountingInvoice(bool strict) const;
    Invoice computeItemInvoice(bool strict) const;
    void updateModeUi();

    void loadMasters();
    void loadConfigFromProfile();
    void refreshLiveBalances();
    void refreshSidePanel(QWidget* focusW);
    void setType(const QString& type);
    void setInvoiceMode(InvoiceMode mode);
    void clearForm();
    int  addRow(bool isDebit, core::Paise amount);
    void removeLastRow();
    int  addItemRow();
    void removeLastItemRow();
    int  addItemLedgerRow(const QString& ledgerName = {}, core::Paise amount = 0, bool hasAmount = false);
    void removeLastItemLedgerRow();
    bool resolveExtraLedger(int i);
    void recalcAutoExtraLedgers();
    void autoFillExtraLedgerAmount(int i);
    void finishExtraLedgers();
    int  effectiveItemGstBp(const core::StockItem* item, const core::Ledger* acct) const;
    void updateCompleter(Row& r);
    void updateItemCompleters();
    void updateHeader();
    void refreshTotals();
    bool dirty() const;
    void focusRowStart(int i);
    bool commitDate();
    bool resolveLedgerField(QLineEdit* edit, bool isDr);
    bool resolveLedger(int i);
    bool resolveStockItem(int i);
    void recalcItemRowAmount(int i);
    void handleEnter(QWidget* w);
    void onAmountEntered(int i);
    void accept();
    void showError(const QString& msg);
    void showOk(const QString& msg);
    const core::Ledger* ledgerByName(const QString& name) const;
    const core::StockItem* stockItemByName(const QString& name) const;

    storage::CompanySession* m_session;
    QString m_type;
    InvoiceMode m_mode = InvoiceMode::AsVoucher;
    QDate m_curDate;
    QVector<core::Ledger> m_ledgers;
    QVector<core::StockItem> m_stockItems;
    QVector<core::Unit> m_units;
    core::Books m_booksSnapshot;
    QHash<QString, int> m_inferredItemGstBp;
    QHash<QString, int> m_inferredAccountGstBp;
    bool m_recalcGuard = false;
    QVector<Row> m_rows;
    QVector<ItemRow> m_itemRows;
    QVector<ItemLedgerRow> m_itemLedgerRows;
    QVector<core::BillAllocation> m_pendingBills;
    QVector<core::CostAllocation> m_costAllocs;
    QPointer<QWidget> m_lastFocus;

    bool m_editing = false;
    bool m_closing = false;
    bool m_hasLastSaved = false;
    bool m_showBalances = true;
    bool m_showDiscount = true;
    bool m_showRef = true;
    bool m_showSupply = true;
    bool m_showNarration = true;
    bool m_skipDate = false;
    bool m_showSideList = true;
    bool m_warnNegCash = true;
    bool m_autoGst = true;
    core::Voucher m_lastSaved;
    QString m_editId;
    QDate m_origDate;
    qint64 m_number = 0;
    QString m_initialSig;
    QString m_placeOfSupply, m_irn, m_ackNo, m_ewbNo, m_vehicleNo, m_transporter;
    QDate m_ackDate, m_ewbDate;
    int m_distanceKm = 0;
    int m_subSupplyType = 1;
    QString m_transMode = QStringLiteral("1");
    QString m_vehicleType = QStringLiteral("R");
    QString m_transporterId, m_transDocNo, m_fromPincode, m_toPincode;
    QString m_signedQrCode, m_einvStatus, m_ewbStatus, m_itcClaimPeriod;
    QString m_itcEligibility = QStringLiteral("Eligible");
    QDate m_transDocDate, m_ewbValidUpto;
    bool m_isReverseCharge = false;

    QLabel* m_badge = nullptr;
    QLabel* m_vchNoLabel = nullptr;
    QLineEdit* m_date = nullptr;
    QLabel* m_weekday = nullptr;
    QLabel* m_refLabel = nullptr;
    QLineEdit* m_refNo = nullptr;
    QLabel* m_supplyLabel = nullptr;
    QComboBox* m_supply = nullptr;

    QWidget* m_itemHeaderHost = nullptr;
    QLineEdit* m_itemParty = nullptr;
    QLabel* m_partyBalLabel = nullptr;
    QStringListModel* m_itemPartyModel = nullptr;
    QLabel* m_itemAcctLabel = nullptr;
    QLineEdit* m_itemAccount = nullptr;
    QLabel* m_acctBalLabel = nullptr;
    QStringListModel* m_itemAccountModel = nullptr;
    QStringListModel* m_itemExtraModel = nullptr;
    QWidget* m_itemGridHost = nullptr;
    QGridLayout* m_itemGrid = nullptr;
    QWidget* m_itemLedgerHost = nullptr;
    QGridLayout* m_itemLedgerGrid = nullptr;

    QFrame* m_sidePanel = nullptr;
    QWidget* m_narHost = nullptr;
    QLabel* m_sideTitle = nullptr;
    QListWidget* m_sideList = nullptr;
    QPointer<QLineEdit> m_sideTargetEdit;
    bool m_sideIsStock = false;
    QPushButton* m_botDelBtn = nullptr;
    QLabel* m_discHead = nullptr;

    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QWidget* m_taxBox = nullptr;
    QLabel* m_taxDetails = nullptr;
    QLabel* m_totals = nullptr;
    QLineEdit* m_narration = nullptr;
    QLabel* m_status = nullptr;
};
