#pragma once
#include <QList>
#include <QString>
#include <QWidget>
#include "ui/ButtonSpec.h"

// Base class for every screen in the navigation stack.
// MainWindow pushes/pops these; Esc always goes back one level.
class Screen : public QWidget {
    Q_OBJECT
public:
    explicit Screen(QWidget* parent = nullptr) : QWidget(parent) {}
    ~Screen() override = default;

    virtual QString title() const = 0;
    virtual QList<ButtonSpec> buttons() { return {}; }
    virtual void onShown() {}
    virtual bool confirmClose() { return true; }   // return false to veto Esc/back (unsaved data)

    virtual bool canExport() const { return false; }
    virtual void triggerExport() {}
    virtual bool canPrint() const { return false; }
    virtual void triggerPrint() {}

signals:
    void openScreen(Screen* next);   // ask MainWindow to push a new screen
    void actionRequested(const QString& actionId);
    void chromeChanged();            // title or button bar changed: MainWindow should refresh them
    void closeRequested();           // ask MainWindow to go back (e.g. after saving)
};
