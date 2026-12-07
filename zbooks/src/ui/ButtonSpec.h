#pragma once
#include <QKeySequence>
#include <QString>
#include <functional>

// One entry in the right-hand TallyPrime button bar.
// Unusable buttons (visible == false or enabled == false) are omitted by ButtonBar
// so users only see options that apply in the current screen state.
struct ButtonSpec {
    QString keyLabel;            // shown on the button, e.g. "F4"
    QString text;                // e.g. "Contra"
    QKeySequence shortcut;       // e.g. QKeySequence("F4")
    std::function<void()> action;
    bool visible = true;
    bool enabled = true;
    bool separatorBefore = false;
    bool pinBottom = false;
};
