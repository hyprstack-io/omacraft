// Copied from REKTify (src/sources.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_sources.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSslKey>

namespace {

QJsonArray affectedItems(const QByteArray &json) {
    return QJsonDocument::fromJson(json).object().value("data").toObject().value("affected_items").toArray();
}

QStringList strings(const QJsonValue &value) {
    QStringList out;
    for (const auto &item : value.toArray())
        out << item.toString();
    return out;
}

}  // namespace

namespace Sources {

QVector<ScaPolicy> parseScaPolicies(const QByteArray &json) {
    QVector<ScaPolicy> out;
    for (const auto &value : affectedItems(json)) {
        const auto o = value.toObject();
        ScaPolicy p;
        p.id = o.value("policy_id").toString();
        p.name = o.value("name").toString(p.id);
        p.score = o.value("score").toInt(-1);
        p.pass = o.value("pass").toInt();
        p.fail = o.value("fail").toInt();
        p.invalid = o.value("invalid").toInt();
        p.total = o.value("total_checks").toInt();
        p.endScan = o.value("end_scan").toString();
        if (!p.id.isEmpty())
            out << p;
    }
    return out;
}

QVector<ScaFinding> parseScaChecks(const QByteArray &json) {
    QVector<ScaFinding> out;
    for (const auto &value : affectedItems(json)) {
        const auto o = value.toObject();
        if (o.value("result").toString() != "failed")
            continue;
        ScaFinding f;
        f.policyId = o.value("policy_id").toString();
        f.id = o.value("id").toInt();
        f.title = o.value("title").toString();
        f.description = o.value("description").toString().trimmed();
        f.rationale = o.value("rationale").toString().trimmed();
        f.remediation = o.value("remediation").toString().trimmed();
        f.file = o.value("file").toString();
        for (const auto &c : o.value("compliance").toArray()) {
            const auto co = c.toObject();
            if (co.value("key").toString() == "cis")
                f.cis << co.value("value").toString();
        }
        out << f;
    }
    return out;
}

QVector<FimFile> parseFim(const QByteArray &json) {
    QVector<FimFile> out;
    for (const auto &value : affectedItems(json)) {
        const auto o = value.toObject();
        if (o.contains("type") && o.value("type").toString() != "file")
            continue;
        FimFile f;
        f.path = o.value("file").toString();
        f.sha256 = o.value("sha256").toString();
        f.date = o.value("date").toString();
        f.mtime = o.value("mtime").toString();
        f.perm = o.value("perm").toString();
        f.owner = o.value("uname").toString();
        f.changes = o.value("changes").toInt();
        if (!f.path.isEmpty())
            out << f;
    }
    return out;
}

QString parseAgentId(const QByteArray &json, const QString &name) {
    for (const auto &value : affectedItems(json)) {
        const auto o = value.toObject();
        if (o.value("name").toString() == name)
            return o.value("id").toString();
    }
    return {};
}

QVector<Advisory> parseArchAudit(const QByteArray &json, QString *error) {
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(json, &parseError);
    if (!doc.isArray()) {
        if (error)
            *error = json.trimmed().isEmpty() ? QString("arch-audit printed nothing.")
                                              : QString("arch-audit's output isn't JSON: %1").arg(parseError.errorString());
        return {};
    }
    QVector<Advisory> out;
    for (const auto &value : doc.array()) {
        const auto o = value.toObject();
        Advisory a;
        a.name = o.value("name").toString();
        a.packages = strings(o.value("packages"));
        a.issues = strings(o.value("issues"));
        a.status = o.value("status").toString();
        a.type = o.value("type").toString();
        a.severity = o.value("severity").toString();
        a.fixed = o.value("fixed").toString();
        if (!a.name.isEmpty())
            out << a;
    }
    if (error)
        error->clear();
    return out;
}

QHash<QString, ScaLink> parseScaMap(const QByteArray &json) {
    QHash<QString, ScaLink> out;
    const auto root = QJsonDocument::fromJson(json).object();
    for (auto policy = root.begin(); policy != root.end(); ++policy) {
        if (!policy.value().isObject())
            continue;
        const auto checks = policy.value().toObject();
        for (auto it = checks.begin(); it != checks.end(); ++it) {
            const auto o = it.value().toObject();
            ScaLink link;
            link.checks = strings(o.value("checks"));
            link.relation = o.value("relation").toString("na");
            link.note = o.value("note").toString();
            out.insert(policy.key() + ":" + it.key(), link);
        }
    }
    return out;
}

QString advisorySeverity(const QString &archSeverity) {
    const QString s = archSeverity.toLower();
    if (s == "critical" || s == "high" || s == "medium" || s == "low")
        return s;
    // "Unknown" means the security team hasn't rated it yet, not that it's harmless.
    return "medium";
}

QString publicKeyPin(const QSslCertificate &certificate) {
    if (certificate.isNull())
        return {};
    return "sha256//" + QCryptographicHash::hash(certificate.publicKey().toDer(), QCryptographicHash::Sha256).toBase64();
}

}  // namespace Sources
