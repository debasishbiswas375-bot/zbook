#pragma once
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include "core/Models.h"

namespace core {

// 1234567.89 rupees -> "12,34,567.89" (Indian digit grouping). Input is whole paise.
inline QString formatRupees(Paise p) {
    const bool neg = p < 0;
    const quint64 a = neg ? quint64(-(p + 1)) + 1 : quint64(p);
    QString r = QString::number(a / 100);
    if (r.size() > 3) {
        const QString last3 = r.right(3);
        QString rest = r.left(r.size() - 3), out;
        while (rest.size() > 2) { out = "," + rest.right(2) + out; rest.chop(2); }
        r = rest + out + "," + last3;
    }
    return QString("%1%2.%3").arg(QString(neg ? "-" : ""), r).arg(a % 100, 2, 10, QChar('0'));
}

// Signed balance (Dr positive, Cr negative) -> "1,00,000.00 Dr" / "250.00 Cr" / "" for zero.
inline QString formatBalance(Paise signedBalance) {
    if (signedBalance == 0) return QString();
    return formatRupees(signedBalance < 0 ? -signedBalance : signedBalance) + (signedBalance > 0 ? " Dr" : " Cr");
}

// Parses "1,23,456.78" / "500" / "12.5" into paise using integer maths only (no floating point).
inline bool parseRupees(const QString& text, Paise* out) {
    QString t = text;
    t.remove(',').remove(' ');
    static const QRegularExpression re("^(\\d{1,13})(?:\\.(\\d{1,2}))?$");
    const auto m = re.match(t);
    if (!m.hasMatch()) return false;
    QString frac = m.captured(2);
    while (frac.size() < 2) frac += '0';
    *out = m.captured(1).toLongLong() * 100 + frac.toLongLong();
    return true;
}

// Formats milli-units (1000 = 1.000) with 0..3 decimal places and optional unit symbol.
inline QString formatQty(MilliQty milli, int decimals, const QString& unit = QString()) {
    const bool neg = milli < 0;
    const quint64 a = neg ? quint64(-(milli + 1)) + 1 : quint64(milli);
    const qint64 whole = qint64(a / 1000);
    const int frac = int(a % 1000);
    QString num = QString("%1%2").arg(neg ? "-" : "").arg(whole);
    if (decimals > 0) {
        const int d = qBound(1, decimals, 3);
        const QString f = QString("%1").arg(frac, 3, 10, QChar('0')).left(d);
        num += "." + f;
    }
    return unit.isEmpty() ? num : (num + " " + unit);
}

// Parses "10", "2.5", "1.250" into milli-units (integer maths only).
inline bool parseQty(const QString& text, MilliQty* out) {
    QString t = text.trimmed();
    t.remove(',').remove(' ');
    static const QRegularExpression re("^(\\d{1,10})(?:\\.(\\d{1,3}))?$");
    const auto m = re.match(t);
    if (!m.hasMatch()) return false;
    QString frac = m.captured(2);
    while (frac.size() < 3) frac += '0';
    *out = m.captured(1).toLongLong() * 1000 + frac.toLongLong();
    return true;
}

// Indian numbering words for Tax Invoices, e.g. "Rupees One Lakh Two Thousand Only".
inline QString amountInWords(Paise p) {
    if (p < 0) p = -p;
    if (p == 0) return QStringLiteral("Rupees Zero Only");

    static const char* kOnes[] = {
        "", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine", "Ten",
        "Eleven", "Twelve", "Thirteen", "Fourteen", "Fifteen", "Sixteen", "Seventeen", "Eighteen", "Nineteen"
    };
    static const char* kTens[] = {
        "", "", "Twenty", "Thirty", "Forty", "Fifty", "Sixty", "Seventy", "Eighty", "Ninety"
    };
    auto twoDigits = [&](int n) -> QString {
        if (n == 0) return {};
        if (n < 20) return QString::fromLatin1(kOnes[n]);
        return QString::fromLatin1(kTens[n / 10]) + (n % 10 ? QString(" ") + kOnes[n % 10] : QString());
    };
    auto chunk = [&](qint64 n) -> QString {
        QString s;
        if (n >= 100) {
            s += QString::fromLatin1(kOnes[n / 100]) + " Hundred";
            n %= 100;
            if (n > 0) s += " ";
        }
        s += twoDigits(int(n));
        return s;
    };

    qint64 rupees = p / 100;
    const int paise = int(p % 100);
    QStringList parts;
    if (rupees >= 10000000) { parts << chunk(rupees / 10000000) + " Crore"; rupees %= 10000000; }
    if (rupees >= 100000)   { parts << twoDigits(int(rupees / 100000)) + " Lakh"; rupees %= 100000; }
    if (rupees >= 1000)     { parts << twoDigits(int(rupees / 1000)) + " Thousand"; rupees %= 1000; }
    if (rupees > 0)         { parts << chunk(rupees); }

    QString out = parts.isEmpty() ? QStringLiteral("Zero") : parts.join(' ');
    out = QStringLiteral("Rupees ") + out;
    if (paise > 0) out += QStringLiteral(" and Paise ") + twoDigits(paise);
    return out + QStringLiteral(" Only");
}

} // namespace core
