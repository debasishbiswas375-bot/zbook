#pragma once
#include <QString>
#include "storage/Db.h"

namespace storage::vouchers {
constexpr int kLatestVersion = 2;
// Upgrades one yearly voucher file (vouch_YYYY-YY.zdb) to kLatestVersion, step by step.
bool migrate(Db& db, QString* err);
}
