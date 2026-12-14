// Copied from REKTify (src/network.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_network.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

#include "rk_backend.h"
#include "rk_catalog.h"
#include "rk_rulegen.h"

namespace {

constexpr int kHistory = 60;
constexpr int kMaxPackets = 5000;

QString readText(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QHash<QString, qint64> readSnmp6() {
    QHash<QString, qint64> out;
    for (const auto &line : readText("/proc/net/snmp6").split('\n', Qt::SkipEmptyParts)) {
        const QStringList f = line.split(' ', Qt::SkipEmptyParts);
        if (f.size() == 2)
            out.insert(f[0], f[1].toLongLong());
    }
    return out;
}

bool hiddenInterface(const QString &name) {
    return name == "lo" || name.startsWith("veth");
}

QString lower(const QString &severity) {
    static const QStringList order{"critical", "high", "medium", "low", "info"};
    const int i = order.indexOf(severity);
    return order.value(std::min(int(order.size()) - 1, i + 1), "info");
}

}  // namespace

// -- PacketModel -----------------------------------------------------------------

void PacketModel::append(const Net::Packet &p) {
    if (m_all.size() >= kMaxPackets)
        return;
    if (m_all.isEmpty())
        m_start = p.time;
    m_all << p;
    if (visible(p)) {
        const int row = m_rows.size();
        beginInsertRows({}, row, row);
        m_rows << m_all.size() - 1;
        endInsertRows();
    }
    emit countChanged();
}

void PacketModel::clear() {
    beginResetModel();
    m_all.clear();
    m_rows.clear();
    endResetModel();
    emit countChanged();
}

void PacketModel::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    m_filter = filter;
    beginResetModel();
    m_rows.clear();
    for (int i = 0; i < m_all.size(); ++i)
        if (visible(m_all[i]))
            m_rows << i;
    endResetModel();
    emit filterChanged();
    emit countChanged();
}

bool PacketModel::visible(const Net::Packet &p) const {
    if (m_filter.isEmpty())
        return true;
    if (m_filter == "plaintext")
        return p.plaintext;
    return p.proto == m_filter;
}

int PacketModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant PacketModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const auto &p = m_all[m_rows[index.row()]];
    auto endpoint = [](const QString &host, int port) {
        if (port < 0)
            return host;
        return host.contains(':') ? QString("[%1]:%2").arg(host).arg(port) : QString("%1:%2").arg(host).arg(port);
    };
    switch (role) {
    case TimeRole: return QString::number(p.time - m_start, 'f', 3);
    case ProtoRole: return p.proto;
    case SrcRole: return endpoint(p.src, p.sport);
    case DstRole: return endpoint(p.dst, p.dport);
    case LengthRole: return p.length;
    case InfoRole: return p.info;
    case PlaintextRole: return p.plaintext;
    case DirectionRole: return p.direction;
    }
    return {};
}

QHash<int, QByteArray> PacketModel::roleNames() const {
    return {{TimeRole, "time"}, {ProtoRole, "proto"}, {SrcRole, "src"}, {DstRole, "dst"},
            {LengthRole, "length"}, {InfoRole, "info"}, {PlaintextRole, "plaintext"}, {DirectionRole, "direction"}};
}

// -- Findings ------------------------------------------------------------------

namespace NetAudit {

QVector<HubItem> findings(const QVector<Net::Socket> &sockets, bool socketsComplete,
                          const Net::FirewallReport &fw, const QHash<QString, int> &plaintextSeen) {
    QVector<HubItem> out;
    auto item = [](const QString &key, const QString &title, const QString &severity) {
        HubItem i;
        i.key = "network:" + key;
        i.source = "network";
        i.title = title;
        i.severity = severity;
        i.category = "Network";
        return i;
    };

    // 1. Services listening beyond this computer.
    QSet<QString> seen;
    for (const auto &s : sockets) {
        if (!s.listening() || s.loopbackOnly() || s.containerOnly())
            continue;
        const Net::Service svc = Net::service(s.localPort, s.proto);
        // UDP sockets on high ports are mostly clients (browsers, games)
        // bound to every address; they answer nothing.
        if (s.proto == "udp" && svc.name.isEmpty() && s.localPort >= 32768)
            continue;
        if (svc.name == "dhcp-client" || svc.name == "dhcpv6-client")
            continue;
        const QString key = QString("listen:%1:%2").arg(s.proto).arg(s.localPort);
        if (seen.contains(key))
            continue;
        seen.insert(key);

        const QString label = svc.label.isEmpty() ? QString("%1 port %2").arg(s.proto.toUpper()).arg(s.localPort) : svc.label;
        const QString who = s.process.isEmpty() ? (socketsComplete ? QString("an unknown process") : QString("a process of another user"))
                                                : s.process;
        HubItem i = item(key, QString("%1 is listening on %2 %3").arg(label, s.proto.toUpper()).arg(s.localPort),
                         svc.exposure.isEmpty() ? (s.proto == "tcp" ? "medium" : "low") : svc.exposure);
        i.extra = QVariantMap{{"proto", s.proto}, {"port", s.localPort}, {"process", s.process}};
        const QString where = s.allInterfaces() ? "every network interface" : QString("%1%2").arg(s.local,
                                                                                                   s.localIface.isEmpty() ? QString() : " (" + s.localIface + ")");
        i.description = QString("%1 accepts %2 connections on port %3 from %4, not just from this computer.")
                            .arg(who, s.proto.toUpper()).arg(s.localPort).arg(where);
        i.evidence = QString("%1 %2 %3:%4%5").arg(s.proto, s.state, s.local).arg(s.localPort)
                         .arg(s.process.isEmpty() ? QString() : QString("  %1 (pid %2)").arg(s.process).arg(s.pid));
        i.rationale = svc.plaintext ? "This service sends what passes through it unencrypted, so anyone on the same network can read or tamper with it."
                                    : "Every service reachable from the network is something an attacker on the same Wi-Fi or LAN can try.";
        const bool docker = s.process == "docker-proxy";
        const QString verdict = docker ? QString("allowed") : Net::inboundVerdict(fw, s.proto, s.localPort);
        if (verdict == "blocked") {
            i.state = "explained";
            i.summary = "Listening, but the firewall drops connections from the network";
            i.note = QString("%1 blocks inbound %2/%3, so only this computer can reach it. Binding it to 127.0.0.1 "
                             "as well keeps it closed if the firewall is ever off.").arg(fw.manager(), s.proto).arg(s.localPort);
        } else if (verdict == "allowed") {
            i.summary = docker ? "Published by Docker, past the firewall" : "Reachable from your network";
            if (docker)
                i.note = "Docker publishes container ports with its own iptables rules, ahead of ufw and firewalld, so the "
                         "firewall can't block this. Publish it as 127.0.0.1:PORT:PORT in the compose file instead.";
            else if (fw.manager().isEmpty())
                i.note = "No firewall is filtering incoming connections, so anything on your network can connect.";
            else
                i.note = QString("%1 lets inbound %2/%3 through.").arg(fw.manager(), s.proto).arg(s.localPort);
        } else {
            i.severity = lower(i.severity);
            i.summary = "Listening on a network address · audit the firewall to see whether it's reachable";
        }
        i.remediation = {
            QString("If you don't need it, stop the service%1.").arg(s.process.isEmpty() ? QString() : " (" + s.process + ")"),
            "If only this computer uses it, set it to listen on 127.0.0.1 instead of every address.",
            QString("Otherwise allow it only from the networks that need it: open the rule builder with \"Make a firewall rule\", "
                    "or `sudo ufw deny %1/%2`.").arg(s.localPort).arg(s.proto)};
        out << i;
    }

    // 2. The firewall itself.
    if (fw.collected) {
        const QString manager = fw.manager();
        if (manager.isEmpty()) {
            HubItem i = item("firewall:none", "No firewall is filtering incoming connections", "high");
            i.checkId = "FIRE-ACTIVE";
            i.summary = "Every listening service is reachable from your network";
            i.rationale = "A firewall that drops unsolicited connections turns a forgotten dev server or database into a non-event.";
            i.remediation = {"Turn on ufw with a deny-incoming default (the FIRE-ACTIVE fix does this), or load an nftables ruleset."};
            out << i;
        }
        QStringList active;
        for (const QString name : {"ufw", "firewalld", "nftables", "iptables"})
            if (fw.services.value(name) == "active")
                active << name;
        if (active.contains("ufw") && active.contains("firewalld")) {
            HubItem i = item("firewall:managers", "ufw and firewalld are both running", "medium");
            i.summary = "Two firewall managers overwrite each other's rules";
            i.evidence = "active: " + active.join(", ");
            i.remediation = {"Keep one: sudo systemctl disable --now firewalld (or ufw)."};
            out << i;
        }
        if (manager == "ufw") {
            if (fw.ufw.defaultIn == "allow") {
                HubItem i = item("firewall:ufw-allow", "ufw allows incoming connections by default", "high");
                i.summary = "Anything not explicitly denied gets in";
                i.remediation = {"sudo ufw default deny incoming", "Then allow only what you need, e.g. sudo ufw allow from 192.168.1.0/24 to any port 22 proto tcp."};
                out << i;
            }
            if (fw.ufw.logging.startsWith("off")) {
                HubItem i = item("firewall:ufw-logging", "ufw isn't logging blocked connections", "low");
                i.summary = "Blocked probes leave no trace";
                i.remediation = {"sudo ufw logging low"};
                out << i;
            }
            for (const auto &r : fw.ufw.rules) {
                if (r.direction != "in" || r.action != "accept" || !r.source.isEmpty())
                    continue;
                bool ok = false;
                const int port = r.ports.section(',', 0, 0).section('-', 0, 0).toInt(&ok);
                if (!ok)
                    continue;
                const Net::Service svc = Net::service(port, r.proto);
                if (svc.exposure != "critical" && svc.exposure != "high")
                    continue;
                HubItem i = item(QString("firewall:open:%1:%2").arg(r.proto, r.ports),
                                 QString("ufw lets anyone reach %1 (%2)").arg(svc.label, r.ports), svc.exposure);
                i.summary = "Allowed from anywhere";
                i.evidence = r.text;
                i.extra = QVariantMap{{"proto", r.proto.isEmpty() ? "tcp" : r.proto}, {"port", port}};
                i.remediation = {QString("Limit it to your network: sudo ufw delete allow %1%2, then sudo ufw allow from 192.168.1.0/24 to any port %1%3.")
                                     .arg(r.ports, r.proto.isEmpty() ? QString() : "/" + r.proto,
                                          r.proto.isEmpty() ? QString() : " proto " + r.proto)};
                out << i;
            }
        }
        if (manager == "nftables" || manager == "iptables") {
            bool dropIn = false;
            for (const auto &c : fw.chains)
                if (c.hook == "input" && c.policy.compare("drop", Qt::CaseInsensitive) == 0)
                    dropIn = true;
            if (!dropIn) {
                HubItem i = item("firewall:accept-policy", QString("%1 accepts incoming connections by default").arg(manager), "high");
                i.summary = "The input chain's policy is accept";
                i.remediation = {"Set the input chain's policy to drop, after rules that accept established traffic, loopback and what you serve."};
                out << i;
            }
        }

        // 3. DNS.
        const auto &dns = fw.dns;
        if (!dns.dnssec.isEmpty() && dns.dnssec.startsWith("no")) {
            HubItem i = item("dns:dnssec", "DNS answers aren't validated (DNSSEC off)", "low");
            i.summary = "A forged DNS answer would be believed";
            i.evidence = "DNSSEC=" + dns.dnssec;
            i.extra = QVariantMap{{"dns", true}};
            i.remediation = {"Generate resolver settings in Network → Rules → DNS, or set DNSSEC=allow-downgrade in a resolved.conf.d drop-in."};
            out << i;
        }
        if (!dns.dnssec.isEmpty() && !dns.dnsOverTls) {
            HubItem i = item("dns:dot", "DNS lookups travel unencrypted", "low");
            i.summary = "Your network and ISP can see and alter every name you look up";
            i.extra = QVariantMap{{"dns", true}};
            i.remediation = {"Use DNS over TLS with a resolver you trust: Network → Rules → DNS generates the settings."};
            out << i;
        }
        if (dns.llmnr) {
            HubItem i = item("dns:llmnr", "LLMNR name resolution is on", "medium");
            i.summary = "Other machines on the network can answer your lookups";
            i.rationale = "LLMNR poisoning is a standard way to capture logins on a shared network.";
            i.remediation = {"Set LLMNR=no in a systemd-resolved drop-in (the DNS generator does this)."};
            out << i;
        }
        if (dns.dnsmasq) {
            const bool local = std::any_of(dns.dnsmasqConfig.begin(), dns.dnsmasqConfig.end(), [](const QString &l) {
                return l.startsWith("listen-address=127.") || l == "local-service" || l.startsWith("interface=lo");
            });
            if (!local) {
                HubItem i = item("dns:dnsmasq", "dnsmasq answers DNS for the whole network", "medium");
                i.summary = "It isn't limited to this computer";
                i.remediation = {"Add listen-address=127.0.0.1,::1 and bind-interfaces (the DNS generator writes both)."};
                out << i;
            }
        }
    }

    // 4. Unencrypted connections right now.
    QHash<QString, QStringList> plainConns;
    for (const auto &s : sockets) {
        if (s.state != "ESTAB" || s.peer.startsWith("127.") || s.peer == "::1" || Net::isPrivateAddress(s.peer))
            continue;
        const Net::Service svc = Net::service(s.peerPort, s.proto);
        if (!svc.plaintext || svc.name == "dns")
            continue;
        plainConns[svc.label] << QString("%1 → %2:%3").arg(s.process.isEmpty() ? QString("?") : s.process, s.peer).arg(s.peerPort);
    }
    for (auto it = plainConns.begin(); it != plainConns.end(); ++it) {
        HubItem i = item("plain:" + it.key().toLower(), QString("Unencrypted %1 connection to the internet").arg(it.key()), "medium");
        i.summary = QString("%1 open now").arg(it.value().size());
        i.evidence = it.value().mid(0, 12).join('\n');
        i.rationale = "Anyone between you and the server can read and change unencrypted traffic, including passwords.";
        i.remediation = {"Use the encrypted version of the service (HTTPS, FTPS/SFTP, IMAPS), or a VPN on untrusted networks."};
        out << i;
    }
    if (!plaintextSeen.isEmpty()) {
        QStringList parts;
        int total = 0;
        for (auto it = plaintextSeen.begin(); it != plaintextSeen.end(); ++it) {
            parts << QString("%1 %2").arg(it.value()).arg(it.key());
            total += it.value();
        }
        parts.sort();
        HubItem i = item("plain:capture", "Your last capture saw unencrypted traffic", total > 50 ? "medium" : "low");
        i.summary = parts.join(" · ");
        i.rationale = "Plain DNS, HTTP and FTP show what you visit and what you send to anyone on the path.";
        i.remediation = {"Find the program in Network → Traffic (filter Plaintext), and switch it to an encrypted protocol.",
                         "Encrypt DNS with the DNS generator in Network → Rules."};
        out << i;
    }
    return out;
}

}  // namespace NetAudit

// -- Network ---------------------------------------------------------------------

Network::~Network() {
    // A QProcess that dies with its owner waits for the process and emits finished
    // from its own destructor, after this object is half gone. Unhook first.
    disconnect(&m_ss, nullptr, this, nullptr);
    if (m_ss.state() != QProcess::NotRunning) {
        m_ss.kill();
        m_ss.waitForFinished(1000);
    }
}

Network::Network(Backend *backend, const QString &statePath, QObject *parent)
    : QObject(parent),
      m_backend(backend),
      m_statePath(statePath.isEmpty()
                      ? QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/rektify/network.json"
                      : statePath) {
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &Network::sample);
    connect(&m_ss, &QProcess::finished, this, [this](int code) {
        if (code != 0)
            return;
        // Our own ss sees other users' sockets but not their processes; keep
        // the root view for a minute after asking for it.
        if (m_socketsComplete && m_completeAge.isValid() && m_completeAge.elapsed() < 60000)
            return;
        setSockets(Net::parseSockets(QString::fromUtf8(m_ss.readAllStandardOutput())), false);
    });
    connect(&m_packets, &PacketModel::countChanged, this, &Network::packetsChanged);

    if (m_backend) {
        connect(m_backend, &Backend::sectionReceived, this,
                [this](const QString &activity, const QString &name, const QString &text) {
            if (activity == "listeners" && name == "ss") {
                m_completeAge.start();
                setSockets(Net::parseSockets(text), true);
            } else if (activity == "firewall") {
                m_pendingSections.insert(name, text);
            }
        });
        connect(m_backend, &Backend::operationFinished, this, [this](const QString &kind, bool ok) {
            if (kind == "firewall") {
                if (ok && !m_pendingSections.isEmpty())
                    setFirewallSections(m_pendingSections, QDateTime::currentDateTime().toString(Qt::ISODate));
                m_pendingSections.clear();
            } else if (kind.startsWith("install-")) {
                emit toolsChanged();
            }
        });
        connect(m_backend, &Backend::captureStarted, this, [this] {
            m_packets.clear();
            m_capturing = true;
            emit captureChanged();
        });
        connect(m_backend, &Backend::packetCaptured, this, [this](const QString &line) {
            Net::Packet p;
            if (Net::parsePacket(line, &p))
                m_packets.append(p);
        });
        connect(m_backend, &Backend::captureFinished, this, [this](bool) {
            m_capturing = false;
            emit captureChanged();
            rebuildFindings();
        });
    }
    load();
    sample();
    refreshSockets();
}

void Network::setMonitoring(bool on) {
    if (on == m_timer.isActive())
        return;
    if (on) {
        sample();
        m_timer.start();
    } else {
        m_timer.stop();
    }
    emit statsChanged();
}

void Network::refreshSockets() {
    if (m_ss.state() != QProcess::NotRunning)
        return;
    m_ss.start("ss", {"-Htuanp"});
}

void Network::setSockets(const QVector<Net::Socket> &sockets, bool complete) {
    // ss names the interface only for %iface binds; find it for addresses
    // that belong to one, so container bridges can be told apart.
    QHash<QString, QString> ifaceOf;
    for (const auto &iface : QNetworkInterface::allInterfaces())
        for (const auto &e : iface.addressEntries())
            ifaceOf.insert(e.ip().toString(), iface.name());
    m_sockets = sockets;
    for (auto &s : m_sockets)
        if (s.localIface.isEmpty() && ifaceOf.contains(s.local))
            s.localIface = ifaceOf.value(s.local);
    m_socketsComplete = complete;
    emit socketsChanged();
    rebuildFindings();
}

void Network::sample() {
    const double elapsed = m_lastSample.isValid() ? m_lastSample.restart() / 1000.0 : 0;
    if (!m_lastSample.isValid())
        m_lastSample.start();

    for (const auto &c : Net::parseNetDev(readText("/proc/net/dev"))) {
        if (elapsed > 0 && m_lastDev.contains(c.name)) {
            const auto &prev = m_lastDev[c.name];
            const double rx = std::max<qint64>(0, c.rxBytes - prev.rxBytes) / elapsed;
            const double tx = std::max<qint64>(0, c.txBytes - prev.txBytes) / elapsed;
            m_rxRate[c.name] = rx;
            m_txRate[c.name] = tx;
            auto push = [](QVector<double> &h, double v) {
                h << v;
                if (h.size() > kHistory)
                    h.remove(0, h.size() - kHistory);
            };
            push(m_rxHistory[c.name], rx);
            push(m_txHistory[c.name], tx);
        }
        m_lastDev[c.name] = c;
    }

    QHash<QString, qint64> snmp = Net::parseSnmp(readText("/proc/net/snmp"));
    const auto v6 = readSnmp6();
    snmp["Udp.InDatagrams"] += v6.value("Udp6InDatagrams");
    snmp["Udp.OutDatagrams"] += v6.value("Udp6OutDatagrams");
    snmp["Udp.NoPorts"] += v6.value("Udp6NoPorts");
    snmp["Icmp.InMsgs"] += v6.value("Icmp6InMsgs");
    snmp["Icmp.OutMsgs"] += v6.value("Icmp6OutMsgs");
    if (elapsed > 0 && !m_lastSnmp.isEmpty()) {
        auto rate = [&](const QString &k) { return std::max<qint64>(0, snmp.value(k) - m_lastSnmp.value(k)) / elapsed; };
        m_counters = {{"tcpIn", rate("Tcp.InSegs")}, {"tcpOut", rate("Tcp.OutSegs")},
                      {"retransmits", rate("Tcp.RetransSegs")}, {"opens", rate("Tcp.ActiveOpens") + rate("Tcp.PassiveOpens")},
                      {"failedOpens", rate("Tcp.AttemptFails")}, {"resets", rate("Tcp.OutRsts")},
                      {"udpIn", rate("Udp.InDatagrams")}, {"udpOut", rate("Udp.OutDatagrams")},
                      {"udpNoPorts", rate("Udp.NoPorts")}, {"icmpIn", rate("Icmp.InMsgs")}, {"icmpOut", rate("Icmp.OutMsgs")},
                      {"established", snmp.value("Tcp.CurrEstab")}};
    }
    m_lastSnmp = snmp;
    if (++m_tick % 3 == 0)
        refreshSockets();
    emit statsChanged();
}

QVariantList Network::interfaces() const {
    QVector<Net::InterfaceCounters> list;
    for (const auto &c : m_lastDev)
        if (!hiddenInterface(c.name) && (c.rxBytes + c.txBytes) > 0)
            list << c;
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.rxBytes + a.txBytes > b.rxBytes + b.txBytes; });
    QVariantList out;
    for (const auto &c : list.mid(0, 6)) {
        QVariantList rx, tx;
        for (double v : m_rxHistory.value(c.name)) rx << v;
        for (double v : m_txHistory.value(c.name)) tx << v;
        out << QVariantMap{{"name", c.name}, {"rx", m_rxRate.value(c.name)}, {"tx", m_txRate.value(c.name)},
                           {"rxTotal", c.rxBytes}, {"txTotal", c.txBytes}, {"rxHistory", rx}, {"txHistory", tx}};
    }
    return out;
}

QStringList Network::captureInterfaces() const {
    QStringList out{"any"};
    for (const auto &name : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        if (name.startsWith("veth"))
            continue;
        const QString state = readText("/sys/class/net/" + name + "/operstate").trimmed();
        if (state == "up" || state == "unknown")
            out << name;
    }
    return out;
}

QVariantList Network::listeners() const {
    QVariantList out;
    QHash<QString, int> index;
    for (const auto &s : m_sockets) {
        if (!s.listening())
            continue;
        const Net::Service svc = Net::service(s.localPort, s.proto);
        const QString key = QString("%1/%2/%3").arg(s.proto).arg(s.localPort).arg(s.process);
        const QString addr = (s.local.contains(':') ? "[" + s.local + "]" : s.local) + (s.localIface.isEmpty() ? QString() : "%" + s.localIface);
        if (index.contains(key)) {
            auto m = out[index[key]].toMap();
            m["address"] = m["address"].toString() + ", " + addr;
            if (!s.loopbackOnly() && !s.containerOnly())
                m["scope"] = s.allInterfaces() ? "all" : "network";
            else if (s.containerOnly() && m["scope"] == "local")
                m["scope"] = "containers";
            out[index[key]] = m;
            continue;
        }
        const QString scope = s.loopbackOnly() ? "local" : s.containerOnly() ? "containers" : s.allInterfaces() ? "all" : "network";
        const bool docker = s.process == "docker-proxy";
        index.insert(key, out.size());
        out << QVariantMap{{"proto", s.proto}, {"port", s.localPort}, {"address", addr}, {"process", s.process},
                           {"pid", s.pid}, {"service", svc.label}, {"exposure", svc.exposure.isEmpty() ? "medium" : svc.exposure},
                           {"plaintext", svc.plaintext}, {"scope", scope}, {"docker", docker}};
    }
    for (auto &v : out) {
        auto m = v.toMap();
        m["verdict"] = m["scope"] == "local" || m["scope"] == "containers" ? m["scope"].toString()
                     : m["docker"].toBool() ? QString("allowed")
                                            : Net::inboundVerdict(m_firewall, m["proto"].toString(), m["port"].toInt());
        v = m;
    }
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        const bool lx = x["scope"] == "local" || x["scope"] == "containers", ly = y["scope"] == "local" || y["scope"] == "containers";
        if (lx != ly)
            return !lx;
        return x["port"].toInt() < y["port"].toInt();
    });
    return out;
}

QVariantList Network::connections() const {
    QVariantList out;
    for (const auto &s : m_sockets) {
        if (s.state != "ESTAB" || s.peer.isEmpty() || s.peer.startsWith("127.") || s.peer == "::1")
            continue;
        const Net::Service svc = Net::service(s.peerPort, s.proto);
        const Net::Service local = Net::service(s.localPort, s.proto);
        const bool inbound = !local.name.isEmpty() && svc.name.isEmpty();
        out << QVariantMap{{"proto", s.proto}, {"process", s.process}, {"remote", s.peer}, {"remotePort", s.peerPort},
                           {"localPort", s.localPort}, {"service", inbound ? local.label : svc.label},
                           {"plaintext", (inbound ? local : svc).plaintext}, {"inbound", inbound},
                           {"private", Net::isPrivateAddress(s.peer)}};
    }
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["plaintext"].toBool() && !b.toMap()["plaintext"].toBool();
    });
    return out;
}

QVariantMap Network::protocolCounts() const {
    QVariantMap out;
    int plain = 0;
    for (const auto &p : m_packets.all()) {
        out[p.proto] = out.value(p.proto).toInt() + 1;
        plain += p.plaintext;
    }
    out["plaintext"] = plain;
    return out;
}

void Network::capture(const QString &iface, const QString &preset, int seconds) {
    if (m_backend)
        m_backend->capturePackets(iface, preset, seconds);
}

void Network::clearPackets() {
    m_packets.clear();
    rebuildFindings();
}

void Network::auditFirewall() {
    if (m_backend) {
        m_pendingSections.clear();
        m_backend->auditFirewall();
    }
}

void Network::listAllListeners() {
    if (m_backend)
        m_backend->listListeners();
}

QVariantMap Network::tools() const {
    QVariantMap out;
    for (const QString t : {"tcpdump", "nmap", "ufw", "nft", "iptables", "firewall-cmd", "dnsmasq", "resolvectl"}) {
        QString path = QStandardPaths::findExecutable(t);
        if (path.isEmpty())
            path = QStandardPaths::findExecutable(t, {"/usr/bin", "/usr/sbin"});
        out[t] = !path.isEmpty();
    }
    return out;
}

QString Network::verdict(const QString &proto, int port) const {
    return Net::inboundVerdict(m_firewall, proto, port);
}

QVariantMap Network::generateFirewall(const QVariantList &rules) const {
    QVector<RuleGen::FirewallRule> list;
    for (const auto &r : rules)
        list << RuleGen::FirewallRule::fromMap(r.toMap());
    const auto o = RuleGen::firewall(list);
    return {{"error", o.error}, {"files", o.files}};
}

QVariantMap Network::generateDns(const QVariantMap &options) const {
    const auto o = RuleGen::dns(RuleGen::DnsOptions::fromMap(options));
    return {{"error", o.error}, {"files", o.files}};
}

// -- Firewall --------------------------------------------------------------------

void Network::setFirewallSections(const QHash<QString, QString> &sections, const QString &when) {
    m_sections = sections;
    m_firewallAt = when;
    m_firewall = Net::parseFirewallSections(sections);
    save();
    emit firewallChanged();
    emit socketsChanged();  // listener verdicts depend on it
    rebuildFindings();
}

QVariantMap Network::firewall() const {
    const auto &f = m_firewall;
    QVariantMap out{{"collected", f.collected},
                    {"when", QDateTime::fromString(m_firewallAt, Qt::ISODate).toString("d MMM HH:mm")},
                    {"manager", f.manager()}};
    QVariantMap services;
    for (auto it = f.services.begin(); it != f.services.end(); ++it)
        services[it.key()] = it.value();
    out["services"] = services;
    out["ufw"] = QVariantMap{{"active", f.ufw.active}, {"logging", f.ufw.logging}, {"defaultIn", f.ufw.defaultIn},
                             {"defaultOut", f.ufw.defaultOut}, {"defaultRouted", f.ufw.defaultRouted}, {"rules", f.ufw.rules.size()}};
    QVariantList chains;
    for (const auto &c : f.chains)
        if (!c.hook.isEmpty())
            chains << QVariantMap{{"backend", c.backend}, {"family", c.family}, {"table", c.table}, {"name", c.name},
                                  {"hook", c.hook}, {"policy", c.policy}, {"rules", c.rules}};
    out["chains"] = chains;
    QVariantList zones;
    for (const auto &z : f.zones)
        if (z.active)
            zones << QVariantMap{{"name", z.name}, {"target", z.target}, {"interfaces", z.interfaces},
                                 {"services", z.services}, {"ports", z.ports}, {"rich", z.richRules}};
    out["zones"] = zones;
    out["dns"] = QVariantMap{{"dnssec", f.dns.dnssec}, {"dnsOverTls", f.dns.dnsOverTls}, {"llmnr", f.dns.llmnr},
                             {"mdns", f.dns.mdns}, {"servers", f.dns.servers}, {"mode", f.dns.resolvConfMode},
                             {"dnsmasq", f.dns.dnsmasq}, {"dnsmasqConfig", f.dns.dnsmasqConfig}};

    // What gets in, in the manager's own terms.
    QVariantList allowed, blocked;
    auto add = [](QVariantList &list, const QString &what, const QString &from, const QString &how) {
        list << QVariantMap{{"what", what}, {"from", from.isEmpty() ? "anywhere" : from}, {"how", how}};
    };
    if (f.manager() == "ufw") {
        for (const auto &r : f.ufw.rules) {
            if (r.direction != "in")
                continue;
            const QString what = r.ports.isEmpty() ? QString("everything") : r.ports + (r.proto.isEmpty() ? QString() : "/" + r.proto);
            const QString label = Net::service(r.ports.section(',', 0, 0).section('-', 0, 0).toInt(), r.proto).label;
            add(r.action == "accept" || r.action == "limit" ? allowed : blocked,
                label.isEmpty() ? what : what + " · " + label, (r.source.isEmpty() && r.family == "ip6" ? QString("anywhere") : r.source) + (r.family == "ip6" ? " (v6)" : ""),
                r.action + (r.iface.isEmpty() ? QString() : " on " + r.iface));
        }
    } else if (f.manager() == "firewalld") {
        for (const auto &z : f.zones) {
            if (!z.active)
                continue;
            for (const auto &s : z.services) add(allowed, s, z.sources.join(", "), "zone " + z.name);
            for (const auto &p : z.ports) add(allowed, p, z.sources.join(", "), "zone " + z.name);
        }
    } else {
        for (const auto &r : f.rules) {
            if (r.direction != "in" || r.ports.isEmpty())
                continue;
            const QString what = r.ports + (r.proto.isEmpty() ? QString() : "/" + r.proto);
            if (r.action == "accept") add(allowed, what, r.source, r.backend + " " + r.chain);
            else if (r.action == "drop" || r.action == "reject") add(blocked, what, r.source, r.backend + " " + r.chain);
        }
    }
    out["allowed"] = allowed;
    out["blocked"] = blocked;
    QVariantMap raw;
    for (auto it = f.raw.begin(); it != f.raw.end(); ++it)
        if (it.key() != "services")
            raw[it.key()] = it.value().left(200000);
    out["raw"] = raw;
    return out;
}

QVariantList Network::firewallRules() const {
    QVariantList out;
    for (const auto &r : m_firewall.rules)
        out << r.toMap();
    for (const auto &r : m_firewall.ufw.rules)
        out << r.toMap();
    return out;
}

void Network::rebuildFindings() {
    QHash<QString, int> plain;
    for (const auto &p : m_packets.all())
        if (p.plaintext)
            ++plain[p.proto];
    m_findings = NetAudit::findings(m_sockets, m_socketsComplete, m_firewall, plain);
    emit findingsChanged();
}

void Network::load() {
    QFile file(m_statePath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto o = QJsonDocument::fromJson(file.readAll()).object();
    QHash<QString, QString> sections;
    const auto s = o.value("firewall").toObject();
    for (auto it = s.begin(); it != s.end(); ++it)
        sections.insert(it.key(), it.value().toString());
    if (!sections.isEmpty()) {
        m_sections = sections;
        m_firewallAt = o.value("firewallAt").toString();
        m_firewall = Net::parseFirewallSections(sections);
    }
}

void Network::save() const {
    QJsonObject sections;
    for (auto it = m_sections.begin(); it != m_sections.end(); ++it)
        sections.insert(it.key(), it.value());
    const QJsonObject root{{"firewallAt", m_firewallAt}, {"firewall", sections}};
    // The firewall's rules map out what's reachable here; keep them private.
    const QString dir = QFileInfo(m_statePath).absolutePath();
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile file(m_statePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.commit();
}
