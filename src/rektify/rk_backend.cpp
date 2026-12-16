#include "rk_backend.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <cmath>

#include "rk_filepicker.h"

namespace {

// Keep the fix/Lynis log readable; Lynis alone prints thousands of lines.
constexpr int kMaxLogLines = 600;

QString lynisUrl(const QString &test) {
    return test.isEmpty() ? QString() : QString("https://cisofy.com/lynis/controls/%1/").arg(test);
}

}  // namespace

Backend::Backend(const QString &helperPath, const QString &checksDirectory, RektifyFilePicker *picker,
                 const QString &pkexec, QObject *parent)
    : QObject(parent), m_helperPath(helperPath), m_pkexec(pkexec), m_picker(picker) {
    QString error;
    m_findings.setChecks(Catalog::load(checksDirectory, &error));
    if (!error.isEmpty())
        setMessage(error, true);
    else if (!QFileInfo(helperPath).isExecutable())
        setMessage(QString("The audit helper is missing or not executable: %1").arg(helperPath), true);

    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyReadStandardOutput, this,
            [this] { m_stream.feed(m_process.readAllStandardOutput()); });
    connect(&m_process, &QProcess::finished, this, &Backend::finished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setMessage(QString("Could not start %1: %2").arg(m_process.program(), m_process.errorString()), true);
            emit busyChanged();
        }
    });

    connect(&m_stream, &HelperStream::header, this, [this](bool root, int total) {
        m_total = total;
        m_done = 0;
        if (m_activity == "audit")
            m_privileged = root;
        emit progressChanged();
    });
    connect(&m_stream, &HelperStream::checkStarted, this, [this](const QString &id) {
        const auto *check = m_findings.check(id);
        setStatus(QString("Checking %1 of %2: %3").arg(m_done + 1).arg(m_total).arg(check ? check->title : id));
    });
    connect(&m_stream, &HelperStream::checkFinished, this, [this](const CheckResult &result) {
        m_findings.setResult(result);
        ++m_done;
        ++m_revision;
        emit progressChanged();
        emit resultsChanged();
    });
    connect(&m_stream, &HelperStream::fixStarted, this, [this](const QString &id) {
        const auto *check = m_findings.check(id);
        const QString title = check ? check->title : id;
        setStatus(QString("Fixing: %1").arg(title));
        appendLog(QString("── %1 (%2)").arg(title, id));
    });
    connect(&m_stream, &HelperStream::fixFinished, this, [this](const QString &id, int code) {
        (code == 0 ? m_fixed : m_fixFailed) << id;
        appendLog(code == 0 ? "Done." : QString("Failed (exit %1); the previous state was restored.").arg(code));
        appendLog("");
        ++m_done;
        emit progressChanged();
    });
    connect(&m_stream, &HelperStream::reverted, this, [this](const QString &id, int code) {
        (code == 0 ? m_fixed : m_fixFailed) << id;
    });
    connect(&m_stream, &HelperStream::restoreStarted, this, [this](const QString &path) {
        setStatus("Restoring " + path);
        appendLog("── " + path);
    });
    connect(&m_stream, &HelperStream::restored, this, [this](const QString &path, int code) {
        (code == 0 ? m_fixed : m_fixFailed) << path;
        appendLog(code == 0 ? "Restored from its package." : QString("Not restored (exit %1).").arg(code));
        appendLog("");
        ++m_done;
        emit progressChanged();
        emit fileRestored(path, code);
    });
    connect(&m_stream, &HelperStream::rkhunterMissing, this, [this] { m_rkhunterMissing = true; });
    connect(&m_stream, &HelperStream::rkhunterStarted, this, [this](const QString &version, bool baseline) {
        m_rkhunterNext = {};
        m_rkhunterNext.version = version;
        m_rkhunterNext.baseline = baseline;
    });
    connect(&m_stream, &HelperStream::rkhunterReport, this, [this](const QString &text, int code) {
        m_rkhunterNext.code = code;
        m_rkhunterNext.warnings = parseRkhunterWarnings(text);
    });
    connect(&m_stream, &HelperStream::rkhunterPackage, this,
            [this](const QString &verdict, const QString &package, const QString &path) {
        // A warning can name several files; the worst verdict wins.
        static const QStringList order{"ok", "unowned", "modified"};
        for (auto &w : m_rkhunterNext.warnings) {
            if (!(w.text + "\n" + w.details).contains(path))
                continue;
            if (order.indexOf(verdict) >= order.indexOf(w.verdict)) {
                w.verdict = verdict;
                w.package = package == "-" ? QString() : package;
                w.path = path;
            }
        }
    });
    connect(&m_stream, &HelperStream::rkhunterBaseline, this, [this](int code) {
        if (code != 0)
            m_fixFailed << "baseline";
        else
            m_fixed << "baseline";
    });
    connect(&m_stream, &HelperStream::section, this, [this](const QString &name, const QString &text) {
        emit sectionReceived(m_activity, name, text);
    });
    connect(&m_stream, &HelperStream::packet, this, &Backend::packetCaptured);
    connect(&m_stream, &HelperStream::captureMissing, this, [this] { m_toolMissing = true; });
    connect(&m_stream, &HelperStream::captureStarted, this, [this](const QString &iface, const QString &, int seconds) {
        setStatus(QString("Capturing on %1 for %2 s…").arg(iface).arg(seconds));
        emit captureStarted();
    });
    connect(&m_stream, &HelperStream::installed, this, [this](const QString &, int code) {
        if (code != 0)
            m_fixFailed << "install";
    });
    connect(&m_stream, &HelperStream::lynisMissing, this, [this] { m_lynisMissing = true; });
    connect(&m_stream, &HelperStream::lynisReport, this, [this](const QString &text) { loadLynisReport(text); });
    connect(&m_stream, &HelperStream::output, this, [this](const QString &line) {
        appendLog(line);
        if (m_activity == "lynis" && !line.trimmed().isEmpty() && !line.trimmed().startsWith('-'))
            setStatus("Lynis: " + line.trimmed().left(90));
        // rkhunter prints a heading per group of tests; show those.
        if (m_activity == "rkhunter" && (line.startsWith("Checking ") || line.startsWith("  Performing ")))
            setStatus("rkhunter: " + line.trimmed().left(90));
    });
    connect(&m_stream, &HelperStream::error, this, [this](const QString &text) {
        setMessage(text, true);
        appendLog(text);
    });
}

Backend::~Backend() {
    // A QProcess that dies with its owner waits for the process and emits finished
    // from its own destructor, after this object is half gone. Unhook first.
    disconnect(&m_process, nullptr, this, nullptr);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

// -- Running the helper ------------------------------------------------------

void Backend::start(const QString &activity, const QStringList &arguments, bool privileged) {
    if (busy())
        return;
    m_stream.reset();
    m_activity = activity;
    m_runPrivileged = privileged;
    m_total = 0;
    m_done = 0;
    m_fixed.clear();
    m_fixFailed.clear();
    m_lynisMissing = false;
    m_rkhunterMissing = false;
    m_toolMissing = false;
    m_rkhunterNext = {};
    if (activity != "audit" && activity != "recheck") {
        m_log.clear();
        emit logChanged();
    }

    if (privileged) {
        if (QStandardPaths::findExecutable(m_pkexec).isEmpty() && !QFileInfo(m_pkexec).isExecutable()) {
            setMessage("pkexec is missing, so REKTify can't ask for administrator rights. Install polkit.", true);
            return;
        }
        m_process.start(m_pkexec, QStringList{m_helperPath} + arguments);
    } else {
        m_process.start(m_helperPath, arguments);
    }
    m_process.closeWriteChannel();
    setStatus(privileged ? "Waiting for administrator authorization…" : "Starting…");
    emit busyChanged();
}

void Backend::finished(int exitCode, QProcess::ExitStatus status) {
    m_stream.finish();
    const QString activity = m_activity;
    QStringList recheckIds;

    // pkexec exits 126 when the password dialog is dismissed and 127 when
    // authorization is refused, before the helper prints anything.
    const bool denied = m_runPrivileged && !m_stream.sawHeader() && (exitCode == 126 || exitCode == 127);
    if (denied) {
        setMessage(activity == "audit"
                       ? "Administrator access was cancelled, so nothing was checked. Press Shift+Space to run "
                         "the checks that don't need it."
                       : "Administrator access was cancelled, so nothing was changed.",
                   true);
    } else if (status == QProcess::CrashExit) {
        setMessage("The helper stopped before it finished.", true);
    } else if (activity == "audit") {
        m_audited = true;
        m_auditedAt = QDateTime::currentDateTime();
        const int skipped = counts().value("root").toInt();
        if (!m_privileged && skipped > 0)
            setMessage(QString("Audited without administrator rights: %1 checks need them to look. Press Space to "
                               "run the full audit.").arg(skipped),
                       false);
        else if (!m_messageIsError || m_message.isEmpty())
            setMessage({}, false);
    } else if (activity == "fix") {
        recheckIds = m_fixed + m_fixFailed;
        const QString summary =
            m_fixFailed.isEmpty() ? QString("Applied %1 fix%2.").arg(m_fixed.size()).arg(m_fixed.size() == 1 ? "" : "es")
                                  : QString("%1 fix%2 applied, %3 failed and %4 rolled back.")
                                        .arg(m_fixed.size()).arg(m_fixed.size() == 1 ? "" : "es")
                                        .arg(m_fixFailed.size()).arg(m_fixFailed.size() == 1 ? "was" : "were");
        setMessage(summary, !m_fixFailed.isEmpty());
        emit operationFinished("fix", m_fixFailed.isEmpty() && exitCode == 0);
    } else if (activity == "revert") {
        recheckIds = m_fixed + m_fixFailed;
        const bool ok = exitCode == 0 && m_fixFailed.isEmpty();
        setMessage(ok ? "Reverted the fix." : "Reverting failed; see the log.", !ok);
        emit operationFinished("revert", ok);
    } else if (activity == "restore") {
        const bool ok = exitCode == 0 && m_fixFailed.isEmpty() && !m_fixed.isEmpty();
        setMessage(ok ? QString("Restored %1 file%2 from %3 package.").arg(m_fixed.size()).arg(m_fixed.size() == 1 ? "" : "s")
                                .arg(m_fixed.size() == 1 ? "its" : "their")
                      : QString("%1 file%2 could not be restored; see the log.").arg(qMax(1, int(m_fixFailed.size())))
                                .arg(m_fixFailed.size() == 1 ? "" : "s"),
                   !ok);
        // pacman -Qkk is how REKTify itself sees modified package files.
        if (m_findings.check("FINT-PACKAGE-FILES"))
            recheckIds << "FINT-PACKAGE-FILES";
        emit operationFinished("restore", ok);
    } else if (activity == "lynis") {
        if (m_lynisMissing)
            setMessage("Lynis is not installed. Press I to install it from the Arch repositories.", true);
        else if (m_lynis.items.isEmpty() && m_lynis.hardeningIndex < 0)
            setMessage(QString("Lynis finished without writing a report (exit %1).").arg(exitCode), true);
        else
            setMessage({}, false);
    } else if (activity == "install") {
        const bool ok = exitCode == 0 && m_fixFailed.isEmpty();
        const bool rk = m_installing == "rkhunter";
        const bool lynis = m_installing == "lynis";
        setMessage(ok ? (rk ? "rkhunter is installed. Press H to scan for rootkits."
                            : lynis ? "Lynis is installed. Press L to run it." : m_installing + " is installed.")
                      : QString("Installing %1 failed; see the log.").arg(m_installing),
                   !ok);
        emit lynisChanged();
        emit rkhunterChanged();
        emit operationFinished(rk ? "install-rkhunter" : lynis ? "install" : "install-" + m_installing, ok);
    } else if (activity == "capture") {
        const bool ok = !m_toolMissing && exitCode == 0;
        setMessage(m_toolMissing ? "tcpdump is not installed; install it from the Traffic view."
                   : ok ? QString() : QString("The capture stopped with an error (exit %1); see the log.").arg(exitCode),
                   !ok);
        emit captureFinished(ok);
    } else if (activity == "task") {
        const bool ok = exitCode == 0;
        if (!ok)
            setMessage(QString("That didn't work (exit %1), and what it changed was put back; see the log.").arg(exitCode), true);
        else
            setMessage({}, false);
        emit operationFinished("task-" + m_task, ok);
    } else if (activity == "listeners" || activity == "firewall") {
        if (exitCode != 0)
            setMessage(QString("Reading the %1 failed (exit %2); see the log.")
                           .arg(activity == "firewall" ? "firewall" : "sockets").arg(exitCode), true);
        else
            setMessage({}, false);
        emit operationFinished(activity, exitCode == 0);
    } else if (activity == "rkhunter") {
        if (m_rkhunterMissing) {
            setMessage("rkhunter is not installed. Install it from the checklist, or: sudo pacman -S rkhunter", true);
        } else if (!m_rkhunterNext.ran() || m_rkhunterNext.code > 1) {
            setMessage(QString("rkhunter didn't finish its scan (exit %1); see the log.")
                           .arg(m_rkhunterNext.ran() ? m_rkhunterNext.code : exitCode), true);
        } else {
            m_rkhunterNext.ranAt = QDateTime::currentDateTime().toString(Qt::ISODate);
            m_rkhunter = m_rkhunterNext;
            const int n = m_rkhunter.warnings.size();
            setMessage(n == 0 ? "rkhunter found nothing." : QString("rkhunter raised %1 warning%2; they're on the checklist.")
                                                               .arg(n).arg(n == 1 ? "" : "s"), false);
            emit rkhunterChanged();
        }
        emit operationFinished("rkhunter", m_rkhunter.ran());
    } else if (activity == "baseline") {
        const bool ok = exitCode == 0 && m_fixFailed.isEmpty() && !m_fixed.isEmpty();
        if (ok)
            m_rkhunter.baseline = true;
        setMessage(ok ? "rkhunter's baseline now matches this system. Scan again (H) to check against it."
                      : "Updating rkhunter's baseline failed; see the log.", !ok);
        emit rkhunterChanged();
        emit operationFinished("baseline", ok);
    }

    m_activity.clear();
    ++m_revision;
    setStatus({});
    emit resultsChanged();
    emit busyChanged();

    // Show the effect of a fix right away. authorization is usually still
    // cached, so this rarely asks for the password again.
    if (!denied && !recheckIds.isEmpty())
        recheck(recheckIds);
}

void Backend::recheck(const QStringList &ids) {
    start("recheck", QStringList{"audit"} + ids, true);
}

void Backend::runAudit(bool privileged) {
    start("audit", {"audit"}, privileged);
}

void Backend::applyFixes(const QStringList &ids) {
    QStringList valid;
    for (const auto &id : ids) {
        const auto *check = m_findings.check(id);
        if (check && check->hasFix && !valid.contains(id))
            valid << id;
    }
    if (valid.isEmpty())
        return;
    start("fix", QStringList{"fix"} + valid, true);
    m_total = valid.size();
}

void Backend::revertFix(const QString &id) {
    if (m_findings.check(id))
        start("revert", {"revert", id}, true);
}

void Backend::restoreFiles(const QStringList &paths) {
    // The helper validates each path again; this only drops obvious junk.
    QStringList valid;
    for (const auto &path : paths)
        if (path.startsWith('/') && !path.contains("/../") && !valid.contains(path))
            valid << path;
    if (valid.isEmpty())
        return;
    start("restore", QStringList{"restore-file"} + valid, true);
    m_total = valid.size();
}

void Backend::runLynis(bool privileged) {
    if (!lynisInstalled()) {
        setMessage("Lynis is not installed. Press I to install it from the Arch repositories.", true);
        return;
    }
    start("lynis", {"lynis"}, privileged);
}

void Backend::installLynis() {
    m_installing = "lynis";
    start("install", {"install-lynis"}, true);
}

bool Backend::rkhunterInstalled() const {
    // rkhunter lives in /usr/bin on Arch, but PATH may not include sbin dirs elsewhere.
    return !QStandardPaths::findExecutable("rkhunter").isEmpty()
           || !QStandardPaths::findExecutable("rkhunter", {"/usr/bin", "/usr/sbin", "/usr/local/bin"}).isEmpty();
}

void Backend::runRkhunter() {
    if (!rkhunterInstalled()) {
        setMessage("rkhunter is not installed. Install it from the checklist, or: sudo pacman -S rkhunter", true);
        return;
    }
    start("rkhunter", {"rkhunter"}, true);
}

void Backend::updateRkhunterBaseline() {
    if (rkhunterInstalled())
        start("baseline", {"rkhunter-baseline"}, true);
}

void Backend::installTool(const QString &name) {
    static const QStringList tools{"tcpdump", "nmap", "tor", "torsocks", "proxychains-ng", "nyx", "torbrowser-launcher"};
    if (!tools.contains(name))
        return;
    m_installing = name;
    start("install", {"install-tool", name}, true);
}

void Backend::listListeners() {
    start("listeners", {"listeners"}, true);
}

void Backend::capturePackets(const QString &iface, const QString &preset, int seconds) {
    // The helper checks all three again; these only keep junk out of argv.
    static const QRegularExpression ifaceRe("^[A-Za-z0-9][A-Za-z0-9._-]{0,14}$");
    if (!ifaceRe.match(iface).hasMatch() || !QStringList{"all", "tcp", "udp", "dns", "http", "tls", "ftp", "icmp", "arp", "plaintext"}.contains(preset)
        || !QList<int>{10, 30, 60, 120}.contains(seconds))
        return;
    start("capture", {"capture", iface, preset, QString::number(seconds)}, true);
}

bool Backend::systemTaskAllowed(const QString &verb, const QString &arg) {
    static const QRegularExpression ifaceRe("^[A-Za-z0-9][A-Za-z0-9._-]{0,14}$");
    if (verb == "ids-enable")
        return ifaceRe.match(arg).hasMatch() && arg != "lo";
    if (verb == "ids-disable" || verb == "ids-update-rules" || verb == "tor-disable")
        return arg.isEmpty();
    if (verb == "tor-enable")
        return arg == "client";
    if (verb == "mac-random")
        return QStringList{"stable", "random", "off"}.contains(arg);
    if (verb == "undo")
        return QStringList{"ids", "tor", "mac"}.contains(arg);
    return false;
}

void Backend::systemTask(const QString &verb, const QString &arg) {
    if (!systemTaskAllowed(verb, arg))
        return;
    m_task = verb;
    start("task", arg.isEmpty() ? QStringList{verb} : QStringList{verb, arg}, true);
}

void Backend::auditFirewall() {
    start("firewall", {"firewall"}, true);
}

void Backend::saveText(const QString &suggestedName, const QString &content) {
    if (!m_picker)
        return;
    m_picker->saveFile("Save", suggestedName, [this, content](const QString &path, const QString &error) {
        if (path.isEmpty()) {
            if (!error.isEmpty())
                setMessage("Couldn't save: " + error, true);
            return;
        }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(content.toUtf8()) < 0 || !file.commit()) {
            setMessage("Couldn't save " + path + ": " + file.errorString(), true);
            return;
        }
        setMessage("Saved " + path, false);
    });
}

void Backend::installRkhunter() {
    m_installing = "rkhunter";
    start("install", {"install-rkhunter"}, true);
}

void Backend::cancel() {
    if (!busy())
        return;
    if (m_runPrivileged) {
        // pkexec runs the helper as root, out of reach of our signals.
        setMessage("The helper is running as root and can't be stopped from here; it will finish on its own.", false);
        return;
    }
    m_process.terminate();
}

void Backend::dismissMessage() {
    setMessage({}, false);
}

void Backend::setMessage(const QString &text, bool isError) {
    if (text == m_message && isError == m_messageIsError)
        return;
    m_message = text;
    m_messageIsError = isError;
    emit messageChanged();
}

void Backend::setStatus(const QString &text) {
    if (text == m_statusText)
        return;
    m_statusText = text;
    emit progressChanged();
}

void Backend::appendLog(const QString &line) {
    m_log << line;
    if (m_log.size() > kMaxLogLines)
        m_log.erase(m_log.begin(), m_log.begin() + (m_log.size() - kMaxLogLines));
    emit logChanged();
}

// -- What the window shows ---------------------------------------------------

QString Backend::auditedAt() const {
    return m_auditedAt.isValid() ? m_auditedAt.toString("ddd d MMM, HH:mm") : QString();
}

int Backend::score() const {
    int earned = 0, possible = 0;
    for (const auto &check : m_findings.checks()) {
        const QString s = m_findings.status(check.id);
        if (s != "pass" && s != "fail")
            continue;
        const int weight = Catalog::severityWeight(check.severity);
        possible += weight;
        if (s == "pass")
            earned += weight;
    }
    return possible == 0 ? -1 : int(std::lround(100.0 * earned / possible));
}

QVariantMap Backend::counts() const {
    QVariantMap out{{"fail", 0}, {"pass", 0}, {"na", 0}, {"root", 0}, {"error", 0}, {"pending", 0},
                    {"critical", 0}, {"high", 0}, {"medium", 0}, {"low", 0}, {"info", 0}, {"fixable", 0}};
    for (const auto &check : m_findings.checks()) {
        const QString s = m_findings.status(check.id);
        out[s] = out[s].toInt() + 1;
        if (s == "fail") {
            out[check.severity] = out[check.severity].toInt() + 1;
            if (check.hasFix)
                out["fixable"] = out["fixable"].toInt() + 1;
        }
    }
    return out;
}

QVariantMap Backend::details(const QString &id) const {
    const auto *check = m_findings.check(id);
    if (!check)
        return {};
    const auto *result = m_findings.result(id);

    QVariantList lynisMatches;
    for (const auto &item : m_lynis.items)
        if (check->lynis.contains(item.test))
            lynisMatches << QVariantMap{{"kind", item.kind}, {"test", item.test}, {"text", item.text}};
    QVariantList lynisRefs;
    for (const auto &test : check->lynis)
        lynisRefs << QVariantMap{{"test", test}, {"url", lynisUrl(test)}};

    return {
        {"id", check->id},
        {"title", check->title},
        {"category", check->category},
        {"severity", check->severity},
        {"description", check->description},
        {"rationale", check->rationale},
        {"remediation", check->remediation},
        {"fixSummary", check->fixSummary},
        {"fixCaution", check->fixCaution},
        {"fixScript", check->fixScript},
        {"hasFix", check->hasFix},
        {"lynis", lynisRefs},
        {"lynisMatches", lynisMatches},
        {"cis", check->cis},
        {"status", m_findings.status(id)},
        {"evidence", result ? result->evidence : QString()},
        {"hasBackup", result && result->hasBackup},
    };
}

QVariantList Backend::fixableFailures() const {
    QVariantList out;
    for (const auto &check : m_findings.checks()) {
        if (!check.hasFix || m_findings.status(check.id) != "fail")
            continue;
        out << QVariantMap{{"id", check.id},
                           {"title", check.title},
                           {"severity", check.severity},
                           {"rank", Catalog::severityRank(check.severity)},
                           {"summary", check.fixSummary},
                           {"caution", check.fixCaution}};
    }
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("rank").toInt() < b.toMap().value("rank").toInt();
    });
    return out;
}

// -- Lynis -------------------------------------------------------------------

bool Backend::lynisInstalled() const {
    return !QStandardPaths::findExecutable("lynis").isEmpty();
}

void Backend::loadLynisReport(const QString &text) {
    m_lynis = parseLynisReport(text);
    m_lynisAt = QDateTime::currentDateTime();
    ++m_revision;
    emit lynisChanged();
    emit resultsChanged();
}

QVariantList Backend::lynisItems() const {
    QVariantList out;
    for (const auto &item : m_lynis.items) {
        QString related;
        for (const auto &check : m_findings.checks())
            if (check.lynis.contains(item.test)) {
                related = check.id;
                break;
            }
        out << QVariantMap{{"kind", item.kind},
                           {"test", item.test},
                           {"text", item.text},
                           {"details", item.details},
                           {"solution", item.solution},
                           {"url", lynisUrl(item.test)},
                           {"related", related}};
    }
    return out;
}

QString Backend::lynisSummary() const {
    if (!m_lynisAt.isValid())
        return {};
    int warnings = 0;
    for (const auto &item : m_lynis.items)
        warnings += item.kind == "warning";
    QStringList parts;
    if (!m_lynis.version.isEmpty())
        parts << "Lynis " + m_lynis.version;
    if (m_lynis.testsPerformed > 0)
        parts << QString("%1 tests").arg(m_lynis.testsPerformed);
    parts << QString("%1 warning%2, %3 suggestion%4")
                 .arg(warnings).arg(warnings == 1 ? "" : "s")
                 .arg(m_lynis.items.size() - warnings).arg(m_lynis.items.size() - warnings == 1 ? "" : "s");
    parts << "ran " + m_lynisAt.toString("HH:mm");
    return parts.join(" · ");
}

// -- Report ------------------------------------------------------------------

QString Backend::reportMarkdown() const {
    QStringList md;
    const auto c = counts();
    md << "# REKTify security report" << ""
       << QString("- Host: %1").arg(QSysInfo::machineHostName())
       << QString("- Audited: %1%2").arg(m_auditedAt.isValid() ? m_auditedAt.toString(Qt::ISODate) : "not yet",
                                         m_privileged ? " (with administrator rights)" : " (without administrator rights)");
    const int s = score();
    md << QString("- Hardening score: %1").arg(s < 0 ? "n/a" : QString("%1/100").arg(s))
       << QString("- %1 failed, %2 passed, %3 not applicable, %4 need administrator rights")
              .arg(c["fail"].toInt()).arg(c["pass"].toInt()).arg(c["na"].toInt()).arg(c["root"].toInt());
    if (m_lynis.hardeningIndex >= 0)
        md << QString("- Lynis hardening index: %1").arg(m_lynis.hardeningIndex);
    md << "";

    auto section = [&](const QString &heading, const QString &status, bool full) {
        QVector<const Check *> list;
        for (const auto &check : m_findings.checks())
            if (m_findings.status(check.id) == status)
                list << &check;
        if (list.isEmpty())
            return;
        std::stable_sort(list.begin(), list.end(), [](const Check *a, const Check *b) {
            return Catalog::severityRank(a->severity) < Catalog::severityRank(b->severity);
        });
        md << "## " + heading << "";
        for (const auto *check : list) {
            if (!full) {
                md << QString("- %1 (`%2`)").arg(check->title, check->id);
                continue;
            }
            md << QString("### %1").arg(check->title) << ""
               << QString("`%1` · %2 · %3").arg(check->id, check->severity, check->category) << ""
               << check->rationale << "";
            const auto *r = m_findings.result(check->id);
            if (r && !r->evidence.isEmpty())
                md << "Found:" << "" << "```" << r->evidence << "```" << "";
            md << "How to fix:" << "";
            for (int i = 0; i < check->remediation.size(); ++i)
                md << QString("%1. %2").arg(i + 1).arg(QString(check->remediation[i]).replace("\n", "\n   "));
            md << "";
        }
        if (!full)
            md << "";
    };
    section("Needs attention", "fail", true);
    section("Couldn't check", "error", true);
    section("Needs administrator rights to check", "root", false);
    section("Passed", "pass", false);
    section("Not applicable", "na", false);

    if (m_reportAppendix)
        md << m_reportAppendix();

    if (!m_lynis.items.isEmpty()) {
        md << "## Lynis findings" << "";
        for (const auto &item : m_lynis.items) {
            QString line = QString("- **%1** %2: %3").arg(item.kind, item.test, item.text);
            if (!item.details.isEmpty())
                line += QString(" (%1)").arg(item.details);
            md << line;
        }
        md << "";
    }
    return md.join('\n');
}

void Backend::exportReport() {
    if (!m_picker) {
        setMessage("Saving needs xdg-desktop-portal, which isn't available.", true);
        return;
    }
    const QString name = QString("rektify-report-%1.md").arg(QDate::currentDate().toString(Qt::ISODate));
    m_picker->saveFile("Save security report", name, [this](const QString &path, const QString &error) {
        if (!error.isEmpty()) {
            setMessage(error, true);
            return;
        }
        if (path.isEmpty())
            return;
        // QSaveFile writes beside the target and renames, so a failed write
        // never leaves a truncated report in place of an older one.
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(reportMarkdown().toUtf8()) < 0 || !file.commit()) {
            setMessage(QString("Could not save %1: %2").arg(path, file.errorString()), true);
            return;
        }
        setMessage(QString("Saved the report to %1").arg(path), false);
    });
}
