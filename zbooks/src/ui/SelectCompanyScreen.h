#pragma once
#include "ui/Screen.h"

class QLineEdit;
class QTableWidget;

// TallyPrime-style "Select Company" browser:
// Lists ZBooks encrypted companies (.zmeta), TallyPrime data folders (.1800/.900 with real name & number),
// and subfolders, with Create Company / Specify Path / Up navigation.
class SelectCompanyScreen : public Screen {
    Q_OBJECT
public:
    explicit SelectCompanyScreen(const QString& initialPath = QString(), QWidget* parent = nullptr);
    QString title() const override { return tr("Select Company"); }
    QList<ButtonSpec> buttons() override;
    void onShown() override;

signals:
    void openZBooksCompany(const QString& dir);
    void createZBooksCompany(const QString& defaultParentDir);
    void openTallyCompany(const QString& tallyDir, const QString& companyName);

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void setPath(const QString& path);
    void reload();
    void activateRow(int row);
    void specifyPath();

    QString m_path;
    QLineEdit* m_filter = nullptr;
    QTableWidget* m_table = nullptr;
};
