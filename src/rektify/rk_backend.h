#pragma once

#include <QDateTime>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "rk_findingsmodel.h"
#include "rk_helperstream.h"

class RektifyFilePicker;

// Runs audits, fixes, and Lynis through rektify-helper, and holds what they
// found. Anything that needs root goes through pkexec; the window never runs
// a privileged command itself.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(FindingsModel *findings READ findings CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString activity READ activity NOTIFY busyChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY progressChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY messageChanged)
    Q_PROPERTY(QString log READ log NOTIFY logChanged)
    Q_PROPERTY(bool audited READ audited NOTIFY resultsChanged)
    Q_PROPERTY(bool privileged READ privileged NOTIFY resultsChanged)
    Q_PROPERTY(QString auditedAt READ auditedAt NOTIFY resultsChanged)
    Q_PROPERTY(int score READ score NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY resultsChanged)
    Q_PROPERTY(int revision READ revision NOTIFY resultsChanged)
    Q_PROPERTY(int checkCount READ checkCount CONSTANT)
    Q_PROPERTY(bool lynisInstalled READ lynisInstalled NOTIFY lynisChanged)
    Q_PROPERTY(int lynisIndex READ lynisIndex NOTIFY lynisChanged)
    Q_PROPERTY(QVariantList lynisItems READ lynisItems NOTIFY lynisChanged)
    Q_PROPERTY(QString lynisSummary READ lynisSummary NOTIFY lynisChanged)
    Q_PROPERTY(bool fromSourceTree READ fromSourceTree CONSTANT)
    Q_PROPERTY(bool rkhunterInstalled READ rkhunterInstalled NOTIFY rkhunterChanged)

public:
    // pkexec is a parameter so tests can run the helper without it.
    explicit Backend(const QString &helperPath, const QString &checksDirectory, RektifyFilePicker *picker = nullptr,
                     const QString &pkexec = "pkexec", QObject *parent = nullptr);
    ~Backend() override;

    FindingsModel *findings() { return &m_findings; }
    bool busy() const { return m_process.state() != QProcess::NotRunning; }
    QString activity() const { return busy() ? m_activity : QString(); }
    QString statusText() const { return m_statusText; }
    double progress() const { return m_total > 0 ? double(m_done) / m_total : 0; }
    QString message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }
    QString log() const { return m_log.join('\n'); }
    bool audited() const { return m_audited; }
    bool privileged() const { return m_privileged; }
    QString auditedAt() const;
    int score() const;
    QVariantMap counts() const;
    int revision() const { return m_revision; }
    int checkCount() const { return m_findings.checks().size(); }
    bool lynisInstalled() const;
    int lynisIndex() const { return m_lynis.hardeningIndex; }
    QVariantList lynisItems() const;
    QString lynisSummary() const;
    bool fromSourceTree() const { return m_fromSourceTree; }
    bool rkhunterInstalled() const;
    const RkhunterReport &rkhunter() const { return m_rkhunter; }
    void setFromSourceTree(bool value) { m_fromSourceTree = value; }

    Q_INVOKABLE void runAudit(bool privileged = true);
    Q_INVOKABLE void applyFixes(const QStringList &ids);
    Q_INVOKABLE void revertFix(const QString &id);
    // Puts files back as their package shipped them (for file-integrity alerts).
    Q_INVOKABLE void restoreFiles(const QStringList &paths);
    Q_INVOKABLE void runLynis(bool privileged = true);
    Q_INVOKABLE void installLynis();
    // rkhunter always runs as root; it can't read what it checks otherwise.
    Q_INVOKABLE void runRkhunter();
    Q_INVOKABLE void updateRkhunterBaseline();
    Q_INVOKABLE void installRkhunter();
    // Installs tcpdump or nmap from the repositories.
    Q_INVOKABLE void installTool(const QString &name);
    // Network views: every process's sockets, a packet capture, the firewall.
    Q_INVOKABLE void listListeners();
    Q_INVOKABLE void capturePackets(const QString &iface, const QString &preset, int seconds);
    Q_INVOKABLE void auditFirewall();
    // A root task from the Network tab: the IDS, Tor, MAC randomization or
    // undoing one of them. verb and arg must be one of the fixed pairs in
    // systemTaskAllowed(); the helper checks them again. Ends with
    // operationFinished("task-" + verb, ok).
    Q_INVOKABLE void systemTask(const QString &verb, const QString &arg);
    static bool systemTaskAllowed(const QString &verb, const QString &arg);
    // Saves text the user generated (rules, profiles) where they pick.
    Q_INVOKABLE void saveText(const QString &suggestedName, const QString &content);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void dismissMessage();
    Q_INVOKABLE void exportReport();

    Q_INVOKABLE QVariantMap details(const QString &id) const;
    // Failing checks with an automated fix, for the "fix several" dialog.
    Q_INVOKABLE QVariantList fixableFailures() const;

    QString reportMarkdown() const;
    // Extra report sections (the hub's combined checklist).
    void setReportAppendix(std::function<QString()> appendix) { m_reportAppendix = std::move(appendix); }
    void loadLynisReport(const QString &text);

signals:
    void busyChanged();
    void progressChanged();
    void messageChanged();
    void logChanged();
    void resultsChanged();
    void lynisChanged();
    // A scan finished with a report, or the baseline was updated.
    void rkhunterChanged();
    // A fix, revert, or install finished; QML shows the log.
    void operationFinished(const QString &kind, bool success);
    void fileRestored(const QString &path, int code);
    void sectionReceived(const QString &activity, const QString &name, const QString &text);
    void packetCaptured(const QString &line);
    void captureStarted();
    void captureFinished(bool ok);

private:
    void start(const QString &activity, const QStringList &arguments, bool privileged);
    void finished(int exitCode, QProcess::ExitStatus status);
    void setMessage(const QString &text, bool isError);
    void setStatus(const QString &text);
    void appendLog(const QString &line);
    void recheck(const QStringList &ids);

    QString m_helperPath;
    QString m_pkexec;
    RektifyFilePicker *m_picker;
    bool m_fromSourceTree = false;

    QProcess m_process;
    HelperStream m_stream;
    FindingsModel m_findings;

    QString m_task;
    QString m_activity;
    bool m_runPrivileged = false;
    QString m_statusText;
    int m_total = 0;
    int m_done = 0;
    QString m_message;
    bool m_messageIsError = false;
    QStringList m_log;
    QStringList m_fixed;      // fixes that succeeded in the current run
    QStringList m_fixFailed;

    bool m_audited = false;
    bool m_privileged = false;
    QDateTime m_auditedAt;
    int m_revision = 0;

    std::function<QString()> m_reportAppendix;
    LynisReport m_lynis;
    QDateTime m_lynisAt;
    bool m_lynisMissing = false;
    RkhunterReport m_rkhunter;
    RkhunterReport m_rkhunterNext;
    bool m_rkhunterMissing = false;
    bool m_toolMissing = false;
    QString m_installing;
};
