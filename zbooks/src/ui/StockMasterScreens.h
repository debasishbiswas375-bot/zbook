#pragma once
#include "core/Models.h"
#include "ui/Screen.h"

namespace storage { class CompanySession; }
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;

// TallyPrime "List of Masters" chooser (Create / Alter -> Ledger, Stock Group, Stock Item, Unit).
class MasterTypeScreen : public Screen {
    Q_OBJECT
public:
    MasterTypeScreen(bool alterMode, QWidget* parent = nullptr);
    QString title() const override { return m_alter ? tr("Alter Master") : tr("Create Master"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

signals:
    void activated(const QString& actionId);

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    bool m_alter = false;
    QListWidget* m_list = nullptr;
};

// Create or alter a Stock Group.
class StockGroupScreen : public Screen {
    Q_OBJECT
public:
    StockGroupScreen(storage::CompanySession* session, const core::StockGroup* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Stock Group Alteration") : tr("Stock Group Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

private:
    void accept();
    void remove();
    storage::CompanySession* m_session;
    bool m_editing = false;
    QString m_editId;
    QLineEdit* m_name = nullptr;
    QComboBox* m_parent = nullptr;
};

// Create or alter a Unit of Measure.
class UnitScreen : public Screen {
    Q_OBJECT
public:
    UnitScreen(storage::CompanySession* session, const core::Unit* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Unit Alteration") : tr("Unit Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

private:
    void accept();
    void remove();
    storage::CompanySession* m_session;
    bool m_editing = false;
    QString m_editId;
    QLineEdit* m_symbol = nullptr;
    QLineEdit* m_formal = nullptr;
    QLineEdit* m_decimals = nullptr;
};

// Create or alter a Stock Item (HSN, GST %, Opening Qty & Rate).
class StockItemScreen : public Screen {
    Q_OBJECT
public:
    StockItemScreen(storage::CompanySession* session, const core::StockItem* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Stock Item Alteration") : tr("Stock Item Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

private:
    void accept();
    void remove();
    void updateOpeningValue();
    storage::CompanySession* m_session;
    bool m_editing = false;
    QString m_editId;
    QLineEdit* m_name = nullptr;
    QComboBox* m_group = nullptr;
    QComboBox* m_unit = nullptr;
    QLineEdit* m_hsn = nullptr;
    QLineEdit* m_gstRate = nullptr;
    QLineEdit* m_openQty = nullptr;
    QLineEdit* m_openRate = nullptr;
    QLabel* m_openVal = nullptr;
};

// Create or alter a Godown / Warehouse.
class GodownScreen : public Screen {
    Q_OBJECT
public:
    GodownScreen(storage::CompanySession* session, const core::Godown* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Godown Alteration") : tr("Godown Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;
private:
    void accept();
    void remove();
    storage::CompanySession* m_session;
    bool m_editing = false;
    QString m_editId;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_addr = nullptr;
};

// Create or alter a Cost Centre.
class CostCentreScreen : public Screen {
    Q_OBJECT
public:
    CostCentreScreen(storage::CompanySession* session, const core::CostCentre* existing = nullptr, QWidget* parent = nullptr);
    QString title() const override { return m_editing ? tr("Cost Centre Alteration") : tr("Cost Centre Creation"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;
private:
    void accept();
    void remove();
    storage::CompanySession* m_session;
    bool m_editing = false;
    QString m_editId;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_cat = nullptr;
};

// Filterable picker for Alter Stock Group / Unit / Stock Item / Godown / Cost Centre (or View Stock Item Vouchers).
class StockMasterListScreen : public Screen {
    Q_OBJECT
public:
    enum class Kind { StockGroup, Unit, StockItemAlter, StockItemVouchers, Godown, CostCentre };

    StockMasterListScreen(storage::CompanySession* session, Kind kind, QWidget* parent = nullptr);
    QString title() const override;
    QList<ButtonSpec> buttons() override;
    void onShown() override;

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void applyFilter(const QString& text);
    void openCurrent();

    storage::CompanySession* m_session;
    Kind m_kind;
    QLineEdit* m_filter = nullptr;
    QListWidget* m_list = nullptr;
    QVector<core::StockGroup> m_groups;
    QVector<core::Unit> m_units;
    QVector<core::StockItem> m_items;
    QVector<core::Godown> m_godowns;
    QVector<core::CostCentre> m_costCentres;
    QVector<int> m_visibleIndices;
};
