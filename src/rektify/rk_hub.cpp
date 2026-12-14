// Copied from REKTify (src/hub.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_hub.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include "rk_backend.h"

#include <QCoreApplication>
#include <QProcess>
#include "rk_catalog.h"

namespace {

QString defaultWazuhConfig() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/rektify/wazuh.json";
}

QString defaultStatePath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/rektify/hub.json";
}

QByteArray readResource(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString shortTime(const QDateTime &t) {
    return t.isValid() ? t.toString("HH:mm") : QString();
}

QString worse(const QString &a, const QString &b) {
    return Catalog::severityRank(a) <= Catalog::severityRank(b) ? a : b;
}

QString fileSha256(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&file) ? QString::fromLatin1(hash.result().toHex()) : QString();
}

}  // namespace

Hub::Hub(Backend *backend, const QString &wazuhConfig, const QString &statePath, const QString &archAudit,
         RektifyClient *rektify, QObject *parent)
    : QObject(parent),
      m_backend(backend),
      m_wazuh(wazuhConfig.isEmpty() ? defaultWazuhConfig() : wazuhConfig),
      m_cves(archAudit),
      m_rektify(rektify ? rektify : new RektifyClient({}, this)),
      m_statePath(statePath.isEmpty() ? defaultStatePath() : statePath) {
    m_scaMap = Sources::parseScaMap(readResource(":/wazuh-sca.json"));
    // While Wazuh is set up in a terminal, look for its connection settings;
    // the whole thing takes a while, so give up after an hour.
    m_wazuhInstall.setInterval(5000);
    connect(&m_wazuhInstall, &QTimer::timeout, this, [this] {
        ++m_wazuhInstallTicks;
        // A repair run rewrites the file, so wait for it to change.
        const QFileInfo config(m_wazuh.configPath());
        const bool connected = config.exists() && config.lastModified() > m_wazuhInstallStarted;
        if (connected || m_wazuhInstallTicks > 720) {
            m_wazuhInstall.stop();
            if (connected)
                m_wazuh.refresh();
            emit changed();
        }
    });
    load();

    connect(&m_wazuh, &WazuhSource::changed, this, &Hub::rebuild);
    connect(&m_cves, &CveSource::changed, this, &Hub::rebuild);
    connect(m_rektify, &RektifyClient::scanFinished, this, &Hub::addScan);
    connect(m_rektify, &RektifyClient::emailFinished, this, &Hub::addEmail);
    if (m_backend) {
        connect(m_backend, &Backend::resultsChanged, this, &Hub::rebuild);
        connect(m_backend, &Backend::busyChanged, this, &Hub::afterBackend);
        connect(m_backend, &Backend::operationFinished, this, [this](const QString &kind, bool) {
            // An upgrade is what clears CVEs, so look again once it's done.
            if (kind == "fix" && std::exchange(m_upgradeRan, false))
                m_cves.refresh();
        });
        m_backend->setReportAppendix([this] { return reportMarkdown(); });
        // rkhunter takes minutes and needs root, so its last report is kept.
        connect(m_backend, &Backend::rkhunterChanged, this, [this] {
            if (m_backend->rkhunter().ran())
                m_rkhunter = m_backend->rkhunter();
            save();
            rebuild();
        });
        connect(m_backend, &Backend::fileRestored, this, [this](const QString &path, int code) {
            // Wazuh will see the file change back; accept the restored
            // version so it doesn't come back as a new alert.
            const QString sha = code == 0 ? fileSha256(path) : QString();
            if (!sha.isEmpty()) {
                m_accepted.insert(path, sha);
                save();
                rebuild();
            }
        });
    }
    rebuild();
}

bool Hub::loading() const {
    return m_wazuh.state() == WazuhSource::State::Loading || m_cves.loading() || m_rektify->busy();
}

void Hub::refresh() {
    m_wazuh.refresh();
    if (m_cves.installed())
        m_cves.refresh();
    emit changed();
}

void Hub::rebuild() {
    ChecklistInputs in;
    in.checks = m_backend ? m_backend->findings() : nullptr;
    if (m_wazuh.state() == WazuhSource::State::Ready || !m_wazuh.findings().isEmpty()) {
        in.sca = m_wazuh.findings();
        in.changedFiles = m_wazuh.changedFiles();
        in.scaMap = m_scaMap;
        if (!m_wazuh.policies().isEmpty())
            in.scaScannedAt = QDateTime::fromString(m_wazuh.policies().first().endScan, Qt::ISODate)
                                  .toLocalTime().toString("ddd d MMM HH:mm");
    }
    in.advisories = m_cves.advisories();
    in.rkhunter = m_rkhunter;
    if (m_network)
        in.network = m_network->findings();
    if (m_scanner)
        in.network += m_scanner->findings();
    in.links = m_links;
    in.reviewed = m_reviewed;
    in.accepted = m_accepted;
    m_model.setItems(Checklist::build(in));
    ++m_revision;
    emit changed();
}

// -- What QML shows ----------------------------------------------------------

QVariantMap Hub::counts() const {
    QVariantMap out{{"open", 0}, {"fixable", 0}, {"explained", 0}, {"reviewed", 0}, {"all", 0},
                    {"critical", 0}, {"high", 0}, {"medium", 0}, {"low", 0}, {"info", 0},
                    {"hardening", 0}, {"wazuh", 0}, {"cve", 0}, {"fim", 0}, {"rkhunter", 0}, {"network", 0}, {"link", 0}};
    for (const auto &i : m_model.items()) {
        out["all"] = out["all"].toInt() + 1;
        if (i.state != "open") {
            out[i.state] = out[i.state].toInt() + 1;
            continue;
        }
        out["open"] = out["open"].toInt() + 1;
        out[i.severity] = out[i.severity].toInt() + 1;
        out[i.source] = out[i.source].toInt() + 1;
        if (i.action != "none")
            out["fixable"] = out["fixable"].toInt() + 1;
    }
    out["notOpen"] = out["explained"].toInt() + out["reviewed"].toInt();
    return out;
}

QVariantList Hub::sources() const {
    const auto c = counts();
    QVariantList out;

    {
        QString detail;
        QString state = "idle";
        if (m_backend && m_backend->audited()) {
            state = "ready";
            const int score = m_backend->score();
            detail = QString("Hardening score %1 · %2 checks").arg(score < 0 ? QString("n/a") : QString::number(score))
                         .arg(m_backend->checkCount());
            if (!m_backend->privileged())
                detail += " · audited without admin rights";
        } else {
            detail = QString("%1 checks · not audited yet (Space)").arg(m_backend ? m_backend->checkCount() : 0);
        }
        out << QVariantMap{{"id", "hardening"}, {"name", "Hardening checks"}, {"state", state}, {"detail", detail},
                           {"open", c["hardening"]}, {"when", m_backend ? m_backend->auditedAt() : QString()}};
    }

    {
        QString state, detail;
        switch (m_wazuh.state()) {
        case WazuhSource::State::Unconfigured: state = "off"; detail = m_wazuh.error(); break;
        case WazuhSource::State::Idle: state = "idle"; detail = "Connected settings found · refresh (R) to read results"; break;
        case WazuhSource::State::Loading: state = "loading"; detail = "Reading results from the Wazuh manager…"; break;
        case WazuhSource::State::Failed: state = "error"; detail = m_wazuh.error(); break;
        case WazuhSource::State::Ready: {
            state = "ready";
            QStringList parts;
            for (const auto &p : m_wazuh.policies())
                parts << QString("%1: score %2, %3 of %4 failed").arg(p.name).arg(p.score).arg(p.fail).arg(p.total);
            detail = QString("Agent %1 (%2) · ").arg(m_wazuh.agentName(), m_wazuh.agentId())
                     + (parts.isEmpty() ? QString("no SCA policy has run yet") : parts.join(" · "));
            break;
        }
        }
        out << QVariantMap{{"id", "wazuh"}, {"name", "Wazuh SCA"}, {"state", state}, {"detail", detail},
                           {"open", c["wazuh"]}, {"when", shortTime(m_wazuh.fetchedAt())}};
        const int files = m_wazuh.changedFiles().size();
        out << QVariantMap{{"id", "fim"}, {"name", "Wazuh file integrity"},
                           {"state", state == "ready" ? "ready" : state},
                           {"detail", state == "ready" ? (files == 0 ? QString("No monitored file has changed since its baseline")
                                                                    : QString("%1 file%2 changed since the baseline").arg(files).arg(files == 1 ? "" : "s"))
                                                       : detail},
                           {"open", c["fim"]}, {"when", shortTime(m_wazuh.fetchedAt())}};
    }

    {
        QString state, detail;
        if (!m_cves.installed()) {
            state = "off";
            detail = "arch-audit is not installed (see PKGS-AUDIT-TOOL)";
        } else if (m_cves.loading()) {
            state = "loading";
            detail = "Reading the Arch security tracker…";
        } else if (!m_cves.error().isEmpty()) {
            state = "error";
            detail = m_cves.error();
        } else if (m_cves.fetchedAt().isValid()) {
            state = "ready";
            int fixable = 0;
            for (const auto &a : m_cves.advisories())
                fixable += !a.fixed.isEmpty();
            detail = QString("%1 advisories · %2 CVEs · %3 with a fix waiting")
                         .arg(m_cves.advisories().size()).arg(m_cves.cveCount()).arg(fixable);
        } else {
            state = "idle";
            detail = "Refresh (R) to check installed packages against the tracker";
        }
        out << QVariantMap{{"id", "cve"}, {"name", "Arch security tracker"}, {"state", state}, {"detail", detail},
                           {"open", c["cve"]}, {"when", shortTime(m_cves.fetchedAt())}};
    }

    {
        QString state, detail;
        const bool installed = m_backend && m_backend->rkhunterInstalled();
        if (m_backend && m_backend->busy() && m_backend->activity() == "rkhunter") {
            state = "loading";
            detail = "Scanning for rootkits; this takes a few minutes…";
        } else if (m_rkhunter.ran()) {
            state = "ready";
            int explained = 0;
            for (const auto &i : m_model.items())
                explained += i.source == "rkhunter" && i.state == "explained";
            const int n = m_rkhunter.warnings.size();
            detail = n == 0 ? QString("No warnings · rkhunter %1").arg(m_rkhunter.version)
                            : QString("%1 warning%2, %3 explained by pacman or known Arch defaults")
                                  .arg(n).arg(n == 1 ? "" : "s").arg(explained);
            if (!installed)
                detail += " · rkhunter is no longer installed";
        } else if (!installed) {
            state = "off";
            detail = "rkhunter is not installed · press H to install it";
        } else {
            state = "idle";
            detail = "Not run yet · press H to scan (admin, a few minutes)";
        }
        const QString when = QDateTime::fromString(m_rkhunter.ranAt, Qt::ISODate).toString("d MMM HH:mm");
        out << QVariantMap{{"id", "rkhunter"}, {"name", "Rootkit hunter"}, {"state", state}, {"detail", detail},
                           {"open", c["rkhunter"]}, {"when", when}};
    }

    if (m_network) {
        const auto fw = m_network->firewall();
        QString state = "idle", detail;
        if (m_backend && m_backend->busy() && (m_backend->activity() == "firewall" || m_backend->activity() == "capture")) {
            state = "loading";
            detail = m_backend->activity() == "firewall" ? "Reading the firewall…" : "Capturing packets…";
        } else if (fw.value("collected").toBool()) {
            state = "ready";
            const QString manager = fw.value("manager").toString();
            const QVector<HubItem> findings = m_network->findings();
            detail = QString("%1 · %2 listening on the network")
                         .arg(manager.isEmpty() ? QString("No firewall filtering") : "Firewall: " + manager)
                         .arg(std::count_if(findings.begin(), findings.end(),
                                            [](const HubItem &i) { return i.key.startsWith("network:listen:"); }));
        } else {
            detail = "Open ports checked live · audit the firewall in Network (N)";
        }
        out << QVariantMap{{"id", "network"}, {"name", "Network"}, {"state", state}, {"detail", detail},
                           {"open", c["network"]}, {"when", fw.value("when")}};
    }

    {
        const QString state = !m_rektify->available() ? "off" : m_rektify->busy() ? "loading" : "ready";
        const QString detail = !m_rektify->available() ? m_rektify->error()
                               : QString("Links and email headers you scan · %1 saved finding%2")
                                     .arg(m_links.size()).arg(m_links.size() == 1 ? "" : "s");
        out << QVariantMap{{"id", "link"}, {"name", "Link & email scanner"}, {"state", state}, {"detail", detail},
                           {"open", c["link"]}, {"when", QString()}};
    }
    return out;
}

QVariantMap Hub::details(const QString &key) const {
    const HubItem *i = m_model.item(key);
    if (!i)
        return {};
    QVariantMap out = i->toMap();
    // What each fix will do, from the same catalog the helper runs.
    QVariantList fixes;
    for (const auto &id : i->fixIds) {
        const Check *c = m_backend ? m_backend->findings()->check(id) : nullptr;
        if (c)
            fixes << QVariantMap{{"id", c->id}, {"title", c->title}, {"summary", c->fixSummary},
                                 {"caution", c->fixCaution}};
    }
    out["fixes"] = fixes;
    return out;
}

QVariantList Hub::plan() const {
    QVariantList out;
    QHash<QString, QVariantMap> byFix;
    QStringList order;
    bool hasBaseline = false;
    for (const auto &i : m_model.items()) {
        if (i.state != "open")
            continue;
        if (i.action == "fix") {
            for (const auto &id : i.fixIds) {
                const Check *c = m_backend ? m_backend->findings()->check(id) : nullptr;
                if (!c || !c->hasFix)
                    continue;
                if (!byFix.contains(id)) {
                    order << id;
                    byFix[id] = QVariantMap{{"kind", "fix"}, {"id", id}, {"title", c->title}, {"severity", i.severity},
                                            {"summary", c->fixSummary}, {"caution", c->fixCaution},
                                            {"findings", QStringList()}, {"chosen", c->fixCaution.isEmpty()}};
                }
                auto &entry = byFix[id];
                entry["severity"] = worse(entry["severity"].toString(), i.severity);
                auto findings = entry["findings"].toStringList();
                findings << i.title;
                entry["findings"] = findings;
            }
        } else if (i.action == "baseline") {
            if (!hasBaseline) {
                hasBaseline = true;
                out << QVariantMap{{"kind", "baseline"}, {"id", "rkhunter"}, {"title", "Record rkhunter's baseline"},
                                   {"severity", i.severity},
                                   {"summary", "Runs rkhunter --propupd, so later scans can tell when a system binary changes."},
                                   {"caution", "Only on a system you trust as it is now: later scans compare against it. "
                                               "The previous baseline is kept in /var/lib/rektify/rkhunter/."},
                                   {"findings", QStringList{i.title}}, {"chosen", false}};
            }
        } else if (i.action == "restore") {
            out << QVariantMap{{"kind", "restore"}, {"id", i.path}, {"title", "Restore " + i.path},
                               {"severity", i.severity},
                               {"summary", "Reinstalls the package that owns it, at the installed version. The changed copy is kept as evidence."},
                               {"caution", "Only if you didn't change this file yourself."},
                               {"findings", QStringList{i.title}}, {"chosen", false}};
        }
    }
    QVariantList fixes;
    for (const auto &id : order)
        fixes << byFix.value(id);
    std::stable_sort(fixes.begin(), fixes.end(), [](const QVariant &a, const QVariant &b) {
        return Catalog::severityRank(a.toMap().value("severity").toString())
               < Catalog::severityRank(b.toMap().value("severity").toString());
    });
    return fixes + out;
}

void Hub::applyPlan(const QStringList &checkIds, const QStringList &paths, bool baseline) {
    if (!m_backend || m_backend->busy())
        return;
    m_upgradeRan = checkIds.contains("PKGS-UPDATES");
    m_queuedRestores = paths;
    // The baseline goes last, so it records files after any restore.
    m_queuedBaseline = baseline;
    if (!checkIds.isEmpty())
        m_backend->applyFixes(checkIds);
    else
        afterBackend();
}

void Hub::afterBackend() {
    // Restores and the rkhunter baseline wait for the fixes (and their
    // re-check) to finish, because the helper runs one job at a time.
    emit changed();
    if (m_backend->busy())
        return;
    if (!m_queuedRestores.isEmpty()) {
        m_backend->restoreFiles(std::exchange(m_queuedRestores, {}));
    } else if (std::exchange(m_queuedBaseline, false)) {
        m_backend->updateRkhunterBaseline();
    }
}

void Hub::setNetwork(Network *network, PortScanner *scanner) {
    m_network = network;
    m_scanner = scanner;
    if (network)
        connect(network, &Network::findingsChanged, this, &Hub::rebuild);
    if (scanner)
        connect(scanner, &PortScanner::findingsChanged, this, &Hub::rebuild);
    rebuild();
}

QString Hub::installWazuh() {
    if (m_wazuhInstall.isActive())
        return "Wazuh is already being set up in a terminal window.";
    QString tool = QStandardPaths::findExecutable("rektify-wazuh");
    const QString local = QCoreApplication::applicationDirPath() + "/../bin/rektify-wazuh";
    if (QCoreApplication::applicationDirPath() != "/usr/bin" && QFileInfo(local).isExecutable())
        tool = QFileInfo(local).canonicalFilePath();
    if (tool.isEmpty())
        return "rektify-wazuh is missing; reinstall the rektify package.";

    // The script is fixed text; the tool's path reaches it as $1, never
    // spliced into the shell code.
    const QString script =
        "printf '\\033]0;REKTify: setting up Wazuh\\007'; "
        "echo 'REKTify is setting up Wazuh on this computer. It will ask for your password for sudo.'; echo; "
        "\"$1\" all; status=$?; echo; "
        "if [ $status -eq 0 ]; then echo 'Done. REKTify picks up the results by itself.'; "
        "else echo \"Setup stopped (exit $status). Fix what it says, then try again from REKTify.\"; fi; "
        "printf 'Press Enter to close this window. '; read _";
    QStringList candidates;
    const QString env = qEnvironmentVariable("TERMINAL");
    for (const QString &t : {QString("xdg-terminal-exec"), env, QString("kitty"), QString("foot"), QString("alacritty"),
                             QString("ghostty"), QString("konsole"), QString("gnome-terminal"), QString("xterm")})
        if (!t.isEmpty() && !candidates.contains(t))
            candidates << t;
    for (const auto &t : candidates) {
        const QString path = QStandardPaths::findExecutable(t);
        if (path.isEmpty())
            continue;
        const QString name = QFileInfo(path).fileName();
        QStringList args;
        if (name == "xdg-terminal-exec" || name == "kitty" || name == "foot")
            args = {};
        else if (name == "gnome-terminal")
            args = {"--"};
        else
            args = {"-e"};
        args << "sh" << "-c" << script << "rektify-wazuh-setup" << tool;
        if (!QProcess::startDetached(path, args))
            continue;
        m_wazuhInstallTicks = 0;
        m_wazuhInstallStarted = QDateTime::currentDateTime();
        m_wazuhInstall.start();
        emit changed();
        return {};
    }
    return "No terminal found to run the setup in. Run rektify-wazuh all yourself.";
}

void Hub::markReviewed(const QString &key) {
    if (!m_model.item(key))
        return;
    m_reviewed.insert(key, QDateTime::currentDateTime().toString("d MMM yyyy"));
    save();
    rebuild();
}

void Hub::reopen(const QString &key) {
    if (m_reviewed.remove(key) > 0) {
        save();
        rebuild();
    }
}

void Hub::acceptFile(const QString &key) {
    const HubItem *i = m_model.item(key);
    if (!i || i->source != "fim" || i->sha256.isEmpty())
        return;
    m_accepted.insert(i->path, i->sha256);
    save();
    rebuild();
}

void Hub::dismiss(const QString &key) {
    const auto before = m_links.size();
    m_links.erase(std::remove_if(m_links.begin(), m_links.end(), [&](const HubItem &i) { return i.key == key; }),
                  m_links.end());
    if (m_links.size() != before) {
        m_reviewed.remove(key);
        save();
        rebuild();
    }
}

QString Hub::reportMarkdown() const {
    QStringList md;
    const auto c = counts();
    md << "## Combined checklist" << ""
       << QString("%1 open (%2 one-click fixable), %3 reviewed or not a gap on this system. Sources:")
              .arg(c["open"].toInt()).arg(c["fixable"].toInt()).arg(c["notOpen"].toInt()) << "";
    for (const auto &s : sources()) {
        const auto m = s.toMap();
        md << QString("- **%1**: %2").arg(m["name"].toString(), m["detail"].toString());
    }
    md << "";
    for (const QString state : {"open", "reviewed", "explained"}) {
        QVector<const HubItem *> list;
        for (const auto &i : m_model.items())
            if (i.state == state)
                list << &i;
        if (list.isEmpty())
            continue;
        md << QString("### %1").arg(state == "open" ? "Open" : state == "reviewed" ? "Reviewed and kept" : "Not a gap here") << "";
        for (const auto *i : list) {
            QString line = QString("- **%1** · %2 · %3").arg(i->title, i->severity, i->summary);
            if (!i->refs.isEmpty())
                line += " · " + i->refs.mid(0, 6).join(", ");
            md << line;
            if (!i->note.isEmpty())
                md << "  " + i->note;
        }
        md << "";
    }
    return md.join('\n');
}

// -- REKTify results ---------------------------------------------------------

namespace {

QString linkSeverity(const QString &risk) {
    if (risk == "CRITICAL") return "critical";
    if (risk == "HIGH") return "high";
    if (risk == "MODERATE") return "medium";
    return "low";
}

void replaceLink(QVector<HubItem> &links, const HubItem &item) {
    links.erase(std::remove_if(links.begin(), links.end(), [&](const HubItem &i) { return i.key == item.key; }),
                links.end());
    links.prepend(item);
    // Keep a working set, not a history.
    if (links.size() > 40)
        links.resize(40);
}

}  // namespace

void Hub::addScan(const QVariantMap &r) {
    const QString host = r.value("hostname").toString();
    if (host.isEmpty())
        return;
    const QString key = "link:" + host;
    const QString risk = r.value("riskLevel").toString();
    const int score = r.value("overallScore").toInt();
    if (risk == "SAFE" || score >= 85) {
        dismiss(key);
        return;
    }
    QVariantList threats = r.value("threats").toList();
    std::stable_sort(threats.begin(), threats.end(), [](const QVariant &a, const QVariant &b) {
        return Catalog::severityRank(a.toMap().value("severity").toString())
               < Catalog::severityRank(b.toMap().value("severity").toString());
    });
    HubItem i;
    i.key = key;
    i.source = "link";
    i.title = "Risky link: " + host;
    i.severity = linkSeverity(risk);
    i.category = "Links";
    i.summary = QString("Grade %1 · %2/100 · %3 threat%4").arg(r.value("grade").toString()).arg(score)
                    .arg(threats.size()).arg(threats.size() == 1 ? "" : "s");
    i.description = QString("Scanned %1.").arg(r.value("targetUrl").toString());
    const QString verdict = r.value("aiAnalysis").toMap().value("verdictSummary").toString();
    i.rationale = verdict.isEmpty() ? QString("Links like this are how phishing pages and malware downloads arrive.") : verdict;
    QStringList evidence;
    for (const auto &t : threats) {
        const auto m = t.toMap();
        evidence << QString("%1  %2").arg(m.value("severity").toString().toUpper(), -9).arg(m.value("title").toString());
        const QString action = m.value("remediation").toMap().value("userAction").toString();
        if (!action.isEmpty() && !i.remediation.contains(action) && i.remediation.size() < 5)
            i.remediation << action;
    }
    i.evidence = evidence.join('\n');
    if (i.remediation.isEmpty())
        i.remediation << "Don't open the link or sign in through it.";
    i.when = QDateTime::fromString(r.value("timestamp").toString(), Qt::ISODate).toLocalTime().toString("d MMM HH:mm");
    replaceLink(m_links, i);
    m_reviewed.remove(key);
    save();
    rebuild();
}

void Hub::addEmail(const QVariantMap &r) {
    const auto summary = r.value("summary").toMap();
    const auto indicators = r.value("securityIndicators").toMap();
    const QString level = indicators.value("threatLevel").toString();
    const QString id = summary.value("messageId").toString().isEmpty() ? r.value("id").toString()
                                                                      : summary.value("messageId").toString();
    const QString key = "mail:" + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
    if (level == "SAFE") {
        dismiss(key);
        return;
    }
    const auto auth = r.value("authResults").toMap();
    auto mech = [&](const char *name) { return auth.value(name).toMap().value("status").toString(); };
    HubItem i;
    i.key = key;
    i.source = "link";
    const QString subject = summary.value("subject").toString();
    const QString from = summary.value("fromAddress").toString();
    i.title = "Suspicious email: " + (subject.isEmpty() ? from : subject);
    i.severity = level == "CRITICAL_PHISHING" ? "critical" : level == "SUSPICIOUS" ? "high" : "low";
    i.category = "Email";
    i.summary = QString("SPF %1 · DKIM %2 · DMARC %3 · risk %4/100")
                    .arg(mech("spf"), mech("dkim"), mech("dmarc")).arg(indicators.value("riskScore").toInt());
    i.description = QString("From %1%2.").arg(from, summary.value("returnPath").toString().isEmpty()
                                                        ? QString()
                                                        : QString(" (return path %1)").arg(summary.value("returnPath").toString()));
    i.rationale = "Forged senders and failed authentication are the marks of phishing and invoice fraud.";
    QStringList evidence;
    for (const auto &f : indicators.value("flags").toList()) {
        const auto m = f.toMap();
        evidence << QString("%1  %2").arg(m.value("severity").toString().toUpper(), -9).arg(m.value("title").toString());
        const QString action = m.value("remediation").toMap().value("recipientAction").toString();
        if (!action.isEmpty() && !i.remediation.contains(action) && i.remediation.size() < 5)
            i.remediation << action;
    }
    i.evidence = evidence.join('\n');
    if (i.remediation.isEmpty())
        i.remediation << "Don't reply, open attachments, or follow links in it. Report it to your mail provider as phishing.";
    i.when = QDateTime::currentDateTime().toString("d MMM HH:mm");
    replaceLink(m_links, i);
    m_reviewed.remove(key);
    save();
    rebuild();
}

// -- Saved state -------------------------------------------------------------

void Hub::load() {
    QFile file(m_statePath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto o = QJsonDocument::fromJson(file.readAll()).object();
    const auto reviewed = o.value("reviewed").toObject();
    for (auto it = reviewed.begin(); it != reviewed.end(); ++it)
        m_reviewed.insert(it.key(), it.value().toString());
    const auto accepted = o.value("acceptedFiles").toObject();
    for (auto it = accepted.begin(); it != accepted.end(); ++it)
        m_accepted.insert(it.key(), it.value().toString());
    m_rkhunter = RkhunterReport::fromMap(o.value("rkhunter").toObject().toVariantMap());
    for (const auto &v : o.value("links").toArray()) {
        HubItem i = HubItem::fromMap(v.toObject().toVariantMap());
        if (i.key.startsWith("link:") || i.key.startsWith("mail:")) {
            i.source = "link";
            i.state = "open";
            i.action = "none";
            m_links << i;
        }
    }
}

void Hub::save() const {
    QJsonObject reviewed, accepted;
    for (auto it = m_reviewed.begin(); it != m_reviewed.end(); ++it)
        reviewed.insert(it.key(), it.value());
    for (auto it = m_accepted.begin(); it != m_accepted.end(); ++it)
        accepted.insert(it.key(), it.value());
    QJsonArray links;
    for (const auto &i : m_links)
        links << QJsonObject::fromVariantMap(i.toMap());
    QJsonObject root{{"reviewed", reviewed}, {"acceptedFiles", accepted}, {"links", links}};
    if (m_rkhunter.ran())
        root.insert("rkhunter", QJsonObject::fromVariantMap(m_rkhunter.toMap()));

    // This file lists the machine's weak spots, so only you can read it.
    const QString dir = QFileInfo(m_statePath).absolutePath();
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile file(m_statePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}
