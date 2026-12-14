// Copied from REKTify (src/catalog.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_catalog.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace {

QString readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll());
}

QStringList strings(const QJsonValue &value) {
    QStringList out;
    for (const auto &item : value.toArray())
        out << item.toString();
    return out;
}

}  // namespace

namespace Catalog {

QVector<Check> load(const QString &directory, QString *error) {
    QVector<Check> checks;
    const QDir dir(directory);
    if (!dir.exists()) {
        if (error)
            *error = QString("The check catalog is missing: %1").arg(directory);
        return checks;
    }

    QStringList problems;
    for (const auto &id : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString base = dir.filePath(id);
        if (!QFile::exists(base + "/check.sh"))
            continue;

        QJsonParseError parseError;
        const auto doc = QJsonDocument::fromJson(readText(base + "/meta.json").toUtf8(), &parseError);
        if (!doc.isObject()) {
            problems << QString("%1: %2").arg(id, parseError.errorString());
            continue;
        }
        const auto meta = doc.object();

        Check check;
        check.id = id;
        check.title = meta.value("title").toString(id);
        check.category = meta.value("category").toString("Other");
        check.severity = meta.value("severity").toString("medium");
        check.description = meta.value("description").toString();
        check.rationale = meta.value("rationale").toString();
        check.remediation = strings(meta.value("remediation"));
        check.fixSummary = meta.value("fixSummary").toString();
        check.fixCaution = meta.value("fixCaution").toString();
        check.lynis = strings(meta.value("lynis"));
        check.cis = strings(meta.value("cis"));
        check.hasFix = QFile::exists(base + "/fix.sh");
        check.hasRevertScript = QFile::exists(base + "/revert.sh");
        if (check.hasFix)
            check.fixScript = readText(base + "/fix.sh");
        checks << check;
    }

    if (error)
        *error = problems.isEmpty() ? QString() : "Some checks could not be read: " + problems.join("; ");
    return checks;
}

int severityRank(const QString &severity) {
    static const QStringList order{"critical", "high", "medium", "low", "info"};
    const int i = order.indexOf(severity);
    return i < 0 ? 2 : i;
}

int severityWeight(const QString &severity) {
    switch (severityRank(severity)) {
    case 0: return 10;
    case 1: return 6;
    case 2: return 3;
    case 3: return 1;
    default: return 0;
    }
}

}  // namespace Catalog
