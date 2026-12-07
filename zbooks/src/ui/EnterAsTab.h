#pragma once
#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QObject>
#include <QWidget>
#include <functional>

// Tally-style form flow: Enter moves to the next field; Enter on the LAST field accepts.
// Also lets Ctrl+A reach the window shortcut even while a text box has focus
// (QLineEdit normally keeps Ctrl+A for "select all").
class EnterAsTab : public QObject {
public:
    EnterAsTab(QWidget* last, std::function<void()> onAccept, QObject* parent)
        : QObject(parent), m_last(last), m_accept(std::move(onAccept)) {}

protected:
    bool eventFilter(QObject* w, QEvent* e) override {
        if (e->type() == QEvent::ShortcutOverride) {
            auto* k = static_cast<QKeyEvent*>(e);
            if (k->key() == Qt::Key_A && (k->modifiers() & Qt::ControlModifier)) { e->ignore(); return true; }
        }
        if (e->type() == QEvent::KeyPress) {
            auto* k = static_cast<QKeyEvent*>(e);
            if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
                if (w == m_last) m_accept();
                else { QKeyEvent tab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier); QCoreApplication::sendEvent(w, &tab); }
                return true;
            }
        }
        return QObject::eventFilter(w, e);
    }

private:
    QObject* m_last;
    std::function<void()> m_accept;
};
