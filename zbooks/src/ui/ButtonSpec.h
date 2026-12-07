#pragma once
#include <QKeySequence>
#include <QString>
#include <functional>

// One entry in the right-hand button bar. The same spec creates BOTH the
// clickable button and the keyboard shortcut, so the two can never disagree.
struct ButtonSpec {
    QString keyLabel;            // shown on the button, e.g. "F4"
    QString text;                // e.g. "Contra"
    QKeySequence shortcut;       // e.g. QKeySequence("F4")
    std::function<void()> action;
};
