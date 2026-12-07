#include "ui/ButtonBar.h"
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

ButtonBar::ButtonBar(QWidget* parent) : QWidget(parent) {
    setObjectName("buttonBar");
    setFixedWidth(210);
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(8, 8, 8, 8);
    m_layout->setSpacing(4);
    m_layout->addStretch(1);
}

void ButtonBar::clear() {
    // Disable first: a still-alive but disabled shortcut cannot cause
    // "ambiguous shortcut" clashes with the new ones before deleteLater runs.
    for (QShortcut* s : m_shortcuts) { s->setEnabled(false); s->deleteLater(); }
    for (QWidget* b : m_buttons)     { b->hide(); b->deleteLater(); }
    m_shortcuts.clear();
    m_buttons.clear();
}

void ButtonBar::setButtons(const QList<ButtonSpec>& specs) {
    clear();
    for (const ButtonSpec& spec : specs) {
        auto* btn = new QPushButton(QStringLiteral("%1: %2").arg(spec.keyLabel, spec.text), this);
        btn->setFocusPolicy(Qt::NoFocus);          // keep keyboard focus on the screen
        connect(btn, &QPushButton::clicked, this, [fn = spec.action] { if (fn) fn(); });
        m_layout->insertWidget(m_layout->count() - 1, btn);   // before the stretch
        m_buttons.push_back(btn);

        if (!spec.shortcut.isEmpty()) {
            auto* sc = new QShortcut(spec.shortcut, this);
            sc->setContext(Qt::WindowShortcut);
            connect(sc, &QShortcut::activated, this, [fn = spec.action] { if (fn) fn(); });
            m_shortcuts.push_back(sc);
        }
    }
}
