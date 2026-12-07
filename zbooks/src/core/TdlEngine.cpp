#include "core/TdlEngine.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>
#include <QUuid>

namespace core {

namespace {
QString stripQuotes(QString s) {
    s = s.trimmed();
    if (s.size() >= 2 && ((s.startsWith('"') && s.endsWith('"')) || (s.startsWith('\'') && s.endsWith('\'')))) {
        s = s.mid(1, s.size() - 2);
    }
    return s.trimmed();
}

QString stripComment(const QString& line) {
    bool inQuote = false;
    QChar qChar;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (inQuote) {
            if (c == qChar) inQuote = false;
            continue;
        }
        if (c == '"' || c == '\'') { inQuote = true; qChar = c; continue; }
        if (c == ';') return line.left(i).trimmed();
    }
    return line.trimmed();
}

QStringList splitColonArgs(const QString& text) {
    QStringList out;
    QString cur;
    bool inQuote = false;
    QChar qChar;
    for (const QChar c : text) {
        if (inQuote) {
            cur += c;
            if (c == qChar) inQuote = false;
            continue;
        }
        if (c == '"' || c == '\'') { inQuote = true; qChar = c; cur += c; continue; }
        if (c == ':') { out << cur.trimmed(); cur.clear(); continue; }
        cur += c;
    }
    if (!cur.trimmed().isEmpty()) out << cur.trimmed();
    return out;
}
} // namespace

QString mapTdlTargetToAction(const QString& verb, const QString& rawTarget) {
    const QString v = verb.trimmed().toLower();
    const QString t = stripQuotes(rawTarget).toLower();

    if (v == "create" || v == "voucher" || t.contains("voucher")) {
        if (t.contains("sales order"))    return QStringLiteral("voucher.salesorder");
        if (t.contains("purchase order")) return QStringLiteral("voucher.purchaseorder");
        if (t.contains("delivery note"))  return QStringLiteral("voucher.deliverynote");
        if (t.contains("receipt note"))   return QStringLiteral("voucher.receiptnote");
        if (t.contains("stock journal"))  return QStringLiteral("voucher.stockjournal");
        if (t.contains("physical stock")) return QStringLiteral("voucher.physicalstock");
        if (t.contains("credit note"))    return QStringLiteral("voucher.creditnote");
        if (t.contains("debit note"))     return QStringLiteral("voucher.debitnote");
        if (t.contains("sales"))          return QStringLiteral("voucher.sales");
        if (t.contains("purchase"))       return QStringLiteral("voucher.purchase");
        if (t.contains("payment"))        return QStringLiteral("voucher.payment");
        if (t.contains("receipt"))        return QStringLiteral("voucher.receipt");
        if (t.contains("contra"))         return QStringLiteral("voucher.contra");
        if (t.contains("journal"))        return QStringLiteral("voucher.journal");
        if (t.contains("ledger"))         return QStringLiteral("master.create.ledger");
        if (t.contains("stock item"))     return QStringLiteral("master.create.stkitem");
        if (t.contains("godown"))         return QStringLiteral("master.create.godown");
        if (t.contains("cost centre"))    return QStringLiteral("master.create.cost");
        if (t.contains("employee"))       return QStringLiteral("master.create.employee");
    }
    if (v == "alter") {
        if (t.contains("ledger"))      return QStringLiteral("master.alter.ledger");
        if (t.contains("stock item"))  return QStringLiteral("master.alter.stkitem");
        if (t.contains("godown"))      return QStringLiteral("master.alter.godown");
        if (t.contains("cost centre")) return QStringLiteral("master.alter.cost");
        if (t.contains("employee"))    return QStringLiteral("master.alter.employee");
    }

    if (t.contains("gstr-1") || t.contains("gstr1"))                   return QStringLiteral("rep.gstr1");
    if (t.contains("gstr-2") || t.contains("gstr2") || t.contains("reconcil")) return QStringLiteral("rep.gstr2");
    if (t.contains("gstr-3b") || t.contains("gstr3b"))                 return QStringLiteral("rep.gstr3b");
    if (t.contains("gstr-9") || t.contains("gstr9"))                   return QStringLiteral("rep.gstr9");
    if (t.contains("e-invoice") || t.contains("eway") || t.contains("e-way")) return QStringLiteral("rep.einv");
    if (t.contains("hsn"))                                             return QStringLiteral("rep.hsn");
    if (t.contains("gst"))                                             return QStringLiteral("rep.gst");
    if (t.contains("tds"))                                             return QStringLiteral("rep.tds");
    if (t.contains("balance sheet"))                                   return QStringLiteral("rep.bs");
    if (t.contains("profit") || t.contains("p&l"))                     return QStringLiteral("rep.pl");
    if (t.contains("trial balance"))                                   return QStringLiteral("rep.tb");
    if (t.contains("day book") || t.contains("daybook"))               return QStringLiteral("txn.daybook");
    if (t.contains("stock summary"))                                   return QStringLiteral("rep.stock");
    if (t.contains("godown"))                                          return QStringLiteral("rep.godowns");
    if (t.contains("batch"))                                           return QStringLiteral("rep.batches");
    if (t.contains("order"))                                           return QStringLiteral("rep.orders");
    if (t.contains("cost"))                                            return QStringLiteral("rep.cost");
    if (t.contains("ratio"))                                           return QStringLiteral("rep.ratio");
    if (t.contains("interest"))                                        return QStringLiteral("rep.interest");
    if (t.contains("pay sheet") || t.contains("payroll"))              return QStringLiteral("rep.paysheet");
    if (t.contains("receivable") || t.contains("outstanding"))         return QStringLiteral("rep.recv");
    if (t.contains("payable"))                                         return QStringLiteral("rep.payb");
    if (t.contains("brs") || t.contains("bank recon"))                 return QStringLiteral("rep.brs");
    if (t.contains("tally") || t.contains("import"))                   return QStringLiteral("company.tally");
    if (t.contains("backup"))                                          return QStringLiteral("company.backup");
    if (t.contains("online"))                                          return QStringLiteral("exchange.online");
    return QStringLiteral("tdl.info:") + stripQuotes(rawTarget);
}

TdlAddon parseTdlSource(const QString& sourceText, const QString& filePath, const QString& name) {
    TdlAddon addon;
    addon.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    addon.filePath = filePath;
    addon.name = name.isEmpty() ? QFileInfo(filePath).fileName() : name;
    addon.enabled = true;

    enum SecKind { SecNone, SecMenu, SecForm, SecSystemUdf, SecOther };
    SecKind secKind = SecNone;
    QString secTarget;

    const QStringList rawLines = sourceText.split('\n');
    addon.lineCount = rawLines.size();
    bool inBlockComment = false;

    for (const QString& rawLine : rawLines) {
        QString line = rawLine.trimmed();
        if (inBlockComment) {
            const int endIdx = line.indexOf("*/");
            if (endIdx < 0) continue;
            line = line.mid(endIdx + 2).trimmed();
            inBlockComment = false;
        }
        if (line.startsWith("/*")) {
            const int endIdx = line.indexOf("*/", 2);
            if (endIdx < 0) { inBlockComment = true; continue; }
            line = line.mid(endIdx + 2).trimmed();
        }
        line = stripComment(line);
        if (line.isEmpty()) continue;

        if (line.startsWith('[') && line.endsWith(']')) {
            const QString inner = line.mid(1, line.size() - 2).trimmed();
            const QStringList hdrParts = splitColonArgs(inner);
            const QString kw = hdrParts.value(0).remove('#').trimmed().toLower();
            const QString target = hdrParts.value(1).trimmed();
            if (kw == "menu") {
                secKind = SecMenu;
                secTarget = target.toLower().contains("display") ? QStringLiteral("DisplayMoreReports")
                                                                 : QStringLiteral("Gateway");
            } else if (kw == "form") {
                secKind = SecForm;
                secTarget = target.toLower().contains("gateway") ? QStringLiteral("Gateway")
                                                                 : QStringLiteral("Voucher");
            } else if (kw == "system" && target.toLower().contains("udf")) {
                secKind = SecSystemUdf;
                secTarget.clear();
            } else {
                secKind = SecOther;
                secTarget = inner;
            }
            continue;
        }

        const QStringList parts = splitColonArgs(line);
        if (parts.isEmpty()) continue;
        const QString head = parts[0].toLower();

        if (secKind == SecMenu && (head == "add" || head == "item" || head == "key item")) {
            int offset = (head == "add") ? 1 : 0;
            const QString itemKind = parts.value(offset).toLower();
            if (itemKind == "item" || itemKind == "key item") ++offset;
            const QString title = stripQuotes(parts.value(offset));
            if (title.isEmpty()) continue;
            QString hotkeyStr;
            int actIdx = offset + 1;
            if (parts.size() > offset + 2 && stripQuotes(parts.value(offset + 1)).size() == 1) {
                hotkeyStr = stripQuotes(parts.value(offset + 1)).toUpper();
                actIdx = offset + 2;
            } else if (itemKind == "key item" && parts.size() > offset + 2) {
                hotkeyStr = stripQuotes(parts.value(offset + 1)).left(1).toUpper();
                actIdx = offset + 2;
            }
            const QString verb = parts.value(actIdx);
            const QString target = parts.size() > actIdx + 1 ? parts.value(actIdx + 1) : parts.value(actIdx);
            TdlMenuItem mi;
            mi.targetMenu = secTarget;
            mi.title = title;
            mi.hotkey = hotkeyStr.isEmpty() ? 0 : hotkeyStr[0].toLatin1();
            mi.actionId = mapTdlTargetToAction(verb, target);
            mi.sourceAddon = addon.name;
            addon.menus.push_back(mi);
        } else if (secKind == SecForm && head == "add" && parts.value(1).toLower() == "button") {
            // Add : Button : Alt+G2 : "GSTR-2B Match" : Display : GSTR-2B
            const QString keyOrTitle = stripQuotes(parts.value(2));
            QString keyLabel = "F10";
            QString btnTitle = keyOrTitle;
            int actIdx = 3;
            if (parts.size() >= 5 && (keyOrTitle.contains('+') || keyOrTitle.startsWith('F', Qt::CaseInsensitive))) {
                keyLabel = keyOrTitle;
                btnTitle = stripQuotes(parts.value(3));
                actIdx = 4;
            }
            const QString verb = parts.value(actIdx);
            const QString target = parts.size() > actIdx + 1 ? parts.value(actIdx + 1) : btnTitle;
            TdlButtonItem bi;
            bi.targetForm = secTarget;
            bi.keyLabel = keyLabel;
            bi.title = btnTitle;
            bi.actionId = mapTdlTargetToAction(verb, target);
            bi.sourceAddon = addon.name;
            addon.buttons.push_back(bi);
        } else if (secKind == SecSystemUdf && parts.size() >= 2) {
            TdlUdfDef u;
            u.name = stripQuotes(parts[0]);
            u.dataType = stripQuotes(parts[1]);
            u.index = parts.value(2).toInt();
            if (!u.name.isEmpty()) addon.udfs.push_back(u);
        }
    }

    return addon;
}

TdlAddon parseTdlFile(const QString& filePath, QString* errorOut) {
    if (errorOut) errorOut->clear();
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QObject::tr("Cannot open TDL file: %1").arg(f.errorString());
        return {};
    }
    const QByteArray raw = f.readAll();
    const bool looksBinary = filePath.endsWith(".tcp", Qt::CaseInsensitive) || raw.contains('\0');
    if (looksBinary) {
        TdlAddon tcp;
        tcp.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        tcp.filePath = filePath;
        tcp.name = QFileInfo(filePath).fileName();
        tcp.isBinaryTcp = true;
        tcp.warnings << QObject::tr("Compiled .tcp binary format is proprietary to Tally Solutions; provide plain-text .tdl/.txt source for full menu/button integration.");
        return tcp;
    }
    return parseTdlSource(QString::fromUtf8(raw), filePath);
}

QVector<TdlAddon> loadTdlRegistry(const QString& registryJsonPath) {
    QFile f(registryJsonPath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) return {};

    QVector<TdlAddon> out;
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject o = v.toObject();
        const QString path = o["filePath"].toString();
        const bool enabled = o["enabled"].toBool(true);
        TdlAddon addon;
        if (!path.isEmpty() && QFileInfo::exists(path)) {
            addon = parseTdlFile(path);
        } else {
            addon.name = o["name"].toString();
            addon.filePath = path;
            addon.warnings << QObject::tr("File not found on disk: %1").arg(path);
        }
        if (!o["id"].toString().isEmpty()) addon.id = o["id"].toString();
        if (!o["name"].toString().isEmpty()) addon.name = o["name"].toString();
        addon.enabled = enabled;
        out.push_back(addon);
    }
    return out;
}

bool saveTdlRegistry(const QString& registryJsonPath, const QVector<TdlAddon>& addons, QString* errorOut) {
    QJsonArray arr;
    for (const TdlAddon& a : addons) {
        arr.append(QJsonObject{
            {"id", a.id},
            {"name", a.name},
            {"filePath", a.filePath},
            {"enabled", a.enabled}
        });
    }
    QFile f(registryJsonPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = f.errorString();
        return false;
    }
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

QString sampleTdlScript() {
    return QStringLiteral(
        ";; ZBooks / TallyPrime Compatible TDL Sample Add-on\n"
        "[#Menu: Gateway of Tally]\n"
        "    Add : Key Item : \"GSTR-2B Match\" : 2 : Display : GSTR-2B\n"
        "    Add : Key Item : \"e-Invoice Register\" : E : Display : e-Invoice\n"
        "\n"
        "[#Menu: Display More Reports]\n"
        "    Add : Item : \"Quick Godown Stock\" : Display : Godown Summary\n"
        "\n"
        "[#Form: Voucher]\n"
        "    Add : Button : Alt+R : \"Ratio View\" : Display : Ratio Analysis\n"
        "\n"
        "[System: UDF]\n"
        "    DriverMobile : String : 1001\n"
        "    DeliverySlot : String : 1002\n");
}

} // namespace core
