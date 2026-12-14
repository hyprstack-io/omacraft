// Copied from REKTify (src/helperstream.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// What rektify-helper reports for one check. The code is the check script's
// exit status: 0 pass, 1 fail, 2 not applicable, 3 needs root, else an error.
struct CheckResult {
    QString id;
    int code = -1;
    QString evidence;
    bool hasBackup = false;
};

// Turns the helper's framed output ("@@" control lines, "| " script output)
// into signals. Output arrives in arbitrary chunks, so it buffers partial lines.
class HelperStream : public QObject {
    Q_OBJECT

public:
    explicit HelperStream(QObject *parent = nullptr) : QObject(parent) {}

    void feed(const QByteArray &bytes);
    void finish();
    void reset();

    bool sawHeader() const { return m_sawHeader; }

signals:
    void header(bool root, int total);
    void checkStarted(const QString &id);
    void checkFinished(const CheckResult &result);
    void fixStarted(const QString &id);
    void fixFinished(const QString &id, int code);
    void reverted(const QString &id, int code);
    void restoreStarted(const QString &path);
    void restored(const QString &path, int code);
    void installed(const QString &package, int code);
    void lynisMissing();
    void lynisReport(const QString &report);
    void rkhunterStarted(const QString &version, bool baseline);
    void rkhunterMissing();
    void rkhunterReport(const QString &report, int code);
    // pacman's verdict on a binary rkhunter flagged: ok, modified, unowned.
    void rkhunterPackage(const QString &verdict, const QString &package, const QString &path);
    void rkhunterBaseline(int code);
    // A named block of command output ("@@SECTION name" … "@@SECTION-END name").
    void section(const QString &name, const QString &text);
    void captureStarted(const QString &iface, const QString &preset, int seconds);
    void captureMissing();
    void packet(const QString &line);
    void captureFinished(int code);
    void output(const QString &line);
    void error(const QString &message);

private:
    void line(const QString &text);

    QByteArray m_buffer;
    QString m_checkId;
    QStringList m_evidence;
    bool m_inReport = false;
    QString m_section;
    QStringList m_report;
    bool m_sawHeader = false;
};

// One warning or suggestion from a Lynis report.
struct LynisItem {
    QString kind;  // warning or suggestion
    QString test;
    QString text;
    QString details;
    QString solution;
};

struct LynisReport {
    int hardeningIndex = -1;
    int testsPerformed = 0;
    QString version;
    QString started;
    QVector<LynisItem> items;
};

// One rkhunter warning, with pacman's word on the files it names.
struct RkhunterWarning {
    QString text;     // the "Warning:" line
    QString details;  // the indented lines under it
    QString verdict;  // ok, modified, unowned, or empty when no packaged file is named
    QString package;
    QString path;
};

struct RkhunterReport {
    QString version;
    bool baseline = false;  // a file-properties baseline existed when it ran
    int code = -1;          // 0 clean, 1 warnings, else rkhunter failed
    QString ranAt;          // ISO date
    QVector<RkhunterWarning> warnings;

    bool ran() const { return code >= 0; }
    QVariantMap toMap() const;
    static RkhunterReport fromMap(const QVariantMap &map);
};

// Parses the helper's "W text" / "+ details" lines.
QVector<RkhunterWarning> parseRkhunterWarnings(const QString &text);

// Parses /var/log/lynis-report.dat style "key=value" and "key[]=a|b|c|" lines.
LynisReport parseLynisReport(const QString &text);
