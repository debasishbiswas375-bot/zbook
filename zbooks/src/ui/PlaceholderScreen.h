#pragma once
#include <QLabel>
#include <QVBoxLayout>
#include "ui/Screen.h"

// Stand-in for screens that arrive in later milestones.
class PlaceholderScreen : public Screen {
public:
    explicit PlaceholderScreen(const QString& title, QWidget* parent = nullptr)
        : Screen(parent), m_title(title) {
        auto* l = new QVBoxLayout(this);
        auto* t = new QLabel(title + QStringLiteral("\n\nThis screen is added in a later milestone.\nPress Esc to go back."));
        t->setObjectName("placeholderText");
        t->setAlignment(Qt::AlignCenter);
        l->addWidget(t);
    }
    QString title() const override { return m_title; }
private:
    QString m_title;
};
