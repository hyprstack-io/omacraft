// Copied from REKTify (src/catalog.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// One security control: what to look for, why it matters, and how to fix it.
// Loaded from helper/checks/<ID>/meta.json, the same directory the root helper
// runs check.sh and fix.sh from, so what the window shows is what runs.
struct Check {
    QString id;
    QString title;
    QString category;
    QString severity;      // critical, high, medium, low, info
    QString description;
    QString rationale;
    QStringList remediation;
    QString fixSummary;
    QString fixCaution;    // set when a fix can break something people rely on
    QString fixScript;     // the exact fix.sh text, shown before asking to run it
    bool hasFix = false;
    bool hasRevertScript = false;
    QStringList lynis;     // related Lynis test IDs
    QStringList cis;       // related CIS controls, as Wazuh SCA policies name them
};

namespace Catalog {
QVector<Check> load(const QString &directory, QString *error = nullptr);

// 0 for critical through 4 for info, for sorting.
int severityRank(const QString &severity);

// How much a control counts toward the hardening score. Informational
// controls count for nothing, so they never lower it.
int severityWeight(const QString &severity);
}
