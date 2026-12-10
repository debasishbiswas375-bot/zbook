#pragma once
#include <QMainWindow>
#include <QVector>
#include <memory>
#include "storage/CompanySession.h"

class QLabel;
class QPushButton;
class QStackedWidget;
class ButtonBar;
class GatewayScreen;
class Screen;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void push(Screen* s);
    void pop();
    void handleAction(const QString& id);

private:
    void showCurrent();
    void refreshChrome();
    void syncSessionUi();
    void popToGateway();
    void createCompany(const QString& defaultParentDir = QString());
    void openCompanyFromDir(const QString& dir);
    void selectCompany();
    void shutCompany();
    void backupCompany();
    void openCompanyMenu();
    void openGoTo();
    void changeCurrentDate();
    void changePeriod();
    void openFeatures();
    void openHelp();
    void openTdlManager();
    void openExchangeMenu();
    void openDataMenu();
    void openImportMenu();
    void openShareMenu();
    void openTallyConnect(const QString& initialDir = QString(), const QString& initialCompany = QString());
    void triggerTopExport();
    void triggerTopPrint();
    void confirmQuit();
    bool requireCompany();

    QStackedWidget* m_stack = nullptr;
    ButtonBar* m_bar = nullptr;
    GatewayScreen* m_gateway = nullptr;
    QPushButton* m_companyMenuBtn = nullptr;
    QPushButton* m_dataBtn = nullptr;
    QPushButton* m_syncBtn = nullptr;
    QPushButton* m_importBtn = nullptr;
    QPushButton* m_exportBtn = nullptr;
    QPushButton* m_shareBtn = nullptr;
    QPushButton* m_printBtn = nullptr;
    QPushButton* m_helpBtn = nullptr;
    QLabel* m_subHeaderTitle = nullptr;
    QPushButton* m_subHeaderClose = nullptr;
    QLabel* m_company = nullptr;
    QLabel* m_breadcrumb = nullptr;
    QVector<Screen*> m_screens;
    std::unique_ptr<storage::CompanySession> m_session;
};
