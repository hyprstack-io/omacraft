#include "rk_idsengine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimeZone>

#include <sys/stat.h>

namespace IdsEngine {

namespace {

QString readText(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QStringList dataLines(const QString &text) {
    QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    if (!lines.isEmpty())
        lines.removeFirst();  // the header
    return lines;
}

Alert make(const QDateTime &now, const QString &severity, const QString &title, const QString &detail,
           const QString &key) {
    Alert a;
    a.time = now;
    a.severity = severity;
    a.engine = "sentinel";
    a.title = title;
    a.detail = detail;
    a.key = key;
    return a;
}

// Suricata writes "2026-12-16T12:00:01.123456+0000".
QDateTime eveTime(const QString &stamp) {
    QDateTime t = QDateTime::fromString(stamp.left(19), "yyyy-MM-ddTHH:mm:ss");
    if (!t.isValid())
        return QDateTime::currentDateTimeUtc();
    static const QRegularExpression offset(R"(([+-])(\d\d):?(\d\d)$)");
    const auto m = offset.match(stamp);
    const int seconds = m.hasMatch() ? (m.captured(2).toInt() * 3600 + m.captured(3).toInt() * 60)
                                           * (m.captured(1) == "-" ? -1 : 1)
                                     : 0;
    t.setTimeZone(QTimeZone::fromSecondsAheadOfUtc(seconds));
    return t.toUTC();
}

QString ipv4FromHex(const QString &hex) {
    bool ok = false;
    const quint32 v = hex.toUInt(&ok, 16);
    if (!ok)
        return {};
    return QString("%1.%2.%3.%4").arg(v & 0xff).arg((v >> 8) & 0xff).arg((v >> 16) & 0xff).arg((v >> 24) & 0xff);
}

// /proc/net/tcp6 prints four 32-bit words, each in host (little-endian) order.
QHostAddress ipv6FromHex(const QString &hex) {
    Q_IPV6ADDR bytes;
    for (int word = 0; word < 4; ++word) {
        for (int b = 0; b < 4; ++b) {
            const int src = word * 8 + (3 - b) * 2;
            bytes[word * 4 + b] = quint8(hex.mid(src, 2).toUInt(nullptr, 16));
        }
    }
    return QHostAddress(bytes);
}

QString nameservers(const QString &resolvConf) {
    QStringList out;
    for (const auto &line : resolvConf.split('\n')) {
        const QString t = line.trimmed();
        if (t.startsWith("nameserver"))
            out << t.mid(10).trimmed();
    }
    return out.join(' ');
}

bool skipInterface(const QString &sysNet, const QString &name) {
    return name == "lo" || name.startsWith("veth") || name.startsWith("docker") || name.startsWith("br-")
           || name.startsWith("virbr") || QFileInfo::exists(sysNet + "/" + name + "/brport");
}

QSet<QString> promiscuous(const QString &sysNet) {
    QSet<QString> out;
    for (const auto &name : QDir(sysNet).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        if (skipInterface(sysNet, name))
            continue;
        bool ok = false;
        const uint flags = readText(sysNet + "/" + name + "/flags").trimmed().toUInt(&ok, 16);
        if (ok && (flags & 0x100))
            out.insert(name);
    }
    return out;
}

}  // namespace

QVariantMap Alert::toMap() const {
    return {{"time", time.toUTC().toString(Qt::ISODate)}, {"severity", severity}, {"engine", engine},
            {"title", title}, {"detail", detail}, {"src", src}, {"dst", dst}, {"key", key}};
}

Alert Alert::fromMap(const QVariantMap &map) {
    Alert a;
    a.time = QDateTime::fromString(map.value("time").toString(), Qt::ISODate);
    a.severity = map.value("severity").toString();
    a.engine = map.value("engine").toString();
    a.title = map.value("title").toString();
    a.detail = map.value("detail").toString();
    a.src = map.value("src").toString();
    a.dst = map.value("dst").toString();
    a.key = map.value("key").toString();
    return a;
}

int severityRank(const QString &severity) {
    static const QHash<QString, int> ranks{{"low", 1}, {"medium", 2}, {"high", 3}, {"critical", 4}};
    return ranks.value(severity, 0);
}

std::optional<Alert> parseEve(const QByteArray &line) {
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    if (o.value("event_type").toString() != "alert")
        return std::nullopt;
    const QJsonObject alert = o.value("alert").toObject();
    const int sev = alert.value("severity").toInt();
    const QString srcIp = o.value("src_ip").toString();
    const QString dstIp = o.value("dest_ip").toString();
    auto endpoint = [](const QString &ip, const QJsonValue &port) {
        return port.isDouble() ? ip + ":" + QString::number(port.toInt()) : ip;
    };
    Alert a;
    a.time = eveTime(o.value("timestamp").toString());
    a.severity = sev == 1 ? "critical" : sev == 2 ? "high" : sev == 3 ? "medium" : "low";
    a.engine = "suricata";
    a.title = alert.value("signature").toString();
    QStringList detail{alert.value("category").toString(), o.value("proto").toString()};
    if (alert.contains("action"))
        detail << "Suricata " + alert.value("action").toString() + " it";
    detail.removeAll(QString());
    a.detail = detail.join(" · ");
    a.src = endpoint(srcIp, o.value("src_port"));
    a.dst = endpoint(dstIp, o.value("dest_port"));
    a.key = QString("suricata:%1:%2").arg(alert.value("signature_id").toInteger()).arg(srcIp);
    if (a.title.isEmpty())
        return std::nullopt;
    return a;
}

QList<ArpEntry> parseArp(const QString &text) {
    QList<ArpEntry> out;
    for (const auto &line : dataLines(text)) {
        const QStringList f = line.simplified().split(' ');
        if (f.size() < 6)
            continue;
        bool ok = false;
        const uint flags = f[2].toUInt(&ok, 16);
        if (!ok || !(flags & 0x2) || f[3] == "00:00:00:00:00:00")
            continue;
        out << ArpEntry{f[0], f[3].toLower(), f[5]};
    }
    return out;
}

QString defaultGateway(const QString &procNetRoute) {
    for (const auto &line : dataLines(procNetRoute)) {
        const QStringList f = line.simplified().split(' ');
        if (f.size() >= 3 && f[1] == "00000000" && f[2] != "00000000")
            return ipv4FromHex(f[2]);
    }
    return {};
}

QList<Alert> arpAlerts(const QList<ArpEntry> &prev, const QList<ArpEntry> &cur, const QString &gateway,
                       QSet<QString> *known, const QDateTime &now) {
    QList<Alert> out;
    auto macOf = [](const QList<ArpEntry> &table, const QString &ip) {
        for (const auto &e : table)
            if (e.ip == ip)
                return e.mac;
        return QString();
    };
    if (!gateway.isEmpty()) {
        const QString was = macOf(prev, gateway);
        const QString now_ = macOf(cur, gateway);
        QStringList sharing;
        for (const auto &e : cur)
            if (e.mac == now_ && e.ip != gateway)
                sharing << e.ip;
        if (!was.isEmpty() && !now_.isEmpty() && was != now_) {
            out << make(now, "critical", "Your router's hardware address changed: possible ARP spoofing",
                        QString("%1 answered as %2 and now answers as %3.%4 Someone on this network may be "
                                "putting themselves between you and the internet. Unless you just replaced the "
                                "router, stop using this network for anything sensitive.")
                            .arg(gateway, was, now_,
                                 sharing.isEmpty() ? QString() : " That card is also " + sharing.join(", ") + "."),
                        "arp-gw:" + gateway + ":" + now_);
        } else if (!now_.isEmpty() && !sharing.isEmpty()) {
            QStringList fresh;
            for (const auto &ip : sharing)
                if (macOf(prev, ip) != now_)
                    fresh << ip;
            if (!fresh.isEmpty())
                out << make(now, "critical", "Another device claims your router's hardware address",
                            QString("%1 (your router) and %2 share the card %3: a sign of ARP spoofing.")
                                .arg(gateway, fresh.join(", "), now_),
                            "arp-dup:" + now_);
        }
    }
    for (const auto &e : cur) {
        if (known->contains(e.mac))
            continue;
        known->insert(e.mac);
        out << make(now, "low", "New device on your network: " + e.ip,
                    QString("%1 (card %2) on %3 hasn't been seen before.").arg(e.ip, e.mac, e.iface),
                    "device:" + e.mac);
    }
    return out;
}

QList<Listener> parseProcNet(const QString &text, const QString &proto) {
    QList<Listener> out;
    QSet<QString> seen;
    for (const auto &line : dataLines(text)) {
        const QStringList f = line.simplified().split(' ');
        if (f.size() < 4 || f[3] != "0A")
            continue;
        const QStringList local = f[1].split(':');
        if (local.size() != 2)
            continue;
        Listener l;
        l.proto = proto.startsWith("tcp") ? "tcp" : proto;
        l.port = local[1].toInt(nullptr, 16);
        if (local[0].size() == 8) {
            l.address = ipv4FromHex(local[0]);
            l.loopback = l.address.startsWith("127.");
        } else if (local[0].size() == 32) {
            const QHostAddress a = ipv6FromHex(local[0]);
            l.address = a.toString();
            l.loopback = a.isLoopback();
        } else {
            continue;
        }
        if (!seen.contains(l.key())) {
            seen.insert(l.key());
            out << l;
        }
    }
    return out;
}

QList<Alert> listenerAlerts(const QList<Listener> &prev, const QList<Listener> &cur, const QDateTime &now) {
    QSet<QString> before;
    for (const auto &l : prev)
        before.insert(l.key());
    QList<Alert> out;
    for (const auto &l : cur) {
        if (l.loopback || before.contains(l.key()))
            continue;
        out << make(now, "medium", QString("A new port is open to the network: %1 %2").arg(l.proto).arg(l.port),
                    QString("Something started listening on %1 port %2, reachable from other devices. If you "
                            "didn't start it, see which program it is in REKTify → Network → Open ports.")
                        .arg(l.address).arg(l.port),
                    "listen:" + l.key());
    }
    return out;
}

std::optional<FwDrop> parseKernelDrop(const QString &line) {
    static const QRegularExpression field(R"((?:^|\s)(IN|SRC|DST|PROTO|DPT)=(\S*))");
    QHash<QString, QString> v;
    for (auto it = field.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        v.insert(m.captured(1), m.captured(2));
    }
    if (v.value("IN").isEmpty() || v.value("SRC").isEmpty() || !v.contains("DPT"))
        return std::nullopt;
    FwDrop d;
    d.src = v.value("SRC");
    d.dst = v.value("DST");
    d.proto = v.value("PROTO");
    d.dport = v.value("DPT").toInt();
    return d;
}

std::optional<Alert> ScanDetector::add(const FwDrop &drop, const QDateTime &now) {
    // Forget addresses that went quiet: a minute for counting, ten for "reported".
    if (m_seen.size() > 100) {
        for (auto it = m_seen.begin(); it != m_seen.end();)
            it = it->isEmpty() || it->last().first.secsTo(now) > 60 ? m_seen.erase(it) : std::next(it);
        for (auto it = m_reported.begin(); it != m_reported.end();)
            it = it->secsTo(now) >= 600 ? m_reported.erase(it) : std::next(it);
    }
    auto &seen = m_seen[drop.src];
    seen.append({now, drop.dport});
    while (!seen.isEmpty() && seen.first().first.secsTo(now) > 60)
        seen.removeFirst();
    QSet<int> ports;
    for (const auto &s : seen)
        ports.insert(s.second);
    if (ports.size() < 15)
        return std::nullopt;
    const QDateTime last = m_reported.value(drop.src);
    if (last.isValid() && last.secsTo(now) < 600)
        return std::nullopt;
    m_reported.insert(drop.src, now);
    seen.clear();
    Alert a = make(now, "high", "Port scan from " + drop.src,
                   QString("%1 tried %2 different ports in under a minute, and your firewall dropped them. "
                           "On your own network, find out which device that is.")
                       .arg(drop.src).arg(ports.size()),
                   "scan:" + drop.src);
    a.src = drop.src;
    a.dst = drop.dst;
    return a;
}

bool AlertGate::allow(const Alert &alert, const QDateTime &now) {
    if (m_lastByKey.size() > 100)
        for (auto it = m_lastByKey.begin(); it != m_lastByKey.end();)
            it = it->secsTo(now) >= 600 ? m_lastByKey.erase(it) : std::next(it);
    const QDateTime last = m_lastByKey.value(alert.key);
    if (last.isValid() && last.secsTo(now) < 600)
        return false;
    while (!m_recent.isEmpty() && m_recent.first().secsTo(now) >= 60)
        m_recent.removeFirst();
    if (m_recent.size() >= 6) {
        ++m_suppressed;
        return false;
    }
    m_recent.append(now);
    m_lastByKey.insert(alert.key, now);
    return true;
}

int AlertGate::takeSuppressed() {
    const int n = m_suppressed;
    m_suppressed = 0;
    return n;
}

Paths Paths::defaults() {
    Paths p;
    const QString state = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/omacraft/rektify";
    p.alertLog = state + "/ids-alerts.jsonl";
    p.state = state + "/ids-watch.json";
    p.settings = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/omacraft/rektify-ids.json";
    return p;
}

Paths Paths::under(const QString &root) {
    Paths p;
    p.arp = root + "/proc/net/arp";
    p.route = root + "/proc/net/route";
    p.tcp = root + "/proc/net/tcp";
    p.tcp6 = root + "/proc/net/tcp6";
    p.sysNet = root + "/sys/class/net";
    p.resolv = root + "/resolv.conf";
    p.eve = root + "/eve.json";
    p.alertLog = root + "/state/ids-alerts.jsonl";
    p.state = root + "/state/ids-watch.json";
    p.settings = root + "/config/rektify-ids.json";
    return p;
}

QVariantMap defaultSettings() {
    return {{"notifyLevel", "high"}, {"arp", true},     {"devices", true}, {"listeners", true},
            {"promisc", true},       {"network", true}, {"scans", true}};
}

QVariantMap readSettings(const QString &path) {
    QVariantMap s = defaultSettings();
    const QVariantMap saved = QJsonDocument::fromJson(readText(path).toUtf8()).object().toVariantMap();
    for (auto it = saved.begin(); it != saved.end(); ++it)
        if (s.contains(it.key()))
            s.insert(it.key(), it.value());
    if (severityRank(s.value("notifyLevel").toString()) == 0)
        s.insert("notifyLevel", "high");
    return s;
}

bool writeSettings(const QString &path, const QVariantMap &settings) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(QJsonObject::fromVariantMap(settings)).toJson(QJsonDocument::Indented));
    return f.commit();
}

QList<Alert> readAlertLog(const QString &path, int max) {
    const QStringList lines = readText(path).split('\n', Qt::SkipEmptyParts);
    QList<Alert> out;
    for (int i = lines.size() - 1; i >= 0 && out.size() < max; --i) {
        const QJsonObject o = QJsonDocument::fromJson(lines[i].toUtf8()).object();
        if (!o.isEmpty())
            out << Alert::fromMap(o.toVariantMap());
    }
    return out;
}

bool appendAlerts(const QString &path, const QList<Alert> &alerts) {
    if (alerts.isEmpty())
        return true;
    const QString dir = QFileInfo(path).absolutePath();
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    // Bounded: past ~2 MB, keep the newest 2000.
    if (QFileInfo(path).size() > 2 * 1024 * 1024) {
        QStringList lines = readText(path).split('\n', Qt::SkipEmptyParts);
        lines = lines.mid(qMax(0, int(lines.size()) - 2000));
        QSaveFile trimmed(path);
        if (trimmed.open(QIODevice::WriteOnly)) {
            trimmed.write((lines.join('\n') + '\n').toUtf8());
            trimmed.commit();
        }
    }
    QFile f(path);
    if (!f.open(QIODevice::Append))
        return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    for (const auto &a : alerts)
        f.write(QJsonDocument(QJsonObject::fromVariantMap(a.toMap())).toJson(QJsonDocument::Compact) + '\n');
    return true;
}

Watch::Watch(const Paths &paths, Notifier notify, QObject *parent)
    : QObject(parent), m_paths(paths), m_notify(std::move(notify)) {
    m_settings = readSettings(m_paths.settings);
    const QJsonObject state = QJsonDocument::fromJson(readText(m_paths.state).toUtf8()).object();
    for (const auto &mac : state.value("knownMacs").toArray())
        m_known.insert(mac.toString());
    m_eveInode = state.value("eveInode").toInteger(-1);
    m_eveOffset = state.value("eveOffset").toInteger(0);
    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, [this] { tick(QDateTime::currentDateTimeUtc()); });
    m_summary.setInterval(60000);
    connect(&m_summary, &QTimer::timeout, this, [this] {
        if (const int n = m_gate.takeSuppressed())
            notifySummary(n);
    });
    connect(&m_kernel, &QProcess::readyReadStandardOutput, this, [this] {
        m_kernelBuffer += m_kernel.readAllStandardOutput();
        qsizetype nl;
        while ((nl = m_kernelBuffer.indexOf('\n')) >= 0) {
            feedKernelLine(QString::fromUtf8(m_kernelBuffer.left(nl)), QDateTime::currentDateTimeUtc());
            m_kernelBuffer.remove(0, nl + 1);
        }
    });
    connect(&m_kernel, &QProcess::finished, this, [this] {
        if (m_useKernelLog)
            QTimer::singleShot(10000, this, [this] { m_kernel.start("journalctl", {"-k", "-f", "-n", "0", "-o", "cat"}); });
    });
}

Watch::~Watch() {
    m_useKernelLog = false;
    m_kernel.disconnect(this);
    if (m_kernel.state() != QProcess::NotRunning) {
        m_kernel.kill();
        m_kernel.waitForFinished(1000);
    }
}

void Watch::start() {
    tick(QDateTime::currentDateTimeUtc());
    m_timer.start();
    m_summary.start();
    if (m_useKernelLog)
        m_kernel.start("journalctl", {"-k", "-f", "-n", "0", "-o", "cat"});
}

void Watch::tick(const QDateTime &now) {
    m_now = now;
    m_settings = readSettings(m_paths.settings);
    const QList<ArpEntry> arp = parseArp(readText(m_paths.arp));
    const QString gateway = defaultGateway(readText(m_paths.route));
    const QList<Listener> listeners = parseProcNet(readText(m_paths.tcp), "tcp") + parseProcNet(readText(m_paths.tcp6), "tcp6");
    const QSet<QString> promisc = promiscuous(m_paths.sysNet);
    const QString dns = nameservers(readText(m_paths.resolv));

    if (!m_primed) {
        // What's there when watching starts is the baseline, not news.
        if (m_known.isEmpty())
            for (const auto &e : arp)
                m_known.insert(e.mac);
        m_primed = true;
    } else {
        QList<Alert> alerts;
        if (m_settings.value("arp").toBool() || m_settings.value("devices").toBool()) {
            for (const auto &a : arpAlerts(m_arp, arp, gateway, &m_known, now))
                if (m_settings.value(a.severity == "low" ? "devices" : "arp").toBool())
                    alerts << a;
        }
        if (m_settings.value("listeners").toBool())
            alerts += listenerAlerts(m_listeners, listeners, now);
        if (m_settings.value("promisc").toBool())
            for (const auto &iface : promisc - m_promisc)
                alerts << make(now, "high", "A network card switched to promiscuous mode: " + iface,
                               "Everything on its network segment can now be captured. Expected if you just "
                               "started Wireshark or tcpdump; if not, find out what did.",
                               "promisc:" + iface);
        if (m_settings.value("network").toBool()) {
            if (!m_gateway.isEmpty() && !gateway.isEmpty() && gateway != m_gateway)
                alerts << make(now, "low", "Joined a different network",
                               "Your router is now " + gateway + " (was " + m_gateway + ").", "gateway:" + gateway);
            if (!m_dns.isEmpty() && !dns.isEmpty() && dns != m_dns)
                alerts << make(now, "medium", "Your DNS servers changed",
                               "From " + m_dns + " to " + dns + ". Expected when you change networks; otherwise "
                               "something may be redirecting your lookups.",
                               "dns:" + dns);
        }
        report(alerts);
    }
    m_arp = arp;
    m_gateway = gateway;
    m_listeners = listeners;
    m_promisc = promisc;
    m_dns = dns;
    readEve();
    if (!m_pending.isEmpty()) {
        report(m_pending);
        m_pending.clear();
    }
    saveState();
}

void Watch::readEve() {
    struct stat st {};
    if (::stat(QFile::encodeName(m_paths.eve).constData(), &st) != 0)
        return;
    const qint64 inode = qint64(st.st_ino);
    const qint64 size = qint64(st.st_size);
    if (m_eveInode < 0) {
        // First run: Suricata's history isn't news either.
        m_eveInode = inode;
        m_eveOffset = size;
        return;
    }
    if (inode != m_eveInode || size < m_eveOffset) {
        // Rotated or truncated: read the new file from the start.
        m_eveInode = inode;
        m_eveOffset = 0;
        m_eveBuffer.clear();
    }
    if (size == m_eveOffset)
        return;
    QFile f(m_paths.eve);
    if (!f.open(QIODevice::ReadOnly) || !f.seek(m_eveOffset))
        return;
    m_eveBuffer += f.read(qMin<qint64>(size - m_eveOffset, 8 * 1024 * 1024));
    m_eveOffset = f.pos();
    qsizetype nl;
    while ((nl = m_eveBuffer.indexOf('\n')) >= 0) {
        if (auto a = parseEve(m_eveBuffer.left(nl)))
            m_pending << *a;
        m_eveBuffer.remove(0, nl + 1);
    }
}

void Watch::feedKernelLine(const QString &line, const QDateTime &now) {
    if (!m_settings.value("scans").toBool())
        return;
    if (const auto drop = parseKernelDrop(line))
        if (const auto alert = m_scans.add(*drop, now))
            report({*alert});
}

void Watch::report(QList<Alert> alerts) {
    if (alerts.isEmpty())
        return;
    appendAlerts(m_paths.alertLog, alerts);
    const int level = severityRank(m_settings.value("notifyLevel").toString());
    for (const auto &a : alerts)
        if (severityRank(a.severity) >= level && m_gate.allow(a, m_now.isValid() ? m_now : a.time) && m_notify)
            m_notify(a);
}

void Watch::saveState() const {
    QJsonArray known;
    for (const auto &mac : m_known)
        known.append(mac);
    const QJsonObject state{{"knownMacs", known},
                            {"eveInode", m_eveInode},
                            {"eveOffset", m_eveOffset},
                            {"pid", QCoreApplication::applicationPid()},
                            {"lastTick", m_now.toString(Qt::ISODate)}};
    QDir().mkpath(QFileInfo(m_paths.state).absolutePath());
    QSaveFile f(m_paths.state);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.commit();
    }
}

void notifyDesktop(const Alert &alert) {
    const bool urgent = severityRank(alert.severity) >= severityRank("high");
    QString body = alert.detail;
    if (!alert.src.isEmpty())
        body += "\n" + alert.src + (alert.dst.isEmpty() ? QString() : " → " + alert.dst);
    // notify-send waits for the action; the process lives until it's answered
    // or dismissed. Arguments, never a shell: alert text comes off the network.
    auto *p = new QProcess(QCoreApplication::instance());
    QObject::connect(p, &QProcess::finished, p, [p] {
        if (p->readAllStandardOutput().trimmed() == "open")
            QProcess::startDetached("omacraft", {"rektify", "ids"});
        p->deleteLater();
    });
    QObject::connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater();
    });
    p->start("notify-send", {"--app-name=OmaCraft", "--icon=security-high", "--category=network.intrusion",
                             "--urgency=" + QString(urgent ? "critical" : "normal"), "--action=open=Open REKTify",
                             "REKTify · " + alert.title, body});
}

void notifySummary(int count) {
    Alert a;
    a.severity = "high";
    a.title = QString("%1 more network alert%2").arg(count).arg(count == 1 ? "" : "s");
    a.detail = "Held back so they don't bury your screen. They're all in REKTify → Network → IDS.";
    notifyDesktop(a);
}

}  // namespace IdsEngine
