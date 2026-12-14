// Copied from REKTify (src/checklist.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_checklist.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QRegularExpression>
#include <algorithm>

#include "rk_catalog.h"
#include "rk_findingsmodel.h"

namespace {

int sourceRank(const QString &source) {
    static const QStringList order{"hardening", "rkhunter", "network", "cve", "fim", "wazuh", "link"};
    const int i = order.indexOf(source);
    return i < 0 ? order.size() : i;
}

QString relationLabel(const QString &relation) {
    if (relation == "fixes") return "REKTify's fix resolves it";
    if (relation == "dropin") return "Same setting, set in a drop-in file";
    if (relation == "default") return "Already the built-in default";
    if (relation == "equivalent") return "Same protection, different form";
    if (relation == "partial") return "REKTify covers part of it";
    if (relation == "conflict") return "Wazuh's value conflicts with Arch";
    return "Doesn't apply here";
}

// "CIS 5.2.4 - Ensure SSH X11 forwarding is disabled" -> the title without
// the prefix; the number goes in refs instead.
QString scaTitle(const QString &title) {
    static const QRegularExpression prefix(R"(^(CIS [\d.]+|[A-Za-z]+(?: Linux)?)\s+-\s+)");
    QString out = title;
    out.remove(prefix);
    if (out.endsWith('.'))
        out.chop(1);
    return out;
}

QStringList quoted(const QStringList &titles) {
    QStringList out;
    for (const auto &t : titles)
        out << QString("“%1”").arg(t);
    return out;
}

}  // namespace

QVariantMap HubItem::toMap() const {
    return {{"key", key},           {"source", source},
            {"title", title},       {"severity", severity},
            {"category", category}, {"state", state},
            {"summary", summary},   {"description", description},
            {"rationale", rationale}, {"remediation", remediation},
            {"evidence", evidence}, {"action", action},
            {"fixIds", fixIds},     {"path", path},
            {"sha256", sha256},     {"checkId", checkId},
            {"refs", refs},         {"link", link},
            {"note", note},         {"related", related},
            {"when", when},       {"extra", extra}};
}

HubItem HubItem::fromMap(const QVariantMap &m) {
    HubItem i;
    i.key = m.value("key").toString();
    i.source = m.value("source").toString();
    i.title = m.value("title").toString();
    i.severity = m.value("severity", "medium").toString();
    i.category = m.value("category").toString();
    i.state = m.value("state", "open").toString();
    i.summary = m.value("summary").toString();
    i.description = m.value("description").toString();
    i.rationale = m.value("rationale").toString();
    i.remediation = m.value("remediation").toStringList();
    i.evidence = m.value("evidence").toString();
    i.action = m.value("action", "none").toString();
    i.fixIds = m.value("fixIds").toStringList();
    i.path = m.value("path").toString();
    i.sha256 = m.value("sha256").toString();
    i.checkId = m.value("checkId").toString();
    i.refs = m.value("refs").toStringList();
    i.link = m.value("link").toString();
    i.note = m.value("note").toString();
    i.related = m.value("related").toList();
    i.when = m.value("when").toString();
    i.extra = m.value("extra").toMap();
    return i;
}

namespace Checklist {

int stateRank(const QString &state) {
    if (state == "open") return 0;
    if (state == "reviewed") return 1;
    return 2;
}

QString severityForPath(const QString &path) {
    for (const char *prefix : {"/usr/bin/", "/usr/sbin/", "/usr/lib/", "/usr/lib64/", "/boot/", "/usr/local/bin/"})
        if (path.startsWith(QLatin1String(prefix)))
            return "high";
    if (path.startsWith("/etc/"))
        return "medium";
    return "low";
}

QVector<HubItem> build(const ChecklistInputs &in) {
    QVector<HubItem> out;
    const FindingsModel *checks = in.checks;
    auto status = [&](const QString &id) { return checks ? checks->status(id) : QString("pending"); };
    auto check = [&](const QString &id) { return checks ? checks->check(id) : nullptr; };

    // Wazuh failures by the REKTify check that covers them.
    QHash<QString, QVariantList> wazuhFor;
    for (const auto &f : in.sca) {
        const auto link = in.scaMap.value(QString("%1:%2").arg(f.policyId).arg(f.id));
        if (link.relation == "conflict" || link.relation == "na")
            continue;
        for (const auto &id : link.checks)
            wazuhFor[id] << QVariantMap{{"source", "wazuh"},
                                        {"title", QString("Wazuh SCA %1: %2").arg(f.id).arg(scaTitle(f.title))},
                                        {"relation", relationLabel(link.relation)},
                                        {"note", link.note}};
    }

    // 1. REKTify's own checks that need attention.
    if (checks) {
        for (const auto &c : checks->checks()) {
            const QString s = status(c.id);
            // "Needs root to tell" isn't a finding; the REKTify tab lists those.
            if (s != "fail" && s != "error")
                continue;
            HubItem i;
            i.key = "hardening:" + c.id;
            i.source = "hardening";
            i.title = c.title;
            i.severity = c.severity;
            i.category = c.category;
            i.summary = s == "fail" ? QString(c.hasFix ? "Fails · one-click fix" : "Fails · fix by hand")
                                    : QString("The check itself failed; see the evidence");
            i.description = c.description;
            i.rationale = c.rationale;
            i.remediation = c.remediation;
            if (const auto *r = checks->result(c.id))
                i.evidence = r->evidence;
            if (s == "fail" && c.hasFix) {
                i.action = "fix";
                i.fixIds = {c.id};
            }
            i.checkId = c.id;
            i.refs = c.lynis;
            i.related = wazuhFor.value(c.id);
            if (s != "fail")
                i.severity = "info";
            out << i;
        }
    }

    // 2. Wazuh SCA failures, unless they're already on a REKTify item.
    for (const auto &f : in.sca) {
        const QString mapKey = QString("%1:%2").arg(f.policyId).arg(f.id);
        const auto link = in.scaMap.value(mapKey);
        QStringList failing, passing, pending, titles;
        const Check *first = nullptr;
        for (const auto &id : link.checks) {
            const QString s = status(id);
            const Check *c = check(id);
            if (c && !first)
                first = c;
            titles << (c ? c->title : id);
            if (s == "fail") failing << id;
            else if (s == "pass" || s == "na") passing << id;
            else pending << id;
        }
        const bool covered = link.relation != "conflict" && link.relation != "na";
        if (covered && !failing.isEmpty())
            continue;  // listed under the REKTify check

        HubItem i;
        i.key = "wazuh:" + mapKey;
        i.source = "wazuh";
        i.title = scaTitle(f.title);
        i.severity = first ? first->severity : "medium";
        i.category = first ? first->category : "Wazuh SCA";
        i.description = f.description;
        i.rationale = f.rationale;
        if (!f.remediation.isEmpty())
            i.remediation << f.remediation;
        if (!f.file.isEmpty())
            i.evidence = "Wazuh checked " + f.file;
        for (const auto &n : f.cis)
            i.refs << "CIS " + n;
        i.checkId = first ? first->id : QString();
        i.when = in.scaScannedAt;
        i.note = link.note;

        if (link.relation == "conflict" || link.relation == "na") {
            i.state = "explained";
            i.summary = relationLabel(link.relation);
        } else if (link.checks.isEmpty()) {
            i.summary = "Wazuh SCA · fix by hand";
        } else if (pending.isEmpty() && failing.isEmpty()) {
            // REKTify looked and it's fine.
            const QString who = quoted(titles).join(", ");
            if (link.relation == "partial") {
                i.summary = "REKTify covers part of this";
                i.note = link.note + QString(" REKTify's part (%1) passes.").arg(who);
            } else {
                i.state = "explained";
                i.summary = relationLabel(link.relation);
                i.note = link.relation == "fixes"
                             ? QString("REKTify's check %1 now passes. Wazuh last scanned %2; this clears at its next "
                                       "scan (every 12 hours, or restart the agent).").arg(who, in.scaScannedAt)
                             : link.note + QString(" REKTify's check %1 passes.").arg(who);
            }
        } else {
            i.summary = "Run a REKTify audit to see whether this is already handled";
            if (link.relation == "fixes") {
                for (const auto &id : pending) {
                    const Check *c = check(id);
                    if (c && c->hasFix)
                        i.fixIds << id;
                }
                if (!i.fixIds.isEmpty())
                    i.action = "fix";
            }
        }
        if (i.state != "open")
            i.severity = "info";
        out << i;
    }

    // 3. Packages with known vulnerabilities.
    for (const auto &a : in.advisories) {
        HubItem i;
        const QString pkgs = a.packages.join(", ");
        i.key = "cve:" + a.name;
        i.source = "cve";
        i.title = QString("%1: %2").arg(pkgs, a.type.isEmpty() || a.type == "unknown" ? QString("unrated vulnerability") : a.type);
        i.severity = Sources::advisorySeverity(a.severity);
        i.category = "Packages";
        i.refs = a.issues;
        i.link = "https://security.archlinux.org/" + a.name;
        const QString cves = QString("%1 CVE%2").arg(a.issues.size()).arg(a.issues.size() == 1 ? "" : "s");
        i.description = QString("The Arch Linux security tracker lists %1 (%2) against the installed %3.")
                            .arg(a.name, cves, pkgs);
        i.rationale = a.severity.compare("unknown", Qt::CaseInsensitive) == 0
                          ? QString("Arch's security team hasn't rated these yet, so treat them as at least medium.")
                          : QString("Rated %1 by Arch's security team.").arg(a.severity);
        i.evidence = a.issues.join("\n");
        if (!a.fixed.isEmpty()) {
            i.summary = QString("%1 · fixed in %2 · one-click upgrade").arg(cves, a.fixed);
            i.action = "fix";
            i.fixIds = {"PKGS-UPDATES"};
            i.checkId = "PKGS-UPDATES";
            i.remediation = {"Upgrade the whole system: REKTify's upgrade fix runs `pacman -Syu` (after a snapper snapshot when one is set up).",
                             QString("Restart programs that use %1, or reboot.").arg(pkgs)};
        } else {
            i.summary = QString("%1 · no fix released yet").arg(cves);
            i.remediation = {QString("No fixed version is out yet. Follow %1 for updates; REKTify flags the upgrade as soon as one lands.").arg(i.link),
                             QString("If you don't need %1, removing it removes the risk. Check what depends on it first with `pactree -r %2`.")
                                 .arg(pkgs, a.packages.value(0))};
        }
        out << i;
    }

    // 4. Files Wazuh saw change.
    for (const auto &f : in.changedFiles) {
        if (in.accepted.value(f.path) == f.sha256 && !f.sha256.isEmpty())
            continue;
        HubItem i;
        i.key = "fim:" + f.path;
        i.source = "fim";
        i.title = "Changed: " + f.path;
        i.severity = Checklist::severityForPath(f.path);
        i.category = "File integrity";
        i.path = f.path;
        i.sha256 = f.sha256;
        i.when = f.date;
        i.summary = QString("Changed %1 time%2 since Wazuh's baseline").arg(f.changes - 1).arg(f.changes == 2 ? "" : "s");
        i.description = "Wazuh's file integrity monitoring recorded changes to this file after its first scan.";
        i.rationale = "Programs and libraries that change outside a package upgrade are how backdoors persist. "
                      "Configuration edits are usually you; package upgrades change files too.";
        i.evidence = QString("sha256 %1\nmode %2, owner %3\nmodified %4\nrecorded %5")
                         .arg(f.sha256, f.perm, f.owner, f.mtime, f.date);
        i.remediation = {"If you (or a package upgrade) changed it, accept the change so it stops showing until the file changes again.",
                         "Otherwise restore it from its package. The changed copy is kept in /var/lib/rektify/restored/ as evidence.",
                         QString("See which package owns it with `pacman -Qo %1`, and when that package last changed in /var/log/pacman.log.").arg(f.path)};
        if (f.path.startsWith("/usr/") || f.path.startsWith("/etc/"))
            i.action = "restore";
        out << i;
    }

    // 5. What rkhunter warned about.
    out += rkhunterItems(in.rkhunter);

    // 6. Network exposure, firewall and DNS.
    out += in.network;

    // 7. Risky links and emails you scanned.
    out += in.links;

    for (auto &i : out)
        if (i.state == "open" && in.reviewed.contains(i.key)) {
            i.state = "reviewed";
            i.when = in.reviewed.value(i.key);
        }

    std::stable_sort(out.begin(), out.end(), [](const HubItem &a, const HubItem &b) {
        const int sa = stateRank(a.state), sb = stateRank(b.state);
        if (sa != sb) return sa < sb;
        const int va = Catalog::severityRank(a.severity), vb = Catalog::severityRank(b.severity);
        if (va != vb) return va < vb;
        const int ra = sourceRank(a.source), rb = sourceRank(b.source);
        if (ra != rb) return ra < rb;
        return a.title.localeAwareCompare(b.title) < 0;
    });
    return out;
}

namespace {

const char *kRkhunterCategoryBinaries = "Changed binaries";

QStringList compromiseSteps() {
    return {"Don't sign in to anything important from this machine until you know more.",
            "Confirm with a second tool: `sudo lynis audit system` and, from a live USB, `chkrootkit` against the mounted disk.",
            "If it holds up, back up your data (not programs), and reinstall from trusted media. A rootkit can hide from every tool running on the system it infected."};
}

HubItem rkhunterItem(const RkhunterWarning &w) {
    HubItem i;
    i.key = "rkhunter:" + QString::fromLatin1(QCryptographicHash::hash((w.text + '\n' + w.path).toUtf8(),
                                                                       QCryptographicHash::Sha1).toHex().left(12));
    i.source = "rkhunter";
    i.category = "rkhunter";
    i.title = w.text.size() > 110 ? w.text.left(107) + "…" : w.text;
    i.severity = "medium";
    i.evidence = w.details.isEmpty() ? w.text : w.text + '\n' + w.details;
    i.path = w.path;
    i.link = "https://rkhunter.sourceforge.net/";
    const QString t = w.text.toLower();
    const QString pkgNote = w.package.isEmpty() ? QString() : QString(" (package %1)").arg(w.package);

    static const QRegularExpression rootkit(R"(rootkit|backdoor|trojan|sniffer|possible .*found|suspicious string)");
    if (t.contains(rootkit)) {
        i.severity = "critical";
        i.summary = "Possible compromise · check it with a second tool";
        i.description = "rkhunter matched something on this system against its list of known rootkits, backdoors and their traces.";
        i.rationale = "rkhunter's signatures do throw false positives, but this kind of warning is the one to take seriously first.";
        i.remediation = compromiseSteps();
        return i;
    }

    if (t.contains("file properties have changed") || t.contains("replaced by a script") || t.contains("has been replaced")) {
        i.category = kRkhunterCategoryBinaries;
        const bool script = t.contains("script");
        if (!w.path.isEmpty())
            i.title = (script ? "Replaced by a script: " : "Changed binary: ") + w.path;
        i.description = script ? "rkhunter expects this command to be a compiled program and found a script instead."
                               : "The file's hash, size or permissions differ from rkhunter's baseline.";
        i.rationale = "Attackers replace common commands (ls, ps, netstat) so their own processes and files stay hidden.";
        if (w.verdict == "ok") {
            i.state = "explained";
            i.severity = "low";
            i.summary = "pacman confirms it's exactly as its package shipped it";
            i.note = script ? QString("Arch ships %1 as a script%2, and pacman's checksum for it matches. Add it to "
                                      "SCRIPTWHITELIST in /etc/rkhunter.conf to stop the warning.").arg(w.path, pkgNote)
                            : QString("pacman's checksum for %1%2 matches the installed package, so this is a package "
                                      "upgrade rkhunter's baseline doesn't know about yet. Update the baseline to stop the warning.")
                                  .arg(w.path, pkgNote);
            i.remediation = {"Update rkhunter's baseline after each system upgrade, or set PKGMGR=PACMAN in /etc/rkhunter.conf "
                             "so rkhunter asks pacman instead."};
        } else if (w.verdict == "modified") {
            i.severity = "critical";
            i.action = "restore";
            i.summary = QString("Differs from the %1 package · restore it").arg(w.package);
            i.note = QString("pacman's checksum for %1 does not match the %2 package. Nothing a normal upgrade does "
                             "explains that.").arg(w.path, w.package);
            i.remediation = QStringList{"Restore it from its package; the changed copy is kept in /var/lib/rektify/restored/ as evidence."}
                            + compromiseSteps().mid(0, 2);
        } else if (w.verdict == "unowned") {
            i.severity = "high";
            i.summary = "No package owns it";
            i.note = QString("%1 doesn't belong to any installed package, so there is no original to compare it with.").arg(w.path);
            i.remediation = {QString("Find out where it came from: `ls -l %1`, `file %1`, and whether you built or copied it yourself.").arg(w.path),
                             "If you can't account for it, treat the machine as compromised."};
        } else {
            i.summary = "Check it against its package";
            i.remediation = {"See which package owns it with `pacman -Qo PATH` and verify it with `pacman -Qkk PACKAGE`."};
        }
        return i;
    }

    if (t.startsWith("hidden file found") || t.startsWith("hidden directory found")) {
        static const QStringList stamps{"/etc/.updated", "/var/.updated", "/usr/.updated"};
        for (const auto &stamp : stamps)
            if (w.text.contains(stamp + ":") || w.text.endsWith(stamp)) {
                i.state = "explained";
                i.severity = "info";
                i.summary = "systemd's update stamp";
                i.note = QString("systemd writes %1 to remember when /usr last changed (ConditionNeedsUpdate). "
                                 "Allow it with ALLOWHIDDENFILE=%1 in /etc/rkhunter.conf.").arg(stamp);
                return i;
            }
        i.summary = "Hidden file in a system directory";
        i.rationale = "Malware hides files with a leading dot in places nobody looks.";
        i.remediation = {"Look at it (`ls -la`, `file`) and find what created it. If it's legitimate, allow it with "
                         "ALLOWHIDDENFILE or ALLOWHIDDENDIR in /etc/rkhunter.conf."};
        return i;
    }

    if (t.contains("ssh and rkhunter configuration options should be the same")) {
        i.state = "explained";
        i.severity = "info";
        i.summary = "rkhunter's own settings disagree with sshd's";
        i.note = "This compares rkhunter.conf with sshd_config, not your SSH security. Set ALLOW_SSH_ROOT_USER in "
                 "/etc/rkhunter.conf to the value sshd uses.";
        i.checkId = "SSH-ROOT-LOGIN";
        return i;
    }

    if (t.contains("listening on the network") || t.contains("promisc") || t.contains("packet cap")) {
        i.severity = "high";
        i.summary = "Something is capturing or listening on the network";
        i.rationale = "Packet sniffers and unexpected listeners are how credentials leave a machine.";
        i.remediation = {"See what it is with `sudo ss -tulpn` and `ip link`; stop it if you didn't start it."};
        i.checkId = "NETW-LISTENING";
        return i;
    }

    i.summary = "rkhunter warning · look into it";
    i.remediation = {"Read the details, then the full log with `sudo rkhunter --check --sk` or /var/log/rkhunter.log."};
    return i;
}

}  // namespace

QVector<HubItem> rkhunterItems(const RkhunterReport &report) {
    QVector<HubItem> out;
    if (!report.ran())
        return out;
    const QString when = QDateTime::fromString(report.ranAt, Qt::ISODate).toString("d MMM HH:mm");
    if (!report.baseline) {
        HubItem i;
        i.key = "rkhunter:baseline";
        i.source = "rkhunter";
        i.category = kRkhunterCategoryBinaries;
        i.title = "rkhunter has no baseline to compare system files with";
        i.severity = "medium";
        i.summary = "Record one · one click";
        i.action = "baseline";
        i.description = "Without a baseline rkhunter can't tell when a system binary changes, which is its main way of spotting a replaced command.";
        i.remediation = {"Record the baseline now (rkhunter --propupd), on a system you trust.",
                         "Update it after each system upgrade, or set PKGMGR=PACMAN in /etc/rkhunter.conf."};
        out << i;
    }
    for (const auto &w : report.warnings) {
        HubItem i = rkhunterItem(w);
        i.when = when;
        out << i;
    }
    return out;
}

}  // namespace Checklist

// -- Model -------------------------------------------------------------------

void ChecklistModel::setItems(const QVector<HubItem> &items) {
    m_items = items;
    rebuild();
}

const HubItem *ChecklistModel::item(const QString &key) const {
    for (const auto &i : m_items)
        if (i.key == key)
            return &i;
    return nullptr;
}

void ChecklistModel::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    m_filter = filter;
    rebuild();
    emit filterChanged();
}

void ChecklistModel::setSource(const QString &source) {
    if (source == m_source)
        return;
    m_source = source;
    rebuild();
    emit filterChanged();
}

bool ChecklistModel::visible(const HubItem &item) const {
    if (!m_source.isEmpty() && item.source != m_source)
        return false;
    if (m_filter == "open")
        return item.state == "open";
    if (m_filter == "fixable")
        return item.state == "open" && item.action != "none";
    if (m_filter == "explained")
        return item.state != "open";
    return true;
}

void ChecklistModel::rebuild() {
    beginResetModel();
    m_rows.clear();
    for (int i = 0; i < m_items.size(); ++i)
        if (visible(m_items[i]))
            m_rows << i;
    endResetModel();
    emit countChanged();
}

int ChecklistModel::indexOf(const QString &key) const {
    for (int row = 0; row < m_rows.size(); ++row)
        if (m_items[m_rows[row]].key == key)
            return row;
    return -1;
}

QString ChecklistModel::keyAt(int row) const {
    return row >= 0 && row < m_rows.size() ? m_items[m_rows[row]].key : QString();
}

int ChecklistModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ChecklistModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const HubItem &i = m_items[m_rows[index.row()]];
    switch (role) {
    case KeyRole: return i.key;
    case SourceRole: return i.source;
    case TitleRole: return i.title;
    case SeverityRole: return i.severity;
    case CategoryRole: return i.category;
    case StateRole: return i.state;
    case SummaryRole: return i.summary;
    case ActionRole: return i.action;
    case RelatedRole: return i.related.size();
    }
    return {};
}

QHash<int, QByteArray> ChecklistModel::roleNames() const {
    return {{KeyRole, "itemKey"},   {SourceRole, "source"},   {TitleRole, "title"},
            {SeverityRole, "severity"}, {CategoryRole, "category"}, {StateRole, "state"},
            {SummaryRole, "summary"}, {ActionRole, "action"},  {RelatedRole, "relatedCount"}};
}
