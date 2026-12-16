#pragma once
#include <QDate>
#include <QString>
#include <QStringList>

namespace core {

// Indian financial year: 1 April - 31 March. 15-Aug-2026 and 10-Feb-2027 are both FY 2026-27.
inline int fyStartYear(const QDate& d) { return d.month() >= 4 ? d.year() : d.year() - 1; }

inline QString fyLabel(const QDate& d) {
    const int y = fyStartYear(d);
    return QString("%1-%2").arg(y).arg((y + 1) % 100, 2, 10, QChar('0'));
}

inline QString vouchersFileName(const QString& fy) { return "vouch_" + fy + ".zdb"; }

// "vouch_2026-27.zdb" -> "2026-27"; anything else -> "".
inline QString fyFromFileName(const QString& name) {
    if (!name.startsWith("vouch_") || !name.endsWith(".zdb")) return {};
    return name.mid(6, name.size() - 6 - 4);
}

// Tally-style quick date entry: "5" = 5th of the current month, "5-2" = 5 Feb in the current
// financial year, "5-2-27" / "05/02/2027" = full date.
inline bool parseVoucherDate(const QString& text, const QDate& ref, QDate* out) {
    QString t = text.trimmed();
    t.replace('/', '-').replace('.', '-').replace(' ', '-');
    const QStringList p = t.split('-', Qt::SkipEmptyParts);
    if (p.isEmpty() || p.size() > 3) return false;

    bool ok = true;
    const int d = p[0].toInt(&ok);
    if (!ok) return false;
    int m = ref.month(), y = ref.year();
    if (p.size() >= 2) {
        m = p[1].toInt(&ok);
        if (!ok) {                                    // month name, as Tally shows it: 14-Dec-26
            static const char* const kMonths[] = {"jan","feb","mar","apr","may","jun","jul","aug","sep","oct","nov","dec"};
            const QString name = p[1].toLower();
            for (int i = 0; i < 12 && !ok; ++i)
                if (name.size() >= 3 && name.startsWith(QLatin1String(kMonths[i]))) { m = i + 1; ok = true; }
        }
        if (!ok) return false;
        if (p.size() == 3) {
            y = p[2].toInt(&ok);
            if (!ok) return false;
            if (y < 100) y += 2000;
        } else {
            y = (m >= 4) ? fyStartYear(ref) : fyStartYear(ref) + 1;
        }
    }
    const QDate dt(y, m, d);
    if (!dt.isValid()) return false;
    *out = dt;
    return true;
}

} // namespace core
