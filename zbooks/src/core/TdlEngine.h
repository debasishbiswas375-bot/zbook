#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

namespace core {

struct TdlMenuItem {
    QString targetMenu; // "Gateway", "DisplayMoreReports"
    QString title;
    char    hotkey = 0;
    QString actionId;   // e.g. "rep.gstr2", "voucher.sales", "tdl.report:<name>"
    QString sourceAddon;
};

struct TdlButtonItem {
    QString targetForm; // "Gateway", "Voucher"
    QString keyLabel;
    QString title;
    QString actionId;
    QString sourceAddon;
};

struct TdlUdfDef {
    QString name;
    QString dataType;   // String, Amount, Date, Number
    int     index = 0;
};

struct TdlAddon {
    QString id;
    QString name;
    QString filePath;
    bool    enabled = true;
    bool    isBinaryTcp = false;
    QVector<TdlMenuItem>   menus;
    QVector<TdlButtonItem> buttons;
    QVector<TdlUdfDef>     udfs;
    QStringList            warnings;
    int                    lineCount = 0;
};

// Parses a plain-text Tally TDL (.tdl / .txt) script into structured menu items,
// buttons, and UDF declarations. Binary .tcp files are flagged as isBinaryTcp.
TdlAddon parseTdlFile(const QString& filePath, QString* errorOut = nullptr);
TdlAddon parseTdlSource(const QString& sourceText, const QString& filePath, const QString& name = QString());

// Maps common Tally TDL targets ("Balance Sheet", "GSTR-1", "Sales", etc.) to ZBooks action IDs.
QString mapTdlTargetToAction(const QString& verb, const QString& target);

// Loads / saves the list of installed TDL add-ons in JSON format (re-parsing enabled source files on load).
QVector<TdlAddon> loadTdlRegistry(const QString& registryJsonPath);
bool saveTdlRegistry(const QString& registryJsonPath, const QVector<TdlAddon>& addons, QString* errorOut = nullptr);

// Returns a built-in sample Tally TDL script demonstrating custom Gateway shortcuts,
// Voucher quick buttons, and UDF definitions.
QString sampleTdlScript();

} // namespace core
