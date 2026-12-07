#pragma once
#include <QKeyEvent>
#include <QListWidget>
#include <functional>

namespace ui {

struct MenuEntry {
    const char* id;      // nullptr -> non-selectable section header or blank spacer
    const char* text;
    char hotkey;         // 0 -> no single-letter hotkey
};

constexpr int kMenuHotkeyRole = Qt::UserRole + 1;

// Populates a Tally-style menu QListWidget from MenuEntry rows and sizes it to fit.
template <size_t N>
inline void populateMenuList(QListWidget* list, const MenuEntry (&entries)[N]) {
    for (const MenuEntry& it : entries) {
        auto* li = new QListWidgetItem(QString::fromUtf8(it.text));
        if (it.id) {
            li->setData(Qt::UserRole, QString::fromLatin1(it.id));
            if (it.hotkey) li->setData(kMenuHotkeyRole, int(it.hotkey));
        } else {
            li->setFlags(Qt::NoItemFlags);
        }
        list->addItem(li);
    }
    list->setFixedHeight(list->sizeHintForRow(0) * list->count() + 18);
    if (list->count() > 1) list->setCurrentRow(1);
}

// Handles single-key mnemonic activation on a Tally-style menu QListWidget.
inline bool handleMenuHotkey(QListWidget* list, QEvent* ev, const std::function<void(const QString&)>& onTrigger) {
    if (ev->type() != QEvent::KeyPress) return false;
    auto* ke = static_cast<QKeyEvent*>(ev);
    if (ke->modifiers() != Qt::NoModifier || ke->text().isEmpty()) return false;
    const int ch = ke->text().at(0).toUpper().unicode();
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem* it = list->item(i);
        if (it->data(kMenuHotkeyRole).toInt() == ch) {
            list->setCurrentRow(i);
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) onTrigger(id);
            return true;
        }
    }
    return false;
}

} // namespace ui
