// Copied from REKTify (src/sources.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QSslCertificate>
#include <QString>
#include <QStringList>
#include <QVector>

// What the hub reads from its sources besides REKTify's own checks: Wazuh's
// configuration assessment (SCA) and file integrity monitoring (FIM) for this
// host's agent, and the Arch security tracker through arch-audit. The parsers
// are free functions so the tests can feed them recorded responses.

struct ScaPolicy {
    QString id;
    QString name;
    int score = -1;
    int pass = 0;
    int fail = 0;
    int invalid = 0;
    int total = 0;
    QString endScan;
};

// One failed SCA check.
struct ScaFinding {
    QString policyId;
    int id = 0;
    QString title;
    QString description;
    QString rationale;
    QString remediation;
    QString file;
    QStringList cis;
};

// A file Wazuh's FIM saw change after its baseline.
struct FimFile {
    QString path;
    QString sha256;
    QString date;   // when Wazuh recorded the latest change
    QString mtime;
    QString perm;
    QString owner;
    int changes = 0;
};

// One Arch Linux security advisory group (AVG) affecting installed packages.
struct Advisory {
    QString name;        // AVG-2901
    QStringList packages;
    QStringList issues;  // CVE IDs
    QString status;      // Vulnerable, Fixed, Unknown
    QString type;        // e.g. "arbitrary code execution"
    QString severity;    // Critical, High, Medium, Low, Unknown
    QString fixed;       // fixed version, empty while there is none
};

// How a Wazuh SCA check relates to REKTify's checks; see data/wazuh-sca.json.
struct ScaLink {
    QStringList checks;
    QString relation;  // fixes, dropin, default, equivalent, partial, conflict, na
    QString note;
};

namespace Sources {

QVector<ScaPolicy> parseScaPolicies(const QByteArray &json);
QVector<ScaFinding> parseScaChecks(const QByteArray &json);
QVector<FimFile> parseFim(const QByteArray &json);
// The agent ID for a name in a /agents response, or empty.
QString parseAgentId(const QByteArray &json, const QString &name);
QVector<Advisory> parseArchAudit(const QByteArray &json, QString *error = nullptr);
// Keyed "policy:id", e.g. "cis_arch_linux:4003".
QHash<QString, ScaLink> parseScaMap(const QByteArray &json);

// REKTify's severity for an arch-audit one.
QString advisorySeverity(const QString &archSeverity);

// The curl/HPKP-style pin of a certificate's public key: "sha256//" + base64
// of the SHA-256 of its SubjectPublicKeyInfo.
QString publicKeyPin(const QSslCertificate &certificate);

}  // namespace Sources
