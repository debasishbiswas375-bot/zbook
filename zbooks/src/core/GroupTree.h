#pragma once
#include <QHash>
#include <QVector>
#include <functional>
#include "core/Models.h"

namespace core {

// Returns groups depth-first (parent, then its children...), each level sorted as given.
inline QVector<Group> orderedGroups(const QVector<Group>& all) {
    QHash<QString, QVector<Group>> kids;
    for (const Group& g : all) kids[g.parentId].push_back(g);
    QVector<Group> out;
    std::function<void(const QString&)> walk = [&](const QString& parent) {
        for (const Group& g : kids.value(parent)) { out.push_back(g); walk(g.id); }
    };
    walk(QString());
    return out;
}

} // namespace core
