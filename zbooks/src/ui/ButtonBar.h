#pragma once
#include <QList>
#include <QWidget>
#include "ui/ButtonSpec.h"

class QVBoxLayout;
class QShortcut;

// TallyPrime-style right-hand panel. Rebuilt whenever the screen or session state changes.
// Automatically hides any unusable ButtonSpec (!visible || !enabled), supports grouped
// spacing (separatorBefore), and pins bottom actions (pinBottom, e.g. F12: Configure).
class ButtonBar : public QWidget {
    Q_OBJECT
public:
    explicit ButtonBar(QWidget* parent = nullptr);
    void setButtons(const QList<ButtonSpec>& specs);

private:
    void clear();
    QVBoxLayout* m_topLayout = nullptr;
    QVBoxLayout* m_bottomLayout = nullptr;
    QList<QWidget*> m_widgets;
    QList<QShortcut*> m_shortcuts;
};
