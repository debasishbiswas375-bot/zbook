#pragma once
#include <QString>
#include "storage/Db.h"

namespace storage::masters {

constexpr int kLatestVersion = 5;

// Upgrades masters.zdb from whatever version it is at to kLatestVersion.
// Every step runs in its own transaction, so a failed step changes nothing.
bool migrate(Db& db, QString* err);

// Inserts the default chart of accounts (groups + Cash ledger). Used on company creation.
bool seedDefaults(Db& db, QString* err);

} // namespace storage::masters
