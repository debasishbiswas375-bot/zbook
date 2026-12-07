#pragma once
#include <QRegularExpression>
#include <QString>
#include "core/Models.h"

namespace core {

// round(num / den) with halves rounded up; num >= 0, den > 0. Integer only: no floating point near money.
inline qint64 divRoundHalfUp(qint64 num, qint64 den) { return (2 * num + den) / (2 * den); }

struct GstAmounts {
    Paise cgst = 0, sgst = 0, igst = 0;
    Paise total() const { return cgst + sgst + igst; }
};

// GST on a taxable value. Within a state the rate splits into CGST + SGST (each half the rate, each rounded
// separately, as invoices do); between states it is IGST at the full rate.
inline GstAmounts gstOn(Paise taxable, int rateBp, bool interState) {
    GstAmounts g;
    if (taxable <= 0 || rateBp <= 0) return g;
    if (interState) g.igst = divRoundHalfUp(taxable * rateBp, 10000);
    else            g.cgst = g.sgst = divRoundHalfUp(taxable * rateBp, 20000);
    return g;
}

// "18" -> 1800, "2.5" -> 250, "0.25" -> 25. Percent with up to two decimals, 0..100.
inline bool parseRatePercent(const QString& text, int* bp) {
    static const QRegularExpression re("^(\\d{1,3})(?:\\.(\\d{1,2}))?$");
    const auto m = re.match(text.trimmed());
    if (!m.hasMatch()) return false;
    QString frac = m.captured(2);
    while (frac.size() < 2) frac += '0';
    const int v = m.captured(1).toInt() * 100 + frac.toInt();
    if (v > 10000) return false;
    *bp = v;
    return true;
}

inline QString formatRatePercent(int bp) {
    QString s = QString("%1.%2").arg(bp / 100).arg(bp % 100, 2, 10, QChar('0'));
    while (s.endsWith('0')) s.chop(1);
    if (s.endsWith('.')) s.chop(1);
    return s;
}

inline bool isValidPan(const QString& pan) {
    static const QRegularExpression re("^[A-Z]{5}[0-9]{4}[A-Z]$");
    return re.match(pan.trimmed().toUpper()).hasMatch();
}

// Checks the 15-character GSTIN layout and its check character (mod-36 checksum).
inline bool isValidGstin(const QString& input) {
    const QString g = input.trimmed().toUpper();
    static const QRegularExpression re("^[0-9]{2}[A-Z]{5}[0-9]{4}[A-Z][1-9A-Z]Z[0-9A-Z]$");
    if (!re.match(g).hasMatch()) return false;
    const int state = g.left(2).toInt();
    if (!((state >= 1 && state <= 38) || state == 97 || state == 99)) return false;
    static const QString alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    int sum = 0;
    for (int i = 0; i < 14; ++i) {
        const int prod = alphabet.indexOf(g[i]) * (i % 2 == 0 ? 1 : 2);
        sum += prod / 36 + prod % 36;
    }
    return g[14] == alphabet[(36 - sum % 36) % 36];
}

} // namespace core
