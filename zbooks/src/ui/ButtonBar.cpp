#include "ui/ButtonBar.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

ButtonBar::ButtonBar(QWidget* parent) : QWidget(parent) {
    setObjectName("buttonBar");
    setFixedWidth(205);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(6, 6, 6, 6);
    outer->setSpacing(0);

    m_topLayout = new QVBoxLayout;
    m_topLayout->setSpacing(3);
    m_bottomLayout = new QVBoxLayout;
    m_bottomLayout->setSpacing(3);

    outer->addLayout(m_topLayout);
    outer->addStretch(1);
    outer->addLayout(m_bottomLayout);
}

void ButtonBar::clear() {
    for (QShortcut* s : m_shortcuts) { s->setEnabled(false); s->deleteLater(); }
    for (QWidget* w : m_widgets)     { w->hide(); w->deleteLater(); }
    m_shortcuts.clear();
    m_widgets.clear();
}

void ButtonBar::setButtons(const QList<ButtonSpec>& specs) {
    clear();
    bool hasTop = false;
    bool hasBottom = false;

    for (const ButtonSpec& spec : specs) {
        if (!spec.visible) continue;

        QVBoxLayout* target = spec.pinBottom ? m_bottomLayout : m_topLayout;
        const bool hadPrevious = spec.pinBottom ? hasBottom : hasTop;
        if (spec.separatorBefore && hadPrevious) {
            auto* gap = new QWidget(this);
            gap->setFixedHeight(8);
            target->addWidget(gap);
            m_widgets.push_back(gap);
        }
        if (spec.pinBottom) hasBottom = true;
        else                hasTop = true;

        auto* btn = new QPushButton(this);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setEnabled(spec.enabled); // greyed out when not applicable, instead of disappearing
        auto* row = new QHBoxLayout(btn);
        row->setContentsMargins(8, 3, 6, 3);
        row->setSpacing(4);

        auto* keyLbl = new QLabel(spec.keyLabel + QStringLiteral(":"), btn);
        keyLbl->setObjectName(spec.enabled ? "sideBtnKey" : "sideBtnKeyDisabled");
        keyLbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto* txtLbl = new QLabel(spec.text, btn);
        txtLbl->setObjectName(spec.enabled ? "sideBtnText" : "sideBtnTextDisabled");
        txtLbl->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto* chev = new QLabel(QString::fromUtf8("\u2039"), btn); // subtle TallyPrime '<' chevron
        chev->setObjectName(spec.enabled ? "sideBtnChevron" : "sideBtnChevronDisabled");
        chev->setAttribute(Qt::WA_TransparentForMouseEvents);

        row->addWidget(keyLbl);
        row->addWidget(txtLbl, 1);
        row->addWidget(chev);
        btn->setMinimumHeight(26);

        connect(btn, &QPushButton::clicked, this, [fn = spec.action] { if (fn) fn(); });
        target->addWidget(btn);
        m_widgets.push_back(btn);

        if (spec.enabled && !spec.shortcut.isEmpty()) {
            auto* sc = new QShortcut(spec.shortcut, this);
            sc->setContext(Qt::WindowShortcut);
            connect(sc, &QShortcut::activated, this, [fn = spec.action] { if (fn) fn(); });
            m_shortcuts.push_back(sc);
        }
    }
}
