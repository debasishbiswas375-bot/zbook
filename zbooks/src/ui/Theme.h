#pragma once
class QApplication;

namespace theme {
// Applies font + stylesheet. All colours live in Theme.cpp so they are easy to tweak.
void apply(QApplication& app);
}
