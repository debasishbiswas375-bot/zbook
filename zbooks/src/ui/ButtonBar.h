#pragma once
#include <QList>
#include <QWidget>
#include "ui/ButtonSpec.h"

class QVBoxLayout;
class QShortcut;

// Right-hand panel (like Tally's F-key buttons). Rebuilt whenever the screen changes.
class ButtonBar : public QWidget {
    Q_OBJECT
public:
    explicit ButtonBar(QWidget* parent = nullptr);
    void setButtons(const QList<ButtonSpec>& specs);

private:
    void clear();
    QVBoxLayout* m_layout;
    QList<QWidget*> m_buttons;
    QList<QShortcut*> m_shortcuts;
};
