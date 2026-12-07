#pragma once
#include <QPointer>
#include <QVector>
#include "core/Models.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QStringListModel;

// Voucher entry & alteration for Contra, Payment, Receipt, Journal,
// Sales, Purchase, CreditNote (Alt+F6), and DebitNote (Alt+F5).
// Supports Accounting Invoice and Item Invoice (Ctrl+H) modes, Bill-wise Refs (Alt+B), and Tax Invoice PDF (Alt+P).
class VoucherScreen : public Screen {
    Q_OBJECT
public:
    VoucherScreen(storage::CompanySession* session, const QString& type, QWidget* parent = nullptr);
    VoucherScreen(storage::CompanySession* session, const core::Voucher& existing, QWidget* parent = nullptr);
    QString title() const override { return tr("Voucher - %1").arg(m_type); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;
    bool confirmClose() override;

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
        QLineEdit* amount = nullptr;
        QStringListModel* model = nullptr;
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
    void toggleItemMode();
    QString signature() const;

    bool isInvoiceType() const {
        return m_type == "Sales" || m_type == "Purchase" || m_type == "CreditNote" || m_type == "DebitNote";
    }
    bool partyIsDebit() const { return m_type == "Sales" || m_type == "DebitNote"; }
    bool firstRowIsDebit() const { return m_type == "Receipt" || m_type == "Journal" || partyIsDebit(); }
    bool interState() const;
    Invoice computeAccountingInvoice(bool strict) const;
    Invoice computeItemInvoice(bool strict) const;
    void updateModeUi();

    void loadMasters();
    void setType(const QString& type);
    void clearForm();
    int  addRow(bool isDebit, core::Paise amount);
    void removeLastRow();
    int  addItemRow();
    void removeLastItemRow();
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
    QDate m_curDate;
    QVector<core::Ledger> m_ledgers;
    QVector<core::StockItem> m_stockItems;
    QVector<Row> m_rows;
    QVector<ItemRow> m_itemRows;
    QVector<core::BillAllocation> m_pendingBills;
    QPointer<QWidget> m_lastFocus;
    bool m_editing = false;
    bool m_closing = false;
    bool m_itemMode = false;
    bool m_hasLastSaved = false;
    core::Voucher m_lastSaved;
    QString m_editId;
    QDate m_origDate;
    qint64 m_number = 0;
    QString m_initialSig;

    QLabel* m_header = nullptr;
    QLineEdit* m_date = nullptr;
    QLabel* m_weekday = nullptr;
    QLabel* m_refLabel = nullptr;
    QLineEdit* m_refNo = nullptr;
    QLabel* m_supplyLabel = nullptr;
    QComboBox* m_supply = nullptr;

    QWidget* m_itemHeaderHost = nullptr;
    QLineEdit* m_itemParty = nullptr;
    QStringListModel* m_itemPartyModel = nullptr;
    QLineEdit* m_itemAccount = nullptr;
    QStringListModel* m_itemAccountModel = nullptr;
    QWidget* m_itemGridHost = nullptr;
    QGridLayout* m_itemGrid = nullptr;

    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QLabel* m_totals = nullptr;
    QLineEdit* m_narration = nullptr;
    QLabel* m_status = nullptr;
};
