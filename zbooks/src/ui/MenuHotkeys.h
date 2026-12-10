#pragma once
#include <QColor>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QListWidget>
#include <QPainter>
#include <QStyledItemDelegate>
#include <functional>

namespace ui {

struct MenuEntry {
    const char* id;      // nullptr -> non-selectable section header or blank spacer
    const char* text;
    char hotkey;         // 0 -> no single-letter hotkey
};

constexpr int kMenuHotkeyRole = Qt::UserRole + 1;

// TallyPrime-style menu delegate:
// - Highlights the hotkey letter in bold Tally blue inside the label (stripping "[X]" suffix if present)
// - Renders selected rows with warm Tally gold (#ffc425)
// - Renders section headers in small muted blue-grey caps
class TallyMenuDelegate : public QStyledItemDelegate {
public:
    explicit TallyMenuDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        QSize s = QStyledItemDelegate::sizeHint(opt, idx);
        const bool isHeader = !(idx.flags() & Qt::ItemIsEnabled);
        const QString txt = idx.data(Qt::DisplayRole).toString().trimmed();
        if (txt.isEmpty()) return QSize(s.width(), 10);
        return QSize(s.width(), isHeader ? 23 : 21);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        p->save();
        const bool enabled = (idx.flags() & Qt::ItemIsEnabled);
        const bool selected = enabled && (opt.state & QStyle::State_Selected);

        if (selected) {
            p->fillRect(opt.rect, QColor("#ffc425"));
        } else {
            p->fillRect(opt.rect, QColor("#e9f3fb"));
        }

        QString text = idx.data(Qt::DisplayRole).toString();
        // Strip legacy trailing "   [X]" badge if present while preserving clean title
        const int br = text.lastIndexOf('[');
        if (br > 0 && text.endsWith(']')) text = text.left(br).trimmed();
        else text = text.trimmed();

        if (text.isEmpty()) {
            p->restore();
            return;
        }

        if (!enabled) {
            QFont f = opt.font;
            f.setPointSize(8);
            f.setBold(true);
            p->setFont(f);
            p->setPen(QColor("#6986a3"));
            const QRect r = opt.rect.adjusted(28, 3, -10, 0);
            p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter, text);
            p->restore();
            return;
        }

        const int hkInt = idx.data(kMenuHotkeyRole).toInt();
        const QChar hk = hkInt ? QChar(hkInt).toUpper() : QChar();

        // Find hotkey position: prefer uppercase match first, else case-insensitive
        int hi = -1;
        if (!hk.isNull()) {
            hi = text.indexOf(hk);
            if (hi < 0) hi = text.indexOf(hk, 0, Qt::CaseInsensitive);
        }

        QFont baseF = opt.font;
        baseF.setPointSize(10);
        baseF.setBold(selected);
        QFont boldBlueF = baseF;
        boldBlueF.setBold(true);

        const QRect r = opt.rect.adjusted(28, 0, -10, 0);
        const QColor baseColor("#102a43");
        const QColor keyColor("#175ea8");

        if (hi < 0) {
            p->setFont(baseF);
            p->setPen(baseColor);
            p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter, text);
        } else {
            const QString pre  = text.left(hi);
            const QString mid  = text.mid(hi, 1);
            const QString post = text.mid(hi + 1);

            QFontMetrics fmBase(baseF);
            QFontMetrics fmBold(boldBlueF);
            int x = r.left();
            const int y = r.top() + (r.height() + fmBase.ascent() - fmBase.descent()) / 2;

            p->setFont(baseF);
            p->setPen(baseColor);
            if (!pre.isEmpty()) {
                p->drawText(x, y, pre);
                x += fmBase.horizontalAdvance(pre);
            }
            p->setFont(boldBlueF);
            p->setPen(keyColor);
            p->drawText(x, y, mid);
            x += fmBold.horizontalAdvance(mid);

            p->setFont(baseF);
            p->setPen(baseColor);
            if (!post.isEmpty()) p->drawText(x, y, post);
        }
        p->restore();
    }
};

// Populates a Tally-style menu QListWidget from MenuEntry rows and sizes it to fit.
template <size_t N>
inline void populateMenuList(QListWidget* list, const MenuEntry (&entries)[N]) {
    list->clear();
    if (!qobject_cast<TallyMenuDelegate*>(list->itemDelegate())) {
        list->setItemDelegate(new TallyMenuDelegate(list));
    }
    int totalH = 12;
    for (const MenuEntry& it : entries) {
        auto* li = new QListWidgetItem(QString::fromUtf8(it.text));
        const bool empty = QString::fromUtf8(it.text).trimmed().isEmpty();
        if (it.id) {
            li->setData(Qt::UserRole, QString::fromLatin1(it.id));
            if (it.hotkey) li->setData(kMenuHotkeyRole, int(it.hotkey));
            totalH += 21;
        } else {
            li->setFlags(Qt::NoItemFlags);
            totalH += empty ? 10 : 23;
        }
        list->addItem(li);
    }
    list->setFixedHeight(totalH);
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
