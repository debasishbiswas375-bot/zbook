#pragma once
#include <QDialog>

namespace storage { class CompanySession; }

// F11: Company Features & Status dialog (shows GST/TDS configuration, FYs, Period, Working Date).
class FeaturesDialog : public QDialog {
    Q_OBJECT
public:
    enum Action { None = 0, ChangeDate, ChangePeriod, Backup };

    explicit FeaturesDialog(storage::CompanySession* session, QWidget* parent = nullptr);
    Action requestedAction() const { return m_action; }

private:
    Action m_action = None;
};

// F1: TallyPrime Keyboard Shortcuts Reference dialog.
class ShortcutsHelpDialog : public QDialog {
    Q_OBJECT
public:
    explicit ShortcutsHelpDialog(QWidget* parent = nullptr);
};
